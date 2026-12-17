M=ips4o_par,ips2ra_par,gnu_par,pstl_par,vq4merge,pdblock,vqsort
for seed in 2718281 1414213; do for t in u64 kv; do for d in ts ts6 tsheavy tslate; do
  ./pbench $t 67108864 $d $seed 7 $M
done; done; done
./pbench u64 67108864 uniform 2718281 7 $M
