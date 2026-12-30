#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <cstring>
static uint64_t sm(uint64_t&s){uint64_t z=(s+=0x9e3779b97f4a7c15ULL);z=(z^(z>>30))*0xbf58476d1ce4e5b9ULL;z=(z^(z>>27))*0x94d049bb133111ebULL;return z^(z>>31);}
template<class T> double bench(size_t m, int which){ // sorts many independent blocks of m keys resident in L2
  size_t blocks = (1<<21)/m; std::vector<T> src(blocks*m), w(blocks*m); uint64_t s=7; for(auto&x:src)x=(T)sm(s);
  double best=1e9; for(int r=0;r<5;r++){ w=src; auto t0=std::chrono::steady_clock::now();
   for(size_t b=0;b<blocks;b++){ T*p=&w[b*m]; if(which==0) hwy::VQSort(p,m,hwy::SortAscending()); else x86simdsortStatic::qsort(p,m);} 
   double t=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count(); best=std::min(best,t);
   for(size_t b=0;b<blocks;b++) if(!std::is_sorted(&w[b*m],&w[b*m]+m)){printf("FAIL\n");exit(1);} }
  return best*1e9/(blocks*m);}
int main(){ for(size_t m: {64,256,1024,4096,16384}) printf("m=%5zu vq32 %.3f vq16 %.3f xss32 %.3f xss16 %.3f ns/key\n",m,bench<uint32_t>(m,0),bench<uint16_t>(m,0),bench<uint32_t>(m,1),bench<uint16_t>(m,1)); }
