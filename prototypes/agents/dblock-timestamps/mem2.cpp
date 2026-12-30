#include <initializer_list>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <chrono>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(int argc,char**argv){
  size_t n=(size_t)1<<atoi(argv[1]); size_t bytes=n*4;
  uint32_t* p=(uint32_t*)malloc(bytes); uint32_t* q=(uint32_t*)malloc(bytes); memset(p,1,bytes); memset(q,1,bytes);
  uint64_t s=1; for(size_t i=0;i<n;i++){ s=s*6364136223846793005ull+1442695040888963407ull; p[i]=s>>32; }
  for(int r=0;r<3;r++){
    double t2=now(); memcpy(q,p,bytes); double t3=now(); asm volatile(""::"r"(q):"memory");
    uint64_t sum=0; double t6=now(); for(size_t i=0;i<n;i++) sum+=p[i]; double t7=now();
    for (int B: {4,6,8,11}) {
      uint32_t off[2048]; size_t R=1<<B; for(size_t i=0;i<R;i++) off[i]=i*(n/R);
      double t4=now(); for(size_t i=0;i<n;i++){ uint32_t x=p[i]; q[off[x>>(32-B)]++]=x; } double t5=now();
      printf("B=%d scatter %.2f ns/key  ",B,(t5-t4)*1e9/n);
    }
    printf("| memcpy %.2f GB/s read %.2f GB/s (%llu)\n", bytes/(t3-t2)/1e9, bytes/(t7-t6)/1e9,(unsigned long long)(sum&1));
  }
}
