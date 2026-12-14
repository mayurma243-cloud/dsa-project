/*
 * app.h - the complete state of the control centre and its operations.
 */
#ifndef APP_H
#define APP_H

#include "pqueue.h"
#include "history.h"
#include "vehicle.h"

#define DEFAULT_DATA_FILE "dispatch_data.txt"

typedef struct {
    PQueue       *pq;        /* pending requests (priority structure) */
    History       hist;      /* dispatched requests (linked list)     */
    Fleet         fleet;     /* vehicles (dynamic array)              */
    long          clock;     /* simulation time in minutes            */
    unsigned long next_seq;  /* next arrival number                   */
    int           eof;       /* console input exhausted               */
} App;

/* app lifecycle (dispatch.c) */
int  app_init(App *app, PQKind kind, int capacity, int load_fleet);
void app_free(App *app);

/* operations (dispatch.c) */
int  app_add_request(App *app, const char *id, const char *loc, int cat,
                     int x, int y, int verbose);
int  app_dispatch(App *app);
void app_peek(const App *app);
void app_display_pending(const App *app);
int  app_apply_aging(App *app, int verbose);
void app_advance_clock(App *app, long minutes);
void app_load_samples(App *app);

/* persistence (storage.c) */
int  storage_save(const App *app, const char *path);
int  storage_load(App *app, const char *path);

#endif
