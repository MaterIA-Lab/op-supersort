#include "kvaos.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static inline uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
int main(){ size_t n=1<<24; std::vector<kvaos::Rec> a(n); uint64_t s=11; for(auto&r:a){r.k=sm(s);r.v=sm(s);}
 // level-by-level: partition all segments larger than 32768
 std::vector<std::pair<size_t,size_t>> segs{{0,n}}; int lvl=0; double tp=0;
 while(true){ std::vector<std::pair<size_t,size_t>> nx; bool any=false; double t0=now();
  for(auto [o,len]:segs){ if(len<=32768){nx.push_back({o,len});continue;} any=true; uint64_t p=kvaos::pick_pivot(a.data()+o,len); size_t l=kvaos::partition(a.data()+o,len,p); nx.push_back({o,l}); nx.push_back({o+l,len-l}); }
  double t1=now(); if(!any)break; tp+=t1-t0; printf("level %d: %.2f ms (%.2f ns/rec)\n",lvl++,(t1-t0)*1e3,(t1-t0)*1e9/n); segs.swap(nx);}
 kvaos::Ctx c; double t0=now(); for(auto [o,len]:segs) kvaos::leaf(a.data()+o,len,c); double t1=now();
 printf("partition total %.1f ms, leaves (%zu, transpose+xss kv+transpose) %.1f ms\n",tp*1e3,segs.size(),(t1-t0)*1e3);
 for(size_t i=1;i<n;i++) if(a[i-1].k>a[i].k){puts("NOT SORTED");return 1;} puts("sorted"); }
