#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <sys/mman.h>
int main(){ for(int huge=0;huge<2;huge++) for(int r=0;r<3;r++){ size_t sz=64u<<20; auto t0=std::chrono::steady_clock::now();
 char*p=(char*)mmap(0,sz,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); if(huge) madvise(p,sz,MADV_HUGEPAGE); for(size_t i=0;i<sz;i+=4096)p[i]=1; auto t1=std::chrono::steady_clock::now(); munmap(p,sz); auto t2=std::chrono::steady_clock::now();
 printf("huge=%d first-touch 64MiB %.2f ms, munmap %.2f ms\n",huge,std::chrono::duration<double,std::milli>(t1-t0).count(),std::chrono::duration<double,std::milli>(t2-t1).count());}}
