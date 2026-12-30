#include "x86simdsort-static-incl.h"
#include <chrono>
#include <cstdio>
#include <vector>
#include <cstring>
#include <cstdlib>
#include <algorithm>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static inline uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
int main(){ size_t n=1<<24; std::vector<uint64_t> a(n),w(n); uint64_t s=9; for(auto&x:a)x=sm(s)>>24;
 std::vector<uint64_t> p=a; std::sort(p.begin(),p.end()); // to make chunked input: shuffle within chunks
 for(size_t c: {1ul<<24, 1ul<<22, 1ul<<20, 1ul<<18, 1ul<<16, 1ul<<14, 1ul<<12}){
  // chunk-partitioned input: chunk j contains the j-th value range, internally random
  std::vector<uint64_t> in=p; uint64_t s2=3; for(size_t o=0;o<n;o+=c) for(size_t i=c-1;i>0;i--){ size_t j=sm(s2)%(i+1); std::swap(in[o+i],in[o+j]); }
  double best=1e9; for(int r=0;r<3;r++){ w=in; double t0=now(); for(size_t o=0;o<n;o+=c) x86simdsortStatic::qsort(w.data()+o,c); best=std::min(best,now()-t0);} 
  printf("xss u64 chunks of %8zu: %.2f ms (%.2f ns/key)\n",c,best*1e3,best*1e9/n);} }
