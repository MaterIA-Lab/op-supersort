#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(){for(int r=0;r<5;r++){size_t n=64<<20;double t0=now();char*p=(char*)aligned_alloc(64,n);for(size_t i=0;i<n;i+=4096)p[i]=1;double t1=now();memset(p,2,n);double t2=now();free(p);printf("touch %.2f ms (%.2f us/page) memset-again %.2f ms\n",(t1-t0)*1e3,(t1-t0)*1e6/(n/4096),(t2-t1)*1e3);}}
