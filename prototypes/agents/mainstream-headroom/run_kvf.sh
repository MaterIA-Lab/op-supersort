#!/bin/bash
out=kv_nt.csv; : > $out
for seed in 4141 5151; do for cell in 19 25; do for th in 1 4; do
 reps=5; if [ $cell -ge 25 ] && [ $th = 1 ]; then reps=3; fi
 ./bench6 kv $cell $th $reps $seed >> $out
done; done; done
echo KVF_DONE >> $out
