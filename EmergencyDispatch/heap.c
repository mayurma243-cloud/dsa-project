/*
 * heap.c - array-based binary max-heap ordered by request_before().
 *
 * a[0] is always the highest-priority request. For node i:
 *   parent = (i-1)/2, left = 2i+1, right = 2i+2.
 * The array grows by doubling with realloc (amortised O(1) per insert).
 */
#include <stdlib.h>
#include <string.h>
#include "pq_internal.h"

#define HEAP_INITIAL_CAP 8

struct Heap {
    Request *a;
    int      n;     /* elements stored    */
    int      cap;   /* elements allocated */
};

Heap *heap_new(void)
{
    Heap *h = (Heap *)malloc(sizeof *h);
    if (h) { h->a = NULL; h->n = 0; h->cap = 0; }
    return h;
}

void heap_free(Heap *h)
{
    if (h) { free(h->a); free(h); }
}

static int heap_reserve(Heap *h, int need)
{
    Request *tmp;
    int newcap;
    if (need <= h->cap) return 1;
    newcap = h->cap ? h->cap : HEAP_INITIAL_CAP;
    while (newcap < need) newcap *= 2;
    tmp = (Request *)realloc(h->a, (size_t)newcap * sizeof *tmp);
    if (tmp == NULL) return 0;            /* old block still valid */
    h->a = tmp;
    h->cap = newcap;
    return 1;
}

static void sift_up(Heap *h, int i)
{
    Request x = h->a[i];
    while (i > 0) {
        int p = (i - 1) / 2;
        if (!request_before(&x, &h->a[p])) break;
        h->a[i] = h->a[p];
        i = p;
    }
    h->a[i] = x;
}

static void sift_down(Heap *h, int i)
{
    Request x = h->a[i];
    for (;;) {
        int c = 2 * i + 1;
        if (c >= h->n) break;
        if (c + 1 < h->n && request_before(&h->a[c + 1], &h->a[c])) c++;
        if (!request_before(&h->a[c], &x)) break;
        h->a[i] = h->a[c];
        i = c;
    }
    h->a[i] = x;
}

PQStatus heap_push(Heap *h, const Request *r)
{
    if (!heap_reserve(h, h->n + 1)) return PQ_NOMEM;
    h->a[h->n] = *r;
    sift_up(h, h->n);
    h->n++;
    return PQ_OK;
}

PQStatus heap_pop(Heap *h, Request *out)
{
    if (h->n == 0) return PQ_EMPTY;
    if (out) *out = h->a[0];
    h->n--;
    if (h->n > 0) {
        h->a[0] = h->a[h->n];
        sift_down(h, 0);
    }
    return PQ_OK;
}

const Request *heap_top(const Heap *h)
{
    return h->n ? &h->a[0] : NULL;
}

int heap_copy(const Heap *h, Request *out, int max)
{
    int n = h->n < max ? h->n : max;
    if (n > 0) memcpy(out, h->a, (size_t)n * sizeof *out);
    return n;
}

/* Merge: append src's array, then rebuild with Floyd's heapify - O(n + m). */
PQStatus heap_absorb(Heap *dst, Heap *src)
{
    int i;
    if (src->n == 0) return PQ_OK;
    if (!heap_reserve(dst, dst->n + src->n)) return PQ_NOMEM;
    memcpy(dst->a + dst->n, src->a, (size_t)src->n * sizeof *src->a);
    dst->n += src->n;
    src->n = 0;
    for (i = dst->n / 2 - 1; i >= 0; i--)
        sift_down(dst, i);
    return PQ_OK;
}

/* Change every key, then rebuild the heap bottom-up (Floyd) - O(n). */
void heap_update_all(Heap *h, PQUpdateFn fn, void *ctx)
{
    int i;
    for (i = 0; i < h->n; i++)
        fn(&h->a[i], ctx);
    for (i = h->n / 2 - 1; i >= 0; i--)
        sift_down(h, i);
}
