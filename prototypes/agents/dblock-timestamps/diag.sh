# Diagnostics on development seed 1 (no claims): disorder phase map, outlier fraction, 16-byte records.
for J in 1000 10000 100000 1000000 4000000 16000000 64000000 256000000; do taskset -c 2 ./bench u64 16777216 jit$J 1 5 vqsort,xss,dblock2; done
for P in 10 30 100 300 600 1000; do taskset -c 2 ./bench u64 16777216 late$P 1 5 vqsort,xss,dblock2; done
for d in ts ts6 tsheavy tslate uniform; do taskset -c 2 ./bench kv 16777216 $d 1 5 vqsort,xss,pdq,ips2ra,ips4o,dblock2; done
