/*
 * pqueue.c - public priority-queue interface. Performs all common checks
 * (NULL pointers, overflow, underflow) once, then delegates to the chosen
 * back-end, so both structures behave identically from the caller's view.
 */
#include <stdlib.h>
#include <string.h>
#include "pq_internal.h"

struct PQueue {
    PQKind kind;
    int    capacity;   /* maximum pending requests (overflow limit) */
    int    size;
    Heap  *heap;       /* used when kind == PQ_BINARY_HEAP  */
    LNode *root;       /* used when kind == PQ_LEFTIST_TREE */
};

PQueue *pq_create(PQKind kind, int capacity)
{
    PQueue *pq;
    if (capacity <= 0 || (kind != PQ_BINARY_HEAP && kind != PQ_LEFTIST_TREE))
        return NULL;
    pq = (PQueue *)malloc(sizeof *pq);
    if (pq == NULL) return NULL;
    pq->kind = kind;
    pq->capacity = capacity;
    pq->size = 0;
    pq->heap = NULL;
    pq->root = NULL;
    if (kind == PQ_BINARY_HEAP && (pq->heap = heap_new()) == NULL) {
        free(pq);
        return NULL;
    }
    return pq;
}

void pq_destroy(PQueue *pq)
{
    if (pq == NULL) return;
    if (pq->kind == PQ_BINARY_HEAP) heap_free(pq->heap);
    else                            lt_free(pq->root);
    free(pq);
}

PQStatus pq_insert(PQueue *pq, const Request *r)
{
    PQStatus st;
    if (pq == NULL || r == NULL) return PQ_BADARG;
    if (pq->size >= pq->capacity) return PQ_FULL;           /* overflow */
    st = (pq->kind == PQ_BINARY_HEAP) ? heap_push(pq->heap, r)
                                      : lt_insert(&pq->root, r);
    if (st == PQ_OK) pq->size++;
    return st;
}

PQStatus pq_extract(PQueue *pq, Request *out)
{
    PQStatus st;
    if (pq == NULL) return PQ_BADARG;
    if (pq->size == 0) return PQ_EMPTY;                     /* underflow */
    st = (pq->kind == PQ_BINARY_HEAP) ? heap_pop(pq->heap, out)
                                      : lt_extract(&pq->root, out);
    if (st == PQ_OK) pq->size--;
    return st;
}

PQStatus pq_peek(const PQueue *pq, Request *out)
{
    const Request *top;
    if (pq == NULL || out == NULL) return PQ_BADARG;
    if (pq->size == 0) return PQ_EMPTY;
    top = (pq->kind == PQ_BINARY_HEAP) ? heap_top(pq->heap) : lt_top(pq->root);
    *out = *top;
    return PQ_OK;
}

PQStatus pq_merge(PQueue *dst, PQueue *src)
{
    PQStatus st = PQ_OK;
    if (dst == NULL || src == NULL || dst == src || dst->kind != src->kind)
        return PQ_BADARG;
    if (dst->size + src->size > dst->capacity) return PQ_FULL;
    if (dst->kind == PQ_BINARY_HEAP) {
        st = heap_absorb(dst->heap, src->heap);
    } else {
        dst->root = lt_merge(dst->root, src->root);
        src->root = NULL;
    }
    if (st == PQ_OK) {
        dst->size += src->size;
        src->size = 0;
    }
    return st;
}

PQStatus pq_reprioritize(PQueue *pq, PQUpdateFn fn, void *ctx)
{
    if (pq == NULL || fn == NULL) return PQ_BADARG;
    if (pq->size == 0) return PQ_OK;
    if (pq->kind == PQ_BINARY_HEAP) {
        heap_update_all(pq->heap, fn, ctx);
        return PQ_OK;
    }
    return lt_update_all(&pq->root, pq->size, fn, ctx);
}

int pq_size(const PQueue *pq)     { return pq ? pq->size : 0; }
int pq_capacity(const PQueue *pq) { return pq ? pq->capacity : 0; }
int pq_is_empty(const PQueue *pq) { return pq == NULL || pq->size == 0; }
int pq_is_full(const PQueue *pq)  { return pq != NULL && pq->size >= pq->capacity; }
PQKind pq_kind(const PQueue *pq)  { return pq->kind; }

int pq_snapshot(const PQueue *pq, Request *out, int max)
{
    if (pq == NULL || out == NULL || max < 0) return -1;
    if (pq->kind == PQ_BINARY_HEAP) return heap_copy(pq->heap, out, max);
    return lt_copy(pq->root, pq->size, out, max);
}

int pq_contains_id(const PQueue *pq, const char *id)
{
    Request *buf;
    int n, i, found = 0;
    if (pq == NULL || id == NULL || pq->size == 0) return 0;
    buf = (Request *)malloc((size_t)pq->size * sizeof *buf);
    if (buf == NULL) return 0;
    n = pq_snapshot(pq, buf, pq->size);
    for (i = 0; i < n && !found; i++)
        if (strcmp(buf[i].id, id) == 0) found = 1;
    free(buf);
    return found;
}

const char *pq_kind_name(PQKind kind)
{
    return kind == PQ_BINARY_HEAP ? "Binary heap priority queue" : "Leftist tree";
}

const char *pq_status_str(PQStatus s)
{
    switch (s) {
    case PQ_OK:     return "OK";
    case PQ_EMPTY:  return "UNDERFLOW - no pending requests";
    case PQ_FULL:   return "OVERFLOW - pending-request capacity reached";
    case PQ_NOMEM:  return "Out of memory";
    case PQ_BADARG: return "Invalid argument";
    }
    return "Unknown status";
}
