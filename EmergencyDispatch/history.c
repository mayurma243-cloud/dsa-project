/*
 * history.c - linked-list dispatch log.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "history.h"

void history_init(History *h)
{
    h->head = h->tail = NULL;
    h->count = 0;
}

int history_add(History *h, const Request *r)
{
    HNode *n = (HNode *)malloc(sizeof *n);
    if (n == NULL) return 0;
    n->req = *r;
    n->next = NULL;
    if (h->tail) h->tail->next = n;
    else         h->head = n;
    h->tail = n;
    h->count++;
    return 1;
}

int history_contains_id(const History *h, const char *id)
{
    const HNode *p;
    for (p = h->head; p; p = p->next)
        if (strcmp(p->req.id, id) == 0) return 1;
    return 0;
}

void history_print(const History *h)
{
    const HNode *p;
    int i = 1;
    char rec[16], dis[16], pos[16];

    if (h->count == 0) {
        printf("\n[INFO] Dispatch history is empty - no request has been dispatched yet.\n");
        return;
    }
    printf("\n------------------------------------------ DISPATCH HISTORY (%d) "
           "------------------------------------------\n", h->count);
    printf("%-4s %-12s %-11s %-34s %-18s %-9s %-9s %-9s %-5s %-9s %s\n", "#", "ID", "Priority",
           "Category", "Location", "(x,y)", "Received", "Sent", "Wait", "Vehicle", "Km");
    for (p = h->head; p; p = p->next, i++) {
        format_sim_time(p->req.received, rec, sizeof rec);
        format_sim_time(p->req.dispatched, dis, sizeof dis);
        snprintf(pos, sizeof pos, "(%d,%d)", p->req.x, p->req.y);
        printf("%-4d %-12s %-11s %-34s %-18.18s %-9s %-9s %-9s %-5ld %-9s %d\n", i, p->req.id,
               severity_label(p->req.priority), category_name(p->req.category),
               p->req.location, pos, rec, dis,
               p->req.dispatched - p->req.received, p->req.vehicle, p->req.distance);
    }
    printf("(Times are simulated: D<day> HH:MM. Wait is in minutes.)\n");
}

void history_free(History *h)
{
    HNode *p = h->head;
    while (p) {
        HNode *next = p->next;
        free(p);
        p = next;
    }
    history_init(h);
}
