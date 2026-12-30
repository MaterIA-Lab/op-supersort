#!/bin/sh
# Holdout runs registered in runs/2026-12-30-replacement-selection/protocol.md (addendum 1). Run from the repo root.
set -e
O=runs/2026-12-30-replacement-selection
IN=jitter16,jitter256,ts100,ts1000,tsheavy,tslate,swaps100,tail100
M16=vqsort,xss,timsort,ck_scalar,dblock2,cws,rs2_16,rs2_256,rs4_16,rs4_256,rs2b_16,rs2b_32,rs2b_64,rs2b_256,rs2b_1024,rs2b_4096,rs4b_16,rs4b_32,rs4b_64,rs4b_256,rs4b_1024,rs4b_4096
M128=xss,dblock2,cws,rs2b_16,rs2b_64,rs2b_256,rs2b_1024,rs4b_16,rs4b_64,rs4b_256,rs4b_1024
for s in 900017 900019; do
  taskset -c 2 ./lab/rsbench 32 16777216 $s 5 $IN $M16 > $O/u32-16m-$s.csv
  taskset -c 2 ./lab/rsbench 32 134217728 $s 5 jitter16,jitter256,ts100 $M128 > $O/u32-128m-$s.csv
done
echo done
