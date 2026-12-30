#include <initializer_list>
#include <sys/mman.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
int main(){ for(size_t mb: {1,4,64,256}){ size_t b=mb<<20; for(int r=0;r<3;r++){ auto t0=std::chrono::steady_clock::now(); char*p=(char*)mmap(0,b,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); for(size_t i=0;i<b;i+=4096)p[i]=1; auto t1=std::chrono::steady_clock::now(); munmap(p,b); auto t2=std::chrono::steady_clock::now(); double f=std::chrono::duration<double>(t1-t0).count(), u=std::chrono::duration<double>(t2-t1).count(); printf("%zuMB fault %.3f ms (%.2f us/page) unmap %.3f ms\n",mb,f*1e3,f*1e6/(b/4096),u*1e3);} } 
 for(int r=0;r<3;r++){ auto t0=std::chrono::steady_clock::now(); void* p=malloc(1<<20); memset(p,0,1<<20); free(p); auto t1=std::chrono::steady_clock::now(); printf("malloc1MB+memset+free %.3f ms\n", std::chrono::duration<double>(t1-t0).count()*1e3);} }
