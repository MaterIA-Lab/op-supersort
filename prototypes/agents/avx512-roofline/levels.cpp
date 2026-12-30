// Per-level cost of vqsort as the array moves from L2 to L3 to DRAM, with data warm (not flushed).
// Also single-core sequential read+write bandwidth at the same footprints.
// author: agent:claude-opus-5-5
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
static uint64_t sm(uint64_t&s){uint64_t z=(s+=0x9e3779b97f4a7c15ULL);z=(z^(z>>30))*0xbf58476d1ce4e5b9ULL;z=(z^(z>>27))*0x94d049bb133111ebULL;return z^(z>>31);}
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(){
  for(size_t n=1<<14;n<=(size_t(1)<<26);n<<=1){
    std::vector<uint32_t> src(n), w(n), w2(n); uint64_t s=n; for(auto&x:src)x=(uint32_t)sm(s);
    int reps = n<=(1<<20)? 15 : 4; double best=1e9, bcopy=1e9;
    for(int r=0;r<reps;r++){ memcpy(w.data(),src.data(),n*4); double t0=now(); hwy::VQSort(w.data(),n,hwy::SortAscending()); best=std::min(best,now()-t0);
      if(!std::is_sorted(w.begin(),w.end())){puts("FAIL");return 2;}
      // warm read+write of the same footprint: copy w -> w2 then back (2 round trips), report one
      double t1=now(); memcpy(w2.data(),w.data(),n*4); memcpy(w.data(),w2.data(),n*4); bcopy=std::min(bcopy,(now()-t1)/2); }
    printf("n=%9zu (%7.2f MiB) vqsort_warm %.3f ns/key   copy_rt %.3f ns/key (%.1f GB/s r+w)\n",n,n*4/1048576.0,best*1e9/n,bcopy*1e9/n,2*4/(bcopy*1e9/n));
  }
}
