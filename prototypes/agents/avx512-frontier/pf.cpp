#include <sys/mman.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(int argc,char**argv){ size_t sz=256ull<<20; int huge=atoi(argv[1]);
 for(int r=0;r<4;r++){ char*p=(char*)mmap(0,sz,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
  if(huge) madvise(p,sz,MADV_HUGEPAGE);
  double t0=now(); for(size_t i=0;i<sz;i+=4096)p[i]=1; double t1=now();
  double t2=now(); memset(p,2,sz); double t3=now();
  printf("huge=%d rep=%d first-touch %.1f ms (%.2f us/4K) ; memset resident %.1f ms (%.1f GB/s)\n",huge,r,(t1-t0)*1e3,(t1-t0)*1e6/(sz/4096),(t3-t2)*1e3,sz/(t3-t2)/1e9);
  munmap(p,sz);} }
