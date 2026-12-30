#include "x86simdsort-static-incl.h"
#include <chrono>
#include <cstdio>
#include <vector>
#include <algorithm>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static inline uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
int main(){ size_t n=1<<24; std::vector<uint64_t> K0(n),V0(n),K(n),V(n); uint64_t s=13; for(size_t i=0;i<n;i++){K0[i]=sm(s);V0[i]=sm(s);}
 for(size_t c: {1ul<<24,1ul<<20,1ul<<15,1ul<<12}){ double best=1e9; for(int r=0;r<3;r++){ K=K0;V=V0; double t0=now(); for(size_t o=0;o<n;o+=c) x86simdsortStatic::keyvalue_qsort(K.data()+o,V.data()+o,c); best=std::min(best,now()-t0);} printf("xss kv SoA chunks of %8zu: %.1f ms (%.2f ns/rec)\n",c,best*1e3,best*1e9/n);} }
