// finish-phase probe: bucket bitmap set + emit variants, keys pre-bucketed by top 12 bits
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include <chrono>
#include <immintrin.h>
#include <sched.h>
constexpr int R=20; constexpr size_t NW=(1u<<R)/64;
static uint64_t* bm; static uint64_t sm[NW/64];
// v1: original (summary in set loop)
static size_t fin_v1(const uint32_t* src,size_t m,uint32_t* out,uint32_t hi,uint32_t* d){
 size_t dn=0; for(size_t i=0;i<m;i++){uint32_t lo=src[i]&((1u<<R)-1); size_t w=lo>>6; uint64_t bit=1ull<<(lo&63); uint64_t o=bm[w]; d[dn]=src[i]; dn+=(o&bit)!=0; bm[w]=o|bit; sm[w>>6]|=1ull<<(w&63);}
 if(dn>1) std::sort(d,d+dn); size_t di=0; uint32_t* o0=out;
 for(size_t sw=0;sw<NW/64;sw++){uint64_t sv=sm[sw]; if(!sv)continue; sm[sw]=0; do{size_t w=sw*64+_tzcnt_u64(sv); sv&=sv-1; uint64_t wv=bm[w]; bm[w]=0; uint32_t base=hi|uint32_t(w*64);
   do{uint32_t v=base|uint32_t(_tzcnt_u64(wv)); wv&=wv-1; *out++=v; while(di<dn&&d[di]==v){*out++=v;++di;}}while(wv);}while(sv);}
 return out-o0;}
// v2: no summary; AVX-512 scan for nonzero words; dup merge deferred
static size_t fin_v2(const uint32_t* src,size_t m,uint32_t* out,uint32_t hi,uint32_t* d){
 size_t dn=0; for(size_t i=0;i<m;i++){uint32_t lo=src[i]&((1u<<R)-1); size_t w=lo>>6; uint64_t bit=1ull<<(lo&63); uint64_t o=bm[w]; d[dn]=src[i]; dn+=(o&bit)!=0; bm[w]=o|bit;}
 uint32_t* o0=out; const __m512i z=_mm512_setzero_si512();
 for(size_t w0=0;w0<NW;w0+=8){ __m512i v=_mm512_load_si512(bm+w0); __mmask8 k=_mm512_test_epi64_mask(v,v); if(!k)continue; _mm512_store_si512(bm+w0,z);
   unsigned kk=k; do{ unsigned j=_tzcnt_u32(kk); kk&=kk-1; uint64_t wv=bm[0]; (void)wv; } while(0); // placeholder
   alignas(64) uint64_t tmpw[8]; _mm512_store_si512(tmpw,v);
   kk=k; do{unsigned j=_tzcnt_u32(kk); kk&=kk-1; uint64_t wv=tmpw[j]; uint32_t base=hi|uint32_t((w0+j)*64); do{*out++=base|uint32_t(_tzcnt_u64(wv)); wv&=wv-1;}while(wv);}while(kk);}
 size_t u=out-o0;
 if(dn){ std::sort(d,d+dn); // merge from the back: uniques o0[0..u), dups d[0..dn) into o0[0..u+dn)
   long i=(long)u-1, j=(long)dn-1, w=(long)(u+dn)-1; while(j>=0){ if(i>=0&&o0[i]>d[j]) o0[w--]=o0[i--]; else o0[w--]=d[j--]; } }
 return u+dn;}
// v3: like v2 but emit via 'popcount==1 fast path' branchless: write tz, advance by popcnt, loop only for extra bits
static size_t fin_v3(const uint32_t* src,size_t m,uint32_t* out,uint32_t hi,uint32_t* d){
 size_t dn=0; for(size_t i=0;i<m;i++){uint32_t lo=src[i]&((1u<<R)-1); size_t w=lo>>6; uint64_t bit=1ull<<(lo&63); uint64_t o=bm[w]; d[dn]=src[i]; dn+=(o&bit)!=0; bm[w]=o|bit;}
 uint32_t* o0=out; const __m512i z=_mm512_setzero_si512(); const __m512i iota=_mm512_set_epi64(7,6,5,4,3,2,1,0);
 for(size_t w0=0;w0<NW;w0+=8){ __m512i v=_mm512_load_si512(bm+w0); __mmask8 k=_mm512_test_epi64_mask(v,v); if(!k)continue; _mm512_store_si512(bm+w0,z);
   // lowest bit position per word via lzcnt(x & -x)
   __m512i low=_mm512_and_si512(v,_mm512_sub_epi64(z,v)); __m512i tz=_mm512_sub_epi64(_mm512_set1_epi64(63),_mm512_lzcnt_epi64(low));
   __m512i rest=_mm512_xor_si512(v,low); __mmask8 multi=_mm512_test_epi64_mask(rest,rest);
   if(!multi){ __m512i val=_mm512_add_epi64(_mm512_slli_epi64(_mm512_add_epi64(iota,_mm512_set1_epi64(w0)),6),tz); val=_mm512_or_si512(val,_mm512_set1_epi64(hi));
     _mm256_mask_compressstoreu_epi32(out,k,_mm512_cvtepi64_epi32(val)); out+=_mm_popcnt_u32(k); }
   else { alignas(64) uint64_t tmpw[8]; _mm512_store_si512(tmpw,v); unsigned kk=k; do{unsigned j=_tzcnt_u32(kk); kk&=kk-1; uint64_t wv=tmpw[j]; uint32_t base=hi|uint32_t((w0+j)*64); do{*out++=base|uint32_t(_tzcnt_u64(wv)); wv&=wv-1;}while(wv);}while(kk);} }
 size_t u=out-o0;
 if(dn){ std::sort(d,d+dn); long i=(long)u-1, j=(long)dn-1, w=(long)(u+dn)-1; while(j>=0){ if(i>=0&&o0[i]>d[j]) o0[w--]=o0[i--]; else o0[w--]=d[j--]; } }
 return u+dn;}
int main(){cpu_set_t c;CPU_ZERO(&c);CPU_SET(2,&c);sched_setaffinity(0,sizeof c,&c);
 bm=(uint64_t*)aligned_alloc(64,NW*8); memset(bm,0,NW*8);
 for(int lg:{20,24,26}){ size_t n=size_t(1)<<lg; std::vector<uint32_t> a(n),t(n),o(n),ref; uint64_t s=271; for(auto&x:a){s=s*6364136223846793005ull+1442695040888963407ull;x=uint32_t(s>>32);}
  ref=a; std::sort(ref.begin(),ref.end());
  std::vector<size_t> off(4097,0); for(auto x:a) off[(x>>R)+1]++; for(int b=0;b<4096;b++) off[b+1]+=off[b]; {std::vector<size_t> p(off.begin(),off.end()-1); for(auto x:a) t[p[x>>R]++]=x;}
  std::vector<uint32_t> d(n/64+65536);
  auto fins={fin_v1,fin_v2,fin_v3}; int vi=1;
  for(auto f:fins){ double best=1e9; for(int r=0;r<3;r++){ auto t0=std::chrono::steady_clock::now(); for(int b=0;b<4096;b++) f(t.data()+off[b],off[b+1]-off[b],o.data()+off[b],uint32_t(b)<<R,d.data()); auto t1=std::chrono::steady_clock::now(); best=std::min(best,std::chrono::duration<double,std::milli>(t1-t0).count());}
   printf("lg=%d v%d finish_ms=%.2f ns/key=%.2f ok=%d\n",lg,vi++,best,best*1e6/n,(int)(o==ref)); }}
}
