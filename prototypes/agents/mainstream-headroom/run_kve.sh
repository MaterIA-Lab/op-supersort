#!/bin/bash
out=kv_holdout.csv; : > $out
for seed in 31337 271828; do for cell in 19 25; do for th in 1 4; do
 reps=5; if [ $cell -ge 25 ] && [ $th = 1 ]; then reps=3; fi
 ./bench5 kv $cell $th $reps $seed >> $out
done; done; done
echo KVE_DONE >> $out
