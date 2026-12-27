// Core clock estimate and in-cache cost of one 256-way scatter pass (radix digit) vs one vqsort partition level.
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
__attribute__((noinline)) uint64_t chain(uint64_t n){ uint64_t x=1; for(uint64_t i=0;i<n;i++){ asm volatile("add $1, %0\n\tadd $1, %0\n\tadd $1, %0\n\tadd $1, %0":"+r"(x)); } return x; }
int main(){
  { double t0=now(); chain(500000000); double t=now()-t0; printf("core clock ~ %.2f GHz (dependent adds)\n", 2e9/t); }
  size_t n=1<<18; std::vector<uint32_t> a(n), b(n); uint64_t s=5; for(auto&x:a)x=(uint32_t)sm(s);
  // plain scatter by top byte, counts precomputed
  for(int mode=0; mode<2; mode++){
    double best=1e9;
    for(int r=0;r<20;r++){
      size_t cnt[256]={0}; for(auto x:a) cnt[x>>24]++; size_t off[256]; size_t acc=0; for(int d=0;d<256;d++){off[d]=acc;acc+=cnt[d];}
      double t0=now();
      if(mode==0){ for(size_t i=0;i<n;i++){ uint32_t v=a[i]; b[off[v>>24]++]=v; } }
      else { // software write-combining: 16-key buffers per bucket in L1, flushed with one 64-byte store
        alignas(64) static uint32_t buf[256][16]; uint8_t fill[256]={0};
        for(size_t i=0;i<n;i++){ uint32_t v=a[i]; unsigned d=v>>24; buf[d][fill[d]++]=v; if(fill[d]==16){ _mm512_storeu_si512(&b[off[d]], _mm512_load_si512(buf[d])); off[d]+=16; fill[d]=0; } }
        for(int d=0;d<256;d++) for(int j=0;j<fill[d];j++) b[off[d]++]=buf[d][j];
      }
      double t=now()-t0; best=std::min(best,t);
    }
    printf("256-way scatter %s: %.3f ns/key (warm, n=%zu, counting excluded)\n", mode?"WC-buffered":"direct", best*1e9/n, n);
  }
}
