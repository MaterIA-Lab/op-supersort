#include "x86simdsort-static-incl.h"
#include <chrono>
#include <cstdio>
#include <vector>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <algorithm>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(){ for(size_t n: {1024ul,4096ul,8192ul,16384ul,65536ul,262144ul,1048576ul}){ size_t tot=1<<24; std::vector<uint32_t> in(tot),w(tot); uint64_t s=7; for(auto&x:in){s=s*6364136223846793005ull+1442695040888963407ull; x=s>>32;}
  double best=1e9; for(int r=0;r<3;r++){ memcpy(w.data(),in.data(),tot*4); double t0=now(); for(size_t o=0;o+n<=tot;o+=n) x86simdsortStatic::qsort(w.data()+o,n); double t1=now(); best=std::min(best,(t1-t0)*1e9/tot);} 
  printf("xss sort of independent %zu-key blocks (sequential over 16M keys): %.2f ns/key\n",n,best);} }
