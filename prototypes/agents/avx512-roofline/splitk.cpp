// Microbenchmark: one binary split level in L1/L2 with masked compress-store vs compress-to-register + full store.
// author: agent:claude-opus-5-5
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
#include <immintrin.h>
static uint64_t sm(uint64_t&s){uint64_t z=(s+=0x9e3779b97f4a7c15ULL);z=(z^(z>>30))*0xbf58476d1ce4e5b9ULL;z=(z^(z>>27))*0x94d049bb133111ebULL;return z^(z>>31);}
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
__attribute__((noinline)) size_t split_cs(const uint32_t*src,uint32_t*dst,size_t len,uint32_t p){ const __m512i P=_mm512_set1_epi32(p); size_t l=0,r=len;
  for(size_t i=0;i+16<=len;i+=16){ __m512i v=_mm512_loadu_si512(src+i); __mmask16 m=_mm512_cmplt_epu32_mask(v,P); unsigned cl=_mm_popcnt_u32(m);
    _mm512_mask_compressstoreu_epi32(dst+l,m,v); l+=cl; r-=16-cl; _mm512_mask_compressstoreu_epi32(dst+r,(__mmask16)~m,v);} return l; }
// left into dst ascending, right into tmp ascending, both with full 16-lane stores (buffers padded by 16); then append tmp after left.
__attribute__((noinline)) size_t split_reg(const uint32_t*src,uint32_t*dst,uint32_t*tmp,size_t len,uint32_t p){ const __m512i P=_mm512_set1_epi32(p); size_t l=0,r=0;
  for(size_t i=0;i+16<=len;i+=16){ __m512i v=_mm512_loadu_si512(src+i); __mmask16 m=_mm512_cmplt_epu32_mask(v,P); unsigned cl=_mm_popcnt_u32(m);
    _mm512_storeu_si512(dst+l,_mm512_maskz_compress_epi32(m,v)); _mm512_storeu_si512(tmp+r,_mm512_maskz_compress_epi32((__mmask16)~m,v)); l+=cl; r+=16-cl;}
  memcpy(dst+l,tmp,r*4); return l; }
int main(){ for(size_t len: {2048,16384,131072}){ std::vector<uint32_t> a(len), d(len+16), t(len+16); uint64_t s=3; for(auto&x:a)x=(uint32_t)sm(s);
  double b1=1e9,b2=1e9; size_t c1=0,c2=0; int reps=(1<<24)/len;
  for(int k=0;k<5;k++){ double t0=now(); for(int r=0;r<reps;r++) c1+=split_cs(a.data(),d.data(),len,0x80000000u); double t1=now(); for(int r=0;r<reps;r++) c2+=split_reg(a.data(),d.data(),t.data(),len,0x80000000u); double t2=now(); b1=std::min(b1,t1-t0); b2=std::min(b2,t2-t1);}
  printf("len %6zu: compressstoreu %.3f ns/key, compress+store %.3f ns/key (%zu %zu)\n",len,b1*1e9/(reps*len),b2*1e9/(reps*len),c1%7,c2%7);} }
