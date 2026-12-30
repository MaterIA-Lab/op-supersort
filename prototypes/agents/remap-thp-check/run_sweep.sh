#!/usr/bin/env bash
# Reproduce the huge-page remap sweep (runs/2026-12-19-remap-huge-sweep) on another Linux host.
# usage: bash run_sweep.sh OUTPUT_DIR [SEEDS] [LOG2N]     e.g. bash run_sweep.sh lab/sweep 2718281,3141592 22
set -euo pipefail
out=${1:?output directory}; seeds=${2:-2718281,3141592}; lg=${3:-22}; cpu=${REMAP_CPU:-3}
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mkdir -p "$out"
shmem=/sys/kernel/mm/transparent_hugepage/shmem_enabled
if ! grep -q '\[advise\]\|\[always\]\|\[within_size\]\|\[force\]' "$shmem"; then
  echo "shmem THP is off ($(cat $shmem)); run: echo advise | sudo tee $shmem" >&2; exit 2
fi
g++ -O3 -DNDEBUG -std=c++20 -march=native "$here/bench_huge.cpp" -o "$out/remap_huge"
{
  echo "utc_started=$(date -u +%FT%TZ)"; echo "kernel=$(uname -r)"
  awk -F': *' '/^model name/{print "processor=" $2; exit}' /proc/cpuinfo
  echo "compiler=$(g++ -dumpfullversion)"; echo "cpu=$cpu"; echo "seeds=$seeds"; echo "log2n=$lg"
  for s in enabled shmem_enabled defrag; do echo "thp_$s=$(cat /sys/kernel/mm/transparent_hugepage/$s)"; done
  echo "bench_sha256=$(sha256sum "$here/bench_huge.cpp" | cut -d' ' -f1)"
} > "$out/metadata.txt"
csv="$out/sweep.csv"; : > "$csv"
for p in 1 0; do for d in 64 16 4 2; do
  SWEEP=$([ "$lg" = 20 ] && echo 20 || echo 1) SEEDS=$seeds PREPARED=$p OVERLAP_DIV=$d \
    taskset -c "$cpu" "$out/remap_huge" candidate 2>>"$out/stderr.txt" |
    awk -v p=$p -v d=$d 'NR==1{print $0",prepared,overlap_div"; next}{print $0","p","d}' >> "$csv"
done; done
python3 "$here/analyze_sweep.py" "$csv" | tee "$out/medians.csv"
