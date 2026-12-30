// scatter probe: fanout F, 4K vs THP pages for src/dst
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include <chrono>
#include <sys/mman.h>
#include <sched.h>
static uint32_t* alloc(size_t bytes,bool huge){void*p=nullptr; posix_memalign(&p,1<<21,bytes); if(huge) madvise(p,bytes,MADV_HUGEPAGE); else madvise(p,bytes,MADV_NOHUGEPAGE); memset(p,0,bytes); return (uint32_t*)p;}
int main(){cpu_set_t c;CPU_ZERO(&c);CPU_SET(2,&c);sched_setaffinity(0,sizeof c,&c);
 size_t n=1<<24; uint64_t s=271;
 for(int huge=0;huge<2;huge++){ uint32_t*a=alloc(n*4,huge),*t=alloc(n*4,huge);
  for(size_t i=0;i<n;i++){s=s*6364136223846793005ull+1442695040888963407ull;a[i]=uint32_t(s>>32);}
  for(int F:{1,16,256,1024,2048,4096,16384}){ int sh=32-__builtin_ctz(F); if(F==1)sh=31;
   std::vector<size_t> h(F+1,0); for(size_t i=0;i<n;i++) h[F==1?0:(a[i]>>sh)]++; size_t acc=0; for(int b=0;b<F;b++){size_t x=h[b];h[b]=acc;acc+=x;}
   double best=1e9; for(int r=0;r<3;r++){ std::vector<size_t> p(h.begin(),h.end()-1); auto t0=std::chrono::steady_clock::now();
    if(F==1) for(size_t i=0;i<n;i++) t[i]=a[i]; else for(size_t i=0;i<n;i++){uint32_t k=a[i]; t[p[k>>sh]++]=k;}
    auto t1=std::chrono::steady_clock::now(); double ms=std::chrono::duration<double,std::milli>(t1-t0).count(); if(ms<best)best=ms;}
   printf("huge=%d fanout=%d best_ms=%.2f\n",huge,F,best);}
  free(a);free(t);}
}
