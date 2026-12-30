#include "bitmap_sort.hpp"
#include <cstdio>
#include <vector>
#include <chrono>
#include <sched.h>
static uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9e3779b97f4a7c15ull);z=(z^(z>>30))*0xbf58476d1ce4e5b9ull;z=(z^(z>>27))*0x94d049bb133111ebull;return z^(z>>31);}
template<int B> void run(int lg){ size_t n=size_t(1)<<lg; std::vector<uint32_t> o(n),w; uint64_t s=271; for(auto&x:o)x=uint32_t(sm(s)>>32);
 for(int r=0;r<4;r++){w=o; bbf::PhaseTimes pt; auto t0=std::chrono::steady_clock::now(); bbf::bitmap_sort<B>(w.data(),n,&pt); auto t1=std::chrono::steady_clock::now();
 if(r==3) printf("lg=%d B=%d total=%.2f hist=%.2f scatter=%.2f finish=%.2f sorted=%d\n",lg,B,std::chrono::duration<double,std::milli>(t1-t0).count(),pt.hist,pt.scatter,pt.finish,(int)std::is_sorted(w.begin(),w.end()));}}
int main(){cpu_set_t c;CPU_ZERO(&c);CPU_SET(2,&c);sched_setaffinity(0,sizeof c,&c); for(int lg:{20,24}){run<8>(lg);run<10>(lg);run<12>(lg);run<14>(lg);run<16>(lg);}}
