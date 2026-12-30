// author: agent:claude-opus-5-5. Phase timing of cookkim_v2 (includes nsort.cpp; adjust the include path to your checkout).
#define main nsort_main
#include "../../../../../home/user/op-supersort/prototypes/agents/simd-nearly-sorted/nsort.cpp"
#undef main
template<class T> void go(size_t n, size_t k, const char* tag){
  T* a=(T*)big(n*sizeof(T)+64); T* o=(T*)big(n*sizeof(T)); T* sc=(T*)big(n*sizeof(T)+64); T* sd=(T*)big(n/8*sizeof(T)+128);
  uint64_t s=6151; for(size_t i=0;i<n;i++)o[i]=(T)splitmix(s); std::sort(o,o+n); for(size_t t=0;t<k;t++)std::swap(o[splitmix(s)%n],o[splitmix(s)%n]);
  for(int simd=1; simd>=0; --simd) for(int r=0;r<3;r++){
    memcpy(a,o,n*sizeof(T)); flush(a,n*sizeof(T)); flush(sc,n*sizeof(T)); flush(sd,n/8*sizeof(T)); flush(o,n*sizeof(T));
    size_t kc=0,c=0; double t0=now_ms(); bool chk = simd? is_sorted_simd(a,n):is_sorted_scalar(a,n); double t1=now_ms();
    bool ok = simd? extract_v2(a,n,sc,kc,sd,c,n/8) : extract_v2_scalar(a,n,sc,kc,sd,c,n/8); double t2=now_ms();
    x86simdsortStatic::qsort(sd,c); double t3=now_ms(); merge_runs(sc,kc,sd,c,a); double t4=now_ms();
    if(r==2) printf("%s simd=%d check %.2f extract %.2f side_sort(%zu=%.2f%%) %.2f merge %.2f total %.2f ok=%d sorted=%d\n",tag,simd,t1-t0,t2-t1,c,100.0*c/n,t3-t2,t4-t3,t4-t0,ok&&!chk,std::is_sorted(a,a+n));
  }
}
int main(){cpu_set_t cs;CPU_ZERO(&cs);CPU_SET(2,&cs);sched_setaffinity(0,sizeof(cs),&cs);
  go<uint32_t>(1<<24,(1<<24)/100,"u32 swaps100"); go<uint32_t>(1<<24,(1<<24)/1000,"u32 swaps1000"); go<uint64_t>(1<<24,(1<<24)/100,"u64 swaps100");}
