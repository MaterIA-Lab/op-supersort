R=/home/user/op-supersort/lab/rustref/target/release/rustref
M=vqsort,xss,pdq,ips4o,learned,dblock,dblock2,dblock2_x
for seed in 314159 161803; do for n in 16777216 67108864; do for d in ts ts6 tsheavy tslate; do
  taskset -c 2 ./bench u64 $n $d $seed 7 $M
  taskset -c 2 $R $n $d $seed 7
done; done; done
for d in uniform sorted95 dup256; do taskset -c 2 ./bench u64 16777216 $d 314159 7 vqsort,xss,pdq,dblock,dblock2,dblock2_x; done
