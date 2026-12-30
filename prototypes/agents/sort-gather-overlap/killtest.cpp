// Idea 21 kill test: can a resident compute-bound sorting loop overlap with a prefetched row gather on one core?
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
static uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static void flush(const void*p,size_t b){const char*c=(const char*)p;for(size_t i=0;i<b;i+=64)_mm_clflushopt((void*)(c+i));_mm_mfence();}
template<int R> struct Row { alignas(64) uint32_t key; uint8_t pad[R-4]; };

template<int R> static inline void copy_row(const Row<R>* src, Row<R>* dst) {
  const __m512i* s=(const __m512i*)src; __m512i* d=(__m512i*)dst;
  for(int l=0;l<R/64;l++) _mm512_stream_si512(d+l,_mm512_load_si512(s+l));
}
static bool getenv_hint=getenv("HINT_T2")!=nullptr;
template<int R> static inline void pf_row(const Row<R>* src){ for(int l=0;l<R/64;l++) { if(getenv_hint) _mm_prefetch((const char*)src+64*l,_MM_HINT_T2); else _mm_prefetch((const char*)src+64*l,_MM_HINT_T0);} ; }

template<int R> void run(size_t n, size_t chunks_per_step_x16, uint64_t seed) {
  // rows, a precomputed sorted index (gather plan), and an independent tag array to sort in 256-tag chunks
  Row<R>* in=(Row<R>*)aligned_alloc(64,n*sizeof(Row<R>)); Row<R>* out=(Row<R>*)aligned_alloc(64,n*sizeof(Row<R>));
  uint64_t s=seed; std::vector<uint64_t> tag(n);
  for(size_t i=0;i<n;i++){ in[i].key=(uint32_t)sm(s); memset(in[i].pad,(int)i,R-4); tag[i]=((uint64_t)in[i].key<<32)|i; }
  hwy::VQSort(tag.data(),n,hwy::SortAscending()); std::vector<uint32_t> idx(n); for(size_t i=0;i<n;i++) idx[i]=(uint32_t)tag[i];
  memset(out,0,n*sizeof(Row<R>));
  const size_t C=256; size_t ns = n*chunks_per_step_x16/16; ns=(ns/C)*C; // tags sorted in total
  std::vector<uint64_t> u(ns), uw(ns); for(auto&x:u)x=sm(s);
  size_t nchunks=ns/C; const int PD=getenv("PD")?atoi(getenv("PD")):32; const bool RES=getenv("RESIDENT")!=nullptr;
  auto gather_range=[&](size_t lo,size_t hi){ for(size_t i=lo;i<hi;i++){ if(i+PD<n) pf_row(&in[idx[i+PD]]); copy_row(&in[idx[i]],&out[i]); } };
  alignas(64) static uint64_t buf[256];
  auto sortchunk=[&](size_t c){ if(RES){ memcpy(buf,u.data()+(c%64)*C,C*8); hwy::VQSort(buf,C,hwy::SortAscending()); uw[c*C]^=buf[c&255]&0; } else hwy::VQSort(uw.data()+c*C,C,hwy::SortAscending()); };
  double tg=1e9,ts=1e9,tc=1e9;
  for(int rep=0;rep<5;rep++){
    flush(in,n*sizeof(Row<R>)); flush(out,n*sizeof(Row<R>));
    double t0=now(); gather_range(0,n); _mm_sfence(); tg=std::min(tg,now()-t0);
    uw=u; t0=now(); for(size_t c=0;c<nchunks;c++) sortchunk(c); ts=std::min(ts,now()-t0);
    flush(in,n*sizeof(Row<R>)); flush(out,n*sizeof(Row<R>)); uw=u;
    t0=now(); size_t g=0;
    for(size_t c=0;c<nchunks;c++){ size_t gh=(c+1)*n/nchunks; gather_range(g,gh); g=gh; sortchunk(c); }
    gather_range(g,n); _mm_sfence(); tc=std::min(tc,now()-t0);
  }
  bool ok=true; for(size_t i=0;i<n&&ok;i++) ok = out[i].key==(uint32_t)(tag[i]>>32) && out[i].pad[0]==(uint8_t)idx[i];
  for(size_t c=0;c<nchunks&&ok&&!RES;c++) ok=std::is_sorted(uw.begin()+c*C,uw.begin()+(c+1)*C);
  double mx=std::max(tg,ts), sum=tg+ts, mn=std::min(tg,ts);
  printf("R=%d n=%zu sorted_tags=%zu gather=%.2f ms sort=%.2f ms combined=%.2f ms sum=%.2f max=%.2f hidden_frac_of_smaller=%.2f %s\n",
    R,n,ns,tg*1e3,ts*1e3,tc*1e3,sum*1e3,mx*1e3,(sum-tc)/mn,ok?"ok":"BAD");
  free(in); free(out);
}
int main(int argc,char**argv){ size_t n=strtoull(argv[1],0,0); int R=atoi(argv[2]); size_t x=strtoull(argv[3],0,0); uint64_t seed=argc>4?strtoull(argv[4],0,0):104729;
  if(R==64) run<64>(n,x,seed); else if(R==128) run<128>(n,x,seed); else run<256>(n,x,seed); }
