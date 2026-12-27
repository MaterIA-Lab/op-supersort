// Kill test for idea 19: conflict-free AVX-512 radix scatter with lane-private sub-buckets.
// Each lane j writes digit d to sub-bucket (d, j); offsets are prefix sums in (d, j) order,
// so every bucket is still contiguous. No VPCONFLICT is needed because the 16 indices
// d*16+j inside one vector are always distinct.
// author: agent:claude-opus-5-5
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
#include <immintrin.h>
#include <cstdlib>
static uint64_t sm(uint64_t&s){uint64_t z=(s+=0x9e3779b97f4a7c15ULL);z=(z^(z>>30))*0xbf58476d1ce4e5b9ULL;z=(z^(z>>27))*0x94d049bb133111ebULL;return z^(z>>31);}
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
template<int SH, int BITS>
static void lane_count(const uint32_t* a, size_t n, uint32_t* cnt /* (1<<BITS)*16 */){
  const __m512i lane=_mm512_setr_epi32(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15), one=_mm512_set1_epi32(1), mask=_mm512_set1_epi32((1<<BITS)-1);
  for(size_t i=0;i+16<=n;i+=16){ __m512i v=_mm512_loadu_si512(a+i); __m512i d=_mm512_and_si512(_mm512_srli_epi32(v,SH),mask);
    __m512i idx=_mm512_add_epi32(_mm512_slli_epi32(d,4),lane); __m512i c=_mm512_i32gather_epi32(idx,cnt,4); _mm512_i32scatter_epi32(cnt,idx,_mm512_add_epi32(c,one),4);}
}
template<int SH, int BITS>
static void lane_scatter(const uint32_t* a, size_t n, uint32_t* out, uint32_t* off){
  const __m512i lane=_mm512_setr_epi32(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15), one=_mm512_set1_epi32(1), mask=_mm512_set1_epi32((1<<BITS)-1);
  for(size_t i=0;i+16<=n;i+=16){ __m512i v=_mm512_loadu_si512(a+i); __m512i d=_mm512_and_si512(_mm512_srli_epi32(v,SH),mask);
    __m512i idx=_mm512_add_epi32(_mm512_slli_epi32(d,4),lane); __m512i p=_mm512_i32gather_epi32(idx,off,4);
    _mm512_i32scatter_epi32(out,p,v,4); _mm512_i32scatter_epi32(off,idx,_mm512_add_epi32(p,one),4);}
}
template<int B> static void test(const std::vector<uint32_t>& a){
  size_t n=a.size();
  std::vector<uint32_t> b(n), c(n); constexpr int R=1<<B; constexpr int SH=32-B;
  std::vector<uint32_t> cnt(R*16), off(R*16);
  double bc=1e9,bs=1e9,bscal=1e9;
  for(int r=0;r<30;r++){
    std::fill(cnt.begin(),cnt.end(),0);
    double t0=now(); lane_count<SH,B>(a.data(),n,cnt.data()); double t1=now();
    uint32_t acc=0; for(int k=0;k<R*16;k++){off[k]=acc;acc+=cnt[k];}
    double t2=now(); lane_scatter<SH,B>(a.data(),n,b.data(),off.data()); double t3=now();
    bc=std::min(bc,t1-t0); bs=std::min(bs,t3-t2);
    // scalar reference pass for the same digit, counting excluded
    size_t sc[R]={0}; for(auto x:a) sc[x>>SH]++; size_t so[R]; size_t q=0; for(int d=0;d<R;d++){so[d]=q;q+=sc[d];}
    double t4=now(); for(size_t i=0;i<n;i++){uint32_t v=a[i]; c[so[v>>SH]++]=v;} double t5=now(); bscal=std::min(bscal,t5-t4);
  }
  // verify: same multiset per bucket and buckets in order
  for(size_t i=1;i<n;i++) if((b[i-1]>>SH)>(b[i]>>SH)){puts("FAIL order");exit(2);}
  std::vector<uint32_t> x=a,y=b; std::sort(x.begin(),x.end()); std::sort(y.begin(),y.end()); if(x!=y){puts("FAIL multiset");exit(2);}
  printf("B=%d n=%zu warm: lane-private count %.3f ns/key, lane-private scatter %.3f ns/key, scalar scatter %.3f ns/key\n",B,n,bc*1e9/n,bs*1e9/n,bscal*1e9/n);
}
int main(){ size_t n=1<<18; std::vector<uint32_t> a(n); uint64_t s=5; for(auto&x:a)x=(uint32_t)sm(s); test<2>(a); test<4>(a); test<5>(a); test<6>(a); test<8>(a); }
