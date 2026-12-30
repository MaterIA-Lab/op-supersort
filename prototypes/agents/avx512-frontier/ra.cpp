#include "ips2ra.hpp"
#include "ips4o.hpp"
#include <chrono>
#include <cstdio>
#include <vector>
#include <cstring>
#include <cstdint>
#include <cstdlib>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(int argc,char**argv){ size_t n=atoll(argv[1]); std::vector<uint32_t> in(n),w(n); uint64_t s=1; for(auto&x:in){s=s*6364136223846793005ull+1442695040888963407ull; x=s>>32;}
 std::vector<uint32_t> buf;
 // Reusable sequential sorters (buffers allocated once)
 auto ra = ips2ra::make_sorter<uint32_t*>();
 auto o4 = ips4o::make_sorter<uint32_t*>();
 for(int r=0;r<5;r++){ 
  memcpy(w.data(),in.data(),n*4); double t0=now(); ips2ra::sort(w.begin(),w.end()); double t1=now();
  memcpy(w.data(),in.data(),n*4); double t2=now(); ra(w.data(),w.data()+n); double t3=now();
  memcpy(w.data(),in.data(),n*4); double t4=now(); o4(w.data(),w.data()+n); double t5=now();
  printf("ips2ra fresh %.2f ms, reused sorter %.2f ms, ips4o reused %.2f ms\n",(t1-t0)*1e3,(t3-t2)*1e3,(t5-t4)*1e3);} }
