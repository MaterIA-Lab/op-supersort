#include "lanedescent.hpp"
#include <chrono>
#include <cstdio>
#include <vector>
#include <cstring>
#include <cstdlib>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static inline uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
int main(int c,char**v){ size_t n=atoll(v[1]); int S=atoi(v[2]); uint64_t s=5,B=sm(s)>>1; std::vector<uint64_t> a(n); for(auto&x:a)x=B+(sm(s)>>(64-S));
 uint64_t mn=*std::min_element(a.begin(),a.end()); int top=63-__builtin_clzll(*std::max_element(a.begin(),a.end())-mn);
 // level-by-level partition timing, without the narrow leaves
 std::vector<std::pair<size_t,size_t>> segs{{0,n}};
 for(int bit=top; bit>=32; bit--){ double t0=now(); std::vector<std::pair<size_t,size_t>> nx;
   for(auto [o,len]:segs){ size_t l=lanedesc::partition_bit(a.data()+o,len,mn,bit); nx.push_back({o,l}); nx.push_back({o+l,len-l}); }
   double t1=now(); if(bit>top-3||bit==32) printf("bit %d: %zu segs, %.2f ms (%.2f ns/key)\n",bit,segs.size(),(t1-t0)*1e3,(t1-t0)*1e9/n); segs.swap(nx);}
 double t0=now(); for(auto [o,len]:segs) if(len) lanedesc::narrow_sort(a.data()+o,len,mn+(((a[o]-mn)>>32)<<32)); double t1=now();
 printf("narrow leaves (%zu segs): %.2f ms\n",segs.size(),(t1-t0)*1e3); printf("sorted=%d\n",(int)std::is_sorted(a.begin(),a.end())); }
