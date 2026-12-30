#!/bin/bash
# Frozen candidate vsq3; holdout seeds 7919 and 15485863 (protocol 2026-12-24 09:28 UTC).
M="vq_tag xss_tag vq_k64 xss_kv lsd_kv lsd_wc distinct rust std_stable vsq2 vsq3"
M64="vq_tag xss_tag vq_k64 xss_kv lsd_kv lsd_wc distinct rust vsq2 vsq3"   # std::stable_sort omitted at 64M for time
for s in 7919 15485863; do for p in 1 2 3; do
  ./st 16777216 $s 5 uniform "$M"
  ./st 16777216 $s 5 dup1000 "$M"
  ./st 16777216 $s 5 low20 "$M"
  ./st 1048576  $s 5 uniform "$M"
done; done > holdout_16M.csv 2> holdout_err.txt
for s in 7919 15485863; do for p in 1 2 3; do ./st 67108864 $s 5 uniform "$M64"; done; done > holdout_64M.csv 2>> holdout_err.txt
echo done
