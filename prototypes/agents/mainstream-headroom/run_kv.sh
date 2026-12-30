#!/bin/bash
out=kv_addendum.csv; : > $out
for seed in 20261221 9001; do for cell in 19 25; do for th in 1 4; do
 reps=5; if [ $cell -ge 25 ] && [ $th = 1 ]; then reps=3; fi
 ./bench2 kv $cell $th $reps $seed >> $out
done; done; done
echo KV_DONE >> $out
