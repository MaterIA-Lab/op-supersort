// vqsort on records already stored in hwy::K64V64 layout {value, key}: no conversion.
#include "hwy/contrib/sort/vqsort.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <algorithm>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static inline uint64_t splitmix(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
int main(int argc,char**argv){ size_t n=atoll(argv[1]); uint64_t seed=atoll(argv[2]); int reps=atoi(argv[3]);
 std::vector<hwy::K64V64> in(n), w(n); uint64_t s=seed, s2=seed^0xABCDEF; std::vector<uint64_t> keys(n);
 for(size_t i=0;i<n;i++){keys[i]=splitmix(s);} for(size_t i=0;i<n;i++){in[i].key=keys[i]; in[i].value=splitmix(s2);}  // same keys/values as bench kv
 std::sort(keys.begin(),keys.end()); std::vector<char> ev(768ull<<20,1); std::vector<double> t;
 for(int r=-1;r<reps;r++){ memcpy(w.data(),in.data(),n*16); for(size_t i=0;i<ev.size();i+=64) ev[i]++;
  double t0=now(); hwy::VQSort(w.data(),n,hwy::SortAscending()); double t1=now();
  for(size_t i=0;i<n;i++) if(w[i].key!=keys[i]){printf("VERIFY FAIL\n");return 3;}
  if(r>=0)t.push_back((t1-t0)*1e3);}
 std::sort(t.begin(),t.end()); printf("vqsort_native_K64V64 n=%zu seed=%llu median_ms=%.2f min_ms=%.2f\n",n,(unsigned long long)seed,t[t.size()/2],t[0]); }
