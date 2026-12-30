#include <chrono>
#include <cstdio>
#include <sys/mman.h>
#include "x86simdsort-static-incl.h"
#include "bitmap_sort.hpp"
using clk=std::chrono::steady_clock;
static double ms(clk::time_point a, clk::time_point b){return std::chrono::duration<double,std::milli>(b-a).count();}
int main(int argc,char**argv){ size_t n=std::atoll(argv[1]); constexpr int B=10; constexpr int SH=32-B; constexpr size_t NB=1<<B, WORDS=(size_t(1)<<SH)/64;
 auto al=[&](size_t k){void*p=aligned_alloc(1<<21,((k*4)+(1<<21)-1)/(1<<21)*(1<<21)); madvise(p,k*4,MADV_HUGEPAGE); memset(p,0,k*4); return (uint32_t*)p;};
 uint32_t*in=al(n+64),*out=al(n+64),*scr=al(n+64); uint64_t s=271; for(size_t i=0;i<n;i++){s=s*6364136223846793005ull+1442695040888963407ull; in[i]=s>>32;}
 bcs::Workspace ws; for(int rep=0;rep<2;rep++){
 auto t0=clk::now(); std::vector<size_t> cnt(NB+1),pos(NB); for(size_t i=0;i<n;i++)cnt[in[i]>>SH]++; size_t S=0,mx=0; for(size_t b=0;b<NB;b++){pos[b]=S;S+=cnt[b];mx=std::max(mx,cnt[b]);} ws.ensure(B,mx);
 auto t1=clk::now(); for(size_t i=0;i<n;i++){uint32_t x=in[i]; scr[pos[x>>SH]++]=x;}
 auto t2=clk::now(); double tset=0,tdec=0,tspl=0; size_t begin=0,totd=0;
 for(size_t b=0;b<NB;b++){ size_t c=cnt[b]; auto a=clk::now(); size_t nd=0; const uint32_t*src=scr+begin;
  for(size_t i=0;i<c;i++){uint32_t x=src[i],lo=x&((1u<<SH)-1); uint64_t bit=1ull<<(lo&63),old=ws.bitmap[lo>>6]; ws.dups[nd]=x; nd+=(old&bit)!=0; ws.bitmap[lo>>6]=old|bit;}
  auto bb=clk::now(); size_t nu=bcs::decode_clear(ws.bitmap,WORDS,uint32_t(b)<<SH,out+begin); auto cc=clk::now(); if(nd)bcs::splice(out+begin,nu,ws.dups,nd); auto dd=clk::now();
  tset+=ms(a,bb);tdec+=ms(bb,cc);tspl+=ms(cc,dd);begin+=c;totd+=nd;}
 auto t3=clk::now(); auto u0=clk::now(); begin=0; for(size_t b=0;b<NB;b++){size_t c=cnt[b]; memcpy(out+begin,scr+begin,c*4); x86simdsortStatic::qsort(out+begin,c); begin+=c;} auto u1=clk::now(); printf("xss finisher %.1f sorted=%d\n",ms(u0,u1),(int)std::is_sorted(out,out+n));
 printf("n=%zu hist %.1f scatter %.1f set %.1f decode %.1f splice %.1f total %.1f dups %zu sorted=%d\n",n,ms(t0,t1),ms(t1,t2),tset,tdec,tspl,ms(t0,t3),totd,(int)std::is_sorted(out,out+n));}
}
