/*
 * history.h - dispatch history kept as a singly linked list (FIFO order).
 * Grows without a fixed limit; each dispatched request is one malloc'd node.
 */
#ifndef HISTORY_H
#define HISTORY_H

#include "request.h"

typedef struct HNode {
    Request       req;
    struct HNode *next;
} HNode;

typedef struct {
    HNode *head;
    HNode *tail;     /* O(1) append */
    int    count;
} History;

void history_init(History *h);
int  history_add(History *h, const Request *r);   /* 1 ok, 0 no memory */
int  history_contains_id(const History *h, const char *id);
void history_print(const History *h);
void history_free(History *h);

#endif
