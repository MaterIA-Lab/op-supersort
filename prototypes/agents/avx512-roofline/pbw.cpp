#include <thread>
#include <vector>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <sys/mman.h>
#include <immintrin.h>
int main(){ size_t b=512ull<<20; char*s=(char*)mmap(0,b,3,0x22,-1,0),*d=(char*)mmap(0,b,3,0x22,-1,0); memset(s,1,b); memset(d,2,b);
 for(int T: {1,2,4}) for(int nt=0;nt<2;nt++){ double best=1e9; for(int r=0;r<4;r++){ for(size_t i=0;i<b;i+=64){_mm_clflushopt(s+i);_mm_clflushopt(d+i);} _mm_mfence();
  auto t0=std::chrono::steady_clock::now(); std::vector<std::thread> th; for(int t=0;t<T;t++) th.emplace_back([=]{ size_t lo=b/T*t, hi=b/T*(t+1); if(nt){ for(size_t i=lo;i<hi;i+=64) _mm512_stream_si512((__m512i*)(d+i),_mm512_load_si512(s+i)); _mm_sfence();} else memcpy(d+lo,s+lo,hi-lo);}); for(auto&x:th)x.join();
  double t=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count(); if(t<best)best=t;} printf("threads %d %s copy 512MB: %.1f ms = %.2f GB/s (read+write %.2f)\n",T,nt?"NT":"memcpy",best*1e3,b/best/1e9,2*b/best/1e9);} }
