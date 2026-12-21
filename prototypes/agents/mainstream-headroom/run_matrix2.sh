#!/bin/bash
# Registered matrix, protocol 2026-12-21-mainstream-headroom
out=matrix_v2.csv; : > $out
for seed in 20261221 9001; do
 for cell in "u32 20" "u32 27" "u64 20" "u64 26" "kv 19" "kv 25"; do
  set -- $cell
  for th in 1 4; do
   reps=5; if [ $2 -ge 25 ] && [ $th = 1 ]; then reps=3; fi
   ./bench3 $1 $2 $th $reps $seed >> $out
  done
 done
done
echo MATRIX2_DONE >> $out
