R=/home/user/op-supersort/lab/rustref/target/release/rustref
M=vqsort,xss,pdq,ips4o,ips2ra,dblock2,dblock3
for seed in 577215 141421; do for n in 16777216 67108864; do for d in ts ts6 tsheavy tslate; do
  taskset -c 2 ./bench kv $n $d $seed 7 $M
  taskset -c 2 $R $n $d $seed 7 kv
done; done; done
for d in uniform sorted95; do taskset -c 2 ./bench kv 16777216 $d 577215 7 $M; done
