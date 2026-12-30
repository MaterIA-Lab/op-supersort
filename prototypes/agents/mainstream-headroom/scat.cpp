#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <chrono>
#include <immintrin.h>
#include <sys/mman.h>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
template<class T> T* al(size_t n){void*p=aligned_alloc(1<<21,((n*sizeof(T)+(1<<21)-1)>>21)<<21); madvise(p,n*sizeof(T),MADV_HUGEPAGE); memset(p,0,n*sizeof(T)); return (T*)p;}
int main(int argc,char**argv){ size_t n=(size_t)1<<atoi(argv[1]); int B=atoi(argv[2]); const int sh=32-B; size_t nb=1u<<B;
 uint32_t*a=al<uint32_t>(n),*t=al<uint32_t>(n); uint64_t s=1; for(size_t i=0;i<n;i++){s=s*6364136223846793005ull+1442695040888963407ull; a[i]=s>>32;}
 size_t h[4096], st[4097], pos[4096];
 for(int r=0;r<3;r++){
  double t0=now(); memset(h,0,sizeof h);
  // 4 sub-histograms to break store-forwarding chains
  static uint32_t h4[4][4096]; memset(h4,0,sizeof h4);
  size_t i=0; for(;i+4<=n;i+=4){h4[0][a[i]>>sh]++;h4[1][a[i+1]>>sh]++;h4[2][a[i+2]>>sh]++;h4[3][a[i+3]>>sh]++;}
  for(;i<n;i++) h4[0][a[i]>>sh]++;
  size_t sum=0; for(size_t b=0;b<nb;b++){st[b]=sum; sum+=h4[0][b]+h4[1][b]+h4[2][b]+h4[3][b];} st[nb]=sum;
  double t1=now(); memcpy(pos,st,sizeof(size_t)*nb);
  for(size_t i=0;i<n;i++){uint32_t v=a[i]; t[pos[v>>sh]++]=v;}
  double t2=now();
  // WC: 16-element buffers, positions kept in-buffer; flush full line with unaligned 512-bit store
  alignas(64) static uint32_t buf[4096][16]; static uint32_t c[4096]; memset(c,0,sizeof c); memcpy(pos,st,sizeof(size_t)*nb);
  for(size_t i=0;i<n;i++){uint32_t v=a[i]; uint32_t b=v>>sh; uint32_t k=c[b]; buf[b][k]=v; k++;
    if(k==16){ _mm512_storeu_si512((void*)(t+pos[b]), _mm512_load_si512(buf[b])); pos[b]+=16; k=0;} c[b]=k; }
  for(size_t b=0;b<nb;b++){memcpy(t+pos[b],buf[b],c[b]*4);}
  double t3=now();
  printf("hist %.1f direct %.1f wc %.1f ms\n",(t1-t0)*1e3,(t2-t1)*1e3,(t3-t2)*1e3);}
}
