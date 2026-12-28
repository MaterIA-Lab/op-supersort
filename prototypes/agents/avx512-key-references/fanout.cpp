// author: agent:claude-opus-5-5. Build: g++ -O3 -march=native fanout.cpp -o fanout
// Scatter cost per key vs fanout on this host (naive scatter; uint32; n=2^24).
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <sched.h>
#include <initializer_list>
static double now(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static size_t c[1<<16];
int main(){
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(2,&cs); sched_setaffinity(0,sizeof(cs),&cs);
  size_t n=1<<24; uint32_t*a=(uint32_t*)aligned_alloc(64,n*4),*b=(uint32_t*)aligned_alloc(64,n*4);
  uint64_t s=7; for(size_t i=0;i<n;i++){s=s*6364136223846793005ull+1442695040888963407ull;a[i]=s>>32;} memset(b,0,n*4);
  for(int D: {1,2,4,6,8,10,12,14,16}){
    size_t NB=1u<<D; double best=1e9;
    for(int r=0;r<3;r++){ memset(c,0,NB*8); for(size_t i=0;i<n;i++)c[a[i]&(NB-1)]++; size_t sum=0; for(size_t j=0;j<NB;j++){size_t x=c[j];c[j]=sum;sum+=x;}
      double t0=now(); for(size_t i=0;i<n;i++){uint32_t k=a[i]; b[c[k&(NB-1)]++]=k;} double t1=now(); if(t1-t0<best)best=t1-t0; }
    printf("fanout %6zu scatter %.3f ns/key\n",NB,best*1e6/n);
  }
}
