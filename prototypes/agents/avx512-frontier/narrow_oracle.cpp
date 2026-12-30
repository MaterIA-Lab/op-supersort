// Oracle kill test for lane-width descent: assume partition into span<2^32 chunks is free.
#include "x86simdsort-static-incl.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <algorithm>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static inline uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
static void narrow_sort(uint64_t* a, size_t n, uint64_t base){ uint32_t* b=(uint32_t*)a;
  for(size_t i=0;i<n;i++) b[i]=(uint32_t)(a[i]-base);
  x86simdsortStatic::qsort(b,n);
  for(size_t i=n;i-->0;) a[i]=base+b[i]; }
int main(int argc,char**argv){ size_t n=atoll(argv[1]); int S=atoi(argv[2]); uint64_t seed=atoll(argv[3]);
 uint64_t s=seed, B=sm(s)>>1; size_t chunks=1ull<<(S-32), cn=n/chunks;
 std::vector<uint64_t> full(n), part(n), w(n);
 for(size_t i=0;i<n;i++) full[i]=B+(sm(s)>>(64-S));
 // oracle input: same multiset arranged so chunk j holds exactly the keys with (k-B)>>32 == j (counts vary)
 part=full; std::vector<size_t> cnt(chunks+1,0); for(auto k:part) cnt[((k-B)>>32)+1]++; for(size_t j=0;j<chunks;j++)cnt[j+1]+=cnt[j];
 { std::vector<size_t> o(cnt.begin(),cnt.end()-1); for(auto k:full) part[o[(k-B)>>32]++]=k; }
 std::vector<uint64_t> ref=full; std::sort(ref.begin(),ref.end()); std::vector<char> ev(768ull<<20,1);
 std::vector<double> ta,tb;
 for(int r=-1;r<7;r++){
  memcpy(w.data(),full.data(),n*8); for(size_t i=0;i<ev.size();i+=64)ev[i]++;
  double t0=now(); x86simdsortStatic::qsort(w.data(),n); double t1=now(); if(memcmp(w.data(),ref.data(),n*8)){puts("FAIL xss");return 3;}
  memcpy(w.data(),part.data(),n*8); for(size_t i=0;i<ev.size();i+=64)ev[i]++;
  double t2=now(); for(size_t j=0;j<chunks;j++) narrow_sort(w.data()+cnt[j],cnt[j+1]-cnt[j],B+(j<<32)); double t3=now();
  if(memcmp(w.data(),ref.data(),n*8)){puts("FAIL oracle");return 3;}
  if(r>=0){ta.push_back((t1-t0)*1e3);tb.push_back((t3-t2)*1e3);} }
 std::sort(ta.begin(),ta.end());std::sort(tb.begin(),tb.end());
 printf("n=%zu S=%d seed=%llu chunks=%zu: xss_u64 %.2f ms, oracle(narrow after free partition) %.2f ms, ratio %.2fx\n",n,S,(unsigned long long)seed,chunks,ta[3],tb[3],ta[3]/tb[3]); (void)cn; }
