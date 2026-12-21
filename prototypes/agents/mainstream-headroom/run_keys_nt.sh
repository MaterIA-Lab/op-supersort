#!/bin/bash
out=keys_nt.csv; : > $out
for seed in 7171 8181; do for cell in "u32 27" "u64 26"; do set -- $cell; for th in 1 4; do
  reps=5; if [ $th = 1 ]; then reps=3; fi
  ./bench8 $1 $2 $th $reps $seed "vqsort xss_avx512 xss_avx512_omp ips2ra ips2ra_par ips4o_par msd_vqsort msd_vqsort_nt" >> $out
done; done; done
echo KEYS_DONE >> $out
