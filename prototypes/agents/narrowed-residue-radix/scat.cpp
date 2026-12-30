#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <chrono>
#include <sys/mman.h>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(int argc,char**argv){
  size_t n=16<<20; int huge=argc>1?atoi(argv[1]):0;
  uint32_t*a=(uint32_t*)aligned_alloc(2<<20,n*4),*t=(uint32_t*)aligned_alloc(2<<20,n*4);
  if(huge){madvise(a,n*4,MADV_HUGEPAGE);madvise(t,n*4,MADV_HUGEPAGE);}
  uint64_t s=1;for(size_t i=0;i<n;i++){s=s*6364136223846793005ull+1442695040888963407ull;a[i]=s>>32;}
  memset(t,0,n*4);
  for(int bits:{0,2,4,6,8,10,11,12}){
    int B=1<<bits; std::vector<size_t> c(B+1,0);
    for(size_t i=0;i<n;i++)c[bits?a[i]>>(32-bits):0]++;
    size_t acc=0;for(int b=0;b<B;b++){size_t x=c[b];c[b]=acc;acc+=x;}
    double best=1e9;
    for(int r=0;r<3;r++){std::vector<size_t>p(c.begin(),c.end());double t0=now();
      for(size_t i=0;i<n;i++){uint32_t k=a[i];t[p[bits?k>>(32-bits):0]++]=k;} double t1=now();best=std::min(best,t1-t0);}
    printf("huge=%d bits=%2d  %.2f ns/key\n",huge,bits,best*1e9/n);
  }
}
