// Idea 18 (64-bit): MSD scatter by top 8 bits, L2 scatter by next 8 bits, then sort 32-bit
// narrowed tags (24 unresolved bits + 8-bit slot) with 16-lane AVX-512 and gather full keys.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include <chrono>
#include <string>
#include <sched.h>
#include "x86simdsort-static-incl.h"
#include "hwy/contrib/sort/vqsort.h"
#include "ips2ra/ips2ra.hpp"
#include <x86intrin.h>
static uint64_t P[6];
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static inline uint64_t mix(uint64_t z){z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}

static void lsd8(uint64_t* a,size_t n){ // 8 passes of 8 bits, all histograms in one read
  uint64_t* t=(uint64_t*)aligned_alloc(64,((n*8+63)/64)*64);
  static size_t cnt[8][256]; memset(cnt,0,sizeof(cnt));
  for(size_t i=0;i<n;i++){uint64_t k=a[i];for(int p=0;p<8;p++)cnt[p][(k>>(8*p))&255]++;}
  uint64_t*src=a,*dst=t;
  for(int p=0;p<8;p++){size_t s=0;for(int b=0;b<256;b++){size_t c=cnt[p][b];cnt[p][b]=s;s+=c;}
    size_t*c=cnt[p];const int sh=8*p;for(size_t i=0;i<n;i++){uint64_t k=src[i];dst[c[(k>>sh)&255]++]=k;}std::swap(src,dst);}
  if(src!=a)memcpy(a,src,n*8); free(t);
}

template<int MODE> // 0: ablation (u64 SIMD base case), 1: narrowed 32-bit tags
static void nrr64(uint64_t* a,size_t n){
  double T0=now(); uint64_t* t=(uint64_t*)aligned_alloc(64,((n*8+63)/64)*64);
  for(size_t i=0;i<n;i+=512) t[i]=0; double T1=now();
  size_t c1[256]={0}; for(size_t i=0;i<n;i++) c1[a[i]>>56]++;
  size_t st1[257],s=0,maxb=0; for(int b=0;b<256;b++){st1[b]=s;s+=c1[b];maxb=std::max(maxb,c1[b]);} st1[256]=n;
  {size_t p[256];memcpy(p,st1,sizeof(p)); for(size_t i=0;i<n;i++){uint64_t k=a[i];t[p[k>>56]++]=k;}}
  double T2=now(); uint64_t* r64=(uint64_t*)aligned_alloc(64,((maxb*8+63)/64)*64+64);
  uint32_t* tg=(uint32_t*)aligned_alloc(64,4096*4);
  size_t out=0;
  for(int b=0;b<256;b++){
    const uint64_t* bk=t+st1[b]; size_t m=st1[b+1]-st1[b]; if(!m) continue;
    uint64_t q0=__rdtsc(); size_t c2[256]={0}; for(size_t i=0;i<m;i++) c2[(bk[i]>>48)&255]++;
    size_t st2[257];s=0;for(int c=0;c<256;c++){st2[c]=s;s+=c2[c];}st2[256]=m;
    size_t p[256];memcpy(p,st2,sizeof(p));
    uint64_t q1=__rdtsc(); for(size_t i=0;i<m;i++){uint64_t k=bk[i];r64[p[(k>>48)&255]++]=k;}
    uint64_t q2=__rdtsc(); P[0]+=q1-q0; P[1]+=q2-q1;
    for(int c=0;c<256;c++){
      size_t lo=st2[c],len=st2[c+1]-lo; if(!len) continue;
      uint64_t* r=r64+lo; uint64_t* o=a+out;
      if(MODE==0 || len>256){ if(len>1) x86simdsortStatic::qsort(r,len); memcpy(o,r,len*8); }
      else {
        uint64_t a0=__rdtsc(); for(size_t i=0;i<len;i++) tg[i]=(uint32_t)((r[i]>>24)&0xFFFFFF)<<8 | (uint32_t)i;
        uint64_t a1=__rdtsc(); if(len>1) x86simdsortStatic::qsort(tg,len);
        uint64_t a2=__rdtsc(); for(size_t i=0;i<len;i++) o[i]=r[tg[i]&255];
        uint64_t a3=__rdtsc(); P[2]+=a1-a0;P[3]+=a2-a1;P[4]+=a3-a2;
        // repair runs whose 24-bit tag prefixes collide (order then decided by low 24 bits)
        for(size_t i=1;i<len;i++) if((tg[i]>>8)==(tg[i-1]>>8)){
          size_t j=i-1; while(i<len && (tg[i]>>8)==(tg[j]>>8)) i++;
          std::sort(o+j,o+i);
        }
      }
      out+=len;
    }
  }
  free(tg);free(r64);free(t);
  if(getenv("PHASES")) fprintf(stderr,"hist2 %.1f scat2 %.1f tag %.1f sort %.1f gather %.1f Mcyc | ",P[0]/1e6,P[1]/1e6,P[2]/1e6,P[3]/1e6,P[4]/1e6),memset(P,0,sizeof(P)); if(getenv("PHASES")) fprintf(stderr,"mode%d faults %.1f level1 %.1f rest %.1f ms\n",MODE,(T1-T0)*1e3,(T2-T1)*1e3,(now()-T2)*1e3);
}
// v2: fused 8+9-bit histogram, SWWC level-1 scatter with NT stores, 9-bit level 2, 22-bit tags + 10-bit slots.
template<int MODE> // 0: ablation (u64 SIMD base), 1: narrowed tags
static void nrr64v2(uint64_t* a,size_t n){
  double T0=now(); uint64_t* t=(uint64_t*)aligned_alloc(64,((n*8+63)/64)*64+64);
  for(size_t i=0;i<n;i+=512) t[i]=0; double T1=now();
  static uint32_t h[256][512]; memset(h,0,sizeof(h));
  for(size_t i=0;i<n;i++){uint64_t k=a[i];h[k>>56][(k>>47)&511]++;}
  size_t st1[257],s=0,maxb=0;
  for(int b=0;b<256;b++){st1[b]=s;size_t c=0;for(int d=0;d<512;d++)c+=h[b][d];s+=c;maxb=std::max(maxb,c);} st1[256]=n;
  double T2=now(); alignas(64) static uint64_t buf[256][8]; uint32_t fill[256]; size_t line[256];
  for(int b=0;b<256;b++){fill[b]=st1[b]&7; line[b]=st1[b]&~(size_t)7;}
  bool first[256]; for(int b=0;b<256;b++) first[b]=true;
  for(size_t i=0;i<n;i++){
    uint64_t k=a[i]; unsigned b=k>>56; uint32_t f=fill[b]; buf[b][f]=k; f++;
    if(f==8){
      __m512i v=_mm512_load_si512(buf[b]);
      if(first[b] && (st1[b]&7)){ __mmask8 m=(__mmask8)(0xFF<<(st1[b]&7)); _mm512_mask_storeu_epi64(t+line[b],m,v);}
      else _mm512_stream_si512((__m512i*)(t+line[b]),v);
      first[b]=false; line[b]+=8; f=0;
    }
    fill[b]=f;
  }
  for(int b=0;b<256;b++){ uint32_t f=fill[b]; size_t lo=(first[b]?(st1[b]&7):0);
    if(f>lo){ __mmask8 m=(__mmask8)(((1u<<f)-1) & (0xFFu<<lo)); _mm512_mask_storeu_epi64(t+line[b],m,_mm512_load_si512(buf[b])); } }
  _mm_sfence(); double T3=now();
  uint64_t* r64=(uint64_t*)aligned_alloc(64,((maxb*8+63)/64)*64+64);
  uint32_t* tg=(uint32_t*)aligned_alloc(64,1024*4);
  size_t out=0;
  for(int b=0;b<256;b++){
    const uint64_t* bk=t+st1[b]; size_t m=st1[b+1]-st1[b]; if(!m) continue;
    size_t st2[513];s=0;for(int c=0;c<512;c++){st2[c]=s;s+=h[b][c];}st2[512]=m;
    size_t p[512];memcpy(p,st2,sizeof(p));
    for(size_t i=0;i<m;i++){uint64_t k=bk[i];r64[p[(k>>47)&511]++]=k;}
    for(int c=0;c<512;c++){
      size_t lo=st2[c],len=st2[c+1]-lo; if(!len) continue;
      uint64_t* r=r64+lo; uint64_t* o=a+out;
      if(MODE==0 || len>1024){ if(len>1) x86simdsortStatic::qsort(r,len); memcpy(o,r,len*8); }
      else {
        for(size_t i=0;i<len;i++) tg[i]=(uint32_t)((r[i]>>25)&0x3FFFFF)<<10 | (uint32_t)i;
        if(len>1) x86simdsortStatic::qsort(tg,len);
        for(size_t i=0;i<len;i++) o[i]=r[tg[i]&1023];
        for(size_t i=1;i<len;i++) if((tg[i]>>10)==(tg[i-1]>>10)){
          size_t j=i-1; while(i<len && (tg[i]>>10)==(tg[j]>>10)) i++;
          std::sort(o+j,o+i);
        }
      }
      out+=len;
    }
  }
  free(tg);free(r64);free(t);
  if(getenv("PHASES")) fprintf(stderr,"v2 mode%d faults %.1f hist %.1f scatter1 %.1f rest %.1f\n",MODE,(T1-T0)*1e3,(T2-T1)*1e3,(T3-T2)*1e3,(now()-T3)*1e3);
}
static void xss_sort(uint64_t*a,size_t n){x86simdsortStatic::qsort(a,n);}
static void vq(uint64_t*a,size_t n){hwy::VQSort(a,n,hwy::SortAscending());}
static void i2r(uint64_t*a,size_t n){ips2ra::sort(a,a+n);}
struct M{const char*name;void(*f)(uint64_t*,size_t);};
int main(int argc,char**argv){
  size_t n=strtoull(argv[1],0,10); uint64_t seed=strtoull(argv[2],0,10);
  int rounds=argc>3?atoi(argv[3]):5; std::string dist=argc>4?argv[4]:"uniform";
  std::string only=argc>5?argv[5]:"";
  cpu_set_t cs;CPU_ZERO(&cs);CPU_SET(2,&cs);sched_setaffinity(0,sizeof(cs),&cs);
  std::vector<uint64_t> in(n),ref,work(n);
  for(size_t i=0;i<n;i++){uint64_t r=mix(seed*0x9E3779B97F4A7C15ull+(i+1)*0xD1B54A32D192ED03ull);
    if(dist=="uniform") in[i]=r;
    else if(dist=="dup") in[i]=mix(r%1000)  ; // 1000 distinct uniform keys
    else if(dist=="low40") in[i]=r>>24;       // narrow domain: top 24 bits zero
    else if(dist=="sorted") in[i]=i*0x10000ull+(r&0xFFFF);
  }
  ref=in; std::sort(ref.begin(),ref.end());
  M ms[]={{"xss_avx512",xss_sort},{"vqsort",vq},{"ips2ra",i2r},{"lsd8x8",lsd8},{"msd_u64base_ablation",nrr64<0>},{"nrr64_tags",nrr64<1>},{"v2_msd_u64base_ablation",nrr64v2<0>},{"v2_nrr64_tags",nrr64v2<1>}};
  int nm=sizeof(ms)/sizeof(ms[0]);
  size_t evn=(size_t)512<<20; std::vector<uint8_t> ev(evn,1);
  for(int r=-1;r<rounds;r++) for(int j=0;j<nm;j++){
    int k=(j+(r<0?0:r))%nm; if(!only.empty()){bool hit=false;size_t a0=0;while(a0<only.size()){size_t e=only.find(' ',a0);if(e==std::string::npos)e=only.size();if(std::string(ms[k].name).find(only.substr(a0,e-a0))!=std::string::npos)hit=true;a0=e+1;}if(!hit)continue;}
    memcpy(work.data(),in.data(),n*8);
    uint64_t acc=0; for(size_t i=0;i<evn;i+=64){ev[i]++;acc+=ev[i];}
    double t0=now(); ms[k].f(work.data(),n); double t1=now();
    if(memcmp(work.data(),ref.data(),n*8)!=0){fprintf(stderr,"WRONG %s\n",ms[k].name);return 1;}
    if(r>=0) printf("%s,%zu,%llu,%d,%s,%.6f,%llu\n",dist.c_str(),n,(unsigned long long)seed,r,ms[k].name,(t1-t0)*1e3,(unsigned long long)(acc&1));
    fflush(stdout);
  }
}
