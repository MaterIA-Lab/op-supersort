// software write-combining scatter probe with 64B NT flushes
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include <chrono>
#include <immintrin.h>
#include <sched.h>
int main(){cpu_set_t c;CPU_ZERO(&c);CPU_SET(2,&c);sched_setaffinity(0,sizeof c,&c);
 size_t n=1<<24; uint64_t s=271; uint32_t*a=(uint32_t*)aligned_alloc(64,n*4),*t=(uint32_t*)aligned_alloc(64,n*4+(1<<20)); memset(t,0,n*4);
 for(size_t i=0;i<n;i++){s=s*6364136223846793005ull+1442695040888963407ull;a[i]=uint32_t(s>>32);}
 for(int F:{256,1024,4096}){ int sh=32-__builtin_ctz(F);
  std::vector<size_t> h(F+1,0); for(size_t i=0;i<n;i++) h[a[i]>>sh]++; size_t acc=0; for(int b=0;b<F;b++){size_t x=h[b];h[b]=acc;acc+=x;}
  // bucket starts must be 64B aligned for pure NT; pad each bucket start up to 16 elements -> use padded layout
  std::vector<size_t> ps(F); size_t pacc=0; for(int b=0;b<F;b++){ps[b]=pacc; size_t cnt=(b+1<F?h[b+1]:n)-h[b]; pacc+=(cnt+15)/16*16;}
  uint32_t* buf=(uint32_t*)aligned_alloc(64,F*64); std::vector<uint32_t> fill(F);
  double best=1e9; for(int r=0;r<3;r++){ std::vector<size_t> p(ps); std::fill(fill.begin(),fill.end(),0); auto t0=std::chrono::steady_clock::now();
   for(size_t i=0;i<n;i++){uint32_t k=a[i]; uint32_t b=k>>sh; uint32_t f=fill[b]; buf[b*16+f]=k; f++; if(f==16){ _mm512_stream_si512((__m512i*)(t+p[b]),_mm512_load_si512(buf+b*16)); p[b]+=16; f=0;} fill[b]=f;}
   for(int b=0;b<F;b++) for(uint32_t j=0;j<fill[b];j++) t[p[b]+j]=buf[b*16+j];
   _mm_sfence(); auto t1=std::chrono::steady_clock::now(); double ms=std::chrono::duration<double,std::milli>(t1-t0).count(); if(ms<best)best=ms;}
  printf("swwc fanout=%d best_ms=%.2f (%.2f ns/key)\n",F,best,best*1e6/n); free(buf);}
}
