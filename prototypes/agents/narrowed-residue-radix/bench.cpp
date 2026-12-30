// Narrowed-residue radix (NRR) kill test vs references, uint32 in-place contract.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include <chrono>
#include <string>
#include <sched.h>
#include <sys/mman.h>
#include "x86simdsort-static-incl.h"
#include "hwy/contrib/sort/vqsort.h"
#include "ips2ra/ips2ra.hpp"

double now();
static inline uint64_t splitmix(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}

// ---------- references ----------
template<int BITS, int PASSES>
static void lsd_radix(uint32_t* a, size_t n){
  constexpr int B=1<<BITS;
  uint32_t* t=(uint32_t*)aligned_alloc(64,((n*4+63)/64)*64);
  static size_t cnt[PASSES][B];
  memset(cnt,0,sizeof(cnt));
  for(size_t i=0;i<n;i++){uint32_t k=a[i];for(int p=0;p<PASSES;p++)cnt[p][(k>>(p*BITS))&(B-1)]++;}
  uint32_t*src=a,*dst=t;
  for(int p=0;p<PASSES;p++){
    size_t s=0;for(int b=0;b<B;b++){size_t c=cnt[p][b];cnt[p][b]=s;s+=c;}
    const int sh=p*BITS;size_t* c=cnt[p];
    for(size_t i=0;i<n;i++){uint32_t k=src[i];dst[c[(k>>sh)&(B-1)]++]=k;}
    std::swap(src,dst);
  }
  if(src!=a) memcpy(a,src,n*4);
  free(t);
}

// ---------- candidate ----------
// Level 1: scatter by top 8 bits into scratch (full keys).
// Level 2 (per L2-resident bucket): scatter by bits 23..16, storing NARROW 16-bit residues.
// Level 3: sort each residue group as uint16 with AVX-512 (32 lanes), rebuild keys on output.
template<bool NARROW>
static void nrr(uint32_t* a, size_t n){
  double T0=now(); uint32_t* t=(uint32_t*)aligned_alloc(64,((n*4+63)/64)*64);
  size_t c1[256]={0};
  for(size_t i=0;i<n;i++) c1[a[i]>>24]++;
  size_t maxb=0,s=0,st1[257];
  for(int b=0;b<256;b++){st1[b]=s;s+=c1[b];maxb=std::max(maxb,c1[b]);}
  st1[256]=n;
  {size_t p[256];memcpy(p,st1,sizeof(p));
   for(size_t i=0;i<n;i++){uint32_t k=a[i];t[p[k>>24]++]=k;}}
  double tl1=now(); void* rb=aligned_alloc(64,((maxb*4+63)/64)*64+64);
  uint16_t* r16=(uint16_t*)rb; uint32_t* r32=(uint32_t*)rb;
  size_t out=0;
  for(int b=0;b<256;b++){
    const uint32_t* bk=t+st1[b]; size_t m=st1[b+1]-st1[b];
    size_t c2[256]={0};
    for(size_t i=0;i<m;i++) c2[(bk[i]>>16)&255]++;
    size_t st2[257];s=0;for(int c=0;c<256;c++){st2[c]=s;s+=c2[c];}st2[256]=m;
    size_t p[256];memcpy(p,st2,sizeof(p));
    if(NARROW){ for(size_t i=0;i<m;i++){uint32_t k=bk[i];r16[p[(k>>16)&255]++]=(uint16_t)k;} }
    else      { for(size_t i=0;i<m;i++){uint32_t k=bk[i];r32[p[(k>>16)&255]++]=k;} }
    for(int c=0;c<256;c++){
      size_t lo=st2[c],hi=st2[c+1],len=hi-lo; if(!len) continue;
      if(NARROW){
        if(len>1) x86simdsortStatic::qsort(r16+lo,len);
        uint32_t pre=((uint32_t)b<<24)|((uint32_t)c<<16);
        uint32_t* o=a+out; const uint16_t* r=r16+lo;
        for(size_t i=0;i<len;i++) o[i]=pre|r[i];
      } else {
        if(len>1) x86simdsortStatic::qsort(r32+lo,len);
        memcpy(a+out,r32+lo,len*4);
      }
      out+=len;
    }
  }
  free(rb);free(t);
  if(getenv("PHASES")) fprintf(stderr,"%s level1 %.2f ms level2+3 %.2f ms\n",NARROW?"nrr16":"nrr32",(tl1-T0)*1e3,(now()-tl1)*1e3);
}

static void ips2ra_sort(uint32_t*a,size_t n){ips2ra::sort(a,a+n);}
static void xss_sort(uint32_t*a,size_t n){x86simdsortStatic::qsort(a,n);}
static void vq(uint32_t*a,size_t n){hwy::VQSort(a,n,hwy::SortAscending());}
static void stdsort(uint32_t*a,size_t n){std::sort(a,a+n);}

struct M{const char*name;void(*f)(uint32_t*,size_t);};
int main(int argc,char**argv){
  size_t n=strtoull(argv[1],0,10); uint64_t seed=strtoull(argv[2],0,10);
  int rounds=argc>3?atoi(argv[3]):5; std::string dist=argc>4?argv[4]:"uniform";
  int cpu=2; cpu_set_t cs;CPU_ZERO(&cs);CPU_SET(cpu,&cs);sched_setaffinity(0,sizeof(cs),&cs);
  std::vector<uint32_t> in(n),ref,work(n);
  uint64_t s=seed;
  for(size_t i=0;i<n;i++){uint64_t r=splitmix(s);
    if(dist=="uniform") in[i]=(uint32_t)r;
    else if(dist=="low24") in[i]=(uint32_t)r&0xFFFFFF;   // narrower domain
    else if(dist=="zipf8") in[i]=(uint32_t)(r>>40) * 0 + (uint32_t)((r&255)<(r>>56&255)? (r>>8)&0xFF : (uint32_t)(r>>16)); // skew control
  }
  ref=in; std::sort(ref.begin(),ref.end());
  M ms[]={{"std_sort",stdsort},{"xss_avx512",xss_sort},{"vqsort",vq},{"ips2ra",ips2ra_sort},
          {"lsd8x4",lsd_radix<8,4>},{"lsd11x3",lsd_radix<11,3>},{"nrr32_ablation",nrr<false>},{"nrr16",nrr<true>}};
  int nm=sizeof(ms)/sizeof(ms[0]);
  size_t evn=(size_t)512<<20; std::vector<uint8_t> ev(evn,1);
  for(int r=-1;r<rounds;r++){
    for(int j=0;j<nm;j++){
      int k=(j+(r<0?0:r))%nm;
      memcpy(work.data(),in.data(),n*4);
      uint64_t acc=0; for(size_t i=0;i<evn;i+=64){ev[i]++;acc+=ev[i];} // evict
      double t0=now(); ms[k].f(work.data(),n); double t1=now();
      bool ok=memcmp(work.data(),ref.data(),n*4)==0;
      if(!ok){fprintf(stderr,"WRONG %s\n",ms[k].name);return 1;}
      if(r>=0) printf("%s,%zu,%llu,%d,%s,%.6f,%llu\n",dist.c_str(),n,(unsigned long long)seed,r,ms[k].name,(t1-t0)*1e3,(unsigned long long)(acc&1));
      fflush(stdout);
    }
  }
}
