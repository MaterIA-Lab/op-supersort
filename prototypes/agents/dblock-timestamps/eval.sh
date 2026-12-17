R=/home/user/op-supersort/lab/rustref/target/release/rustref
M=vqsort,xss,pdq,ips4o,ips2ra,learned,stable,dblock,dblock_x
for seed in 130363 271828; do for n in 16777216 67108864; do for d in ts ts6; do
  taskset -c 2 ./bench u64 $n $d $seed 7 $M
  taskset -c 2 $R $n $d $seed 7
done; done; done
for d in uniform sorted95 tsheavy; do taskset -c 2 ./bench u64 16777216 $d 130363 7 vqsort,xss,pdq,dblock,dblock_x; done
