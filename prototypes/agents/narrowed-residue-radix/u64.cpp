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
int main(){
  cpu_set_t cs;CPU_ZERO(&cs);CPU_SET(2,&cs);sched_setaffinity(0,sizeof(cs),&cs);
  size_t N=1<<24; std::vector<uint64_t> in(N),w(N); uint64_t s=7;
  for(auto&x:in){s+=0x9E3779B97F4A7C15ull;uint64_t z=s;z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;x=z^(z>>31);}
  std::vector<uint32_t> k32(N),v32(N);
  for(size_t i=0;i<N;i++){k32[i]=in[i]>>32;v32[i]=(uint32_t)in[i];}
  std::vector<uint32_t> wk(N),wv(N);
  for(size_t m: {256ul,4096ul,65536ul,1ul<<20,1ul<<24}){
    double a=1e9,b=1e9,c=1e9;
    for(int r=0;r<2;r++){memcpy(w.data(),in.data(),N*8);double t0=now();
      for(size_t o=0;o<N;o+=m) x86simdsortStatic::qsort(w.data()+o,m); a=std::min(a,now()-t0);
      memcpy(w.data(),in.data(),N*8);t0=now();
      for(size_t o=0;o<N;o+=m) hwy::VQSort(w.data()+o,m,hwy::SortAscending()); b=std::min(b,now()-t0);
      memcpy(wk.data(),k32.data(),N*4);memcpy(wv.data(),v32.data(),N*4);t0=now();
      for(size_t o=0;o<N;o+=m) x86simdsortStatic::keyvalue_qsort(wk.data()+o,wv.data()+o,m); c=std::min(c,now()-t0);}
    printf("chunk=%9zu  u64 xss %.2f  u64 vq %.2f  kv32 xss %.2f ns/key\n",m,a*1e9/N,b*1e9/N,c*1e9/N);
  }
}
