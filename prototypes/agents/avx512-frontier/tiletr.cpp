// Kill test: in-place AoS -> tiled SoA (per tile of B records: [B keys][B values]) and back, AVX-512.
#include <immintrin.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <cstdint>
#include <algorithm>
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
template<int B> void fwd(uint64_t* a, size_t n){  // n records, a = 2n words
  alignas(64) uint64_t buf[2*B];
  const __m512i ik=_mm512_setr_epi64(0,2,4,6,8,10,12,14), iv=_mm512_setr_epi64(1,3,5,7,9,11,13,15);
  for(size_t t=0;t+B<=n;t+=B){ uint64_t* p=a+2*t; memcpy(buf,p,16*B);
    for(int i=0;i<B;i+=8){ __m512i x=_mm512_load_si512(buf+2*i), y=_mm512_load_si512(buf+2*i+8);
      _mm512_storeu_si512(p+i,_mm512_permutex2var_epi64(x,ik,y)); _mm512_storeu_si512(p+B+i,_mm512_permutex2var_epi64(x,iv,y)); } } }
template<int B> void inv(uint64_t* a, size_t n){
  alignas(64) uint64_t buf[2*B];
  const __m512i lo=_mm512_setr_epi64(0,8,1,9,2,10,3,11), hi=_mm512_setr_epi64(4,12,5,13,6,14,7,15);
  for(size_t t=0;t+B<=n;t+=B){ uint64_t* p=a+2*t; memcpy(buf,p,16*B);
    for(int i=0;i<B;i+=8){ __m512i k=_mm512_load_si512(buf+i), v=_mm512_load_si512(buf+B+i);
      _mm512_storeu_si512(p+2*i,_mm512_permutex2var_epi64(k,lo,v)); _mm512_storeu_si512(p+2*i+8,_mm512_permutex2var_epi64(k,hi,v)); } } }
int main(int argc,char**argv){ size_t n=atoll(argv[1]); std::vector<uint64_t> a(2*n),c; for(size_t i=0;i<2*n;i++)a[i]=i*0x9E3779B97F4A7C15ull; c=a; std::vector<char> ev(768ull<<20,1);
 std::vector<double> tf,ti,tc; std::vector<uint64_t> d(2*n);
 for(int r=0;r<7;r++){ for(size_t i=0;i<ev.size();i+=64) ev[i]++; double t0=now(); fwd<512>(a.data(),n); double t1=now();
  for(size_t i=0;i<ev.size();i+=64) ev[i]++; double t2=now(); inv<512>(a.data(),n); double t3=now();
  for(size_t i=0;i<ev.size();i+=64) ev[i]++; double t4=now(); memcpy(d.data(),a.data(),16*n); double t5=now();
  if(memcmp(a.data(),c.data(),16*n)){printf("ROUNDTRIP FAIL\n");return 3;}
  tf.push_back((t1-t0)*1e3); ti.push_back((t3-t2)*1e3); tc.push_back((t5-t4)*1e3);}
 std::sort(tf.begin(),tf.end());std::sort(ti.begin(),ti.end());std::sort(tc.begin(),tc.end());
 printf("n=%zu records: AoS->tiledSoA %.2f ms, tiledSoA->AoS %.2f ms, sum %.2f ms; resident memcpy same bytes %.2f ms\n",n,tf[3],ti[3],tf[3]+ti[3],tc[3]); }
