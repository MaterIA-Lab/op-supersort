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

// Table-driven split: permutation from two 8-lane mask lookups, one vpermd, two full stores into separate buffers.
static uint64_t lut[256];  // byte k: index of k-th lane (left lanes first, then right lanes)
static void init_lut(){ for(int m=0;m<256;m++){ uint64_t v=0; int k=0; for(int j=0;j<8;j++) if(m>>j&1) v|=uint64_t(j)<<(8*k++); for(int j=0;j<8;j++) if(!(m>>j&1)) v|=uint64_t(j)<<(8*k++); lut[m]=v; } }
__attribute__((noinline)) size_t split_lut(const uint32_t*src,uint32_t*dst,uint32_t*tmp,size_t len,uint32_t p){ const __m512i P=_mm512_set1_epi32(p); size_t l=0,r=0;
  for(size_t i=0;i+16<=len;i+=16){ __m512i v=_mm512_loadu_si512(src+i); unsigned m=_mm512_cmplt_epu32_mask(v,P); unsigned m0=m&255, m1=m>>8;
    unsigned c0=_mm_popcnt_u32(m0), c1=_mm_popcnt_u32(m1);
    // half permutations as byte indices; high half indices +8
    uint64_t a=lut[m0], b=lut[m1]+0x0808080808080808ull;
    // left = a[0..c0) ++ b[0..c1); right = a[c0..8) ++ b[c1..8)
    unsigned __int128 A=a, B=b;
    unsigned __int128 left = (A & ((((unsigned __int128)1)<<(8*c0))-1)) | ((B & ((((unsigned __int128)1)<<(8*c1))-1)) << (8*c0));
    unsigned __int128 right = (A >> (8*c0)) | ((B >> (8*c1)) << (8*(8-c0)));
    __m128i li=_mm_set_epi64x((long long)(uint64_t)(left>>64),(long long)(uint64_t)left), ri=_mm_set_epi64x((long long)(uint64_t)(right>>64),(long long)(uint64_t)right);
    __m512i L=_mm512_permutexvar_epi32(_mm512_cvtepu8_epi32(li),v), R=_mm512_permutexvar_epi32(_mm512_cvtepu8_epi32(ri),v);
    _mm512_storeu_si512(dst+l,L); _mm512_storeu_si512(tmp+r,R); unsigned cl=c0+c1; l+=cl; r+=16-cl; }
  memcpy(dst+l,tmp,r*4); return l; }

int main(){ init_lut(); for(size_t len: {2048,16384,131072}){ std::vector<uint32_t> a(len), d(len+16), t(len+16); uint64_t s=3; for(auto&x:a)x=(uint32_t)sm(s);
  double b1=1e9,b2=1e9,b3=1e9; size_t c1=0,c2=0,c3=0; int reps=(1<<24)/len;
  for(int k=0;k<5;k++){ double t0=now(); for(int r=0;r<reps;r++) c1+=split_cs(a.data(),d.data(),len,0x80000000u); double t1=now(); for(int r=0;r<reps;r++) c2+=split_reg(a.data(),d.data(),t.data(),len,0x80000000u); double t2=now(); b1=std::min(b1,t1-t0); b2=std::min(b2,t2-t1); double t3=now(); for(int r=0;r<reps;r++) c3+=split_lut(a.data(),d.data(),t.data(),len,0x80000000u); b3=std::min(b3,now()-t3);}
  { std::vector<uint32_t> e(len+16); size_t q=split_cs(a.data(),e.data(),len,0x80000000u); size_t q2=split_lut(a.data(),d.data(),t.data(),len,0x80000000u); std::vector<uint32_t> x(e.begin(),e.begin()+q),y(d.begin(),d.begin()+q2); std::sort(x.begin(),x.end()); std::sort(y.begin(),y.end()); if(q!=q2||x!=y){puts("LUT FAIL");return 2;} }
  printf("len %6zu: compressstoreu %.3f ns/key, compress+store %.3f ns/key, lut+vpermd %.3f ns/key (%zu %zu %zu)\n",len,b1*1e9/(reps*len),b2*1e9/(reps*len),b3*1e9/(reps*len),c1%7,c2%7,c3%7);} }
