#include <chrono>
#include <cstdio>
#include <vector>
#include <cstring>
#include <cstdint>
#include <cstdlib>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(int argc,char**argv){ size_t n=atoll(argv[1]); int bits=atoi(argv[2]); size_t B=1u<<bits; std::vector<uint32_t> in(n),out(n); uint64_t s=1; for(auto&x:in){s=s*6364136223846793005ull+1442695040888963407ull; x=s>>32;}
 std::vector<size_t> cnt(B),off(B);
 for(int r=0;r<5;r++){ double t0=now(); std::fill(cnt.begin(),cnt.end(),0); for(size_t i=0;i<n;i++) cnt[in[i]&(B-1)]++; double t1=now();
  size_t a=0; for(size_t d=0;d<B;d++){off[d]=a;a+=cnt[d];}
  double t2=now(); for(size_t i=0;i<n;i++){uint32_t x=in[i]; out[off[x&(B-1)]++]=x;} double t3=now();
  // sequential copy for comparison
  double t4=now(); memcpy(out.data(),in.data(),n*4); double t5=now();
  printf("n=%zu buckets=%zu hist %.2f ns/key scatter %.2f ns/key memcpy %.2f ns/key\n",n,B,(t1-t0)*1e9/n,(t3-t2)*1e9/n,(t5-t4)*1e9/n);} }
