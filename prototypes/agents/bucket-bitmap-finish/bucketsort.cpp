#include <cstdio>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <chrono>
#include <sched.h>
#include "x86simdsort-static-incl.h"
#include "hwy/contrib/sort/vqsort.h"
int main(){cpu_set_t c;CPU_ZERO(&c);CPU_SET(2,&c);sched_setaffinity(0,sizeof c,&c);
 for(int lg:{20,24}){ size_t n=size_t(1)<<lg; std::vector<uint32_t> a(n),t(n),w; uint64_t s=271; for(auto&x:a){s=s*6364136223846793005ull+1442695040888963407ull;x=uint32_t(s>>32);}
 for(int B:{8,12}){ int R=32-B; size_t NB=1u<<B; std::vector<size_t> off(NB+1,0); for(auto x:a) off[(x>>R)+1]++; for(size_t b=0;b<NB;b++) off[b+1]+=off[b]; {std::vector<size_t> p(off.begin(),off.end()-1); for(auto x:a) t[p[x>>R]++]=x;}
  for(int m=0;m<2;m++){ double best=1e9; for(int r=0;r<3;r++){ w=t; auto t0=std::chrono::steady_clock::now();
    for(size_t b=0;b<NB;b++){ if(m==0) x86simdsortStatic::qsort(w.data()+off[b],off[b+1]-off[b]); else hwy::VQSort(w.data()+off[b],off[b+1]-off[b],hwy::SortAscending()); }
    auto t1=std::chrono::steady_clock::now(); best=std::min(best,std::chrono::duration<double,std::milli>(t1-t0).count());}
   printf("lg=%d B=%d %s per-bucket sort: %.2f ms (%.2f ns/key) sorted=%d\n",lg,B,m?"vqsort":"xss512",best,best*1e6/n,(int)std::is_sorted(w.begin(),w.end()));}}}
}
