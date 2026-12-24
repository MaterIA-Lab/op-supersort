#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <chrono>
#include <algorithm>
#include <sched.h>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(){
  cpu_set_t cs;CPU_ZERO(&cs);CPU_SET(2,&cs);sched_setaffinity(0,sizeof(cs),&cs);
  for(size_t n: {4096ul,16384ul,65536ul,262144ul,1048576ul}){
  uint32_t*a=(uint32_t*)aligned_alloc(64,n*4),*t=(uint32_t*)aligned_alloc(64,n*4);
  uint64_t s=1;for(size_t i=0;i<n;i++){s=s*6364136223846793005ull+1442695040888963407ull;a[i]=s>>32;}
  memset(t,0,n*4);
  for(int bits:{4,6,8,10,12}){
    int B=1<<bits; std::vector<uint32_t> c(B+1,0);
    for(size_t i=0;i<n;i++)c[a[i]>>(32-bits)]++;
    uint32_t acc=0;for(int b=0;b<B;b++){uint32_t x=c[b];c[b]=acc;acc+=x;}
    double best=1e9; int reps=std::max<size_t>(1,(1<<24)/n);
    for(int r=0;r<3;r++){double t0=now();for(int q=0;q<reps;q++){std::vector<uint32_t>p(c.begin(),c.end());
      for(size_t i=0;i<n;i++){uint32_t k=a[i];t[p[k>>(32-bits)]++]=k;}} double t1=now();best=std::min(best,(t1-t0)/reps);}
    printf("n=%8zu bits=%2d  %.2f ns/key\n",n,bits,best*1e9/n);
  }}
}
