#!/bin/sh
# Holdout runs registered in runs/2026-12-30-replacement-selection/protocol.md. Run from the repo root.
set -e
O=runs/2026-12-30-replacement-selection
IN=jitter16,jitter256,ts100,ts1000,tsheavy,tslate,swaps100,tail100
for s in 900011 900013; do
  taskset -c 2 ./lab/rsbench 32 16777216 $s 5 $IN > $O/u32-16m-$s.csv
  taskset -c 2 ./lab/rsbench 32 134217728 $s 5 $IN > $O/u32-128m-$s.csv
done
echo done
