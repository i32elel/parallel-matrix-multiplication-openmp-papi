# Parallel Matrix Multiplication with OpenMP and PAPI

A performance study of dense matrix multiplication (`C = A × B`, double precision) on a multicore CPU. It compares a sequential version with an OpenMP version and uses PAPI hardware counters to relate the measured speedup to cache behaviour.

Coursework for *Parallel Architecture* (Arquitectura Paralela), Computer Engineering degree.

**Author:** Khalid El Khiraoui

## Contents

| File | Description |
|---|---|
| `matrix_seq.c` | Sequential baseline |
| `matrix_omp.c` | OpenMP version, reports wall-clock time |
| `matrix_papi.c` | OpenMP version with per-thread PAPI counters, prints one CSV row |
| `run_experiments.sh` | Runs all configurations and writes a CSV file |
| `resultados_corregidos.csv` | Corrected measurements, used in this README |
| `resultados.csv` | Original measurements, used in the Spanish report |
| `docs/report_es.pdf` | Full report (Spanish) |
| `docs/slides_es.pdf` | Presentation slides (Spanish) |
| `docs/ERRATA.md` | Corrections to the report and slides (Spanish) |

## Implementation

All versions use the classic triple loop in `i-j-k` order, with matrices stored as one-dimensional row-major arrays. The cost is O(n³), with 2n³ floating-point operations.

- **Parallelisation:** only the outer loop is distributed, using `schedule(static)`, because every row costs the same amount of work. Each thread writes its own rows of `C` and only reads `A` and `B`, so there are no data races.
- **Memory access:** `A` is read by rows, with good spatial locality. `B` is read by columns, which has poor locality and is the main source of cache misses.
- **Instrumentation:** each thread creates its own PAPI event set. An OpenMP `reduction` adds up the counters of all threads.

## Build and run

Requirements: GCC with OpenMP support, and PAPI for `matrix_papi`.

```bash
gcc -O2 matrix_seq.c -o matrix_seq
gcc -O2 -fopenmp matrix_omp.c -o matrix_omp
gcc -O2 -fopenmp matrix_papi.c -o matrix_papi -lpapi

./matrix_seq 1024        # <n>
./matrix_omp 4 1024      # <threads> <n>
./matrix_papi 4 1024     # <threads> <n>
```

`matrix_papi` uses native Alder Lake P-core events (`adl_glc::*`), so other CPUs need different event names. Reading the counters may also require:

```bash
sudo sysctl -w kernel.perf_event_paranoid=0
```

## Experimental setup

| | |
|---|---|
| CPU | Intel Core i7-12650H (6 P-cores + 4 E-cores, 16 threads) |
| Cache | 24 MB shared L3, 9.5 MB total L2 |
| RAM | 16 GB |
| OS | Linux Mint 21.3, kernel 6.8 |
| Compiler | GCC 11.4.0, `-O2 -fopenmp` |
| PAPI | 7.2.0 |

Matrix sizes of 256, 512, 1024 and 2048 were run with 1, 2, 4 and 8 threads, with five repetitions per configuration. Threads were pinned to P-cores, because the `adl_glc` events do not count work done on E-cores. With 8 threads, two of the six P-cores run two threads each. The CPU frequency governor was `powersave`.

To reproduce the measurements:

```bash
./run_experiments.sh results.csv
```

## Results

Means of the five repetitions in `resultados_corregidos.csv`.

### Execution time (seconds)

| n | 1 thread | 2 threads | 4 threads | 8 threads |
|---:|---:|---:|---:|---:|
| 256 | 0.0085 | 0.0046 | 0.0028 | 0.0031 |
| 512 | 0.258 | 0.141 | 0.088 | 0.060 |
| 1024 | 2.269 | 1.239 | 0.777 | 0.570 |
| 2048 | 30.73 | 14.00 | 7.74 | 9.77 |

### Speedup (efficiency)

| n | 2 threads | 4 threads | 8 threads |
|---:|---:|---:|---:|
| 256 | 1.85 (92%) | 3.05 (76%) | 2.77 (35%) |
| 512 | 1.83 (92%) | 2.94 (73%) | 4.28 (53%) |
| 1024 | 1.83 (92%) | 2.92 (73%) | 3.98 (50%) |
| 2048 | 2.20 (110%) | 3.97 (99%) | 3.15 (39%) |

### Cycles per instruction (CPI)

| n | 1 thread | 2 threads | 4 threads | 8 threads |
|---:|---:|---:|---:|---:|
| 256 | 0.32 | 0.32 | 0.32 | 0.52 |
| 512 | 1.24 | 1.22 | 1.23 | 1.41 |
| 1024 | 1.38 | 1.35 | 1.34 | 1.50 |
| 2048 | 2.31 | 1.87 | 1.62 | 2.80 |

### L3 cache misses at n = 2048 (millions)

| 1 thread | 2 threads | 4 threads | 8 threads |
|---:|---:|---:|---:|
| 1073 | 453 | 223 | 252 |

### Findings

- **CPI rises with matrix size.** With one thread it goes from 0.32 at `n = 256` to 2.31 at `n = 2048`, as more accesses miss in the caches.
- **Four threads are the best choice at `n = 2048`.** Eight threads are slower than four (9.77 s against 7.74 s) and CPI rises to 2.80. Threads then share cores and compete for cache and memory.
- **Speedup is slightly superlinear at `n = 2048` with 2 threads** (2.20). L3 misses and CPI both fall as threads are added up to four, which is consistent with better cache use.
- **Eight threads bring no benefit at `n = 256`.** The run takes only a few milliseconds, so overhead and core sharing outweigh the extra parallelism.

## Differences from the Spanish report

The report and slides use the original measurements in `resultados.csv`. These problems were found later:

- **CPI:** the original cycle event, `CPU_CLK_UNHALTED:THREAD`, counted at about 38 MHz on this machine, giving CPI values about 100 times too low. The code now uses `CPU_CLK_UNHALTED:THREAD_P`, which agrees with `perf` to within about 2%.
- **Counters with 8 threads:** threads were not pinned, and the recorded instruction totals were 0.75 to 1.17 times the expected value. Those cache-miss figures are not comparable with the other thread counts.
- **Memory footprint:** three `2048 × 2048` double matrices take 96 MiB, not 768 MB.

Execution times differ between the two datasets because thread placement and the frequency governor are different. See `docs/ERRATA.md` for page references.

## Possible improvements

- Loop tiling (blocking) or `i-k-j` loop order to improve locality
- Explicit SIMD vectorisation
- A distributed-memory version with MPI
