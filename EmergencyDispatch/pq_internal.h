/*
 * pq_internal.h - functions shared between pqueue.c and the two back-ends.
 * Not part of the public interface.
 */
#ifndef PQ_INTERNAL_H
#define PQ_INTERNAL_H

#include "pqueue.h"

/* ---------- Binary heap (heap.c) ---------- */
typedef struct Heap Heap;
Heap          *heap_new(void);
void           heap_free(Heap *h);
PQStatus       heap_push(Heap *h, const Request *r);
PQStatus       heap_pop(Heap *h, Request *out);
const Request *heap_top(const Heap *h);
int            heap_copy(const Heap *h, Request *out, int max);
PQStatus       heap_absorb(Heap *dst, Heap *src);
void           heap_update_all(Heap *h, PQUpdateFn fn, void *ctx);

/* ---------- Leftist tree (leftist.c) ---------- */
typedef struct LNode LNode;
PQStatus       lt_insert(LNode **root, const Request *r);
PQStatus       lt_extract(LNode **root, Request *out);
const Request *lt_top(const LNode *root);
int            lt_copy(const LNode *root, int count, Request *out, int max);
LNode         *lt_merge(LNode *a, LNode *b);
void           lt_free(LNode *root);
PQStatus       lt_update_all(LNode **root, int count, PQUpdateFn fn, void *ctx);

#endif
