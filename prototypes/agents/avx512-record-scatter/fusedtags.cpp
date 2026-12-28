// author: agent:claude-opus-5-5. Build: g++ -O3 -march=native -std=c++20 -Ilab/ext/x86-simd-sort/src fusedtags.cpp -o fusedtags
// Kill test idea 21: is a tag radix partition free inside the key-extraction pass of 64/128-byte rows?
#include <immintrin.h>
#include <sys/mman.h>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <sched.h>
#include <vector>
#include <algorithm>
#include "x86simdsort-static-incl.h"
static double now(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static void flush(const void* p,size_t b){for(size_t i=0;i<b;i+=64)_mm_clflushopt((void*)((const char*)p+i));_mm_mfence();}
template<int R> struct alignas(64) Row{uint32_t key,pad;uint64_t id;uint64_t w[R/8-2];};
constexpr int BB=11; constexpr size_t NB=1u<<BB; constexpr size_t CAP=1536; // fixed capacity per bucket
alignas(64) static uint64_t wc[NB][8]; static uint32_t fill[NB]; static size_t pos[NB];
template<int R> void run(size_t n){
  Row<R>* src=(Row<R>*)aligned_alloc(64,n*R); uint64_t* tags=(uint64_t*)aligned_alloc(64,n*8); uint64_t* bk=(uint64_t*)aligned_alloc(64,NB*CAP*8);
  uint64_t s=5; for(size_t i=0;i<n;i++){s=s*6364136223846793005ull+1442695040888963407ull; src[i].key=s>>32; src[i].id=i; for(int w=0;w<R/8-2;w++)src[i].w[w]=s*w;}
  memset(tags,0,n*8); memset(bk,0,NB*CAP*8);
  for(int r=0;r<4;r++){
    flush(src,n*R); flush(tags,n*8); flush(bk,NB*CAP*8);
    double t0=now(); for(size_t i=0;i<n;i++) tags[i]=((uint64_t)src[i].key<<32)|i; double t1=now();
    double t2=now(); x86simdsortStatic::qsort(tags,n); double t3=now();
    flush(src,n*R); flush(bk,NB*CAP*8);
    // fused: extract and scatter tags into fixed-capacity buckets through 64-byte WC buffers (NT flush)
    double t4=now();
    for(size_t b=0;b<NB;b++){fill[b]=0;pos[b]=b*CAP;}
    bool over=false;
    for(size_t i=0;i<n;i++){ uint32_t k=src[i].key; size_t b=k>>(32-BB); uint32_t f=fill[b]; wc[b][f]=((uint64_t)k<<32)|i;
      if(++f==8){ if(pos[b]+8>(b+1)*CAP){over=true;} else {_mm512_stream_si512((__m512i*)(bk+pos[b]),_mm512_load_si512(wc[b])); pos[b]+=8;} f=0;} fill[b]=f; }
    _mm_sfence(); double t5=now();
    // per-bucket sort in L1
    double t6=now(); size_t tot=0;
    for(size_t b=0;b<NB;b++){ size_t m=pos[b]-b*CAP; memcpy(bk+pos[b],wc[b],fill[b]*8); m+=fill[b]; x86simdsortStatic::qsort(bk+b*CAP,m); tot+=m;} double t7=now();
    // verify bucket concatenation equals sorted tags
    bool ok=!over && tot==n; size_t o=0; for(size_t b=0;b<NB && ok;b++){ size_t m=pos[b]-b*CAP+fill[b]; if(memcmp(bk+b*CAP,tags+o,m*8)) ok=false; o+=m;}
    if(r) printf("R=%d extract %.2f fullsort %.2f | fused_extract_scatter %.2f bucket_sorts %.2f ok=%d\n",R,t1-t0,t3-t2,t5-t4,t7-t6,ok);
  }
}
int main(){cpu_set_t cs;CPU_ZERO(&cs);CPU_SET(2,&cs);sched_setaffinity(0,sizeof(cs),&cs); run<64>(1<<21); run<128>(1<<20);}
