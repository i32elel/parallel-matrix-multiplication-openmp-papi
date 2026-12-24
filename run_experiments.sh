#!/bin/bash
# Runs every configuration with matrix_papi and writes a CSV file.
# Usage: ./run_experiments.sh [output.csv]
#
# Threads are pinned to P-cores (CPUs 0-11 on the i7-12650H) because the
# adl_glc events do not count work executed on E-cores. The first six threads
# use separate physical cores; threads 7 and 8 share a core through SMT.
set -e
out=${1:-results.csv}
export OMP_PROC_BIND=true
export OMP_PLACES="{0},{2},{4},{6},{8},{10},{1},{3}"

echo "n,hilos,tiempo,gflops,ciclos,instrucciones,cpi,fallos_L1,fallos_L2,fallos_L3" > "$out"
for n in 256 512 1024 2048; do
    for h in 1 2 4 8; do
        for r in 1 2 3 4 5; do
            ./matrix_papi "$h" "$n" >> "$out"
        done
    done
done
