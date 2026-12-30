// x86-simd-sort keyvalue_qsort on native SoA columns (u64 keys, u64 values): no layout conversion.
#include "x86simdsort-static-incl.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <algorithm>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static inline uint64_t splitmix(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
static uint64_t mix(uint64_t k,uint64_t v){uint64_t s=k*0x9E3779B97F4A7C15ull^v;return splitmix(s);}
int main(int argc,char**argv){ size_t n=atoll(argv[1]); uint64_t seed=atoll(argv[2]); int reps=atoi(argv[3]);
 std::vector<uint64_t> k0(n),v0(n),k(n),v(n),ks; uint64_t s=seed,s2=seed^0xABCDEF,h0=0;
 for(size_t i=0;i<n;i++)k0[i]=splitmix(s); for(size_t i=0;i<n;i++){v0[i]=splitmix(s2);h0+=mix(k0[i],v0[i]);}
 ks=k0; std::sort(ks.begin(),ks.end()); std::vector<char> ev(768ull<<20,1); std::vector<double> t;
 for(int r=-1;r<reps;r++){ memcpy(k.data(),k0.data(),n*8); memcpy(v.data(),v0.data(),n*8); for(size_t i=0;i<ev.size();i+=64) ev[i]++;
  double t0=now(); x86simdsortStatic::keyvalue_qsort(k.data(),v.data(),n); double t1=now();
  uint64_t h=0; for(size_t i=0;i<n;i++){ if(k[i]!=ks[i]){printf("VERIFY FAIL\n");return 3;} h+=mix(k[i],v[i]);} if(h!=h0){printf("VERIFY FAIL hash\n");return 3;}
  if(r>=0)t.push_back((t1-t0)*1e3);}
 std::sort(t.begin(),t.end()); printf("xss_keyvalue_native_soa n=%zu seed=%llu median_ms=%.2f min_ms=%.2f\n",n,(unsigned long long)seed,t[t.size()/2],t[0]); }
