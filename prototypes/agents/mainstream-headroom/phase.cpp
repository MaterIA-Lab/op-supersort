#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <chrono>
#include <vector>
#include "hwy/contrib/sort/vqsort.h"
static double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
int main(int argc,char**argv){ size_t n=(size_t)1<<atoi(argv[1]); int B=atoi(argv[2]);
 std::vector<uint32_t> a(n), t(n), in(n); uint64_t s=1; for(auto&x:in){s=s*6364136223846793005ull+1442695040888963407ull; x=s>>32;}
 for(int r=0;r<3;r++){ a=in; double t0=now(); hwy::VQSort(a.data(),n,hwy::SortAscending()); double t1=now();
  a=in; size_t nb=1<<B; std::vector<size_t> h(nb+1); double t2=now(); for(size_t i=0;i<n;i++) h[a[i]>>(32-B)]++;
  size_t sum=0; std::vector<size_t> st(nb+1); for(size_t b=0;b<nb;b++){st[b]=sum; sum+=h[b];} st[nb]=sum; std::vector<size_t> pos(st);
  double t3=now(); for(size_t i=0;i<n;i++){uint32_t v=a[i]; t[pos[v>>(32-B)]++]=v;} double t4=now();
  for(size_t b=0;b<nb;b++) hwy::VQSort(t.data()+st[b],st[b+1]-st[b],hwy::SortAscending()); double t5=now();
  printf("vq %.2f | hist %.2f scatter %.2f bucketsort %.2f ms\n",(t1-t0)*1e3,(t3-t2)*1e3,(t4-t3)*1e3,(t5-t4)*1e3);}
}
