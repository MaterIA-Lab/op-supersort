// Multi-thread scaling probe: T threads each run vqsort on its own N/T slice (pinned), plus T-thread copy bandwidth.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <thread>
#include <vector>
#include <pthread.h>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
static uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
static void pin(int c){cpu_set_t s;CPU_ZERO(&s);CPU_SET(c,&s);pthread_setaffinity_np(pthread_self(),sizeof s,&s);}
static void flush(const void*p,size_t b){const char*c=(const char*)p;for(size_t i=0;i<b;i+=64)_mm_clflushopt((void*)(c+i));_mm_mfence();}
template<class T> void run(size_t n){
  std::vector<T> in(n), w(n); uint64_t s=99; for(auto&x:in)x=(T)sm(s);
  for(int T_:{1,2,4}){ for(int mode=0;mode<2;mode++){ double best=1e9;
    for(int r=0;r<4;r++){ memcpy(w.data(),in.data(),n*sizeof(T)); flush(w.data(),n*sizeof(T));
      std::vector<T> dst; if(mode==1){dst.assign(n,0);} 
      auto t0=std::chrono::steady_clock::now(); std::vector<std::thread> th;
      for(int t=0;t<T_;t++) th.emplace_back([&,t]{pin(t); size_t lo=n*t/T_, hi=n*(t+1)/T_;
        if(mode==0) hwy::VQSort(w.data()+lo,hi-lo,hwy::SortAscending()); else memcpy(dst.data()+lo,w.data()+lo,(hi-lo)*sizeof(T));});
      for(auto&x:th)x.join(); double t=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count(); best=std::min(best,t);
      if(mode==0) for(int t=0;t<T_;t++){size_t lo=n*t/T_,hi=n*(t+1)/T_; if(!std::is_sorted(w.begin()+lo,w.begin()+hi)) printf("BAD\n");}}
    printf("%zuB n=%zu threads=%d %s total %.1f ms = %.3f ns/key aggregate\n",sizeof(T),n,T_,mode?"copy(resident dst)":"slice-vqsort",best*1e3,best*1e9/n);}}
}
int main(int c,char**v){size_t n=strtoull(v[1],0,0); if(v[2][0]=='8') run<uint64_t>(n); else run<uint32_t>(n);}
