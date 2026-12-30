// author: agent:claude-opus-5-5. Build: g++ -O3 -march=native alias.cpp -o alias
// Is the plain-scatter penalty caused by 4K aliasing between counter loads and scattered stores?
// Same 256-way scatter; counters as uint64 (2 KiB table), as uint32 (1 KiB), and counters kept
// in a table padded so each counter sits on its own 64-byte line (16 KiB: aliasing spread wider),
// plus a variant whose stores go to a sequential array (no scatter) but loads/stores the counters.
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <sched.h>
static double now(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
alignas(4096) static uint64_t c64[256]; alignas(4096) static uint32_t c32[256]; alignas(4096) static uint64_t cpad[256*8];
int main(){
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(2,&cs); sched_setaffinity(0,sizeof(cs),&cs);
  size_t n=1<<24; uint32_t*a=(uint32_t*)aligned_alloc(64,n*4),*b=(uint32_t*)aligned_alloc(64,n*4);
  uint64_t s=7; for(size_t i=0;i<n;i++){s=s*6364136223846793005ull+1442695040888963407ull;a[i]=s>>32;} memset(b,0,n*4);
  size_t h[256]={}; for(size_t i=0;i<n;i++)h[a[i]&255]++;
  auto init=[&](){size_t sum=0; for(int j=0;j<256;j++){c64[j]=sum;c32[j]=(uint32_t)sum;cpad[j*8]=sum;sum+=h[j];}};
  for(int r=0;r<3;r++){
    init(); double t0=now(); for(size_t i=0;i<n;i++){uint32_t k=a[i]; b[c64[k&255]++]=k;} double t1=now();
    init(); double t2=now(); for(size_t i=0;i<n;i++){uint32_t k=a[i]; b[c32[k&255]++]=k;} double t3=now();
    init(); double t4=now(); for(size_t i=0;i<n;i++){uint32_t k=a[i]; b[cpad[(k&255)*8]++]=k;} double t5=now();
    init(); double t6=now(); for(size_t i=0;i<n;i++){uint32_t k=a[i]; c64[k&255]++; b[i]=k;} double t7=now();
    // scatter with counter kept in a register file emulation: digit sorted input (all same bucket stream) -> sequential
    printf("u64ctr %.2f u32ctr %.2f padctr %.2f ctr+seqstore %.2f ns/key\n",(t1-t0)*1e6/n,(t3-t2)*1e6/n,(t5-t4)*1e6/n,(t7-t6)*1e6/n);
  }
  volatile uint32_t sink=b[n/2]; (void)sink;
}
