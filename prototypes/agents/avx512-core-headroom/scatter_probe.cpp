// One write-combining scatter pass of uint64 tags by the top DB key bits (idea 22 kill estimate).
#include <chrono>
#include <cstdio>
#include <vector>
#include "wc_radix.hpp"
static uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
template<int DB> void go(size_t n){ std::vector<uint64_t> t(n); uint64_t s=104729; for(size_t i=0;i<n;i++) t[i]=(sm(s)<<32)|i;
  uint64_t* d=(uint64_t*)aligned_alloc(64,n*8); memset(d,0,n*8); std::vector<size_t> off(1u<<DB,0);
  for(auto x:t) off[x>>(64-DB)]++; size_t a=0; for(auto&o:off){size_t c=o;o=a;a+=c;}
  double best=1e9; for(int r=0;r<5;r++){ auto t0=std::chrono::steady_clock::now(); wcr::pass<uint64_t,true,DB>(t.data(),d,n,off.data(),64-DB); best=std::min(best,std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count()); }
  bool ok=true; for(size_t i=1;i<n;i++) if((d[i-1]>>(64-DB))>(d[i]>>(64-DB))) ok=false;
  printf("u64 tags n=%zu digit_bits=%d one NT write-combining pass: %.2f ns/key %s\n",n,DB,best*1e9/n,ok?"ok":"BAD"); free(d);}
int main(){ size_t n=1<<24; go<8>(n); go<10>(n); go<12>(n); }
