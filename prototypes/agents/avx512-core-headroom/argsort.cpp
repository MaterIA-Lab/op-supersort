// uint32 argsort references on AVX-512: const keys in, uint32 permutation out (ties in any order).
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <numeric>
#include <vector>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "../narrow-tag-argsort/narrow_argsort.hpp"
static uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static void flush(const void*p,size_t b){const char*c=(const char*)p;for(size_t i=0;i<b;i+=64)_mm_clflushopt((void*)(c+i));_mm_mfence();}
using F=std::function<void(const uint32_t*,uint32_t*,size_t)>;
int main(int argc,char**argv){
  size_t n=strtoull(argv[1],0,0); uint64_t seed=strtoull(argv[2],0,0); int reps=atoi(argv[3]); int dist=argc>4?atoi(argv[4]):0; const char* only=argc>5?argv[5]:"";
  std::vector<uint32_t> k(n), out(n); uint64_t s=seed; for(auto&x:k) x=dist==1? (uint32_t)(sm(s)%1000) : dist==2 ? (uint32_t)(sm(s)&0xFFFFF) : (uint32_t)sm(s);
  std::vector<std::pair<const char*,F>> M={
   {"vq_tags",[](const uint32_t*k,uint32_t*o,size_t n){ uint64_t*t=(uint64_t*)aligned_alloc(64,(n*8+63)/64*64); for(size_t i=0;i<n;i++) t[i]=((uint64_t)k[i]<<32)|i; hwy::VQSort(t,n,hwy::SortAscending()); for(size_t i=0;i<n;i++) o[i]=(uint32_t)t[i]; free(t);}},
   {"xss_tags",[](const uint32_t*k,uint32_t*o,size_t n){ uint64_t*t=(uint64_t*)aligned_alloc(64,(n*8+63)/64*64); for(size_t i=0;i<n;i++) t[i]=((uint64_t)k[i]<<32)|i; x86simdsortStatic::qsort(t,n); for(size_t i=0;i<n;i++) o[i]=(uint32_t)t[i]; free(t);}},
   {"xss_kv32",[](const uint32_t*k,uint32_t*o,size_t n){ uint32_t*c=(uint32_t*)aligned_alloc(64,(n*4+63)/64*64); memcpy(c,k,n*4); for(size_t i=0;i<n;i++) o[i]=(uint32_t)i; x86simdsortStatic::keyvalue_qsort(c,o,n); free(c);}},
   {"vq_k32v32",[](const uint32_t*k,uint32_t*o,size_t n){ hwy::K32V32*t=(hwy::K32V32*)nta::alloc_huge(n*8); for(size_t i=0;i<n;i++){t[i].key=k[i];t[i].value=(uint32_t)i;} hwy::VQSort(t,n,hwy::SortAscending()); for(size_t i=0;i<n;i++) o[i]=t[i].value; free(t);}},
   {"vq_tags_huge",[](const uint32_t*k,uint32_t*o,size_t n){ uint64_t*t=(uint64_t*)nta::alloc_huge(n*8); for(size_t i=0;i<n;i++) t[i]=((uint64_t)k[i]<<32)|i; hwy::VQSort(t,n,hwy::SortAscending()); for(size_t i=0;i<n;i++) o[i]=(uint32_t)t[i]; free(t);}},
   {"xss_tags_huge",[](const uint32_t*k,uint32_t*o,size_t n){ uint64_t*t=(uint64_t*)nta::alloc_huge(n*8); for(size_t i=0;i<n;i++) t[i]=((uint64_t)k[i]<<32)|i; x86simdsortStatic::qsort(t,n); for(size_t i=0;i<n;i++) o[i]=(uint32_t)t[i]; free(t);}},
   {"xss_kv32_huge",[](const uint32_t*k,uint32_t*o,size_t n){ uint32_t*c=(uint32_t*)nta::alloc_huge(n*4); memcpy(c,k,n*4); for(size_t i=0;i<n;i++) o[i]=(uint32_t)i; x86simdsortStatic::keyvalue_qsort(c,o,n); free(c);}},
   {"nta_4096",[](const uint32_t*k,uint32_t*o,size_t n){ nta::argsort<false>(k,o,n,4096);}},
   {"msd_wide_2048",[](const uint32_t*k,uint32_t*o,size_t n){ nta::argsort<true>(k,o,n,2048);}},
   {"nta_1024",[](const uint32_t*k,uint32_t*o,size_t n){ nta::argsort<false>(k,o,n,1024);}},
   {"nta_2048",[](const uint32_t*k,uint32_t*o,size_t n){ nta::argsort<false>(k,o,n,2048);}},
   {"xss_argsort64",[](const uint32_t*k,uint32_t*o,size_t n){ size_t*a=(size_t*)aligned_alloc(64,(n*8+63)/64*64); for(size_t i=0;i<n;i++)a[i]=i; x86simdsortStatic::argsort(k,a,n); for(size_t i=0;i<n;i++) o[i]=(uint32_t)a[i]; free(a);}},
  };
  for(int r=-1;r<reps;r++) for(size_t m=0;m<M.size();m++){ auto&mm=M[(m+(r<0?0:r))%M.size()]; if(*only && !strstr(only,mm.first)) continue;
    memset(out.data(),0,n*4); flush(k.data(),n*4); flush(out.data(),n*4);
    double t0=now(); mm.second(k.data(),out.data(),n); double t=now()-t0;
    bool ok=true; std::vector<uint8_t> seen(n,0); for(size_t i=0;i<n&&ok;i++){ if(out[i]>=n||seen[out[i]]) ok=false; else seen[out[i]]=1; if(i&&k[out[i-1]]>k[out[i]]) ok=false; }
    bool stable=true; for(size_t i=1;i<n;i++) if(k[out[i-1]]==k[out[i]] && out[i-1]>out[i]) {stable=false;break;}
    if(r>=0) printf("argsort,%zu,%llu,%d,%d,%s,%.6f,%s\n",n,(unsigned long long)seed,dist,r,mm.first,t*1e3,ok?(stable?"ok":"ok-unstable"):"BAD"); }
}
