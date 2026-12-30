#!/bin/sh
# Holdout runs registered in runs/2026-12-30-nearly-sorted-decision/protocol.md. Run from the repo root.
set -e
O=runs/2026-12-30-nearly-sorted-decision
ALL=jitter16,jitter256,ts100,ts1000,tsheavy,tslate,swaps100,swaps1000,tail100,random,sorted
BIG=jitter16,jitter256,ts100,ts1000,tsheavy,tslate,swaps100,swaps1000
BIGM=vqsort,xss,pdqsort,timsort,ck_scalar,ck1_scalar,p3_style,ck_simd,dblock2,cws
for s in 900001 900007; do
  taskset -c 2 ./lab/decide 32 16777216 $s 5 $ALL > $O/u32-16m-$s.csv
  taskset -c 2 ./lab/decide 32 134217728 $s 5 $BIG $BIGM > $O/u32-128m-$s.csv
  taskset -c 2 ./lab/decide 64 16777216 $s 5 ts,ts6,tsheavy,tslate > $O/u64-16m-$s.csv
done
echo done
