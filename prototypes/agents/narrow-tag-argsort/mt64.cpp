// 4-thread uint64-key argsort: narrow tags vs the same parallel MSD composition with 128-bit kv per bucket.
// Scope probe: does the mechanism's gain over the composition survive when memory traffic is shared by 4 cores?
// author: agent:claude-opus-5-5
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>
#include <pthread.h>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "narrow_argsort.hpp"
static uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static void flush(const void*p,size_t b){const char*c=(const char*)p;for(size_t i=0;i<b;i+=64)_mm_clflushopt((void*)(c+i));_mm_mfence();}
static void pin(int c){cpu_set_t s;CPU_ZERO(&s);CPU_SET(c,&s);pthread_setaffinity_np(pthread_self(),sizeof s,&s);}
struct alignas(16) P { uint64_t k, i; };
constexpr int DB=13, TH=4; constexpr unsigned D=1u<<DB;
// MODE 0 narrow tags (VQSort inside), 2 composition (x86-simd-sort keyvalue inside)
template<int MODE> static void argsort_mt(const uint64_t* k, uint32_t* out, size_t n){
  uint64_t mns[TH], mxs[TH]; std::vector<std::vector<uint32_t>> H(TH, std::vector<uint32_t>(D));
  auto par=[&](auto f){ std::vector<std::thread> th; for(int t=0;t<TH;t++) th.emplace_back([&,t]{pin(t); f(t);}); for(auto&x:th) x.join(); };
  par([&](int t){ size_t lo=n*t/TH,hi=n*(t+1)/TH; uint64_t a=~0ull,b=0; for(size_t i=lo;i<hi;i++){a=std::min(a,k[i]);b=std::max(b,k[i]);} mns[t]=a; mxs[t]=b; });
  uint64_t mn=*std::min_element(mns,mns+TH), mx=*std::max_element(mxs,mxs+TH); int rb=64-__builtin_clzll(mx-mn); int shift=rb-DB;
  par([&](int t){ size_t lo=n*t/TH,hi=n*(t+1)/TH; uint32_t* h=H[t].data(); for(size_t i=lo;i<hi;i++) h[(k[i]-mn)>>shift]++; });
  std::vector<size_t> off(D+1); std::vector<std::vector<size_t>> start(TH, std::vector<size_t>(D)); size_t acc=0;
  for(unsigned d=0;d<D;d++){ off[d]=acc; for(int t=0;t<TH;t++){ start[t][d]=acc; acc+=H[t][d]; } } off[D]=n;
  P* T=(P*)nta::alloc_huge(n*sizeof(P));
  par([&](int t){ size_t lo=n*t/TH,hi=n*(t+1)/TH; constexpr int L=4; P (*buf)[L]=(P(*)[L])aligned_alloc(64,sizeof(P)*L*D); std::vector<size_t> pos=start[t];
    const size_t* st=start[t].data(); std::vector<size_t> end(D); for(unsigned d=0;d<D;d++) end[d]=st[d]+H[t][d];
    for(size_t i=lo;i<hi;i++){ uint64_t kk=k[i]-mn; unsigned d=(unsigned)(kk>>shift); size_t p=pos[d]++; unsigned slot=p&(L-1); buf[d][slot]=P{kk,i};
      if(slot==L-1){ size_t base=p-(L-1); if(base>=st[d]) _mm512_stream_si512((__m512i*)(T+base),_mm512_load_si512((const void*)buf[d])); else for(size_t x=st[d]-base;x<L;x++) T[base+x]=buf[d][x]; } }
    for(unsigned d=0;d<D;d++){ size_t p=pos[d], base=p&~(size_t)(L-1); if(p==base) continue; size_t lo2=st[d]>base?st[d]-base:0; for(size_t x=lo2;x<p-base;x++) T[base+x]=buf[d][x]; }
    _mm_sfence(); free(buf); });
  // a thread-local partial line may share a 64-byte line with another thread's run: those were written with plain stores
  std::atomic<unsigned> next{0};
  par([&](int){ std::vector<uint64_t> B(2*16384);
    for(unsigned d; (d=next.fetch_add(1))<D;){ size_t m=off[d+1]-off[d]; if(!m) continue; P* t=T+off[d]; uint32_t* o=out+off[d];
      if(m==1){o[0]=(uint32_t)t[0].i; continue;} int L=64-__builtin_clzll(m-1); if(B.size()<2*m) B.resize(2*m);
      if(MODE==2 || shift+L>64){ uint64_t* kk=B.data(); uint64_t* vv=B.data()+m; for(size_t j=0;j<m;j++){kk[j]=t[j].k; vv[j]=t[j].i;} x86simdsortStatic::keyvalue_qsort(kk,vv,m); for(size_t j=0;j<m;j++) o[j]=(uint32_t)vv[j]; continue; }
      uint64_t rmask=(1ull<<shift)-1, jm=(1ull<<L)-1; for(size_t j=0;j<m;j++) B[j]=((t[j].k&rmask)<<L)|j; hwy::VQSort(B.data(),m,hwy::SortAscending());
      for(size_t x=0;x<m;x++) o[x]=(uint32_t)t[B[x]&jm].i; } });
  free(T);
}
int main(int argc,char**argv){ size_t n=strtoull(argv[1],0,0); uint64_t seed=strtoull(argv[2],0,0); int reps=atoi(argv[3]);
  std::vector<uint64_t> k(n); std::vector<uint32_t> out(n); uint64_t s=seed; for(auto&x:k)x=sm(s);
  for(int r=-1;r<reps;r++) for(int m=0;m<2;m++){ int mm=(m+(r<0?0:r))%2; memset(out.data(),0,n*4); flush(k.data(),n*8); flush(out.data(),n*4);
    double t0=now(); if(mm==0) argsort_mt<0>(k.data(),out.data(),n); else argsort_mt<2>(k.data(),out.data(),n); double t=now()-t0;
    bool ok=true; std::vector<uint8_t> seen(n,0); for(size_t i=0;i<n&&ok;i++){ if(out[i]>=n||seen[out[i]]) ok=false; else seen[out[i]]=1; if(i&&k[out[i-1]]>k[out[i]]) ok=false; }
    if(r>=0) printf("mt64,%zu,%llu,0,%d,%s,%.6f,%s\n",n,(unsigned long long)seed,r,mm==0?"nta64_4t":"msd_wide64_xss_4t",t*1e3,ok?"ok":"BAD"); }
}
