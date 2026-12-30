// Stable uint32 argsort on AVX-512: packed u64 tags vs separate key/value lanes.
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <sys/mman.h>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
static uint64_t sm(uint64_t &s){uint64_t z=(s+=0x9e3779b97f4a7c15ULL);z=(z^(z>>30))*0xbf58476d1ce4e5b9ULL;z=(z^(z>>27))*0x94d049bb133111ebULL;return z^(z>>31);}
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static void flush(const void*p,size_t b){const char*c=(const char*)p;for(size_t i=0;i<b;i+=64)_mm_clflushopt((void*)(c+i));_mm_mfence();}
static void* scratch(size_t b, bool pre){ void*p=mmap(0,b,3,MAP_PRIVATE|MAP_ANONYMOUS|(pre?MAP_POPULATE:0),-1,0); return p;}
// Contract: immutable uint32 keys, reused uint32 output of stable source indices. Scratch mapped inside the timer.
static void packed_vq(const uint32_t*k,uint32_t*out,size_t n){
  uint64_t*t=(uint64_t*)scratch(n*8,false);
  for(size_t i=0;i<n;i++) t[i]=(uint64_t(k[i])<<32)|i;
  hwy::VQSort(t,n,hwy::SortAscending());
  for(size_t i=0;i<n;i++) out[i]=(uint32_t)t[i];
  munmap(t,n*8);}
static void packed_xss(const uint32_t*k,uint32_t*out,size_t n){
  uint64_t*t=(uint64_t*)scratch(n*8,false);
  for(size_t i=0;i<n;i++) t[i]=(uint64_t(k[i])<<32)|i;
  x86simdsortStatic::qsort(t,n);
  for(size_t i=0;i<n;i++) out[i]=(uint32_t)t[i];
  munmap(t,n*8);}
// Separate 16-lane key and value vectors, then exact repair of equal-key runs for stability.
static void kv_xss(const uint32_t*k,uint32_t*out,size_t n){
  uint32_t*kk=(uint32_t*)scratch(n*4,false);
  memcpy(kk,k,n*4);
  for(size_t i=0;i<n;i++) out[i]=(uint32_t)i;
  x86simdsortStatic::keyvalue_qsort(kk,out,n);
  for(size_t i=0;i+1<n;){ if(kk[i]!=kk[i+1]){i++;continue;} size_t j=i+1; while(j+1<n&&kk[j+1]==kk[i]) j++; std::sort(out+i,out+j+1); i=j+1; }
  munmap(kk,n*4);}
int main(int argc,char**argv){
  size_t n=strtoull(argv[1],0,10); uint64_t seed=strtoull(argv[2],0,10); int reps=atoi(argv[3]); int dist=argc>4?atoi(argv[4]):32;
  std::vector<uint32_t> k(n), ref(n), out(n);
  uint64_t s=seed; for(auto&x:k){ x=(uint32_t)sm(s); if(dist<32) x&=(1u<<dist)-1; }
  { std::vector<uint64_t> t(n); for(size_t i=0;i<n;i++) t[i]=(uint64_t(k[i])<<32)|i; std::sort(t.begin(),t.end()); for(size_t i=0;i<n;i++) ref[i]=(uint32_t)t[i]; }
  const char* names[]={"packed_vq","packed_xss","kv_xss"};
  for(int r=-1;r<reps;r++) for(int mi=0;mi<3;mi++){ int m=(mi+r+1)%3; memset(out.data(),0xff,n*4); flush(k.data(),n*4); flush(out.data(),n*4);
    double t0=now(); if(m==0)packed_vq(k.data(),out.data(),n); else if(m==1)packed_xss(k.data(),out.data(),n); else kv_xss(k.data(),out.data(),n); double t1=now();
    if(memcmp(out.data(),ref.data(),n*4)){fprintf(stderr,"VERIFY FAIL %s\n",names[m]);return 2;}
    if(r>=0) printf("argsort,%zu,%llu,%d,%d,%s,%.4f,%.4f\n",n,(unsigned long long)seed,dist,r,names[m],(t1-t0)*1e3,(t1-t0)*1e9/n);}
}
