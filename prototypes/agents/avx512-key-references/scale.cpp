// author: agent:claude-opus-5-5. Build: g++ -O3 -march=native -std=c++20 -Ilab/ext/x86-simd-sort/src scale.cpp -o scale
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>
#include <sched.h>
#include "x86simdsort-static-incl.h"
static double now(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(){
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(2,&cs); sched_setaffinity(0,sizeof(cs),&cs);
  size_t N=1<<26; std::vector<uint32_t> orig(N), a(N); uint64_t s=99; for(auto&x:orig){s=s*6364136223846793005ull+1442695040888963407ull;x=s>>32;}
  for(int lg=8; lg<=26; lg+=2){ size_t n=1u<<lg; size_t tot=std::max(n,(size_t)1<<22); // sort tot/n arrays of size n, data warm per array
    double best=1e9; for(int r=0;r<3;r++){ memcpy(a.data(),orig.data(),tot*4); double t0=now(); for(size_t o=0;o<tot;o+=n) x86simdsortStatic::qsort(a.data()+o,n); double t1=now(); best=std::min(best,t1-t0);} 
    printf("n=2^%d %.3f ns/key\n",lg,best*1e6/tot); }
}
