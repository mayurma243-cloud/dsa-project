/*
 * benchmark.c - empirical comparison of the two priority-queue back-ends.
 *
 * The same pseudo-random workload (fixed seed, so runs are repeatable) is fed
 * to both structures. We time insertion, extraction and merge, and check that
 * (a) each structure extracts in correct priority order and (b) both produce
 * the identical dispatch sequence, which shows the rule is applied consistently.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "benchmark.h"
#include "pqueue.h"

typedef struct {
    double insert_ms, extract_ms, merge_ms;
    int    order_ok;
} BenchResult;

static double ms_since(clock_t start)
{
    return 1000.0 * (double)(clock() - start) / CLOCKS_PER_SEC;
}

static int bench_one(PQKind kind, const Request *reqs, int n,
                     unsigned long *order, BenchResult *res)
{
    PQueue *pq, *a, *b;
    Request prev, cur;
    clock_t t;
    int i;

    res->order_ok = 1;

    /* insert + extract */
    if ((pq = pq_create(kind, n)) == NULL) return 0;
    t = clock();
    for (i = 0; i < n; i++)
        if (pq_insert(pq, &reqs[i]) != PQ_OK) { pq_destroy(pq); return 0; }
    res->insert_ms = ms_since(t);

    t = clock();
    for (i = 0; i < n; i++) {
        if (pq_extract(pq, &cur) != PQ_OK) { pq_destroy(pq); return 0; }
        order[i] = cur.seq;
        if (i > 0 && request_before(&cur, &prev)) res->order_ok = 0;
        prev = cur;
    }
    res->extract_ms = ms_since(t);
    if (!pq_is_empty(pq)) res->order_ok = 0;
    pq_destroy(pq);

    /* merge two halves (e.g. absorbing a neighbouring control centre's backlog) */
    a = pq_create(kind, n);
    b = pq_create(kind, n);
    if (a == NULL || b == NULL) { pq_destroy(a); pq_destroy(b); return 0; }
    for (i = 0; i < n; i++)
        pq_insert(i < n / 2 ? a : b, &reqs[i]);
    t = clock();
    if (pq_merge(a, b) != PQ_OK || pq_size(a) != n || !pq_is_empty(b))
        res->order_ok = 0;
    res->merge_ms = ms_since(t);
    pq_destroy(a);
    pq_destroy(b);
    return 1;
}

void print_structure_comparison(void)
{
    printf("\n================ PRIORITY QUEUE vs LEFTIST TREE ================\n");
    printf("%-22s %-20s %-20s\n", "Operation", "Binary heap (array)", "Leftist tree (nodes)");
    printf("%-22s %-20s %-20s\n", "Insert request", "O(log n)", "O(log n)");
    printf("%-22s %-20s %-20s\n", "Dispatch (extract)", "O(log n)", "O(log n)");
    printf("%-22s %-20s %-20s\n", "Peek next", "O(1)", "O(1)");
    printf("%-22s %-20s %-20s\n", "Merge two queues", "O(n + m)", "O(log n + log m)");
    printf("%-22s %-20s %-20s\n", "Memory per request", "record only", "record + 2 ptrs + npl");
    printf("%-22s %-20s %-20s\n", "Allocation", "few reallocs", "1 malloc per request");
    printf("%-22s %-20s %-20s\n", "Cache locality", "excellent", "poor (pointer chasing)");
    printf("----------------------------------------------------------------\n");
    printf("Conclusion: a single city control centre only inserts and removes,\n");
    printf("so the binary-heap priority queue is the better default: simpler,\n");
    printf("less memory and faster in practice. A leftist tree is preferable\n");
    printf("when whole queues must be combined often (e.g. merging the backlog\n");
    printf("of a neighbouring district during an outage), because it merges in\n");
    printf("O(log n) instead of O(n).\n");
    printf("================================================================\n");
}

int run_benchmark(int n)
{
    Request *reqs;
    unsigned long *order_heap, *order_lt;
    BenchResult rh, rl;
    int i, ok, same = 1;

    if (n < BENCH_MIN || n > BENCH_MAX) {
        printf("[INVALID] Benchmark size must be %d..%d.\n", BENCH_MIN, BENCH_MAX);
        return 0;
    }
    reqs       = (Request *)malloc((size_t)n * sizeof *reqs);
    order_heap = (unsigned long *)malloc((size_t)n * sizeof *order_heap);
    order_lt   = (unsigned long *)malloc((size_t)n * sizeof *order_lt);
    if (!reqs || !order_heap || !order_lt) {
        printf("[ERROR] Not enough memory for a benchmark of %d requests.\n", n);
        free(reqs); free(order_heap); free(order_lt);
        return 0;
    }

    srand(2024u);
    for (i = 0; i < n; i++) {
        char id[ID_MAX], loc[LOC_MAX];
        snprintf(id, sizeof id, "B%07d", i);
        snprintf(loc, sizeof loc, "Zone-%d", rand() % 50 + 1);
        request_init(&reqs[i], id, loc, rand() % CAT_COUNT + 1, rand() % 101, rand() % 101, (unsigned long)i, 0);
    }

    ok = bench_one(PQ_BINARY_HEAP, reqs, n, order_heap, &rh) &&
         bench_one(PQ_LEFTIST_TREE, reqs, n, order_lt, &rl);
    if (!ok) {
        printf("[ERROR] Benchmark failed (out of memory).\n");
    } else {
        for (i = 0; i < n; i++)
            if (order_heap[i] != order_lt[i]) { same = 0; break; }
        printf("\nBenchmark with %d random requests (times in ms, clock()):\n", n);
        printf("%-16s %12s %12s %12s %10s\n", "Structure", "insert all", "extract all", "merge", "order ok");
        printf("%-16s %12.3f %12.3f %12.3f %10s\n", "Binary heap",
               rh.insert_ms, rh.extract_ms, rh.merge_ms, rh.order_ok ? "yes" : "NO");
        printf("%-16s %12.3f %12.3f %12.3f %10s\n", "Leftist tree",
               rl.insert_ms, rl.extract_ms, rl.merge_ms, rl.order_ok ? "yes" : "NO");
        printf("Identical dispatch sequence from both structures: %s\n", same ? "YES" : "NO");
        if (n < 10000)
            printf("(Tip: use 100000 or more requests for measurable timings.)\n");
    }
    free(reqs); free(order_heap); free(order_lt);
    return ok && same && rh.order_ok && rl.order_ok;
}
