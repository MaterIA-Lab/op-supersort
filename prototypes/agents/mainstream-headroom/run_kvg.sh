#!/bin/bash
out=kv_scope.csv; : > $out
for gen in narrow32 dup1000 sorted zipf; do for th in 1 4; do
  KV_GEN=$gen ./bench7 kv 24 $th 3 6161 | sed "s/^kv,/kv-$gen,/" >> $out
done; done
echo KVG_DONE >> $out
