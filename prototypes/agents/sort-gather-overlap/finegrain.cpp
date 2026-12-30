// Idea 21 kill test, fine-grained: interleave one prefetched row copy every K vectors of an AVX-512
// compress partition loop over a resident tag buffer, versus each loop alone.
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <immintrin.h>
static uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static void flush(const void*p,size_t b){const char*c=(const char*)p;for(size_t i=0;i<b;i+=64)_mm_clflushopt((void*)(c+i));_mm_mfence();}
constexpr int R=128;
struct alignas(64) Row { uint32_t key; uint8_t pad[R-4]; };
static int PD=32;
// gather state
struct G { const Row* in; Row* out; const uint32_t* idx; size_t i, n; };
static inline void gstep(G& g){ if(g.i>=g.n) return; size_t i=g.i++; if(i+PD<g.n){ const char* p=(const char*)&g.in[g.idx[i+PD]]; _mm_prefetch(p,_MM_HINT_T0); _mm_prefetch(p+64,_MM_HINT_T0);} 
  const __m512i* s=(const __m512i*)&g.in[g.idx[i]]; __m512i* d=(__m512i*)&g.out[i]; _mm512_stream_si512(d,_mm512_load_si512(s)); _mm512_stream_si512(d+1,_mm512_load_si512(s+1)); }
// one out-of-place partition pass of m tags around pivot; every K vectors do one gather step (K=0: none)
template<int K> static void part(const uint64_t* src, uint64_t* dst, size_t m, uint64_t pivot, G& g){
  __m512i pv=_mm512_set1_epi64((long long)pivot); uint64_t* l=dst; uint64_t* r=dst+m; 
  for(size_t v=0; v<m; v+=8){ __m512i x=_mm512_loadu_si512(src+v); __mmask8 lt=_mm512_cmplt_epu64_mask(x,pv); int c=__builtin_popcount(lt);
    _mm512_mask_compressstoreu_epi64(l,lt,x); l+=c; r-=8-c; _mm512_mask_compressstoreu_epi64(r,(__mmask8)~lt,x);
    if(K && (v/8)%K==K-1) gstep(g); }
}
int main(int argc,char**argv){
  size_t n=argc>1?strtoull(argv[1],0,0):1048576; PD=argc>3?atoi(argv[3]):32;
  size_t m=getenv("M")?strtoull(getenv("M"),0,0):32768; // resident tag buffer (default 256 KiB, L2)
  Row* in=(Row*)aligned_alloc(64,n*sizeof(Row)); Row* out=(Row*)aligned_alloc(64,n*sizeof(Row)); uint64_t s=104729;
  std::vector<uint32_t> idx(n); for(size_t i=0;i<n;i++){ in[i].key=(uint32_t)sm(s); memset(in[i].pad,(int)i,R-4); idx[i]=(uint32_t)i; }
  for(size_t i=n-1;i>0;i--) std::swap(idx[i],idx[sm(s)%(i+1)]);
  memset(out,0,n*sizeof(Row));
  uint64_t* a=(uint64_t*)aligned_alloc(64,m*8); uint64_t* b=(uint64_t*)aligned_alloc(64,m*8); for(size_t i=0;i<m;i++) a[i]=sm(s);
  // partition work equivalent: total vector iterations = rows * ratio
  double ratio = argc>2?atof(argv[2]):2.4; size_t passes=(size_t)(n*ratio/(m/8.0));
  G g0{in,out,idx.data(),0,0};
  double tp=1e9,tg=1e9,tc=1e9;
  for(int rep=0;rep<5;rep++){
    flush(in,n*sizeof(Row)); flush(out,n*sizeof(Row));
    double t0=now(); G g{in,out,idx.data(),0,n}; while(g.i<n) gstep(g); _mm_sfence(); tg=std::min(tg,now()-t0);
    t0=now(); for(size_t p=0;p<passes;p++){ part<0>(p&1?b:a,p&1?a:b,m,1ull<<63,g0);} tp=std::min(tp,now()-t0);
    flush(in,n*sizeof(Row)); flush(out,n*sizeof(Row));
    // K chosen so that the gather finishes with the partition work: one step per K vectors
    t0=now(); G g2{in,out,idx.data(),0,n};
    size_t vec_total=passes*(m/8); size_t K=std::max<size_t>(1,vec_total/n);
    for(size_t p=0;p<passes;p++){ const uint64_t* sp=p&1?b:a; uint64_t* dp=p&1?a:b;
      switch(K){case 1: part<1>(sp,dp,m,1ull<<63,g2);break; case 2: part<2>(sp,dp,m,1ull<<63,g2);break; case 3: part<3>(sp,dp,m,1ull<<63,g2);break; default: part<4>(sp,dp,m,1ull<<63,g2);} }
    while(g2.i<n) gstep(g2); _mm_sfence(); tc=std::min(tc,now()-t0);
  }
  bool ok=true; for(size_t i=0;i<n&&ok;i++) ok=out[i].key==in[idx[i]].key && out[i].pad[5]==(uint8_t)idx[i];
  size_t vec_total=passes*(m/8);
  printf("rows=%zu partition_vectors_per_row=%.2f PD=%d gather=%.2f ms partition=%.2f ms interleaved=%.2f ms sum=%.2f max=%.2f hidden_frac_of_smaller=%.2f K=%zu %s\n",
    n,(double)vec_total/n,PD,tg*1e3,tp*1e3,tc*1e3,(tg+tp)*1e3,std::max(tg,tp)*1e3,(tg+tp-tc)/std::min(tg,tp),std::max<size_t>(1,vec_total/n),ok?"ok":"BAD");
}
