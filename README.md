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
| `resultados.csv` | Raw measurements |
| `docs/report_es.pdf` | Full report (Spanish) |
| `docs/slides_es.pdf` | Presentation slides (Spanish) |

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
| OS | Linux Mint 21.3 |
| Compiler | GCC 11.4.0, `-O2 -fopenmp` |
| PAPI | 6.0.0 |

Matrix sizes of 256, 512, 1024 and 2048 were run with 1, 2, 4 and 8 threads, with five repetitions per configuration. The `n = 2048`, single-thread case has eight.

## Results

The tables show means computed from `resultados.csv`. For `n = 2048` with one thread, two outliers (79.2 s and 60.4 s) are excluded.

### Execution time (seconds)

| n | 1 thread | 2 threads | 4 threads | 8 threads |
|---:|---:|---:|---:|---:|
| 256 | 0.0100 | 0.0057 | 0.0049 | 0.0078 |
| 512 | 0.256 | 0.129 | 0.070 | 0.039 |
| 1024 | 2.281 | 1.169 | 0.582 | 0.409 |
| 2048 | 31.68 | 12.75 | 6.00 | 5.44 |

### Speedup (efficiency)

| n | 2 threads | 4 threads | 8 threads |
|---:|---:|---:|---:|
| 256 | 1.76 (88%) | 2.05 (51%) | 1.28 (16%) |
| 512 | 1.99 (100%) | 3.65 (91%) | 6.58 (82%) |
| 1024 | 1.95 (98%) | 3.92 (98%) | 5.57 (70%) |
| 2048 | 2.48 (124%) | 5.28 (132%) | 5.82 (73%) |

### Findings

- **Small matrices do not scale.** At `n = 256` the work is so short that threading overhead dominates, and 8 threads are slower than 4.
- **Four threads give the best balance for large matrices.** Eight threads are still the fastest in absolute terms, but efficiency drops to about 70% for `n ≥ 1024`.
- **Speedup is superlinear at `n = 2048`.** It exceeds the thread count with 2 and 4 threads. L3 misses fall sharply at the same time, from more than 1 billion with one thread to about 218 million with four, which points to better cache use as the cause.

## Limitations

- **The absolute CPI values are not reliable.** The recorded CPI (0.003 to 0.05) is below what this processor can physically achieve, so the cycle counter appears to be under-reporting. Wall-clock times do not depend on it.
- **The single-thread `n = 2048` baseline is noisy.** Its runs range from 30 s to 79 s, so the superlinear speedup figures depend on how outliers are handled. The Spanish report uses 31.61 s, which gives almost the same speedups.
- **The report overstates some memory footprints.** Three `2048 × 2048` double matrices take 96 MiB, not the 768 MB stated in the report and slides. They still exceed the 24 MB L3 cache.

## Possible improvements

- Loop tiling (blocking) or `i-k-j` loop order to improve locality
- Explicit SIMD vectorisation
- A distributed-memory version with MPI
