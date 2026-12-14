/*
 * dispatch.c - control-centre operations: register, dispatch with vehicle
 * selection, aging, simulation clock and the pending-request display.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"

int app_init(App *app, PQKind kind, int capacity, int load_fleet)
{
    app->pq = pq_create(kind, capacity);
    if (app->pq == NULL) return 0;
    history_init(&app->hist);
    fleet_init(&app->fleet);
    app->clock = 0;
    app->next_seq = 1;
    app->eof = 0;
    if (load_fleet) fleet_load_defaults(&app->fleet);
    return 1;
}

void app_free(App *app)
{
    pq_destroy(app->pq);
    app->pq = NULL;
    history_free(&app->hist);
    fleet_free(&app->fleet);
}

static void print_request_details(const char *title, const Request *r)
{
    char t[16];
    format_sim_time(r->received, t, sizeof t);
    printf("  %s\n", title);
    printf("    Request ID : %s\n", r->id);
    printf("    Location   : %s  (grid %d,%d)\n", r->location, r->x, r->y);
    printf("    Category   : %s\n", category_name(r->category));
    printf("    Priority   : %s", severity_label(r->priority));
    if (r->priority != r->severity) printf("  (raised by aging from %s)", severity_label(r->severity));
    printf("\n    Needs      : %s\n", vehicle_type_name(category_vehicle(r->category)));
    printf("    Received   : %s  (arrival #%lu)\n", t, r->seq);
}

int app_add_request(App *app, const char *id_in, const char *loc, int cat,
                    int x, int y, int verbose)
{
    char id[ID_MAX];
    Request r;
    PQStatus st;
    VehicleType vt;

    if (pq_is_full(app->pq)) {
        printf("[OVERFLOW] Pending queue is full (%d/%d). Dispatch a request first.\n",
               pq_size(app->pq), pq_capacity(app->pq));
        return 0;
    }
    if (validate_id(id_in)) { printf("[INVALID] %s\n", validate_id(id_in)); return 0; }
    strcpy(id, id_in);
    normalize_id(id);
    if (pq_contains_id(app->pq, id) || history_contains_id(&app->hist, id)) {
        printf("[INVALID] Request ID '%s' already exists. IDs must be unique.\n", id);
        return 0;
    }
    if (!request_init(&r, id, loc, cat, x, y, app->next_seq, app->clock)) {
        printf("[INVALID] Request data rejected.\n");
        return 0;
    }
    st = pq_insert(app->pq, &r);
    if (st != PQ_OK) {
        printf("[ERROR] Could not queue request: %s.\n", pq_status_str(st));
        return 0;
    }
    app->next_seq++;
    if (verbose) {
        vt = category_vehicle(r.category);
        printf("[OK] Request queued (%d/%d pending).\n", pq_size(app->pq), pq_capacity(app->pq));
        print_request_details("Assigned priority:", &r);
        printf("    Free %s units right now: %d\n", vehicle_type_name(vt),
               fleet_available_count(&app->fleet, vt));
    }
    return 1;
}

/*
 * Dispatch: take requests from the top of the priority structure until one
 * has a free vehicle of the required type. Requests that had to be skipped
 * are put back unchanged, so they stay at the front of the queue.
 */
int app_dispatch(App *app)
{
    Request r, *skipped;
    Vehicle *v = NULL;
    int nskip = 0, dist = 0, i, found = 0;
    char eta[16], back[16];

    printf("\n--- Dispatch highest-priority request ---\n");
    if (pq_is_empty(app->pq)) {
        printf("[UNDERFLOW] No pending requests - nothing to dispatch.\n");
        return 0;
    }
    skipped = (Request *)malloc((size_t)pq_size(app->pq) * sizeof *skipped);
    if (skipped == NULL) {
        printf("[ERROR] Out of memory.\n");
        return 0;
    }
    while (pq_extract(app->pq, &r) == PQ_OK) {
        v = fleet_nearest_available(&app->fleet, category_vehicle(r.category), r.x, r.y, &dist);
        if (v) { found = 1; break; }
        skipped[nskip++] = r;
    }
    for (i = 0; i < nskip; i++)
        if (pq_insert(app->pq, &skipped[i]) != PQ_OK)
            printf("[ERROR] Could not return request %s to the queue.\n", skipped[i].id);

    if (nskip > 0) {
        printf("[WAITING] %d higher-priority request(s) stay first in the queue - no free unit:\n", nskip);
        for (i = 0; i < nskip; i++)
            printf("    %-12s %-11s needs %s\n", skipped[i].id,
                   severity_label(skipped[i].priority),
                   vehicle_type_name(category_vehicle(skipped[i].category)));
    }
    free(skipped);
    if (!found) {
        printf("[NO VEHICLE] No suitable vehicle is free for any pending request.\n");
        printf("             Advance the clock (option 8) or add a vehicle (option 7).\n");
        return 0;
    }

    r.dispatched = app->clock;
    strcpy(r.vehicle, v->id);
    r.distance = dist;
    fleet_assign(v, &r, app->clock, dist);
    format_sim_time(app->clock + dist / KM_PER_MIN, eta, sizeof eta);
    format_sim_time(v->busy_until, back, sizeof back);

    print_request_details("DISPATCHED:", &r);
    printf("    Vehicle    : %s (%s), nearest free unit, %d km away\n",
           v->id, vehicle_type_name(v->type), dist);
    printf("    Arrives    : %s   back in service: %s\n", eta, back);
    if (!history_add(&app->hist, &r))
        printf("[WARNING] Out of memory: dispatched but not logged in history.\n");
    printf("  Remaining pending requests: %d\n", pq_size(app->pq));
    return 1;
}

void app_peek(const App *app)
{
    Request r;
    Vehicle *v;
    int dist = 0;
    printf("\n--- Next request in the queue ---\n");
    if (pq_peek(app->pq, &r) == PQ_EMPTY) {
        printf("[INFO] No pending requests.\n");
        return;
    }
    print_request_details("Top of queue:", &r);
    v = fleet_nearest_available((Fleet *)&app->fleet, category_vehicle(r.category), r.x, r.y, &dist);
    if (v) printf("    Would send : %s, %d km away\n", v->id, dist);
    else   printf("    Would send : none free - it will wait; a lower request may go first\n");
}

void app_display_pending(const App *app)
{
    int n = pq_size(app->pq), i;
    Request *buf;
    char now[16], pri[32], pos[16];

    if (n == 0) {
        printf("\n[INFO] No pending requests.\n");
        return;
    }
    buf = (Request *)malloc((size_t)n * sizeof *buf);
    if (buf == NULL || pq_snapshot(app->pq, buf, n) != n) {
        printf("[ERROR] Not enough memory to list pending requests.\n");
        free(buf);
        return;
    }
    qsort(buf, (size_t)n, sizeof *buf, request_cmp_qsort);   /* sort a COPY */
    format_sim_time(app->clock, now, sizeof now);
    printf("\n------------------------ PENDING REQUESTS (%d/%d) in priority order at %s "
           "------------------------\n", n, pq_capacity(app->pq), now);
    printf("%-4s %-12s %-20s %-12s %-34s %-18s %-9s %s\n", "Rank", "ID", "Priority",
           "Needs", "Category", "Location", "(x,y)", "Wait(min)");
    for (i = 0; i < n; i++) {
        const Request *r = &buf[i];
        if (r->priority != r->severity)
            snprintf(pri, sizeof pri, "%s (aged)", severity_label(r->priority));
        else
            snprintf(pri, sizeof pri, "%s", severity_label(r->priority));
        snprintf(pos, sizeof pos, "(%d,%d)", r->x, r->y);
        printf("%-4d %-12s %-20s %-12s %-34s %-18.18s %-9s %ld\n", i + 1, r->id, pri,
               vehicle_type_name(category_vehicle(r->category)), category_name(r->category),
               r->location, pos, app->clock - r->received);
    }
    free(buf);
}

typedef struct {
    long now;
    int  changed;
    int  verbose;
} AgingCtx;

static void age_one(Request *r, void *p)
{
    AgingCtx *c = (AgingCtx *)p;
    int np = request_effective_priority(r, c->now);
    if (np != r->priority) {
        if (c->verbose)
            printf("  [AGING] %s has waited %ld min: priority %s -> %s\n", r->id,
                   c->now - r->received, severity_label(r->priority), severity_label(np));
        r->priority = np;
        c->changed++;
    }
}

int app_apply_aging(App *app, int verbose)
{
    AgingCtx ctx;
    PQStatus st;
    ctx.now = app->clock;
    ctx.changed = 0;
    ctx.verbose = verbose;
    st = pq_reprioritize(app->pq, age_one, &ctx);
    if (st != PQ_OK) {
        printf("[ERROR] Aging skipped: %s.\n", pq_status_str(st));
        return 0;
    }
    return ctx.changed;
}

void app_advance_clock(App *app, long minutes)
{
    char t[16];
    int freed, aged;
    app->clock += minutes;
    format_sim_time(app->clock, t, sizeof t);
    printf("\n--- Clock advanced by %ld min. Time is now %s ---\n", minutes, t);
    freed = fleet_release_completed(&app->fleet, app->clock, 1);
    aged = app_apply_aging(app, 1);
    if (freed == 0 && aged == 0)
        printf("  No vehicles finished and no priorities changed.\n");
}

void app_load_samples(App *app)
{
    static const struct { const char *id, *loc; int cat, x, y; } S[] = {
        { "R101", "MG Road, Sector 4",       CAT_MINOR_ACCIDENT,         62, 30 },
        { "R102", "City Hospital Road",      CAT_CARDIAC_ARREST,         25, 18 },
        { "R103", "Old Market Lane",         CAT_BUILDING_FIRE,          45, 58 },
        { "R104", "Riverside Park",          CAT_ANIMAL_RESCUE,          10, 90 },
        { "R105", "Highway NH-48, km 12",    CAT_MAJOR_ACCIDENT,         88, 75 },
        { "R106", "Green Towers, Flat 7B",   CAT_STRUCTURE_FIRE_TRAPPED, 55, 45 },
        { "R107", "Station Square",          CAT_VIOLENT_CRIME,          38, 42 },
        { "R108", "Industrial Area Phase 2", CAT_HAZMAT,                 70, 85 }
    };
    int i, added = 0, total = (int)(sizeof S / sizeof S[0]);

    printf("\n--- Loading %d sample requests ---\n", total);
    for (i = 0; i < total; i++) {
        if (pq_is_full(app->pq)) {
            printf("[OVERFLOW] Queue full after %d sample(s); remaining samples skipped.\n", added);
            break;
        }
        if (app_add_request(app, S[i].id, S[i].loc, S[i].cat, S[i].x, S[i].y, 0))
            added++;
    }
    printf("[OK] %d sample request(s) added. Pending: %d/%d\n",
           added, pq_size(app->pq), pq_capacity(app->pq));
}
