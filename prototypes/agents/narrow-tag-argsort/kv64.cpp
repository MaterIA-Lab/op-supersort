// In-place key-value sort of parallel uint64 key and uint64 value arrays (ties in any order):
// libraries vs bucket-local narrow tags. author: agent:claude-opus-5-5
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
struct alignas(16) P { uint64_t k, v; };
template<int DB> static void scatter(const uint64_t* __restrict k, const uint64_t* __restrict val, size_t n, uint64_t mn, int shift, P* __restrict dst, const size_t* off){
  constexpr unsigned D=1u<<DB; constexpr int L=4; P (*buf)[L]=(P(*)[L])aligned_alloc(64,sizeof(P)*L*D); size_t* pos=(size_t*)malloc(8*D);
  for(unsigned d=0;d<D;d++) pos[d]=off[d];
  for(size_t i=0;i<n;i++){ uint64_t kk=k[i]-mn; unsigned d=(unsigned)(kk>>shift); size_t p=pos[d]++; unsigned slot=p&(L-1); buf[d][slot]=P{kk,val[i]};
    if(slot==L-1){ size_t base=p-(L-1); __m512i v=_mm512_load_si512((const void*)buf[d]);
      if(base>=off[d]) _mm512_stream_si512((__m512i*)(dst+base),v); else _mm512_mask_storeu_epi64((uint64_t*)(dst+base),(__mmask8)(0xFFu<<(2*(off[d]-base))),v);} }
  for(unsigned d=0;d<D;d++){ size_t p=pos[d], base=p&~(size_t)(L-1); if(p==base) continue; size_t lo=off[d]>base?off[d]-base:0, hi=p-base; if(lo>=hi) continue;
    __m512i v=_mm512_load_si512((const void*)buf[d]); unsigned m=((1u<<(2*hi))-1)&~((1u<<(2*lo))-1); _mm512_mask_storeu_epi64((uint64_t*)(dst+base),(__mmask8)m,v);}
  _mm_sfence(); free(pos); free(buf);
}
// WIDE: 0 narrow tags, 2 composition with x86-simd-sort keyvalue per bucket
template<int DB,int WIDE> static void run(uint64_t* k,uint64_t* val,size_t n,uint64_t mn,int rb){
  constexpr unsigned D=1u<<DB; int shift=rb-DB; size_t* off=(size_t*)calloc(D+1,8); uint32_t* h=(uint32_t*)calloc(D,4);
  for(size_t i=0;i<n;i++) h[(k[i]-mn)>>shift]++; size_t acc=0,mxb=0; for(unsigned d=0;d<D;d++){off[d]=acc;acc+=h[d];mxb=std::max<size_t>(mxb,h[d]);} off[D]=n; free(h);
  P* T=(P*)nta::alloc_huge(n*sizeof(P)); scatter<DB>(k,val,n,mn,shift,T,off);
  uint64_t* B=(uint64_t*)nta::alloc64(2*mxb*8+64);
  for(unsigned d=0;d<D;d++){ size_t m=off[d+1]-off[d]; if(!m) continue; P* t=T+off[d]; uint64_t* ko=k+off[d]; uint64_t* vo=val+off[d];
    int L=m>1?64-__builtin_clzll(m-1):1; uint64_t rmask=(1ull<<shift)-1;
    if(WIDE==2 || shift+L>64){ for(size_t j=0;j<m;j++){ko[j]=t[j].k+mn; vo[j]=t[j].v;} x86simdsortStatic::keyvalue_qsort(ko,vo,m); continue; }
    for(size_t j=0;j<m;j++) B[j]=((t[j].k&rmask)<<L)|j; hwy::VQSort(B,m,hwy::SortAscending()); uint64_t jm=(1ull<<L)-1;
    for(size_t x=0;x<m;x++){ const P& q=t[B[x]&jm]; ko[x]=q.k+mn; vo[x]=q.v; } }
  free(B); free(T); free(off);
}
template<int WIDE> static void ntakv(uint64_t* k,uint64_t* v,size_t n){
  uint64_t mn=~0ull,mx=0; for(size_t i=0;i<n;i++){mn=std::min(mn,k[i]);mx=std::max(mx,k[i]);}
  uint64_t r=mx-mn; if(!r) return; int rb=64-__builtin_clzll(r);
  int want=63-__builtin_clzll(std::max<size_t>(1,n/2048)); want=std::max(want,rb-52); int db=std::max(1,std::min({want,rb,14}));
  switch(db){
#define C(x) case x: run<x,WIDE>(k,v,n,mn,rb); break;
  C(1)C(2)C(3)C(4)C(5)C(6)C(7)C(8)C(9)C(10)C(11)C(12)C(13)C(14)
#undef C
  }
}
using F=std::function<void(uint64_t*,uint64_t*,size_t)>;
int main(int argc,char**argv){ size_t n=strtoull(argv[1],0,0); uint64_t seed=strtoull(argv[2],0,0); int reps=atoi(argv[3]); const char* only=argc>4?argv[4]:"";
  std::vector<uint64_t> k0(n), v0(n), k(n), v(n); uint64_t s=seed; for(size_t i=0;i<n;i++){k0[i]=sm(s); v0[i]=sm(s);}
  // reference result: sort (key, value) pairs by key; values of equal keys compared as multisets
  std::vector<std::pair<uint64_t,uint64_t>> ref(n); for(size_t i=0;i<n;i++) ref[i]={k0[i],v0[i]}; std::sort(ref.begin(),ref.end());
  std::vector<std::pair<const char*,F>> M={
   {"xss_kv",[](uint64_t*k,uint64_t*v,size_t n){ x86simdsortStatic::keyvalue_qsort(k,v,n);}},
   {"vq_k64v64",[](uint64_t*k,uint64_t*v,size_t n){ hwy::K64V64*t=(hwy::K64V64*)nta::alloc_huge(n*16); for(size_t i=0;i<n;i++){t[i].key=k[i];t[i].value=v[i];} hwy::VQSort(t,n,hwy::SortAscending()); for(size_t i=0;i<n;i++){k[i]=t[i].key;v[i]=t[i].value;} free(t);}},
   {"msd_wide_xss",[](uint64_t*k,uint64_t*v,size_t n){ ntakv<2>(k,v,n);}},
   {"nta_kv",[](uint64_t*k,uint64_t*v,size_t n){ ntakv<0>(k,v,n);}},
  };
  for(int r=-1;r<reps;r++) for(size_t m=0;m<M.size();m++){ auto&mm=M[(m+(r<0?0:r))%M.size()]; if(*only&&!strstr(only,mm.first)) continue;
    memcpy(k.data(),k0.data(),n*8); memcpy(v.data(),v0.data(),n*8); flush(k.data(),n*8); flush(v.data(),n*8);
    double t0=now(); mm.second(k.data(),v.data(),n); double t=now()-t0;
    // verify: keys sorted, and (key,value) multiset preserved: sort each equal-key run's values and compare to ref
    bool ok=true; for(size_t i=0;i<n&&ok;){ size_t j=i; while(j<n&&k[j]==k[i]) j++; std::vector<uint64_t> a(v.begin()+i,v.begin()+j); std::sort(a.begin(),a.end());
      for(size_t x=i;x<j&&ok;x++) ok = ref[x].first==k[x] && ref[x].second==a[x-i]; i=j; }
    if(r>=0) printf("kv64,%zu,%llu,0,%d,%s,%.6f,%s\n",n,(unsigned long long)seed,r,mm.first,t*1e3,ok?"ok":"BAD"); }
}
