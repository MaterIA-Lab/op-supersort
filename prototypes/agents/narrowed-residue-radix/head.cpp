#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include <chrono>
#include <sched.h>
#include "x86simdsort-static-incl.h"
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(){
  cpu_set_t cs;CPU_ZERO(&cs);CPU_SET(2,&cs);sched_setaffinity(0,sizeof(cs),&cs);
  size_t N=1<<24; std::vector<uint32_t> in(N),w(N); uint64_t s=7;
  for(auto&x:in){s=s*6364136223846793005ull+1442695040888963407ull;x=s>>32;}
  for(size_t m=1<<12;m<=N;m<<=1){
    // sort N/m chunks of size m each (all chunks from data in memory) -> per-key cost
    double best=1e9;
    for(int r=0;r<3;r++){memcpy(w.data(),in.data(),N*4);double t0=now();
      for(size_t o=0;o<N;o+=m) x86simdsortStatic::qsort(w.data()+o,m);
      best=std::min(best,now()-t0);}
    printf("chunk=%9zu  %.3f ns/key  total(16M) %.1f ms\n",m,best*1e9/N,best*1e3);
  }
}
