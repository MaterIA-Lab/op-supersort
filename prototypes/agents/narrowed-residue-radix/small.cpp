#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include <chrono>
#include <sched.h>
#include "x86simdsort-static-incl.h"
#include "hwy/contrib/sort/vqsort.h"
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
template<class T> void run(const char*nm){
  size_t N=1<<22; std::vector<T> in(N),w(N); uint64_t s=11;
  for(auto&x:in){s=s*6364136223846793005ull+1442695040888963407ull;x=(T)(s>>32);}
  for(size_t m=16;m<=65536;m<<=1){
    double b1=1e9,b2=1e9;
    for(int r=0;r<3;r++){memcpy(w.data(),in.data(),N*sizeof(T));double t0=now();
      for(size_t o=0;o<N;o+=m) x86simdsortStatic::qsort(w.data()+o,m); b1=std::min(b1,now()-t0);
      memcpy(w.data(),in.data(),N*sizeof(T));t0=now();
      for(size_t o=0;o<N;o+=m) hwy::VQSort(w.data()+o,m,hwy::SortAscending()); b2=std::min(b2,now()-t0);}
    printf("%s chunk=%6zu xss %.3f ns/key  vq %.3f ns/key\n",nm,m,b1*1e9/N,b2*1e9/N);
  }
}
int main(){cpu_set_t cs;CPU_ZERO(&cs);CPU_SET(2,&cs);sched_setaffinity(0,sizeof(cs),&cs);run<uint32_t>("u32");run<uint16_t>("u16");}
