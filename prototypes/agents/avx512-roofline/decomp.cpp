// Decompose large-array vqsort time: one 128M sort vs 8 independent 16M segments,
// and 1/2/4 concurrent independent sorts on separate cores (bandwidth contention).
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>
#include <sched.h>
#include <sys/mman.h>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
static uint64_t sm(uint64_t &s){uint64_t z=(s+=0x9e3779b97f4a7c15ULL);z=(z^(z>>30))*0xbf58476d1ce4e5b9ULL;z=(z^(z>>27))*0x94d049bb133111ebULL;return z^(z>>31);}
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static void flush(const void*p,size_t b){const char*c=(const char*)p;for(size_t i=0;i<b;i+=64)_mm_clflushopt((void*)(c+i));_mm_mfence();}
static void pin(int c){cpu_set_t s;CPU_ZERO(&s);CPU_SET(c,&s);sched_setaffinity(0,sizeof s,&s);}
int main(int argc,char**argv){
  uint64_t seed=strtoull(argv[1],0,10); int reps=atoi(argv[2]);
  const size_t N=size_t(1)<<27;  // 128M uint32 = 512 MiB
  uint32_t*src=(uint32_t*)mmap(0,N*4,3,0x22,-1,0),*w=(uint32_t*)mmap(0,N*4,3,0x22,-1,0);
  uint64_t s=seed; for(size_t i=0;i<N;i++) src[i]=(uint32_t)sm(s);
  pin(3);
  for(int r=-1;r<reps;r++){
    // A: one sort of all N keys.
    memcpy(w,src,N*4); flush(w,N*4); double t0=now(); hwy::VQSort(w,N,hwy::SortAscending()); double tA=now()-t0;
    for(size_t i=1;i<N;i++) if(w[i-1]>w[i]){puts("FAIL A");return 2;}
    // B: eight independent 16M segments (each fits in L3), same thread, all flushed first.
    memcpy(w,src,N*4); flush(w,N*4); t0=now(); for(int g=0;g<8;g++) hwy::VQSort(w+g*(N/8),N/8,hwy::SortAscending()); double tB=now()-t0;
    for(int g=0;g<8;g++) for(size_t i=g*(N/8)+1;i<(g+1)*(N/8);i++) if(w[i-1]>w[i]){puts("FAIL B");return 2;}
    // C: T concurrent independent sorts of N/4 keys each on CPUs 0..T-1 (T=1,2,4): per-core slowdown under contention.
    double tC[3]; int Ts[3]={1,2,4};
    for(int ti=0;ti<3;ti++){ int T=Ts[ti]; memcpy(w,src,N*4); flush(w,N*4);
      std::vector<std::thread> th; std::vector<double> el(T);
      double c0=now();
      for(int t=0;t<T;t++) th.emplace_back([&,t]{ pin(t); double a=now(); hwy::VQSort(w+t*(N/4),N/4,hwy::SortAscending()); el[t]=now()-a; });
      for(auto&x:th) x.join(); tC[ti]=now()-c0;
      for(int t=0;t<T;t++) for(size_t i=t*(N/4)+1;i<(t+1)*(N/4);i++) if(w[i-1]>w[i]){puts("FAIL C");return 2;}
      pin(3); }
    if(r>=0) printf("decomp,%llu,%d,one128M_ns_key=%.4f,eight16M_ns_key=%.4f,conc1_32M=%.4f,conc2_32M=%.4f,conc4_32M=%.4f\n",(unsigned long long)seed,r,
       tA*1e9/N,tB*1e9/N,tC[0]*1e9/(N/4),tC[1]*1e9/(N/4*2),tC[2]*1e9/(N/4*4));
    fflush(stdout);
  }
}
