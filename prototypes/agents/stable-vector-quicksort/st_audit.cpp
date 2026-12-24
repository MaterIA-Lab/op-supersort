// Stable sort of SoA (uint32 key, uint32 value) pairs: references vs vectorized stable quicksort (VSQ).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include <chrono>
#include <string>
#include <immintrin.h>
#include <sched.h>
#include "x86simdsort-static-incl.h"
#include "hwy/contrib/sort/vqsort.h"
extern "C" void rust_stable_kv(uint32_t*,uint32_t*,size_t);
extern "C" void rust_tag_unstable_kv(uint32_t*,uint32_t*,size_t);
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static inline uint64_t mix(uint64_t z){z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
template<class T> static T* alloc(size_t n){return (T*)aligned_alloc(64,((n*sizeof(T)+63)/64)*64+64);}

// ---------------- references ----------------
static void tag_gather_vq(uint32_t*k,uint32_t*v,size_t n){
  uint64_t* t=alloc<uint64_t>(n); for(size_t i=0;i<n;i++) t[i]=((uint64_t)k[i]<<32)|i;
  hwy::VQSort(t,n,hwy::SortAscending());
  uint32_t* ov=alloc<uint32_t>(n); memcpy(ov,v,n*4);
  for(size_t i=0;i<n;i++){k[i]=t[i]>>32; v[i]=ov[(uint32_t)t[i]];}
  free(ov);free(t);
}
static void tag_gather_xss(uint32_t*k,uint32_t*v,size_t n){
  uint64_t* t=alloc<uint64_t>(n); for(size_t i=0;i<n;i++) t[i]=((uint64_t)k[i]<<32)|i;
  x86simdsortStatic::qsort(t,n);
  uint32_t* ov=alloc<uint32_t>(n); memcpy(ov,v,n*4);
  for(size_t i=0;i<n;i++){k[i]=t[i]>>32; v[i]=ov[(uint32_t)t[i]];}
  free(ov);free(t);
}
static void k64v64_vq(uint32_t*k,uint32_t*v,size_t n){   // tag carries the payload: no gather
  hwy::K64V64* t=alloc<hwy::K64V64>(n);
  for(size_t i=0;i<n;i++){t[i].key=((uint64_t)k[i]<<32)|i; t[i].value=v[i];}
  hwy::VQSort(t,n,hwy::SortAscending());
  for(size_t i=0;i<n;i++){k[i]=t[i].key>>32; v[i]=(uint32_t)t[i].value;}
  free(t);
}
static void kv64_xss(uint32_t*k,uint32_t*v,size_t n){
  uint64_t* t=alloc<uint64_t>(n); uint64_t* p=alloc<uint64_t>(n);
  for(size_t i=0;i<n;i++){t[i]=((uint64_t)k[i]<<32)|i; p[i]=v[i];}
  x86simdsortStatic::keyvalue_qsort(t,p,n);
  for(size_t i=0;i<n;i++){k[i]=t[i]>>32; v[i]=(uint32_t)p[i];}
  free(p);free(t);
}
template<int BITS,int PASSES> static void lsd_kv(uint32_t*k,uint32_t*v,size_t n){
  constexpr int B=1<<BITS; uint32_t*tk=alloc<uint32_t>(n),*tv=alloc<uint32_t>(n);
  static size_t cnt[PASSES][B]; memset(cnt,0,sizeof(cnt));
  for(size_t i=0;i<n;i++){uint32_t x=k[i];for(int p=0;p<PASSES;p++)cnt[p][(x>>(p*BITS))&(B-1)]++;}
  uint32_t*sk=k,*sv=v,*dk=tk,*dv=tv;
  for(int p=0;p<PASSES;p++){size_t s=0;for(int b=0;b<B;b++){size_t c=cnt[p][b];cnt[p][b]=s;s+=c;}
    size_t*c=cnt[p];int sh=p*BITS; for(size_t i=0;i<n;i++){uint32_t x=sk[i];size_t d=c[(x>>sh)&(B-1)]++;dk[d]=x;dv[d]=sv[i];}
    std::swap(sk,dk);std::swap(sv,dv);}
  if(sk!=k){memcpy(k,sk,n*4);memcpy(v,sv,n*4);} free(tk);free(tv);
}
static void std_stable(uint32_t*k,uint32_t*v,size_t n){
  std::vector<std::pair<uint32_t,uint32_t>> p(n); for(size_t i=0;i<n;i++)p[i]={k[i],v[i]};
  std::stable_sort(p.begin(),p.end(),[](auto&a,auto&b){return a.first<b.first;});
  for(size_t i=0;i<n;i++){k[i]=p[i].first;v[i]=p[i].second;}
}

// Strong stable radix reference: LSD 8x4 with fused histograms and software write-combining (NT stores).
template<int NB=256> struct WCStream { // one destination array, NB buckets, 64 B buffers aligned to destination lines
  alignas(64) uint32_t buf[NB][16]; uint32_t fill[NB]; uint32_t* line[NB]; uint32_t lo[NB]; bool first[NB];
  void init(uint32_t* dst,const size_t* st){ for(int b=0;b<NB;b++){ uint32_t* p=dst+st[b]; uintptr_t off=((uintptr_t)p&63)/4;
      fill[b]=(uint32_t)off; lo[b]=(uint32_t)off; line[b]=p-off; first[b]=true; } }
  inline void put(unsigned b,uint32_t x){ uint32_t f=fill[b]; buf[b][f]=x; if(++f==16){ __m512i a=_mm512_load_si512(buf[b]);
      if(first[b]&&lo[b]) _mm512_mask_storeu_epi32(line[b],(__mmask16)(0xFFFFu<<lo[b]),a); else _mm512_stream_si512((__m512i*)line[b],a);
      first[b]=false; line[b]+=16; f=0;} fill[b]=f; }
  void finish(){ for(int b=0;b<NB;b++){ uint32_t f=fill[b], l0=first[b]?lo[b]:0; if(f>l0)
      _mm512_mask_storeu_epi32(line[b],(__mmask16)(((1u<<f)-1)&(0xFFFFu<<l0)),_mm512_load_si512(buf[b])); } }
};
// Joint key+value write combining: one fill counter and one flush branch per row (needs equal line offsets).
template<int NB=256> struct WCPair {
  alignas(64) uint32_t bk[NB][16]; alignas(64) uint32_t bv[NB][16]; uint32_t fill[NB]; uint32_t lo[NB]; size_t line[NB]; bool first[NB];
  uint32_t *dk,*dv;
  static bool ok(const uint32_t* a,const uint32_t* b){ return (((uintptr_t)a)&63)==(((uintptr_t)b)&63); }
  void init(uint32_t* k,uint32_t* v,const size_t* st){ dk=k; dv=v; size_t base=(((uintptr_t)k)&63)/4;
    for(int b=0;b<NB;b++){ size_t g=st[b]+base; fill[b]=(uint32_t)(g&15); lo[b]=fill[b]; line[b]=g-(g&15); first[b]=true; } }
  inline void put(unsigned b,uint32_t x,uint32_t y){ uint32_t f=fill[b]; bk[b][f]=x; bv[b][f]=y;
    if(++f==16){ size_t base=(((uintptr_t)dk)&63)/4; uint32_t* pk=dk+line[b]-base; uint32_t* pv=dv+line[b]-base;
      __m512i a=_mm512_load_si512(bk[b]), c=_mm512_load_si512(bv[b]);
      if(first[b]&&lo[b]){ __mmask16 m=(__mmask16)(0xFFFFu<<lo[b]); _mm512_mask_storeu_epi32(pk,m,a); _mm512_mask_storeu_epi32(pv,m,c); }
      else { _mm512_stream_si512((__m512i*)pk,a); _mm512_stream_si512((__m512i*)pv,c); }
      first[b]=false; line[b]+=16; f=0; }
    fill[b]=f; }
  void finish(){ size_t base=(((uintptr_t)dk)&63)/4; for(int b=0;b<NB;b++){ uint32_t f=fill[b], l0=first[b]?lo[b]:0; if(f>l0){
      __mmask16 m=(__mmask16)(((1u<<f)-1)&(0xFFFFu<<l0));
      _mm512_mask_storeu_epi32(dk+line[b]-base,m,_mm512_load_si512(bk[b])); _mm512_mask_storeu_epi32(dv+line[b]-base,m,_mm512_load_si512(bv[b])); } } }
};
static void lsd_wcp(uint32_t*k,uint32_t*v,size_t n){
  uint32_t*tk=alloc<uint32_t>(n),*tv=alloc<uint32_t>(n);
  static size_t cnt[4][256]; memset(cnt,0,sizeof(cnt));
  for(size_t i=0;i<n;i++){uint32_t x=k[i];cnt[0][x&255]++;cnt[1][(x>>8)&255]++;cnt[2][(x>>16)&255]++;cnt[3][x>>24]++;}
  static WCPair<256> P; static WCStream<256> SK,SV;
  uint32_t*sk=k,*sv=v,*dk=tk,*dv=tv;
  for(int p=0;p<4;p++){ size_t st[256],s=0; for(int b=0;b<256;b++){st[b]=s;s+=cnt[p][b];} int sh=8*p;
    if(WCPair<256>::ok(dk,dv)){ P.init(dk,dv,st); for(size_t i=0;i<n;i++){uint32_t x=sk[i]; P.put((x>>sh)&255,x,sv[i]);} P.finish(); }
    else { SK.init(dk,st); SV.init(dv,st); for(size_t i=0;i<n;i++){uint32_t x=sk[i]; unsigned b=(x>>sh)&255; SK.put(b,x); SV.put(b,sv[i]);} SK.finish(); SV.finish(); }
    _mm_sfence(); std::swap(sk,dk); std::swap(sv,dv); }
  free(tk);free(tv);
}
static void lsd_wc(uint32_t*k,uint32_t*v,size_t n){
  uint32_t*tk=alloc<uint32_t>(n),*tv=alloc<uint32_t>(n);
  static size_t cnt[4][256]; memset(cnt,0,sizeof(cnt));
  for(size_t i=0;i<n;i++){uint32_t x=k[i];cnt[0][x&255]++;cnt[1][(x>>8)&255]++;cnt[2][(x>>16)&255]++;cnt[3][x>>24]++;}
  static WCStream<256> SK,SV;
  uint32_t*sk=k,*sv=v,*dk=tk,*dv=tv;
  for(int p=0;p<4;p++){ size_t st[256],s=0; for(int b=0;b<256;b++){st[b]=s;s+=cnt[p][b];}
    SK.init(dk,st); SV.init(dv,st); int sh=8*p;
    for(size_t i=0;i<n;i++){uint32_t x=sk[i]; unsigned b=(x>>sh)&255; SK.put(b,x); SV.put(b,sv[i]);}
    SK.finish(); SV.finish(); _mm_sfence(); std::swap(sk,dk); std::swap(sv,dv); }
  free(tk);free(tv); // four passes: the result is back in k, v
}
static void lsd_wc11(uint32_t*k,uint32_t*v,size_t n){ // 11+11+10 bits, three passes, result copied back once
  uint32_t*tk=alloc<uint32_t>(n),*tv=alloc<uint32_t>(n);
  static size_t cnt[3][2048]; memset(cnt,0,sizeof(cnt));
  for(size_t i=0;i<n;i++){uint32_t x=k[i];cnt[0][x&2047]++;cnt[1][(x>>11)&2047]++;cnt[2][x>>22]++;}
  static WCStream<2048> SK,SV;
  uint32_t*sk=k,*sv=v,*dk=tk,*dv=tv;
  for(int p=0;p<3;p++){ static size_t st[2048]; size_t s=0; for(int b=0;b<2048;b++){st[b]=s;s+=cnt[p][b];}
    SK.init(dk,st); SV.init(dv,st); int sh=11*p;
    for(size_t i=0;i<n;i++){uint32_t x=sk[i]; unsigned b=(x>>sh)&2047; SK.put(b,x); SV.put(b,sv[i]);}
    SK.finish(); SV.finish(); _mm_sfence(); std::swap(sk,dk); std::swap(sv,dv); }
  memcpy(k,sk,n*4); memcpy(v,sv,n*4); free(tk);free(tv);
}
// Strong low-cardinality reference: hash the distinct keys (<= 4096) and remember each row's bucket id,
// sort the distinct keys, then one stable write-combined scatter. Falls back to lsd_wc when there are more keys.
static void distinct_count(uint32_t*k,uint32_t*v,size_t n){
  constexpr size_t CAP=8192, MAXD=4096; static uint32_t hk[CAP]; static int32_t hid[CAP];
  memset(hid,-1,sizeof(hid)); uint32_t dk[MAXD]; size_t nd=0;
  uint16_t* bid=alloc<uint16_t>(n); static size_t cnt[MAXD];
  for(size_t i=0;i<n;i++){ uint32_t x=k[i]; size_t h=(x*0x9E3779B1u)>>19;
    while(hid[h]>=0 && hk[h]!=x) h=(h+1)&(CAP-1);
    if(hid[h]<0){ if(nd==MAXD){ free(bid); lsd_wc(k,v,n); return; } hk[h]=x; hid[h]=(int32_t)nd; dk[nd]=x; cnt[nd]=0; nd++; }
    bid[i]=(uint16_t)hid[h]; cnt[hid[h]]++; }
  uint32_t ord[MAXD]; for(size_t j=0;j<nd;j++) ord[j]=(uint32_t)j;
  std::sort(ord,ord+nd,[&](uint32_t a,uint32_t b){return dk[a]<dk[b];});
  static size_t st[MAXD]; size_t s=0; for(size_t j=0;j<nd;j++){ st[ord[j]]=s; s+=cnt[ord[j]]; }
  uint32_t*tk=alloc<uint32_t>(n),*tv=alloc<uint32_t>(n);
  static WCPair<MAXD> P; P.init(tk,tv,st);
  for(size_t i=0;i<n;i++) P.put(bid[i],k[i],v[i]);
  P.finish(); _mm_sfence();
  memcpy(k,tk,n*4); memcpy(v,tv,n*4); free(tk);free(tv);free(bid);
}
// Tuned low-cardinality reference: the hash pass also streams keys and values into scratch, then one
// write-combined stable scatter goes straight back into the caller arrays (no copy-back). Compact 64-bit table.
static void distinct_count2(uint32_t*k,uint32_t*v,size_t n){
  constexpr size_t CAP=4096, MAXD=2048; alignas(64) static uint64_t tab[CAP]; memset(tab,0,sizeof(tab));
  uint32_t dk[MAXD]; size_t nd=0; static size_t cnt[MAXD];
  uint16_t* bid=alloc<uint16_t>(n); uint32_t*tk=alloc<uint32_t>(n+16),*tv=alloc<uint32_t>(n+16);
  size_t i=0;
  auto look=[&](uint32_t x)->int{ size_t h=(x*0x9E3779B1u)>>20; for(;;){ uint64_t e=tab[h];
      if(!e){ if(nd==MAXD) return -1; tab[h]=((uint64_t)x<<32)|(uint32_t)(nd+1); dk[nd]=x; cnt[nd]=0; return (int)nd++; }
      if((uint32_t)(e>>32)==x) return (int)(uint32_t)e-1; h=(h+1)&(CAP-1);} };
  for(;i+16<=n;i+=16){
    _mm512_stream_si512((__m512i*)(tk+i),_mm512_loadu_si512(k+i)); _mm512_stream_si512((__m512i*)(tv+i),_mm512_loadu_si512(v+i));
    for(int j=0;j<16;j++){ int b=look(k[i+j]); if(b<0){ free(bid);free(tk);free(tv); lsd_wcp(k,v,n); return; } bid[i+j]=(uint16_t)b; cnt[b]++; }
  }
  for(;i<n;i++){ tk[i]=k[i]; tv[i]=v[i]; int b=look(k[i]); if(b<0){ free(bid);free(tk);free(tv); lsd_wcp(k,v,n); return; } bid[i]=(uint16_t)b; cnt[b]++; }
  _mm_sfence();
  uint32_t ord[MAXD]; for(size_t j=0;j<nd;j++) ord[j]=(uint32_t)j;
  std::sort(ord,ord+nd,[&](uint32_t a,uint32_t b){return dk[a]<dk[b];});
  static size_t st[MAXD]; size_t s=0; for(size_t j=0;j<nd;j++){ st[ord[j]]=s; s+=cnt[ord[j]]; }
  if(WCPair<MAXD>::ok(k,v)){ static WCPair<MAXD> P; P.init(k,v,st); for(i=0;i<n;i++) P.put(bid[i],tk[i],tv[i]); P.finish(); }
  else { static WCStream<MAXD> SK,SV; SK.init(k,st); SV.init(v,st); for(i=0;i<n;i++){ SK.put(bid[i],tk[i]); SV.put(bid[i],tv[i]); } SK.finish(); SV.finish(); }
  _mm_sfence(); free(tk);free(tv);free(bid);
}
// Dictionary-code reference: order-preserving codes for <=2048 distinct keys, then stable LSD radix on the
// codes in passes of 6 bits (<=64 buckets, joint write combining), carrying the values; keys rebuilt from codes.
static void dict_lsd(uint32_t*k,uint32_t*v,size_t n){
  constexpr size_t CAP=4096, MAXD=2048; alignas(64) static uint64_t tab[CAP]; memset(tab,0,sizeof(tab));
  uint32_t dk[MAXD]; size_t nd=0;
  uint32_t* code=alloc<uint32_t>(n+16);
  for(size_t i=0;i<n;i++){ uint32_t x=k[i]; size_t h=(x*0x9E3779B1u)>>20;
    for(;;){ uint64_t e=tab[h]; if(!e){ if(nd==MAXD){ free(code); lsd_wcp(k,v,n); return; } tab[h]=((uint64_t)x<<32)|(uint32_t)(nd+1); dk[nd]=x; code[i]=(uint32_t)nd++; break; }
      if((uint32_t)(e>>32)==x){ code[i]=(uint32_t)e-1; break; } h=(h+1)&(CAP-1);} }
  uint32_t ord[MAXD]; for(size_t j=0;j<nd;j++) ord[j]=(uint32_t)j;
  std::sort(ord,ord+nd,[&](uint32_t a,uint32_t b){return dk[a]<dk[b];});
  uint32_t rank[MAXD], sk[MAXD]; for(size_t j=0;j<nd;j++){ rank[ord[j]]=(uint32_t)j; sk[j]=dk[ord[j]]; }
  for(size_t i=0;i<n;i++) code[i]=rank[code[i]];                      // order-preserving codes
  int bits=1; while((1u<<bits)<nd) bits++; int passes=(bits+5)/6;
  uint32_t*tc=alloc<uint32_t>(n+16),*tv=alloc<uint32_t>(n+16);
  uint32_t *sc=code,*sv=v,*dc=tc,*dv=tv; bool vfirst=true;
  static WCPair<64> P; static WCStream<64> SA,SB;
  for(int p=0;p<passes;p++){ int sh=6*p; size_t c[64]={0}; for(size_t i=0;i<n;i++) c[(sc[i]>>sh)&63]++;
    size_t st[64],s=0; for(int b=0;b<64;b++){st[b]=s;s+=c[b];}
    if(WCPair<64>::ok(dc,dv)){ P.init(dc,dv,st); for(size_t i=0;i<n;i++){uint32_t x=sc[i]; P.put((x>>sh)&63,x,sv[i]);} P.finish(); }
    else { SA.init(dc,st); SB.init(dv,st); for(size_t i=0;i<n;i++){uint32_t x=sc[i]; unsigned b=(x>>sh)&63; SA.put(b,x); SB.put(b,sv[i]);} SA.finish(); SB.finish(); }
    _mm_sfence(); std::swap(sc,dc); if(vfirst){ sv=tv; dv=v; vfirst=false; } else std::swap(sv,dv); }
  for(size_t i=0;i<n;i++) k[i]=sk[sc[i]];
  if(sv!=v) memcpy(v,sv,n*4);
  free(code);free(tc);free(tv);
}
// ---------------- candidate: vectorized stable quicksort (VSQ) ----------------
// Out-of-place stable two-way partition with order-preserving compress on separate key and value streams.
namespace vsq {
static constexpr size_t BASE=64;
template<bool LE> static size_t count(const uint32_t* k,size_t n,uint32_t p){
  __m512i P=_mm512_set1_epi32(p); size_t c=0,i=0;
  for(;i+16<=n;i+=16){__m512i x=_mm512_loadu_si512(k+i); c+=_mm_popcnt_u32(LE?_mm512_cmple_epu32_mask(x,P):_mm512_cmplt_epu32_mask(x,P));}
  for(;i<n;i++) c+= LE? (k[i]<=p) : (k[i]<p);
  return c;
}
template<bool LE> static void part(const uint32_t* k,const uint32_t* v,size_t n,uint32_t p,uint32_t* ok,uint32_t* ov,size_t L){
  uint32_t *lk=ok,*lv=ov,*rk=ok+L,*rv=ov+L; __m512i P=_mm512_set1_epi32(p); size_t i=0;
  for(;i+16<=n;i+=16){
    __m512i kk=_mm512_loadu_si512(k+i), vv=_mm512_loadu_si512(v+i);
    __mmask16 m= LE? _mm512_cmple_epu32_mask(kk,P) : _mm512_cmplt_epu32_mask(kk,P);
    unsigned c=_mm_popcnt_u32(m); __mmask16 ml=(__mmask16)((1u<<c)-1), mr=(__mmask16)((1u<<(16-c))-1);
    _mm512_mask_storeu_epi32(lk,ml,_mm512_maskz_compress_epi32(m,kk));
    _mm512_mask_storeu_epi32(lv,ml,_mm512_maskz_compress_epi32(m,vv));
    _mm512_mask_storeu_epi32(rk,mr,_mm512_maskz_compress_epi32((__mmask16)~m,kk));
    _mm512_mask_storeu_epi32(rv,mr,_mm512_maskz_compress_epi32((__mmask16)~m,vv));
    lk+=c;lv+=c;rk+=16-c;rv+=16-c;
  }
  for(;i<n;i++){bool l= LE? k[i]<=p : k[i]<p; if(l){*lk++=k[i];*lv++=v[i];} else {*rk++=k[i];*rv++=v[i];}}
}
// stable base case: sort (key<<32 | slot) tags with the AVX-512 network, then permute values
static void base(const uint32_t* xk,const uint32_t* xv,size_t n,uint32_t* ak,uint32_t* av){
  alignas(64) uint64_t t[BASE]; alignas(64) uint32_t tv[BASE];
  for(size_t i=0;i<n;i++){t[i]=((uint64_t)xk[i]<<32)|i; tv[i]=xv[i];}
  if(n>1) x86simdsortStatic::qsort(t,n);
  for(size_t i=0;i<n;i++){ak[i]=t[i]>>32; av[i]=tv[(uint32_t)t[i]];}
}
static uint32_t pivot(const uint32_t* k,size_t n){
  uint32_t s[15]; for(int i=0;i<15;i++) s[i]=k[(n/16)*(i+1)]; std::nth_element(s,s+7,s+15); return s[7];
}
// data in X (=A if inA else B). Result must end in A.
static void rec(uint32_t* Ak,uint32_t* Av,uint32_t* Bk,uint32_t* Bv,size_t n,bool inA){
  uint32_t *Xk=inA?Ak:Bk,*Xv=inA?Av:Bv,*Yk=inA?Bk:Ak,*Yv=inA?Bv:Av;
  if(n<=BASE){ base(Xk,Xv,n,Ak,Av); return; }
  uint32_t p=pivot(Xk,n);
  size_t L=count<false>(Xk,n,p);
  if(L==0){ // p is the minimum: split off the keys equal to p (already in stable order)
    size_t E=count<true>(Xk,n,p);
    if(E==n){ if(!inA){memcpy(Ak,Xk,n*4);memcpy(Av,Xv,n*4);} return; }
    part<true>(Xk,Xv,n,p,Yk,Yv,E);
    if(inA){ memcpy(Ak,Yk,E*4); memcpy(Av,Yv,E*4); } // equal block final (Y=B here)
    rec(Ak+E,Av+E,Bk+E,Bv+E,n-E,!inA);
    return;
  }
  part<false>(Xk,Xv,n,p,Yk,Yv,L);
  rec(Ak,Av,Bk,Bv,L,!inA);
  rec(Ak+L,Av+L,Bk+L,Bv+L,n-L,!inA);
}
static void sort(uint32_t*k,uint32_t*v,size_t n){
  uint32_t*bk=alloc<uint32_t>(n),*bv=alloc<uint32_t>(n);
  rec(k,v,bk,bv,n,true); free(bk);free(bv);
}
}
namespace vsq2 {
// v2: full-width stores where the spill is provably dead, 256-element base with narrowed 32-bit tags.
static constexpr size_t BASE=256;
static uint32_t *gAend_k,*gAend_v,*gBend_k,*gBend_v;
template<bool LE> static size_t count(const uint32_t* k,size_t n,uint32_t p){
  __m512i P=_mm512_set1_epi32(p); size_t c=0,i=0;
  for(;i+16<=n;i+=16){__m512i x=_mm512_loadu_si512(k+i); c+=_mm_popcnt_u32(LE?_mm512_cmple_epu32_mask(x,P):_mm512_cmplt_epu32_mask(x,P));}
  for(;i<n;i++) c+= LE? (k[i]<=p) : (k[i]<p);
  return c;
}
template<bool LE> static void part(const uint32_t* k,const uint32_t* v,size_t n,uint32_t p,uint32_t* ok,uint32_t* ov,size_t L,const uint32_t* endk){
  uint32_t *lk=ok,*lv=ov,*rk=ok+L,*rv=ov+L; const uint32_t* lend=ok+L; __m512i P=_mm512_set1_epi32(p); size_t i=0;
  const ptrdiff_t vo=ov-ok; // values buffer is the same shape as keys
  for(;i+16<=n;i+=16){
    __m512i kk=_mm512_loadu_si512(k+i), vv=_mm512_loadu_si512(v+i);
    __mmask16 m= LE? _mm512_cmple_epu32_mask(kk,P) : _mm512_cmplt_epu32_mask(kk,P);
    unsigned c=_mm_popcnt_u32(m);
    __m512i lk_=_mm512_maskz_compress_epi32(m,kk), lv_=_mm512_maskz_compress_epi32(m,vv);
    __m512i rk_=_mm512_maskz_compress_epi32((__mmask16)~m,kk), rv_=_mm512_maskz_compress_epi32((__mmask16)~m,vv);
    if(lk+16<=lend){ _mm512_storeu_si512(lk,lk_); _mm512_storeu_si512(lv,lv_); }
    else { __mmask16 ml=(__mmask16)((1u<<c)-1); _mm512_mask_storeu_epi32(lk,ml,lk_); _mm512_mask_storeu_epi32(lv,ml,lv_); }
    if(rk+16<=endk){ _mm512_storeu_si512(rk,rk_); _mm512_storeu_si512(rv,rv_); }
    else { __mmask16 mr=(__mmask16)((1u<<(16-c))-1); _mm512_mask_storeu_epi32(rk,mr,rk_); _mm512_mask_storeu_epi32(rv,mr,rv_); }
    lk+=c;lv+=c;rk+=16-c;rv+=16-c;
  }
  (void)vo;
  for(;i<n;i++){bool l= LE? k[i]<=p : k[i]<p; if(l){*lk++=k[i];*lv++=v[i];} else {*rk++=k[i];*rv++=v[i];}}
}
static void base(const uint32_t* xk,const uint32_t* xv,size_t n,uint32_t* ak,uint32_t* av){
  alignas(64) uint32_t tv[BASE]; alignas(64) uint32_t t32[BASE]; alignas(64) uint64_t t64[BASE];
  uint32_t mn=xk[0],mx=xk[0]; for(size_t i=1;i<n;i++){mn=std::min(mn,xk[i]);mx=std::max(mx,xk[i]);}
  memcpy(tv,xv,n*4);
  if(mx-mn < (1u<<24)){
    for(size_t i=0;i<n;i++) t32[i]=((xk[i]-mn)<<8)|(uint32_t)i;
    if(n>1) x86simdsortStatic::qsort(t32,n);
    for(size_t i=0;i<n;i++){ak[i]=mn+(t32[i]>>8); av[i]=tv[t32[i]&255];}
  } else {
    for(size_t i=0;i<n;i++) t64[i]=((uint64_t)xk[i]<<32)|i;
    if(n>1) x86simdsortStatic::qsort(t64,n);
    for(size_t i=0;i<n;i++){ak[i]=t64[i]>>32; av[i]=tv[(uint32_t)t64[i]];}
  }
}
static uint32_t pivot(const uint32_t* k,size_t n){
  uint32_t s[15]; for(int i=0;i<15;i++) s[i]=k[(n/16)*(i+1)]; std::nth_element(s,s+7,s+15); return s[7];
}
static void rec(uint32_t* Ak,uint32_t* Av,uint32_t* Bk,uint32_t* Bv,size_t n,bool inA){
  uint32_t *Xk=inA?Ak:Bk,*Xv=inA?Av:Bv,*Yk=inA?Bk:Ak,*Yv=inA?Bv:Av;
  if(n<=BASE){ base(Xk,Xv,n,Ak,Av); return; }
  uint32_t p=pivot(Xk,n);
  size_t L=count<false>(Xk,n,p);
  if(L==0){
    size_t E=count<true>(Xk,n,p);
    if(E==n){ if(!inA){memcpy(Ak,Xk,n*4);memcpy(Av,Xv,n*4);} return; }
    part<true>(Xk,Xv,n,p,Yk,Yv,E,Yk+n);
    if(inA){ memcpy(Ak,Yk,E*4); memcpy(Av,Yv,E*4); }
    rec(Ak+E,Av+E,Bk+E,Bv+E,n-E,!inA);
    return;
  }
  part<false>(Xk,Xv,n,p,Yk,Yv,L,Yk+n);
  rec(Ak,Av,Bk,Bv,L,!inA);
  rec(Ak+L,Av+L,Bk+L,Bv+L,n-L,!inA);
}
static void sort(uint32_t*k,uint32_t*v,size_t n){
  // both scratch arrays get 16 elements of slack; the user arrays get none
  uint32_t*bk=alloc<uint32_t>(n+16),*bv=alloc<uint32_t>(n+16);
  gAend_k=k+n; gBend_k=bk+n+16;
  rec(k,v,bk,bv,n,true); free(bk);free(bv);
}
}
namespace vsq3 {
// v3: one stable 256-way top pass (digit taken from the key range) with write-combined streaming stores
// into the aligned scratch, then vsq2 recursion on each bucket.
static void kway_top(const uint32_t* k,const uint32_t* v,size_t n,uint32_t* bk,uint32_t* bv,size_t* st /*257*/){
  __m512i mn=_mm512_set1_epi32(-1),mx=_mm512_setzero_si512(); size_t i=0;
  for(;i+16<=n;i+=16){__m512i x=_mm512_loadu_si512(k+i);mn=_mm512_min_epu32(mn,x);mx=_mm512_max_epu32(mx,x);}
  uint32_t lo=_mm512_reduce_min_epu32(mn),hi=_mm512_reduce_max_epu32(mx);
  for(;i<n;i++){lo=std::min(lo,k[i]);hi=std::max(hi,k[i]);}
  uint32_t d=hi-lo; int sh = d? std::max(0,32-__builtin_clz(d)-8) : 0;   // (key-lo)>>sh < 256 (plus at most 1 bit)
  // (hi-lo)>>sh < 256 holds by construction
  static uint32_t h[4][256]; memset(h,0,sizeof(h));
  for(i=0;i+4<=n;i+=4){h[0][(k[i]-lo)>>sh]++;h[1][(k[i+1]-lo)>>sh]++;h[2][(k[i+2]-lo)>>sh]++;h[3][(k[i+3]-lo)>>sh]++;}
  for(;i<n;i++)h[0][(k[i]-lo)>>sh]++;
  size_t s=0; for(int b=0;b<256;b++){st[b]=s; s+=h[0][b]+h[1][b]+h[2][b]+h[3][b];} st[256]=n;
  alignas(64) static uint32_t fk[256][16], fv[256][16]; uint32_t fill[256]; size_t line[256]; bool first[256];
  for(int b=0;b<256;b++){fill[b]=st[b]&15; line[b]=st[b]&~(size_t)15; first[b]=true;}
  for(i=0;i<n;i++){
    uint32_t x=k[i]; unsigned b=(x-lo)>>sh; uint32_t f=fill[b]; fk[b][f]=x; fv[b][f]=v[i]; f++;
    if(f==16){
      __m512i a=_mm512_load_si512(fk[b]), c=_mm512_load_si512(fv[b]);
      if(first[b] && (st[b]&15)){ __mmask16 m=(__mmask16)(0xFFFFu<<(st[b]&15)); _mm512_mask_storeu_epi32(bk+line[b],m,a); _mm512_mask_storeu_epi32(bv+line[b],m,c);}
      else { _mm512_stream_si512((__m512i*)(bk+line[b]),a); _mm512_stream_si512((__m512i*)(bv+line[b]),c); }
      first[b]=false; line[b]+=16; f=0;
    }
    fill[b]=f;
  }
  for(int b=0;b<256;b++){ uint32_t f=fill[b]; uint32_t l0=first[b]?(st[b]&15):0;
    if(f>l0){ __mmask16 m=(__mmask16)(((1u<<f)-1) & (0xFFFFu<<l0));
      _mm512_mask_storeu_epi32(bk+line[b],m,_mm512_load_si512(fk[b])); _mm512_mask_storeu_epi32(bv+line[b],m,_mm512_load_si512(fv[b])); } }
  _mm_sfence();
}
static void sort(uint32_t*k,uint32_t*v,size_t n){
  if(n < (1u<<16)){ vsq2::sort(k,v,n); return; }
  static size_t OFK = getenv("OFK")? strtoull(getenv("OFK"),0,10):0, OFV = getenv("OFV")? strtoull(getenv("OFV"),0,10):0;
  uint32_t*bk0=alloc<uint32_t>(n+16+OFK),*bv0=alloc<uint32_t>(n+16+OFV); uint32_t*bk=bk0+OFK,*bv=bv0+OFV;
  size_t st[257]; kway_top(k,v,n,bk,bv,st);
  for(int b=0;b<256;b++){ size_t lo=st[b],m=st[b+1]-lo; if(m) vsq2::rec(k+lo,v+lo,bk+lo,bv+lo,m,false); }
  free(bk0);free(bv0);
}
}
namespace vsq4 {
// v4 = v3 + pivot lookahead: the partition also counts keys below the children's pivots.
using vsq2::BASE; using vsq2::base;
static size_t LOOK = getenv("LOOK")? strtoull(getenv("LOOK"),0,10) : 8192;
static inline bool choose(const uint32_t* k,size_t n,uint32_t p,uint32_t& pl,uint32_t& pr){
  uint32_t s[31]; for(int i=0;i<31;i++) s[i]=k[(n/32)*(i+1)-1]; std::sort(s,s+31);
  int a=0; while(a<31 && s[a]<p) a++;            // samples below p: s[0..a)
  pl = a? s[a/2] : p;  pr = (a<31)? s[a+(31-a)/2] : p;
  return true;
}
static uint32_t pivot0(const uint32_t* k,size_t n){ uint32_t s[31]; for(int i=0;i<31;i++) s[i]=k[(n/32)*(i+1)-1]; std::nth_element(s,s+15,s+31); return s[15]; }
// partition by key<p (stable), counting left keys < pl and right keys < pr
static void part(const uint32_t* k,const uint32_t* v,size_t n,uint32_t p,uint32_t* ok,uint32_t* ov,size_t L,const uint32_t* endk,
                 uint32_t pl,uint32_t pr,size_t& cl,size_t& cr){
  uint32_t *lk=ok,*lv=ov,*rk=ok+L,*rv=ov+L; const uint32_t* lend=ok+L;
  __m512i P=_mm512_set1_epi32(p),PL=_mm512_set1_epi32(pl),PR=_mm512_set1_epi32(pr); size_t i=0, a=0,b=0;
  for(;i+16<=n;i+=16){
    __m512i kk=_mm512_loadu_si512(k+i), vv=_mm512_loadu_si512(v+i);
    __mmask16 m=_mm512_cmplt_epu32_mask(kk,P);
    a+=_mm_popcnt_u32(_mm512_mask_cmplt_epu32_mask(m,kk,PL));
    b+=_mm_popcnt_u32(_mm512_mask_cmplt_epu32_mask((__mmask16)~m,kk,PR));
    unsigned c=_mm_popcnt_u32(m);
    __m512i lk_=_mm512_maskz_compress_epi32(m,kk), lv_=_mm512_maskz_compress_epi32(m,vv);
    __m512i rk_=_mm512_maskz_compress_epi32((__mmask16)~m,kk), rv_=_mm512_maskz_compress_epi32((__mmask16)~m,vv);
    if(lk+16<=lend){ _mm512_storeu_si512(lk,lk_); _mm512_storeu_si512(lv,lv_); }
    else { __mmask16 ml=(__mmask16)((1u<<c)-1); _mm512_mask_storeu_epi32(lk,ml,lk_); _mm512_mask_storeu_epi32(lv,ml,lv_); }
    if(rk+16<=endk){ _mm512_storeu_si512(rk,rk_); _mm512_storeu_si512(rv,rv_); }
    else { __mmask16 mr=(__mmask16)((1u<<(16-c))-1); _mm512_mask_storeu_epi32(rk,mr,rk_); _mm512_mask_storeu_epi32(rv,mr,rv_); }
    lk+=c;lv+=c;rk+=16-c;rv+=16-c;
  }
  for(;i<n;i++){ if(k[i]<p){a+=k[i]<pl;*lk++=k[i];*lv++=v[i];} else {b+=k[i]<pr;*rk++=k[i];*rv++=v[i];}}
  cl=a; cr=b;
}
// p and L (= number of keys < p) are known on entry
static void rec(uint32_t* Ak,uint32_t* Av,uint32_t* Bk,uint32_t* Bv,size_t n,bool inA,uint32_t p,size_t L){
  uint32_t *Xk=inA?Ak:Bk,*Xv=inA?Av:Bv,*Yk=inA?Bk:Ak,*Yv=inA?Bv:Av;
  if(n<=BASE){ base(Xk,Xv,n,Ak,Av); return; }
  if(L==0 || n<LOOK){ vsq2::rec(Ak,Av,Bk,Bv,n,inA); return; }   // equal-key path, and small nodes use the count pass
  uint32_t pl,pr; choose(Xk,n,p,pl,pr); size_t cl,cr;
  part(Xk,Xv,n,p,Yk,Yv,L,Yk+n,pl,pr,cl,cr);
  rec(Ak,Av,Bk,Bv,L,!inA,pl,cl);
  rec(Ak+L,Av+L,Bk+L,Bv+L,n-L,!inA,pr,cr);
}
static void rec0(uint32_t* Ak,uint32_t* Av,uint32_t* Bk,uint32_t* Bv,size_t n,bool inA){
  uint32_t* Xk=inA?Ak:Bk; if(n<=BASE){ base(Xk,inA?Av:Bv,n,Ak,Av); return; }
  uint32_t p=pivot0(Xk,n); rec(Ak,Av,Bk,Bv,n,inA,p,vsq2::count<false>(Xk,n,p));
}
static void sort(uint32_t*k,uint32_t*v,size_t n){
  if(n < (1u<<16)){ uint32_t*bk=alloc<uint32_t>(n+16),*bv=alloc<uint32_t>(n+16); rec0(k,v,bk,bv,n,true); free(bk);free(bv); return; }
  uint32_t*bk=alloc<uint32_t>(n+16),*bv=alloc<uint32_t>(n+16);
  size_t st[257]; vsq3::kway_top(k,v,n,bk,bv,st);
  for(int b=0;b<256;b++){ size_t lo=st[b],m=st[b+1]-lo; if(m) rec0(k+lo,v+lo,bk+lo,bv+lo,m,false); }
  free(bk);free(bv);
}
}
namespace vsq5 {
// v5: top 256-way write-combined pass to scratch, then per bucket (in L2) a second stable 256-way
// range-digit pass back into the caller arrays' scratch... buckets of <=256 go to the narrowed SIMD base,
// larger sub-buckets fall back to the stable vector quicksort (vsq2::rec).
static void l2pass(const uint32_t* xk,const uint32_t* xv,size_t n,uint32_t* yk,uint32_t* yv,size_t* st){
  uint32_t lo=xk[0],hi=xk[0]; for(size_t i=1;i<n;i++){lo=std::min(lo,xk[i]);hi=std::max(hi,xk[i]);}
  uint32_t d=hi-lo; int sh= d? std::max(0,32-__builtin_clz(d)-8):0;
  uint32_t h[256]={0}; for(size_t i=0;i<n;i++) h[(xk[i]-lo)>>sh]++;
  size_t s=0; for(int b=0;b<256;b++){st[b]=s;s+=h[b];} st[256]=n;
  size_t p[256]; memcpy(p,st,sizeof(p));
  for(size_t i=0;i<n;i++){uint32_t x=xk[i]; size_t q=p[(x-lo)>>sh]++; yk[q]=x; yv[q]=xv[i];}
}
static void sort(uint32_t*k,uint32_t*v,size_t n){
  if(n < (1u<<16)){ vsq2::sort(k,v,n); return; }
  uint32_t*bk=alloc<uint32_t>(n+16),*bv=alloc<uint32_t>(n+16);
  size_t st[257]; vsq3::kway_top(k,v,n,bk,bv,st);     // data now in B
  for(int b=0;b<256;b++){ size_t lo=st[b],m=st[b+1]-lo; if(!m) continue;
    uint32_t *Bk=bk+lo,*Bv=bv+lo,*Ak=k+lo,*Av=v+lo;
    if(m<=vsq2::BASE){ vsq2::base(Bk,Bv,m,Ak,Av); continue; }
    size_t s2[257]; l2pass(Bk,Bv,m,Ak,Av,s2);         // data now in A (L2 resident)
    for(int c=0;c<256;c++){ size_t l2=s2[c],m2=s2[c+1]-l2; if(!m2) continue;
      if(m2<=vsq2::BASE) vsq2::base(Ak+l2,Av+l2,m2,Ak+l2,Av+l2);
      else vsq2::rec(Ak+l2,Av+l2,Bk+l2,Bv+l2,m2,true);
    }
  }
  free(bk);free(bv);
}
}
static void vsq_sort(uint32_t*k,uint32_t*v,size_t n){vsq::sort(k,v,n);}
static void vsq2_sort(uint32_t*k,uint32_t*v,size_t n){vsq2::sort(k,v,n);}
static void vsq3_sort(uint32_t*k,uint32_t*v,size_t n){vsq3::sort(k,v,n);}
static void vsq5_sort(uint32_t*k,uint32_t*v,size_t n){vsq5::sort(k,v,n);}
static void vsq4_sort(uint32_t*k,uint32_t*v,size_t n){vsq4::sort(k,v,n);}
static void rs_stable(uint32_t*k,uint32_t*v,size_t n){rust_stable_kv(k,v,n);}
static void rs_tag(uint32_t*k,uint32_t*v,size_t n){rust_tag_unstable_kv(k,v,n);}

struct M{const char*name;void(*f)(uint32_t*,uint32_t*,size_t);};
int main(int argc,char**argv){
  size_t n=strtoull(argv[1],0,10); uint64_t seed=strtoull(argv[2],0,10);
  int rounds=argc>3?atoi(argv[3]):5; std::string dist=argc>4?argv[4]:"uniform"; std::string only=argc>5?argv[5]:"";
  cpu_set_t cs;CPU_ZERO(&cs);CPU_SET(2,&cs);sched_setaffinity(0,sizeof(cs),&cs);
  std::vector<uint32_t> ik(n),iv(n),rk(n),rv(n),wk(n),wv(n);
  for(size_t i=0;i<n;i++){uint64_t r=mix(seed*0x9E3779B97F4A7C15ull+(i+1)*0xD1B54A32D192ED03ull);
    if(dist=="uniform") ik[i]=(uint32_t)r;
    else if(dist=="dup1000") ik[i]=(uint32_t)mix(r%1000);
    else if(dist.rfind("card",0)==0) ik[i]=(uint32_t)mix(r%strtoull(dist.c_str()+4,0,10));
    else if(dist=="dup16") ik[i]=(uint32_t)(r%16);
    else if(dist=="low20") ik[i]=(uint32_t)r&0xFFFFF;
    else if(dist=="sorted") ik[i]=(uint32_t)(i<<4)+((r>>40)&31);
    else if(dist=="allsame") ik[i]=7;
    iv[i]=(uint32_t)(r>>32);}
  { std::vector<std::pair<uint32_t,uint32_t>> p(n); for(size_t i=0;i<n;i++)p[i]={ik[i],iv[i]};
    std::stable_sort(p.begin(),p.end(),[](auto&a,auto&b){return a.first<b.first;});
    for(size_t i=0;i<n;i++){rk[i]=p[i].first;rv[i]=p[i].second;} }
  M ms[]={{"vq_tag_gather",tag_gather_vq},{"xss_tag_gather",tag_gather_xss},{"vq_k64v64",k64v64_vq},{"xss_kv64",kv64_xss},
          {"lsd_kv8x4",lsd_kv<8,4>},{"lsd_wc8x4",lsd_wc},{"lsd_wcp8x4",lsd_wcp},{"lsd_wc11x3",lsd_wc11},{"distinct_count",distinct_count},{"distinct_count2",distinct_count2},{"dict_lsd",dict_lsd},{"lsd_kv11x3",lsd_kv<11,3>},{"std_stable",std_stable},{"rust_stable",rs_stable},{"rust_tag_unstable",rs_tag},
          {"vsq",vsq_sort},{"vsq2",vsq2_sort},{"vsq3",vsq3_sort},{"vsq4",vsq4_sort},{"vsq5",vsq5_sort}};
  int nm=sizeof(ms)/sizeof(ms[0]);
  size_t evn=(size_t)512<<20; std::vector<uint8_t> ev(evn,1);
  for(int r=-1;r<rounds;r++) for(int j=0;j<nm;j++){
    int k=(j+(r<0?0:r))%nm;
    if(!only.empty()){bool hit=false;size_t a0=0;while(a0<only.size()){size_t e=only.find(' ',a0);if(e==std::string::npos)e=only.size();if(std::string(ms[k].name).find(only.substr(a0,e-a0))!=std::string::npos)hit=true;a0=e+1;}if(!hit)continue;}
    memcpy(wk.data(),ik.data(),n*4); memcpy(wv.data(),iv.data(),n*4);
    uint64_t acc=0; for(size_t i=0;i<evn;i+=64){ev[i]++;acc+=ev[i];}
    double t0=now(); ms[k].f(wk.data(),wv.data(),n); double t1=now();
    if(memcmp(wk.data(),rk.data(),n*4)||memcmp(wv.data(),rv.data(),n*4)){fprintf(stderr,"WRONG %s %s\n",ms[k].name,dist.c_str());return 1;}
    if(r>=0) printf("%s,%zu,%llu,%d,%s,%.6f,%llu\n",dist.c_str(),n,(unsigned long long)seed,r,ms[k].name,(t1-t0)*1e3,(unsigned long long)(acc&1));
    fflush(stdout);
  }
}
