for t in u32 u64 kv; do for n in 1000000 16777216 67108864; do for d in uniform low20 dup256 sorted95 ts; do
  ./bench $t $n $d 104729 3 pdq,ips4o,ips2ra,vqsort,xss
done; done; done
