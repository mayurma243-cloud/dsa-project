/*
 * pqueue.h - Abstract priority queue of emergency requests.
 *
 * Two interchangeable implementations sit behind this one interface:
 *   PQ_BINARY_HEAP  - array-based binary max-heap (dynamic array, realloc)
 *   PQ_LEFTIST_TREE - pointer-based leftist tree   (one malloc per node)
 * Both order requests with request_before() from request.h.
 */
#ifndef PQUEUE_H
#define PQUEUE_H

#include "request.h"

typedef enum {
    PQ_OK = 0,
    PQ_EMPTY,     /* underflow: nothing to remove / peek      */
    PQ_FULL,      /* overflow: configured capacity reached    */
    PQ_NOMEM,     /* malloc/realloc failed                    */
    PQ_BADARG     /* NULL pointer or mismatched structures    */
} PQStatus;

typedef enum { PQ_BINARY_HEAP = 1, PQ_LEFTIST_TREE = 2 } PQKind;

typedef struct PQueue PQueue;

PQueue     *pq_create(PQKind kind, int capacity);   /* NULL on error */
void        pq_destroy(PQueue *pq);

PQStatus    pq_insert(PQueue *pq, const Request *r);
PQStatus    pq_extract(PQueue *pq, Request *out);    /* remove highest  */
PQStatus    pq_peek(const PQueue *pq, Request *out); /* look, no remove */
PQStatus    pq_merge(PQueue *dst, PQueue *src);      /* src becomes empty */

/* Apply fn to every pending request (e.g. aging), then restore the order.
 * Heap: Floyd heapify O(n). Leftist tree: pairwise merging O(n). */
typedef void (*PQUpdateFn)(Request *r, void *ctx);
PQStatus    pq_reprioritize(PQueue *pq, PQUpdateFn fn, void *ctx);

int         pq_size(const PQueue *pq);
int         pq_capacity(const PQueue *pq);
int         pq_is_empty(const PQueue *pq);
int         pq_is_full(const PQueue *pq);
PQKind      pq_kind(const PQueue *pq);

/* Copy all pending requests (unordered) into out[0..max-1]; returns count or -1. */
int         pq_snapshot(const PQueue *pq, Request *out, int max);
int         pq_contains_id(const PQueue *pq, const char *id);

const char *pq_kind_name(PQKind kind);
const char *pq_status_str(PQStatus s);

#endif
