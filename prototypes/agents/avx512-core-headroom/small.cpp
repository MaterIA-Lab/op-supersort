// Base-case floor: many independent small sorts, resident in L1/L2, no flush.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
static uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
int main(){
  for (size_t k : {16,64,256,1024,4096}) {
    size_t total = 1<<18; size_t groups = total/k; std::vector<uint32_t> in(total), w(total), r(total); uint64_t s=7; for(auto&x:in) x=(uint32_t)sm(s);
    r=in; for(size_t g=0;g<groups;g++) std::sort(r.begin()+g*k, r.begin()+(g+1)*k);
    for (int m=0;m<2;m++){ double best=1e9; for(int rep=0;rep<9;rep++){ w=in; auto t0=std::chrono::steady_clock::now();
      for(size_t g=0;g<groups;g++){ if(m==0) hwy::VQSort(w.data()+g*k,k,hwy::SortAscending()); else x86simdsortStatic::qsort(w.data()+g*k,k);} 
      double t=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count(); best=std::min(best,t);} 
      printf("k=%zu %s %.3f ns/key %s\n",k,m?"xss":"vqsort",best*1e9/total, w==r?"ok":"BAD"); }
  }
}
