// uint64-key argsort (uint32 index output): libraries vs bucket-local narrow tags (64-bit tags instead of 128-bit pairs).
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <vector>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "narrow_argsort.hpp"
static uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static void flush(const void*p,size_t b){const char*c=(const char*)p;for(size_t i=0;i<b;i+=64)_mm_clflushopt((void*)(c+i));_mm_mfence();}
struct alignas(16) P { uint64_t k, i; };
// Line stores for the write-combining scatter: 64-byte streaming store (AVX-512 or two AVX2 halves),
// and a plain copy of pairs [lo, hi) for the partial head/tail lines of a bucket.
static inline void line_full(P* dst, const P* src) {
#if defined(__AVX512F__)
  _mm512_stream_si512((__m512i*)dst, _mm512_load_si512((const void*)src));
#else
  _mm256_stream_si256((__m256i*)dst, _mm256_load_si256((const __m256i*)src));
  _mm256_stream_si256((__m256i*)dst + 1, _mm256_load_si256((const __m256i*)src + 1));
#endif
}
static inline void line_part(P* dst, const P* src, size_t lo, size_t hi) { for (size_t x = lo; x < hi; x++) dst[x] = src[x]; }
// scatter (key - mn, i) pairs by digit, write-combined in 64-byte lines (4 pairs)
template<int DB> static void scatter64(const uint64_t* __restrict k, size_t n, uint64_t mn, int shift, P* __restrict dst, const size_t* off){
  constexpr unsigned D=1u<<DB; constexpr int L=4; P (*buf)[L]=(P(*)[L])aligned_alloc(64,sizeof(P)*L*D); size_t* pos=(size_t*)malloc(8*D);
  for(unsigned d=0;d<D;d++) pos[d]=off[d];
  for(size_t i=0;i<n;i++){ uint64_t kk=k[i]-mn; unsigned d=(unsigned)(kk>>shift); size_t p=pos[d]++; unsigned slot=p&(L-1); buf[d][slot]=P{kk,i};
    if(slot==L-1){ size_t base=p-(L-1);
      if(base>=off[d]) line_full(dst+base,buf[d]); else line_part(dst+base,buf[d],off[d]-base,L);} }
  for(unsigned d=0;d<D;d++){ size_t p=pos[d], base=p&~(size_t)(L-1); if(p==base) continue; size_t lo=off[d]>base?off[d]-base:0, hi=p-base; if(lo>=hi) continue;
    line_part(dst+base,buf[d],lo,hi);}
  _mm_sfence(); free(pos); free(buf);
}
template<int DB,int WIDE> static void run64(const uint64_t* k,uint32_t* out,size_t n,uint64_t mn,int rb){
  constexpr unsigned D=1u<<DB; int shift=rb-DB; size_t* off=(size_t*)calloc(D+1,8); uint32_t* h=(uint32_t*)calloc(D,4);
  for(size_t i=0;i<n;i++) h[(k[i]-mn)>>shift]++; size_t acc=0,mxb=0; for(unsigned d=0;d<D;d++){off[d]=acc;acc+=h[d];mxb=std::max<size_t>(mxb,h[d]);} off[D]=n; free(h);
  P* T=(P*)nta::alloc_huge(n*sizeof(P)); scatter64<DB>(k,n,mn,shift,T,off);
  uint64_t* B=(uint64_t*)nta::alloc64(2*mxb*8+64);
  for(unsigned d=0;d<D;d++){ size_t m=off[d+1]-off[d]; P* t=T+off[d]; uint32_t* o=out+off[d]; if(!m) continue; if(m==1){o[0]=(uint32_t)t[0].i;continue;}
    if(shift==0 && WIDE!=1 && WIDE!=2){ for(size_t j=0;j<m;j++) o[j]=(uint32_t)t[j].i; continue; } // the digit is the whole key: bucket already in stable order
    int L=64-__builtin_clzll(m-1); uint64_t rmask= shift>=64?~0ull:((1ull<<shift)-1);
    if(WIDE==2){ uint64_t* kk=B; uint64_t* vv=B+mxb; for(size_t j=0;j<m;j++){kk[j]=t[j].k; vv[j]=t[j].i;}
      x86simdsortStatic::keyvalue_qsort(kk,vv,m); for(size_t j=0;j<m;j++) o[j]=(uint32_t)vv[j]; continue; }
    if(WIDE==1 || shift+L>64){ hwy::K64V64* kv=(hwy::K64V64*)t; for(size_t j=0;j<m;j++){ uint64_t kk=t[j].k, ii=t[j].i; kv[j].key=kk; kv[j].value=ii; }
      hwy::VQSort(kv,m,hwy::SortAscending()); for(size_t j=0;j<m;j++) o[j]=(uint32_t)kv[j].value; continue; }
    for(size_t j=0;j<m;j++) B[j]=((t[j].k&rmask)<<L)|j; if(WIDE==3) x86simdsortStatic::qsort(B,m); else hwy::VQSort(B,m,hwy::SortAscending()); uint64_t jm=(1ull<<L)-1;
    for(size_t x=0;x<m;x++) o[x]=(uint32_t)t[B[x]&jm].i; }
  free(B); free(T); free(off);
}
template<int WIDE> static void nta64(const uint64_t* k,uint32_t* out,size_t n){
  uint64_t mn=~0ull,mx=0; for(size_t i=0;i<n;i++){mn=std::min(mn,k[i]);mx=std::max(mx,k[i]);}
  uint64_t r=mx-mn; if(!r){for(size_t i=0;i<n;i++)out[i]=(uint32_t)i;return;} int rb=64-__builtin_clzll(r);
  int want=63-__builtin_clzll(std::max<size_t>(1,n/2048)); want=std::max(want,rb-52); // keep remainder + local position within 64 bits
  int db=std::max(1,std::min({want,rb,14}));
  switch(db){
#define C(x) case x: run64<x,WIDE>(k,out,n,mn,rb); break;
  C(1)C(2)C(3)C(4)C(5)C(6)C(7)C(8)C(9)C(10)C(11)C(12)C(13)C(14)
#undef C
  }
}
using F=std::function<void(const uint64_t*,uint32_t*,size_t)>;
int main(int argc,char**argv){ size_t n=strtoull(argv[1],0,0); uint64_t seed=strtoull(argv[2],0,0); int reps=atoi(argv[3]); const char* only=argc>4?argv[4]:""; int dist=argc>5?atoi(argv[5]):0;
  std::vector<uint64_t> k(n); std::vector<uint32_t> out(n); uint64_t s=seed; for(auto&x:k){ x=sm(s); if(dist==1) x%=1000; else if(dist==2) x&=(1ull<<40)-1; }
  if(dist==3) std::sort(k.begin(),k.end()); if(dist==4) std::sort(k.rbegin(),k.rend());
  if(dist==5){ std::sort(k.begin(),k.end()); for(size_t i=0;i<n/100;i++){ size_t a=sm(s)%n,b=sm(s)%n; std::swap(k[a],k[b]); } } // 1% random swaps
  std::vector<std::pair<const char*,F>> M={
   {"vq_k64v64",[](const uint64_t*k,uint32_t*o,size_t n){ hwy::K64V64*t=(hwy::K64V64*)nta::alloc_huge(n*16); for(size_t i=0;i<n;i++){t[i].key=k[i];t[i].value=i;} hwy::VQSort(t,n,hwy::SortAscending()); for(size_t i=0;i<n;i++) o[i]=(uint32_t)t[i].value; free(t);}},
   {"xss_kv64",[](const uint64_t*k,uint32_t*o,size_t n){ uint64_t*c=(uint64_t*)nta::alloc_huge(n*8); uint64_t*v=(uint64_t*)nta::alloc_huge(n*8); memcpy(c,k,n*8); for(size_t i=0;i<n;i++)v[i]=i; x86simdsortStatic::keyvalue_qsort(c,v,n); for(size_t i=0;i<n;i++)o[i]=(uint32_t)v[i]; free(c); free(v);}},
   {"xss_argsort64",[](const uint64_t*k,uint32_t*o,size_t n){ size_t*a=(size_t*)nta::alloc_huge(n*8); for(size_t i=0;i<n;i++)a[i]=i; x86simdsortStatic::argsort(k,a,n); for(size_t i=0;i<n;i++)o[i]=(uint32_t)a[i]; free(a);}},
   {"msd_wide64",[](const uint64_t*k,uint32_t*o,size_t n){ nta64<1>(k,o,n);}},
   {"msd_wide64_xss",[](const uint64_t*k,uint32_t*o,size_t n){ nta64<2>(k,o,n);}},
   {"nta64_xssinner",[](const uint64_t*k,uint32_t*o,size_t n){ nta64<3>(k,o,n);}},
   {"nta64",[](const uint64_t*k,uint32_t*o,size_t n){ nta64<0>(k,o,n);}},
  };
  for(int r=-1;r<reps;r++) for(size_t m=0;m<M.size();m++){ auto&mm=M[(m+(r<0?0:r))%M.size()]; if(*only&&!strstr(only,mm.first)) continue;
    memset(out.data(),0,n*4); flush(k.data(),n*8); flush(out.data(),n*4); double t0=now(); mm.second(k.data(),out.data(),n); double t=now()-t0;
    bool ok=true; std::vector<uint8_t> seen(n,0); for(size_t i=0;i<n&&ok;i++){ if(out[i]>=n||seen[out[i]]) ok=false; else seen[out[i]]=1; if(i&&k[out[i-1]]>k[out[i]]) ok=false; }
    if(r>=0) printf("argsort64,%zu,%llu,%d,%d,%s,%.6f,%s\n",n,(unsigned long long)seed,dist,r,mm.first,t*1e3,ok?"ok":"BAD"); }
}
