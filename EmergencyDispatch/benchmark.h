/*
 * benchmark.h - side-by-side comparison of the binary heap and leftist tree.
 */
#ifndef BENCHMARK_H
#define BENCHMARK_H

#define BENCH_MIN 1
#define BENCH_MAX 500000

void print_structure_comparison(void);
int  run_benchmark(int n);      /* returns 1 if both structures agree */

#endif
