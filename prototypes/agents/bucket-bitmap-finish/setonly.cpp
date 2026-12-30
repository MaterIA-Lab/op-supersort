#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <chrono>
#include <sched.h>
constexpr int R=20; constexpr size_t NW=(1u<<R)/64;
int main(){cpu_set_t c;CPU_ZERO(&c);CPU_SET(2,&c);sched_setaffinity(0,sizeof c,&c);
 uint64_t* bm=(uint64_t*)aligned_alloc(64,NW*8); memset(bm,0,NW*8);
 size_t n=1<<24; std::vector<uint32_t> a(n),t(n); uint64_t s=271; for(auto&x:a){s=s*6364136223846793005ull+1442695040888963407ull;x=uint32_t(s>>32);}
 std::vector<size_t> off(4097,0); for(auto x:a) off[(x>>R)+1]++; for(int b=0;b<4096;b++) off[b+1]+=off[b]; {std::vector<size_t> p(off.begin(),off.end()-1); for(auto x:a) t[p[x>>R]++]=x;}
 double best=1e9; uint64_t sink=0;
 for(int r=0;r<3;r++){auto t0=std::chrono::steady_clock::now();
  for(int b=0;b<4096;b++){ for(size_t i=off[b];i<off[b+1];i++){uint32_t lo=t[i]&((1u<<R)-1); bm[lo>>6]|=1ull<<(lo&63);} 
    for(size_t i=off[b];i<off[b+1];i++){uint32_t lo=t[i]&((1u<<R)-1); sink+=bm[lo>>6]; bm[lo>>6]=0;} }
  auto t1=std::chrono::steady_clock::now(); best=std::min(best,std::chrono::duration<double,std::milli>(t1-t0).count());}
 printf("set+clear-by-key: %.2f ms (%.2f ns/key) sink=%llu\n",best,best*1e6/n,(unsigned long long)sink);
 // pure streaming read of t for scale
 best=1e9; for(int r=0;r<3;r++){auto t0=std::chrono::steady_clock::now(); uint64_t acc=0; for(size_t i=0;i<n;i++) acc+=t[i]; sink+=acc; auto t1=std::chrono::steady_clock::now(); best=std::min(best,std::chrono::duration<double,std::milli>(t1-t0).count());}
 printf("read: %.2f ms\n",best);
 // reference: sort each bucket with std::sort
}
