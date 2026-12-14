# Emergency Dispatch System — Complete Source Code

## 1. `app.h`

```c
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
```

## 2. `request.h`

```c
/*
 * request.h - Emergency request record, categories, the documented severity
 *             scale, vehicle-type mapping, aging rule and the priority rule.
 */
#ifndef REQUEST_H
#define REQUEST_H

#define ID_MAX  16      /* IDs: 1..15 characters + '\0'        */
#define LOC_MAX 64      /* location text: 1..63 characters      */

#define GRID_MIN 0      /* city map is a GRID_MAX x GRID_MAX km grid */
#define GRID_MAX 100

#define AGING_INTERVAL 15   /* every 15 min waited -> priority +1        */
#define AGING_CAP      4    /* aging never lifts above 4-SEVERE, so it can
                               never overtake a CRITICAL request           */
#define SHIFT_START_MIN (8 * 60)   /* simulation minute 0 = Day 1, 08:00   */

typedef enum {
    SEV_LOW = 1, SEV_MODERATE, SEV_SERIOUS, SEV_SEVERE, SEV_CRITICAL
} Severity;

typedef enum {
    VT_AMBULANCE = 1, VT_FIRE, VT_POLICE, VT_COUNT = VT_POLICE
} VehicleType;

typedef enum {
    CAT_CARDIAC_ARREST = 1,      /* 5 CRITICAL - ambulance   */
    CAT_STRUCTURE_FIRE_TRAPPED,  /* 5 CRITICAL - fire engine */
    CAT_MAJOR_ACCIDENT,          /* 4 SEVERE   - ambulance   */
    CAT_HAZMAT,                  /* 4 SEVERE   - fire engine */
    CAT_SEVERE_MEDICAL,          /* 4 SEVERE   - ambulance   */
    CAT_BUILDING_FIRE,           /* 3 SERIOUS  - fire engine */
    CAT_VIOLENT_CRIME,           /* 3 SERIOUS  - police      */
    CAT_MINOR_ACCIDENT,          /* 2 MODERATE - police      */
    CAT_SMALL_FIRE,              /* 2 MODERATE - fire engine */
    CAT_NON_URGENT_MEDICAL,      /* 1 LOW      - ambulance   */
    CAT_ANIMAL_RESCUE,           /* 1 LOW      - fire engine */
    CAT_COUNT = CAT_ANIMAL_RESCUE
} Category;

typedef struct {
    char          id[ID_MAX];
    char          location[LOC_MAX];
    Category      category;
    int           severity;      /* base severity, fixed by category        */
    int           priority;      /* effective priority = severity + aging    */
    int           x, y;          /* incident position on the city grid       */
    unsigned long seq;           /* arrival number: tie-breaker (FIFO)       */
    long          received;      /* simulation minute                        */
    long          dispatched;    /* simulation minute, -1 while pending      */
    char          vehicle[ID_MAX]; /* assigned unit ("" while pending)       */
    int           distance;      /* km driven by the unit                    */
} Request;

/* Category / severity / vehicle lookup */
int         category_valid(int c);
const char *category_name(Category c);
int         category_severity(Category c);
VehicleType category_vehicle(Category c);
const char *severity_label(int sev);
int         vehicle_type_valid(int t);
const char *vehicle_type_name(VehicleType t);
void        print_category_menu(void);
void        print_severity_scale(void);

/* Validation: NULL if valid, otherwise an error message */
const char *validate_id(const char *id);
const char *validate_location(const char *loc);
const char *validate_coord(int v);
void        normalize_id(char *id);

/* Build a pending request; 1 on success, 0 if any field is invalid. */
int request_init(Request *r, const char *id, const char *loc, int category,
                 int x, int y, unsigned long seq, long now);

/* Aging: priority the request should have at simulation time 'now'. */
int request_effective_priority(const Request *r, long now);

/*
 * THE priority rule, used by every structure:
 *   a before b  iff  a.priority > b.priority, or
 *                    equal priority and a.seq < b.seq (first come, first served)
 */
int request_before(const Request *a, const Request *b);
int request_cmp_qsort(const void *a, const void *b);

/* Helpers */
int  grid_distance(int x1, int y1, int x2, int y2);   /* city blocks (km) */
void format_sim_time(long minute, char *buf, unsigned long size);

#endif
```

## 3. `vehicle.h`

```c
/*
 * vehicle.h - emergency vehicle fleet stored in a dynamic array.
 *
 * A dynamic array suits the fleet: it is small (<= MAX_VEHICLES), units are
 * added but never removed during a shift, and dispatch needs a full scan to
 * find the nearest free unit of the right type anyway (O(V)).
 */
#ifndef VEHICLE_H
#define VEHICLE_H

#include "request.h"

#define MAX_VEHICLES  50
#define ON_SCENE_MIN  20   /* minutes spent at the incident        */
#define KM_PER_MIN    1    /* 60 km/h average urban response speed */

typedef enum { VS_AVAILABLE = 0, VS_BUSY = 1 } VehicleStatus;

typedef struct {
    char          id[ID_MAX];
    VehicleType   type;
    int           x, y;            /* current position                  */
    VehicleStatus status;
    long          busy_until;      /* minute the job finishes (if busy) */
    char          request[ID_MAX]; /* request being served ("" if free) */
    int           dest_x, dest_y;  /* incident position (if busy)       */
} Vehicle;

typedef struct {
    Vehicle *v;
    int      count;
    int      cap;
} Fleet;

typedef enum { FL_OK = 0, FL_FULL, FL_NOMEM, FL_DUP, FL_INVALID } FleetStatus;

void        fleet_init(Fleet *f);
void        fleet_free(Fleet *f);
FleetStatus fleet_add(Fleet *f, const char *id, int type, int x, int y);
const char *fleet_status_str(FleetStatus s);
int         fleet_load_defaults(Fleet *f);
Vehicle    *fleet_find(Fleet *f, const char *id);
Vehicle    *fleet_nearest_available(Fleet *f, VehicleType type, int x, int y, int *dist);
int         fleet_available_count(const Fleet *f, VehicleType type);
void        fleet_assign(Vehicle *v, const Request *r, long now, int dist);
int         fleet_release_completed(Fleet *f, long now, int verbose);
void        fleet_print(const Fleet *f, long now);

#endif
```

## 4. `pqueue.h`

```c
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
```

## 5. `pq_internal.h`

```c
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
```

## 6. `history.h`

```c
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
```

## 7. `input.h`

```c
/*
 * input.h - safe line-based console input (no scanf pitfalls).
 */
#ifndef INPUT_H
#define INPUT_H

#include <stddef.h>

#define INPUT_BUF 256

typedef enum {
    INPUT_OK = 0,
    INPUT_EOF,        /* end of input stream                     */
    INPUT_TOO_LONG,   /* line longer than buffer; rest discarded */
    INPUT_INVALID     /* not a valid integer / out of range      */
} InputStatus;

void        trim(char *s);
InputStatus read_line(const char *prompt, char *buf, size_t size);
InputStatus read_int(const char *prompt, int *out);

#endif
```

## 8. `benchmark.h`

```c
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
```

## 9. `main.c`

```c
/*
 * main.c - Emergency Vehicle Dispatch Management System (menu-driven).
 *
 * Usage: ./dispatch [capacity]
 *   capacity = maximum number of pending requests (1..100000, default 100).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "app.h"
#include "input.h"
#include "benchmark.h"

#define DEFAULT_CAPACITY 100
#define MAX_CAPACITY     100000
#define MAX_ADVANCE      1440       /* at most one day per clock step */

/* Read an integer in [lo, hi]. Returns 1 ok, 0 invalid (message shown), -1 EOF. */
static int ask_int(App *app, const char *prompt, int lo, int hi, int *out)
{
    InputStatus st = read_int(prompt, out);
    if (st == INPUT_EOF) { app->eof = 1; return -1; }
    if (st != INPUT_OK || *out < lo || *out > hi) {
        printf("[INVALID] Please enter a whole number from %d to %d.\n", lo, hi);
        return 0;
    }
    return 1;
}

/* Read a text line. Returns 1 ok, 0 too long (message shown), -1 EOF. */
static int ask_text(App *app, const char *prompt, char *buf, size_t size)
{
    InputStatus st = read_line(prompt, buf, size);
    if (st == INPUT_EOF) { app->eof = 1; return -1; }
    if (st == INPUT_TOO_LONG) { printf("[INVALID] Input line too long.\n"); return 0; }
    return 1;
}

static void register_request(App *app)
{
    char id[INPUT_BUF], loc[INPUT_BUF];
    const char *err;
    int cat, x, y;

    printf("\n--- Register new emergency request ---\n");
    if (pq_is_full(app->pq)) {
        printf("[OVERFLOW] Pending queue is full (%d/%d). Dispatch a request first.\n",
               pq_size(app->pq), pq_capacity(app->pq));
        return;
    }
    if (ask_text(app, "Request ID (1-15 chars: letters, digits, '-', '_'): ", id, sizeof id) != 1) return;
    if ((err = validate_id(id)) != NULL) { printf("[INVALID] %s\n", err); return; }
    normalize_id(id);
    if (pq_contains_id(app->pq, id) || history_contains_id(&app->hist, id)) {
        printf("[INVALID] Request ID '%s' already exists. IDs must be unique.\n", id);
        return;
    }
    if (ask_text(app, "Location (1-63 chars): ", loc, sizeof loc) != 1) return;
    if ((err = validate_location(loc)) != NULL) { printf("[INVALID] %s\n", err); return; }
    if (ask_int(app, "Grid X coordinate (0-100 km): ", GRID_MIN, GRID_MAX, &x) != 1) return;
    if (ask_int(app, "Grid Y coordinate (0-100 km): ", GRID_MIN, GRID_MAX, &y) != 1) return;
    print_category_menu();
    if (ask_int(app, "Emergency category number: ", 1, CAT_COUNT, &cat) != 1) return;
    app_add_request(app, id, loc, cat, x, y, 1);
}

static void add_vehicle(App *app)
{
    char id[INPUT_BUF];
    const char *err;
    int type, x, y;
    FleetStatus st;

    printf("\n--- Add vehicle to fleet ---\n");
    if (app->fleet.count >= MAX_VEHICLES) {
        printf("[OVERFLOW] Fleet is full (%d/%d vehicles).\n", app->fleet.count, MAX_VEHICLES);
        return;
    }
    if (ask_text(app, "Vehicle ID (e.g. AMB-3): ", id, sizeof id) != 1) return;
    if ((err = validate_id(id)) != NULL) { printf("[INVALID] %s\n", err); return; }
    normalize_id(id);
    if (fleet_find(&app->fleet, id)) {
        printf("[INVALID] Vehicle '%s' already exists. Vehicle IDs must be unique.\n", id);
        return;
    }
    printf("  Vehicle types: 1. Ambulance   2. Fire engine   3. Police car\n");
    if (ask_int(app, "Type: ", 1, VT_COUNT, &type) != 1) return;
    if (ask_int(app, "Station X coordinate (0-100 km): ", GRID_MIN, GRID_MAX, &x) != 1) return;
    if (ask_int(app, "Station Y coordinate (0-100 km): ", GRID_MIN, GRID_MAX, &y) != 1) return;
    st = fleet_add(&app->fleet, id, type, x, y);
    if (st == FL_OK) {
        printf("[OK] %s (%s) added at (%d,%d). Fleet: %d/%d\n", id,
               vehicle_type_name((VehicleType)type), x, y, app->fleet.count, MAX_VEHICLES);
    } else {
        printf("[INVALID] %s.\n", fleet_status_str(st));
    }
}

static void advance_clock(App *app)
{
    int m;
    char t[16];
    format_sim_time(app->clock, t, sizeof t);
    printf("\nCurrent simulated time: %s\n", t);
    if (ask_int(app, "Advance the clock by how many minutes (1-1440)? ", 1, MAX_ADVANCE, &m) != 1) return;
    app_advance_clock(app, m);
}

static void file_menu(App *app, int save)
{
    char path[INPUT_BUF];
    printf("\n--- %s data ---\n", save ? "Save" : "Load");
    if (ask_text(app, "File name [" DEFAULT_DATA_FILE "]: ", path, sizeof path) != 1) return;
    if (path[0] == '\0') strcpy(path, DEFAULT_DATA_FILE);
    if (save) storage_save(app, path);
    else      storage_load(app, path);
}

static void benchmark_menu(App *app)
{
    int n;
    print_structure_comparison();
    if (ask_int(app, "Number of random requests for benchmark (1-500000): ",
                BENCH_MIN, BENCH_MAX, &n) != 1) return;
    run_benchmark(n);
}

static void print_menu(const App *app)
{
    char t[16];
    format_sim_time(app->clock, t, sizeof t);
    printf("\n================================================================\n");
    printf("   EMERGENCY VEHICLE DISPATCH - CITY CONTROL CENTRE\n");
    printf("   Time %s | %s | Pending %d/%d | Fleet %d\n", t,
           pq_kind(app->pq) == PQ_BINARY_HEAP ? "Binary heap" : "Leftist tree",
           pq_size(app->pq), pq_capacity(app->pq), app->fleet.count);
    printf("================================================================\n");
    printf("   1. Register new emergency request\n");
    printf("   2. Dispatch highest-priority request\n");
    printf("   3. View next request (peek)\n");
    printf("   4. Display pending requests\n");
    printf("   5. Display dispatch history\n");
    printf("   6. Display vehicle fleet\n");
    printf("   7. Add vehicle to fleet\n");
    printf("   8. Advance simulation clock\n");
    printf("   9. Save data to file\n");
    printf("  10. Load data from file\n");
    printf("  11. Show severity scale and rules\n");
    printf("  12. Compare heap vs leftist tree (benchmark)\n");
    printf("  13. Load sample requests\n");
    printf("   0. Exit\n");
}

static int parse_capacity(int argc, char **argv, int *cap)
{
    char *end;
    long v;
    if (argc < 2) { *cap = DEFAULT_CAPACITY; return 1; }
    if (argc > 2) return 0;
    errno = 0;
    v = strtol(argv[1], &end, 10);
    if (errno || *end != '\0' || end == argv[1] || v < 1 || v > MAX_CAPACITY) return 0;
    *cap = (int)v;
    return 1;
}

static int choose_structure(PQKind *kind)
{
    int choice;
    InputStatus st;
    for (;;) {
        printf("\nSelect priority structure:\n");
        printf("  1. Binary heap priority queue (recommended)\n");
        printf("  2. Leftist tree\n");
        st = read_int("Choice: ", &choice);
        if (st == INPUT_EOF) return 0;
        if (st == INPUT_OK && (choice == 1 || choice == 2)) {
            *kind = (PQKind)choice;
            return 1;
        }
        printf("[INVALID] Please enter 1 or 2.\n");
    }
}

int main(int argc, char **argv)
{
    App app;
    PQKind kind;
    int capacity, choice, running = 1;
    InputStatus st;

    if (!parse_capacity(argc, argv, &capacity)) {
        fprintf(stderr, "Usage: %s [capacity]   (capacity: 1..%d, default %d)\n",
                argv[0], MAX_CAPACITY, DEFAULT_CAPACITY);
        return EXIT_FAILURE;
    }
    if (!choose_structure(&kind)) {
        printf("\nNo input. Exiting.\n");
        return EXIT_SUCCESS;
    }
    if (!app_init(&app, kind, capacity, 1)) {
        fprintf(stderr, "[FATAL] Could not allocate the priority queue.\n");
        return EXIT_FAILURE;
    }
    printf("[OK] Using %s, capacity %d. Default fleet of %d vehicles on duty.\n",
           pq_kind_name(kind), capacity, app.fleet.count);

    while (running && !app.eof) {
        print_menu(&app);
        st = read_int("Enter choice: ", &choice);
        if (st == INPUT_EOF) break;
        if (st != INPUT_OK) { printf("[INVALID] Enter a number from the menu.\n"); continue; }
        switch (choice) {
        case 1:  register_request(&app);                 break;
        case 2:  app_dispatch(&app);                     break;
        case 3:  app_peek(&app);                         break;
        case 4:  app_display_pending(&app);              break;
        case 5:  history_print(&app.hist);               break;
        case 6:  fleet_print(&app.fleet, app.clock);     break;
        case 7:  add_vehicle(&app);                      break;
        case 8:  advance_clock(&app);                    break;
        case 9:  file_menu(&app, 1);                     break;
        case 10: file_menu(&app, 0);                     break;
        case 11: print_severity_scale();                 break;
        case 12: benchmark_menu(&app);                   break;
        case 13: app_load_samples(&app);                 break;
        case 0:  running = 0;                            break;
        default: printf("[INVALID] Option %d does not exist. Choose 0-13.\n", choice);
        }
    }
    if (running) printf("\n[INFO] End of input reached.\n");
    printf("Shutting down: %d request(s) pending, %d dispatched. (Unsaved changes are lost.)\n",
           pq_size(app.pq), app.hist.count);
    app_free(&app);
    printf("All memory released. Goodbye.\n");
    return EXIT_SUCCESS;
}
```

## 10. `request.c`

```c
/*
 * request.c - severity scale, vehicle mapping, validation, aging and the
 *             single priority rule.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "request.h"

typedef struct {
    const char *name;
    int         severity;
    VehicleType vehicle;
} CategoryInfo;

/* Documented severity scale: index = Category value. */
static const CategoryInfo CATEGORY_TABLE[CAT_COUNT + 1] = {
    { "(invalid)",                         0,            0            },
    { "Cardiac arrest / not breathing",    SEV_CRITICAL, VT_AMBULANCE },
    { "Structure fire, persons trapped",   SEV_CRITICAL, VT_FIRE      },
    { "Major road accident with injuries", SEV_SEVERE,   VT_AMBULANCE },
    { "Hazardous material leak",           SEV_SEVERE,   VT_FIRE      },
    { "Severe bleeding / breathing diff.", SEV_SEVERE,   VT_AMBULANCE },
    { "Building fire, nobody trapped",     SEV_SERIOUS,  VT_FIRE      },
    { "Violent crime in progress",         SEV_SERIOUS,  VT_POLICE    },
    { "Minor road accident, no injuries",  SEV_MODERATE, VT_POLICE    },
    { "Small outdoor fire",                SEV_MODERATE, VT_FIRE      },
    { "Non-urgent medical / minor injury", SEV_LOW,      VT_AMBULANCE },
    { "Animal rescue",                     SEV_LOW,      VT_FIRE      }
};

static const char *SEVERITY_NAMES[] = {
    "?", "1-LOW", "2-MODERATE", "3-SERIOUS", "4-SEVERE", "5-CRITICAL"
};

static const char *SEVERITY_MEANING[] = {
    "",
    "No immediate risk to life or property; respond when free",
    "Limited risk; contained incident, respond after higher levels",
    "Risk of escalation or injury; respond promptly",
    "Serious threat to life/health; respond urgently",
    "Immediate threat to life; respond at once"
};

static const char *VEHICLE_NAMES[] = { "?", "Ambulance", "Fire engine", "Police car" };

int category_valid(int c) { return c >= 1 && c <= CAT_COUNT; }

const char *category_name(Category c)
{
    return category_valid((int)c) ? CATEGORY_TABLE[c].name : CATEGORY_TABLE[0].name;
}

int category_severity(Category c)
{
    return category_valid((int)c) ? CATEGORY_TABLE[c].severity : 0;
}

VehicleType category_vehicle(Category c)
{
    return category_valid((int)c) ? CATEGORY_TABLE[c].vehicle : (VehicleType)0;
}

const char *severity_label(int sev)
{
    return (sev >= SEV_LOW && sev <= SEV_CRITICAL) ? SEVERITY_NAMES[sev] : SEVERITY_NAMES[0];
}

int vehicle_type_valid(int t) { return t >= 1 && t <= VT_COUNT; }

const char *vehicle_type_name(VehicleType t)
{
    return vehicle_type_valid((int)t) ? VEHICLE_NAMES[t] : VEHICLE_NAMES[0];
}

void print_category_menu(void)
{
    int c;
    printf("  Emergency categories:\n");
    for (c = 1; c <= CAT_COUNT; c++)
        printf("   %2d. %-34s [%-10s] needs %s\n", c, CATEGORY_TABLE[c].name,
               SEVERITY_NAMES[CATEGORY_TABLE[c].severity],
               VEHICLE_NAMES[CATEGORY_TABLE[c].vehicle]);
}

void print_severity_scale(void)
{
    int s, c;
    printf("\n================== DOCUMENTED SEVERITY SCALE & RULES ==================\n");
    for (s = SEV_CRITICAL; s >= SEV_LOW; s--) {
        printf("%-11s %s\n", SEVERITY_NAMES[s], SEVERITY_MEANING[s]);
        for (c = 1; c <= CAT_COUNT; c++)
            if (CATEGORY_TABLE[c].severity == s)
                printf("              - (%2d) %-34s -> %s\n", c, CATEGORY_TABLE[c].name,
                       VEHICLE_NAMES[CATEGORY_TABLE[c].vehicle]);
    }
    printf("\nPRIORITY RULE\n");
    printf("  1. Higher priority is dispatched first.\n");
    printf("  2. Equal priority: earlier arrival first (first come, first served).\n");
    printf("  3. Priority starts at the category's severity; operators cannot type it.\n");
    printf("AGING RULE (prevents starvation)\n");
    printf("  Every %d minutes a request waits, its priority rises by 1, up to\n", AGING_INTERVAL);
    printf("  %s. Aging can never lift a request to CRITICAL, so life-threatening\n",
           SEVERITY_NAMES[AGING_CAP]);
    printf("  calls are always served before aged ones.\n");
    printf("VEHICLE RULE\n");
    printf("  The highest-priority request that has a free vehicle of the required\n");
    printf("  type is served, using the NEAREST such vehicle (city-block distance).\n");
    printf("  Higher requests with no free vehicle stay at the front of the queue.\n");
    printf("  Vehicles drive at 60 km/h (1 km per minute) and spend 20 minutes on\n");
    printf("  scene, then become available again at the incident location.\n");
    printf("=======================================================================\n");
}

const char *validate_id(const char *id)
{
    size_t i, len;
    if (id == NULL || (len = strlen(id)) == 0)
        return "ID must not be empty.";
    if (len >= ID_MAX)
        return "ID is too long (maximum 15 characters).";
    for (i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)id[i];
        if (!isalnum(ch) && ch != '-' && ch != '_')
            return "ID may contain only letters, digits, '-' and '_'.";
    }
    return NULL;
}

const char *validate_location(const char *loc)
{
    size_t i, len;
    int has_text = 0;
    if (loc == NULL || (len = strlen(loc)) == 0)
        return "Location must not be empty.";
    if (len >= LOC_MAX)
        return "Location is too long (maximum 63 characters).";
    for (i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)loc[i];
        if (!isprint(ch))
            return "Location contains non-printable characters.";
        if (ch == '|')
            return "Location may not contain the '|' character.";
        if (!isspace(ch))
            has_text = 1;
    }
    return has_text ? NULL : "Location must not be blank.";
}

const char *validate_coord(int v)
{
    return (v >= GRID_MIN && v <= GRID_MAX) ? NULL
           : "Coordinate must be between 0 and 100.";
}

void normalize_id(char *id)
{
    for (; *id; id++)
        *id = (char)toupper((unsigned char)*id);
}

int request_init(Request *r, const char *id, const char *loc, int category,
                 int x, int y, unsigned long seq, long now)
{
    if (r == NULL || validate_id(id) || validate_location(loc) ||
        !category_valid(category) || validate_coord(x) || validate_coord(y))
        return 0;
    memset(r, 0, sizeof *r);
    strcpy(r->id, id);
    normalize_id(r->id);
    strcpy(r->location, loc);
    r->category   = (Category)category;
    r->severity   = category_severity((Category)category);
    r->priority   = r->severity;
    r->x          = x;
    r->y          = y;
    r->seq        = seq;
    r->received   = now;
    r->dispatched = -1;
    r->vehicle[0] = '\0';
    r->distance   = 0;
    return 1;
}

int request_effective_priority(const Request *r, long now)
{
    long waited = now - r->received, bonus;
    if (r->severity >= AGING_CAP || waited <= 0)
        return r->severity;
    bonus = waited / AGING_INTERVAL;
    if (bonus > AGING_CAP - r->severity)
        bonus = AGING_CAP - r->severity;
    return r->severity + (int)bonus;
}

int request_before(const Request *a, const Request *b)
{
    if (a->priority != b->priority)
        return a->priority > b->priority;
    return a->seq < b->seq;
}

int request_cmp_qsort(const void *pa, const void *pb)
{
    const Request *a = (const Request *)pa, *b = (const Request *)pb;
    if (request_before(a, b)) return -1;
    if (request_before(b, a)) return 1;
    return 0;
}

int grid_distance(int x1, int y1, int x2, int y2)
{
    return abs(x1 - x2) + abs(y1 - y2);
}

void format_sim_time(long minute, char *buf, unsigned long size)
{
    long t = SHIFT_START_MIN + (minute < 0 ? 0 : minute);
    snprintf(buf, (size_t)size, "D%ld %02ld:%02ld", t / 1440 + 1, (t % 1440) / 60, t % 60);
}
```

## 11. `vehicle.c`

```c
/*
 * vehicle.c - fleet management: add units, find the nearest free unit,
 *             assign jobs and release units when their job is finished.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vehicle.h"

void fleet_init(Fleet *f)
{
    f->v = NULL;
    f->count = 0;
    f->cap = 0;
}

void fleet_free(Fleet *f)
{
    free(f->v);
    fleet_init(f);
}

Vehicle *fleet_find(Fleet *f, const char *id)
{
    int i;
    for (i = 0; i < f->count; i++)
        if (strcmp(f->v[i].id, id) == 0) return &f->v[i];
    return NULL;
}

FleetStatus fleet_add(Fleet *f, const char *id_in, int type, int x, int y)
{
    char id[ID_MAX];
    Vehicle *v;

    if (validate_id(id_in) || !vehicle_type_valid(type) || validate_coord(x) || validate_coord(y))
        return FL_INVALID;
    strcpy(id, id_in);
    normalize_id(id);
    if (fleet_find(f, id)) return FL_DUP;
    if (f->count >= MAX_VEHICLES) return FL_FULL;
    if (f->count == f->cap) {
        int nc = f->cap ? f->cap * 2 : 4;
        Vehicle *tmp = (Vehicle *)realloc(f->v, (size_t)nc * sizeof *tmp);
        if (tmp == NULL) return FL_NOMEM;
        f->v = tmp;
        f->cap = nc;
    }
    v = &f->v[f->count++];
    memset(v, 0, sizeof *v);
    strcpy(v->id, id);
    v->type = (VehicleType)type;
    v->x = x;
    v->y = y;
    v->status = VS_AVAILABLE;
    v->busy_until = 0;
    return FL_OK;
}

const char *fleet_status_str(FleetStatus s)
{
    switch (s) {
    case FL_OK:      return "OK";
    case FL_FULL:    return "OVERFLOW - fleet is at its maximum size";
    case FL_NOMEM:   return "Out of memory";
    case FL_DUP:     return "A vehicle with this ID already exists";
    case FL_INVALID: return "Invalid vehicle data";
    }
    return "Unknown";
}

int fleet_load_defaults(Fleet *f)
{
    static const struct { const char *id; int type, x, y; } D[] = {
        { "AMB-1",  VT_AMBULANCE, 20, 20 },
        { "AMB-2",  VT_AMBULANCE, 75, 70 },
        { "FIRE-1", VT_FIRE,      50, 50 },
        { "FIRE-2", VT_FIRE,      15, 80 },
        { "POL-1",  VT_POLICE,    70, 25 },
        { "POL-2",  VT_POLICE,    35, 40 }
    };
    int i, ok = 0;
    for (i = 0; i < (int)(sizeof D / sizeof D[0]); i++)
        if (fleet_add(f, D[i].id, D[i].type, D[i].x, D[i].y) == FL_OK) ok++;
    return ok;
}

/* Linear scan: nearest available unit of 'type'; ties -> earlier in the fleet. */
Vehicle *fleet_nearest_available(Fleet *f, VehicleType type, int x, int y, int *dist)
{
    Vehicle *best = NULL;
    int i, d, bestd = 0;
    for (i = 0; i < f->count; i++) {
        Vehicle *v = &f->v[i];
        if (v->type != type || v->status != VS_AVAILABLE) continue;
        d = grid_distance(v->x, v->y, x, y);
        if (best == NULL || d < bestd) { best = v; bestd = d; }
    }
    if (best && dist) *dist = bestd;
    return best;
}

int fleet_available_count(const Fleet *f, VehicleType type)
{
    int i, n = 0;
    for (i = 0; i < f->count; i++)
        if (f->v[i].type == type && f->v[i].status == VS_AVAILABLE) n++;
    return n;
}

void fleet_assign(Vehicle *v, const Request *r, long now, int dist)
{
    v->status = VS_BUSY;
    v->busy_until = now + dist / KM_PER_MIN + ON_SCENE_MIN;
    strcpy(v->request, r->id);
    v->dest_x = r->x;
    v->dest_y = r->y;
}

int fleet_release_completed(Fleet *f, long now, int verbose)
{
    int i, n = 0;
    char t[16];
    for (i = 0; i < f->count; i++) {
        Vehicle *v = &f->v[i];
        if (v->status == VS_BUSY && v->busy_until <= now) {
            format_sim_time(v->busy_until, t, sizeof t);
            if (verbose)
                printf("  [FREE] %s finished job %s at %s; available at (%d,%d).\n",
                       v->id, v->request, t, v->dest_x, v->dest_y);
            v->status = VS_AVAILABLE;
            v->x = v->dest_x;
            v->y = v->dest_y;
            v->request[0] = '\0';
            n++;
        }
    }
    return n;
}

void fleet_print(const Fleet *f, long now)
{
    int i;
    char t[16];
    if (f->count == 0) {
        printf("\n[INFO] The fleet is empty. Add vehicles first.\n");
        return;
    }
    format_sim_time(now, t, sizeof t);
    printf("\n------------------ VEHICLE FLEET (%d/%d) at %s ------------------\n",
           f->count, MAX_VEHICLES, t);
    printf("%-10s %-12s %-10s %-10s %s\n", "ID", "Type", "Status", "Position", "Current job");
    for (i = 0; i < f->count; i++) {
        const Vehicle *v = &f->v[i];
        char pos[16];
        snprintf(pos, sizeof pos, "(%d,%d)", v->x, v->y);
        if (v->status == VS_BUSY) {
            format_sim_time(v->busy_until, t, sizeof t);
            printf("%-10s %-12s %-10s %-10s %s at (%d,%d), free at %s\n", v->id,
                   vehicle_type_name(v->type), "BUSY", pos, v->request, v->dest_x, v->dest_y, t);
        } else {
            printf("%-10s %-12s %-10s %-10s -\n", v->id, vehicle_type_name(v->type), "AVAILABLE", pos);
        }
    }
    printf("Available now: %d ambulance(s), %d fire engine(s), %d police car(s)\n",
           fleet_available_count(f, VT_AMBULANCE), fleet_available_count(f, VT_FIRE),
           fleet_available_count(f, VT_POLICE));
}
```

## 12. `dispatch.c`

```c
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
```

## 13. `pqueue.c`

```c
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
```

## 14. `heap.c`

```c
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
```

## 15. `leftist.c`

```c
/*
 * leftist.c - leftist tree (leftist max-heap) ordered by request_before().
 *
 * Every node stores its null-path length (npl): the length of the shortest
 * path to a missing child. Leftist property: npl(left) >= npl(right), so the
 * right spine has at most log2(n+1) nodes. Every operation is built on
 * merge(), which only walks the two right spines: O(log n).
 */
#include <stdlib.h>
#include "pq_internal.h"

struct LNode {
    Request       data;
    int           npl;
    struct LNode *left;
    struct LNode *right;
};

static int npl(const LNode *n) { return n ? n->npl : -1; }

LNode *lt_merge(LNode *a, LNode *b)
{
    LNode *tmp;
    if (a == NULL) return b;
    if (b == NULL) return a;
    if (request_before(&b->data, &a->data)) {  /* a must be the higher root */
        tmp = a; a = b; b = tmp;
    }
    a->right = lt_merge(a->right, b);          /* recursion depth O(log n) */
    if (npl(a->left) < npl(a->right)) {        /* restore leftist property */
        tmp = a->left; a->left = a->right; a->right = tmp;
    }
    a->npl = npl(a->right) + 1;
    return a;
}

PQStatus lt_insert(LNode **root, const Request *r)
{
    LNode *n = (LNode *)malloc(sizeof *n);
    if (n == NULL) return PQ_NOMEM;
    n->data = *r;
    n->npl = 0;
    n->left = n->right = NULL;
    *root = lt_merge(*root, n);
    return PQ_OK;
}

PQStatus lt_extract(LNode **root, Request *out)
{
    LNode *old = *root;
    if (old == NULL) return PQ_EMPTY;
    if (out) *out = old->data;
    *root = lt_merge(old->left, old->right);
    free(old);
    return PQ_OK;
}

const Request *lt_top(const LNode *root)
{
    return root ? &root->data : NULL;
}

/*
 * Iterative pre-order copy. The LEFT side of a leftist tree may be O(n) deep,
 * so recursion is avoided; an explicit stack of 'count' pointers is used.
 */
int lt_copy(const LNode *root, int count, Request *out, int max)
{
    const LNode **stack;
    int top = 0, n = 0;
    if (root == NULL || max <= 0) return 0;
    stack = (const LNode **)malloc((size_t)(count + 1) * sizeof *stack);
    if (stack == NULL) return -1;
    stack[top++] = root;
    while (top > 0 && n < max) {
        const LNode *cur = stack[--top];
        out[n++] = cur->data;
        if (cur->right) stack[top++] = cur->right;
        if (cur->left)  stack[top++] = cur->left;
    }
    free(stack);
    return n;
}

/* Free every node in O(n) time and O(1) extra space using right rotations. */
void lt_free(LNode *root)
{
    while (root) {
        if (root->left) {
            LNode *l = root->left;
            root->left = l->right;
            l->right = root;
            root = l;
        } else {
            LNode *r = root->right;
            free(root);
            root = r;
        }
    }
}

/*
 * Change every key, then rebuild in O(n): turn every node into a one-node
 * tree and merge them pairwise through a circular FIFO queue.
 * Memory is reserved first, so on failure nothing is changed.
 */
PQStatus lt_update_all(LNode **root, int count, PQUpdateFn fn, void *ctx)
{
    LNode **q;
    int head = 0, tail = 1, i, items;
    if (*root == NULL || count <= 0) return PQ_OK;
    q = (LNode **)malloc((size_t)count * sizeof *q);
    if (q == NULL) return PQ_NOMEM;

    q[0] = *root;                       /* breadth-first collection */
    while (head < tail) {
        LNode *n = q[head++];
        if (n->left)  q[tail++] = n->left;
        if (n->right) q[tail++] = n->right;
    }
    for (i = 0; i < tail; i++) {        /* detach and update every node */
        fn(&q[i]->data, ctx);
        q[i]->left = q[i]->right = NULL;
        q[i]->npl = 0;
    }
    items = tail;                       /* pairwise merge, queue is full */
    head = 0;
    tail = 0;
    while (items > 1) {
        LNode *a = q[head]; head = (head + 1) % count;
        LNode *b = q[head]; head = (head + 1) % count;
        q[tail] = lt_merge(a, b);  tail = (tail + 1) % count;
        items--;
    }
    *root = q[head];
    free(q);
    return PQ_OK;
}
```

## 16. `history.c`

```c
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
```

## 17. `input.c`

```c
/*
 * input.c - console input helpers built on fgets/strtol.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include "input.h"

void trim(char *s)
{
    char *start = s, *end;
    while (*start && isspace((unsigned char)*start)) start++;
    if (start != s) memmove(s, start, strlen(start) + 1);
    end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) end--;
    *end = '\0';
}

InputStatus read_line(const char *prompt, char *buf, size_t size)
{
    size_t len;
    int ch;

    if (prompt) { printf("%s", prompt); fflush(stdout); }
    if (fgets(buf, (int)size, stdin) == NULL) return INPUT_EOF;

    len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[len - 1] = '\0';
    } else if (!feof(stdin)) {
        /* line did not fit: discard the remainder so it is not read as the next answer */
        while ((ch = getchar()) != '\n' && ch != EOF)
            ;
        buf[0] = '\0';
        return INPUT_TOO_LONG;
    }
    trim(buf);
    return INPUT_OK;
}

InputStatus read_int(const char *prompt, int *out)
{
    char buf[64];
    char *end;
    long v;
    InputStatus st = read_line(prompt, buf, sizeof buf);

    if (st != INPUT_OK) return st == INPUT_TOO_LONG ? INPUT_INVALID : st;
    if (buf[0] == '\0') return INPUT_INVALID;
    errno = 0;
    v = strtol(buf, &end, 10);
    if (errno == ERANGE || *end != '\0' || v < INT_MIN || v > INT_MAX)
        return INPUT_INVALID;
    *out = (int)v;
    return INPUT_OK;
}
```

## 18. `storage.c`

```c
/*
 * storage.c - save and load the whole control-centre state as a text file.
 *
 * Format (one record per line, fields separated by '|'):
 *   EVDMS 1
 *   CLOCK <minute> <next_seq>
 *   VEHICLE id|type|x|y|status|busy_until|request|dest_x|dest_y
 *   PENDING id|location|category|x|y|seq|received
 *   HISTORY id|location|category|x|y|seq|received|dispatched|vehicle|km|priority
 *   END
 *
 * Loading is all-or-nothing: the file is read into a temporary App and every
 * field is validated. Only if the whole file is valid does it replace the
 * current state; otherwise the current data is kept unchanged.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "app.h"

#define LINE_MAX_LEN 512
#define FILE_MAGIC   "EVDMS 1"

static int by_seq(const void *a, const void *b)
{
    unsigned long x = ((const Request *)a)->seq, y = ((const Request *)b)->seq;
    return (x > y) - (x < y);
}

int storage_save(const App *app, const char *path)
{
    FILE *fp;
    Request *buf = NULL;
    const HNode *h;
    int n = pq_size(app->pq), i, ok;

    if (n > 0) {
        buf = (Request *)malloc((size_t)n * sizeof *buf);
        if (buf == NULL || pq_snapshot(app->pq, buf, n) != n) {
            printf("[ERROR] Out of memory while saving.\n");
            free(buf);
            return 0;
        }
        qsort(buf, (size_t)n, sizeof *buf, by_seq);
    }
    fp = fopen(path, "w");
    if (fp == NULL) {
        printf("[ERROR] Cannot open '%s' for writing: %s\n", path, strerror(errno));
        free(buf);
        return 0;
    }
    fprintf(fp, "%s\nCLOCK %ld %lu\n", FILE_MAGIC, app->clock, app->next_seq);
    for (i = 0; i < app->fleet.count; i++) {
        const Vehicle *v = &app->fleet.v[i];
        fprintf(fp, "VEHICLE %s|%d|%d|%d|%d|%ld|%s|%d|%d\n", v->id, (int)v->type, v->x, v->y,
                (int)v->status, v->busy_until, v->request[0] ? v->request : "-",
                v->dest_x, v->dest_y);
    }
    for (i = 0; i < n; i++)
        fprintf(fp, "PENDING %s|%s|%d|%d|%d|%lu|%ld\n", buf[i].id, buf[i].location,
                (int)buf[i].category, buf[i].x, buf[i].y, buf[i].seq, buf[i].received);
    for (h = app->hist.head; h; h = h->next)
        fprintf(fp, "HISTORY %s|%s|%d|%d|%d|%lu|%ld|%ld|%s|%d|%d\n", h->req.id,
                h->req.location, (int)h->req.category, h->req.x, h->req.y, h->req.seq,
                h->req.received, h->req.dispatched, h->req.vehicle, h->req.distance,
                h->req.priority);
    fprintf(fp, "END\n");
    free(buf);
    ok = !ferror(fp);
    if (fclose(fp) != 0) ok = 0;
    if (!ok) {
        printf("[ERROR] Writing '%s' failed.\n", path);
        return 0;
    }
    printf("[OK] Saved %d vehicle(s), %d pending and %d dispatched request(s) to '%s'.\n",
           app->fleet.count, n, app->hist.count, path);
    return 1;
}

/* ------------------------------ loading ------------------------------ */

static int split(char *s, char **f, int max)
{
    int n = 0;
    f[n++] = s;
    for (; *s; s++) {
        if (*s == '|') {
            *s = '\0';
            if (n == max) return -1;
            f[n++] = s + 1;
        }
    }
    return n;
}

static int to_long(const char *s, long lo, long hi, long *out)
{
    char *end;
    long v;
    if (*s == '\0') return 0;
    errno = 0;
    v = strtol(s, &end, 10);
    if (errno || *end != '\0' || v < lo || v > hi) return 0;
    *out = v;
    return 1;
}

/* Parse the common request fields: id|location|category|x|y|seq|received */
static const char *parse_request(char **f, const App *t, Request *r)
{
    long cat, x, y, seq, rec;
    if (validate_id(f[0])) return "bad request ID";
    if (validate_location(f[1])) return "bad location";
    if (!to_long(f[2], 1, CAT_COUNT, &cat)) return "bad category";
    if (!to_long(f[3], GRID_MIN, GRID_MAX, &x) || !to_long(f[4], GRID_MIN, GRID_MAX, &y))
        return "bad coordinates";
    if (!to_long(f[5], 1, (long)t->next_seq - 1, &seq)) return "bad arrival number";
    if (!to_long(f[6], 0, t->clock, &rec)) return "bad received time";
    if (pq_contains_id(t->pq, f[0]) || history_contains_id(&t->hist, f[0]))
        return "duplicate request ID";
    if (!request_init(r, f[0], f[1], (int)cat, (int)x, (int)y, (unsigned long)seq, rec))
        return "invalid request";
    return NULL;
}

static const char *load_line(App *t, char *line, int *have_clock, int *have_end)
{
    char *f[12];
    Request r;

    if (line[0] == '\0') return NULL;
    if (*have_end) return "data after END";

    if (strncmp(line, "CLOCK ", 6) == 0) {
        long clk;
        unsigned long seq;
        char extra;
        if (*have_clock) return "duplicate CLOCK record";
        if (sscanf(line + 6, "%ld %lu %c", &clk, &seq, &extra) != 2 || clk < 0 || seq < 1)
            return "bad CLOCK record";
        t->clock = clk;
        t->next_seq = seq;
        *have_clock = 1;
        return NULL;
    }
    if (strcmp(line, "END") == 0) { *have_end = 1; return NULL; }
    if (!*have_clock) return "CLOCK record must come first";

    if (strncmp(line, "VEHICLE ", 8) == 0) {
        long type, x, y, st, until, dx, dy;
        Vehicle *v;
        if (split(line + 8, f, 12) != 9) return "VEHICLE needs 9 fields";
        if (!to_long(f[1], 1, VT_COUNT, &type) || !to_long(f[2], 0, GRID_MAX, &x) ||
            !to_long(f[3], 0, GRID_MAX, &y) || !to_long(f[4], 0, 1, &st) ||
            !to_long(f[5], 0, 100000000L, &until) || !to_long(f[7], 0, GRID_MAX, &dx) ||
            !to_long(f[8], 0, GRID_MAX, &dy))
            return "bad VEHICLE field";
        switch (fleet_add(&t->fleet, f[0], (int)type, (int)x, (int)y)) {
        case FL_OK:    break;
        case FL_DUP:   return "duplicate vehicle ID";
        case FL_FULL:  return "too many vehicles";
        case FL_NOMEM: return "out of memory";
        default:       return "bad vehicle ID";
        }
        v = &t->fleet.v[t->fleet.count - 1];
        if (st == VS_BUSY) {
            if (validate_id(f[6])) return "busy vehicle without a valid request ID";
            v->status = VS_BUSY;
            v->busy_until = until;
            strcpy(v->request, f[6]);
            normalize_id(v->request);
            v->dest_x = (int)dx;
            v->dest_y = (int)dy;
        }
        return NULL;
    }
    if (strncmp(line, "PENDING ", 8) == 0) {
        const char *err;
        if (split(line + 8, f, 12) != 7) return "PENDING needs 7 fields";
        if ((err = parse_request(f, t, &r)) != NULL) return err;
        r.priority = request_effective_priority(&r, t->clock);
        switch (pq_insert(t->pq, &r)) {
        case PQ_OK:   return NULL;
        case PQ_FULL: return "more pending requests than the queue capacity";
        default:      return "could not store pending request";
        }
    }
    if (strncmp(line, "HISTORY ", 8) == 0) {
        const char *err;
        long sent, km, pri;
        if (split(line + 8, f, 12) != 11) return "HISTORY needs 11 fields";
        if ((err = parse_request(f, t, &r)) != NULL) return err;
        if (!to_long(f[7], r.received, t->clock, &sent)) return "bad dispatch time";
        if (validate_id(f[8])) return "bad vehicle ID";
        if (!to_long(f[9], 0, 2 * GRID_MAX, &km)) return "bad distance";
        if (!to_long(f[10], SEV_LOW, SEV_CRITICAL, &pri)) return "bad priority";
        r.dispatched = sent;
        strcpy(r.vehicle, f[8]);
        normalize_id(r.vehicle);
        r.distance = (int)km;
        r.priority = (int)pri;
        return history_add(&t->hist, &r) ? NULL : "out of memory";
    }
    return "unknown record type";
}

int storage_load(App *app, const char *path)
{
    FILE *fp;
    App tmp;
    char line[LINE_MAX_LEN];
    const char *err = NULL;
    int lineno = 0, have_clock = 0, have_end = 0, eof_flag;
    size_t len;

    fp = fopen(path, "r");
    if (fp == NULL) {
        printf("[ERROR] Cannot open '%s': %s\n", path, strerror(errno));
        return 0;
    }
    if (!app_init(&tmp, pq_kind(app->pq), pq_capacity(app->pq), 0)) {
        printf("[ERROR] Out of memory.\n");
        fclose(fp);
        return 0;
    }
    while (err == NULL && fgets(line, sizeof line, fp) != NULL) {
        lineno++;
        len = strlen(line);
        if (len > 0 && line[len - 1] == '\n') line[--len] = '\0';
        else if (!feof(fp)) { err = "line too long"; break; }
        if (len > 0 && line[len - 1] == '\r') line[--len] = '\0';
        if (lineno == 1) {
            if (strcmp(line, FILE_MAGIC) != 0) err = "not a dispatch data file (bad header)";
            continue;
        }
        err = load_line(&tmp, line, &have_clock, &have_end);
    }
    if (err == NULL && ferror(fp)) err = "read error";
    if (err == NULL && lineno == 0) err = "file is empty";
    if (err == NULL && !have_end) err = "file is incomplete (missing END)";
    fclose(fp);

    if (err) {
        printf("[ERROR] Load failed at line %d: %s.\n        Current data kept unchanged.\n",
               lineno, err);
        app_free(&tmp);
        return 0;
    }
    eof_flag = app->eof;
    app_free(app);
    *app = tmp;
    app->eof = eof_flag;
    printf("[OK] Loaded %d vehicle(s), %d pending and %d dispatched request(s) from '%s'.\n",
           app->fleet.count, pq_size(app->pq), app->hist.count, path);
    return 1;
}
```

## 19. `benchmark.c`

```c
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
```

## 20. `Makefile`

```makefile
CC      ?= gcc
CFLAGS  = -std=c99 -Wall -Wextra -pedantic -O2
CORE    = request.c pqueue.c heap.c leftist.c history.c vehicle.c dispatch.c storage.c benchmark.c

all: dispatch test_pq

dispatch: main.c input.c $(CORE) *.h
	$(CC) $(CFLAGS) -o $@ main.c input.c $(CORE)

test_pq: tests/test_pq.c $(CORE) *.h
	$(CC) $(CFLAGS) -o $@ tests/test_pq.c $(CORE)

test: all
	./test_pq
	sh tests/run_sessions.sh

clean:
	rm -f dispatch test_pq tests/*.out

.PHONY: all test clean
```

## 21. `tests/test_pq.c`

```c
/*
 * test_pq.c - automated unit tests: normal, boundary and invalid cases,
 * run against BOTH priority structures.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../request.h"
#include "../pqueue.h"
#include "../history.h"
#include "../benchmark.h"
#include "../vehicle.h"
#include "../app.h"

static int passed = 0, failed = 0;

#define CHECK(cond, msg) do {                                   \
        if (cond) { passed++; }                                 \
        else { failed++; printf("  FAIL: %s (line %d)\n", msg, __LINE__); } \
    } while (0)

static Request mk(const char *id, int cat, unsigned long seq)
{
    Request r;
    request_init(&r, id, "Test Street", cat, 50, 50, seq, 0);
    return r;
}

static void test_validation(void)
{
    Request r;
    char id[] = "ab-1_x";
    printf("Validation tests\n");
    CHECK(validate_id("") != NULL,                 "empty ID rejected");
    CHECK(validate_id(NULL) != NULL,               "NULL ID rejected");
    CHECK(validate_id("A") == NULL,                "1-char ID accepted (lower bound)");
    CHECK(validate_id("ABCDEFGHIJKLMNO") == NULL,  "15-char ID accepted (upper bound)");
    CHECK(validate_id("ABCDEFGHIJKLMNOP") != NULL, "16-char ID rejected");
    CHECK(validate_id("AB C") != NULL,             "space in ID rejected");
    CHECK(validate_id("R#1") != NULL,              "symbol in ID rejected");
    CHECK(validate_id("a-1_B") == NULL,            "letters/digits/-/_ accepted");
    normalize_id(id);
    CHECK(strcmp(id, "AB-1_X") == 0,               "ID normalised to upper case");

    CHECK(validate_location("") != NULL,           "empty location rejected");
    CHECK(validate_location("    ") != NULL,       "blank location rejected");
    CHECK(validate_location("X") == NULL,          "1-char location accepted");
    {
        char loc[LOC_MAX + 1];
        memset(loc, 'L', LOC_MAX - 1); loc[LOC_MAX - 1] = '\0';
        CHECK(validate_location(loc) == NULL,      "63-char location accepted");
        loc[LOC_MAX - 1] = 'L'; loc[LOC_MAX] = '\0';
        CHECK(validate_location(loc) != NULL,      "64-char location rejected");
    }
    CHECK(validate_location("Main\tSt") != NULL,   "tab (non-printable) rejected");

    CHECK(!category_valid(0),                      "category 0 invalid");
    CHECK(!category_valid(-3),                     "negative category invalid");
    CHECK(!category_valid(CAT_COUNT + 1),          "category 12 invalid");
    CHECK(category_valid(1) && category_valid(CAT_COUNT), "categories 1 and 11 valid");
    CHECK(category_severity(CAT_CARDIAC_ARREST) == SEV_CRITICAL, "cardiac arrest is CRITICAL");
    CHECK(category_severity(CAT_ANIMAL_RESCUE) == SEV_LOW,       "animal rescue is LOW");

    CHECK(!request_init(&r, "R1", "Somewhere", 0, 1, 1, 1, 0),  "request_init rejects bad category");
    CHECK(!request_init(&r, "", "Somewhere", 1, 1, 1, 1, 0),    "request_init rejects bad ID");
    CHECK(!request_init(&r, "R1", "", 1, 1, 1, 1, 0),           "request_init rejects bad location");
    CHECK(!request_init(&r, "R1", "Somewhere", 1, -1, 5, 1, 0), "request_init rejects x = -1");
    CHECK(!request_init(&r, "R1", "Somewhere", 1, 5, 101, 1, 0), "request_init rejects y = 101");
    CHECK(request_init(&r, "R1", "Somewhere", 1, 0, 100, 1, 0), "coordinates 0 and 100 accepted");
    CHECK(validate_location("A|B") != NULL, "'|' in location rejected");
    CHECK(request_init(&r, "r1", "Somewhere", 3, 10, 20, 7, 0) && r.severity == SEV_SEVERE &&
          strcmp(r.id, "R1") == 0 && r.seq == 7,     "request_init normal case");
}

static void test_rule(void)
{
    Request hi = mk("H", CAT_CARDIAC_ARREST, 5), lo = mk("L", CAT_ANIMAL_RESCUE, 1);
    Request early = mk("E", CAT_HAZMAT, 1), late = mk("T", CAT_MAJOR_ACCIDENT, 2);
    printf("Priority rule tests\n");
    CHECK(request_before(&hi, &lo) && !request_before(&lo, &hi), "higher severity first");
    CHECK(request_before(&early, &late) && !request_before(&late, &early),
          "equal severity -> earlier arrival first");
    CHECK(!request_before(&hi, &hi), "rule is irreflexive");
}

static void test_structure(PQKind kind)
{
    PQueue *pq, *a, *b;
    Request r = mk("INIT", CAT_HAZMAT, 0), out;
    int i;
    const char *name = pq_kind_name(kind);

    printf("%s tests\n", name);

    /* invalid creation */
    CHECK(pq_create(kind, 0) == NULL,  "capacity 0 rejected");
    CHECK(pq_create(kind, -5) == NULL, "negative capacity rejected");
    CHECK(pq_create((PQKind)9, 5) == NULL, "unknown kind rejected");

    /* empty structure / underflow */
    pq = pq_create(kind, 5);
    CHECK(pq != NULL && pq_is_empty(pq) && pq_size(pq) == 0, "new queue is empty");
    CHECK(pq_extract(pq, &out) == PQ_EMPTY, "extract from empty -> UNDERFLOW");
    CHECK(pq_peek(pq, &out) == PQ_EMPTY,    "peek on empty -> EMPTY");
    CHECK(pq_insert(pq, NULL) == PQ_BADARG, "insert NULL -> BADARG");
    CHECK(pq_insert(NULL, &r) == PQ_BADARG, "insert into NULL queue -> BADARG");
    CHECK(pq_snapshot(pq, &out, 1) == 0,    "snapshot of empty queue is 0");

    /* normal ordering */
    r = mk("A", CAT_MINOR_ACCIDENT, 1);          pq_insert(pq, &r);   /* sev 2 */
    r = mk("B", CAT_CARDIAC_ARREST, 2);          pq_insert(pq, &r);   /* sev 5 */
    r = mk("C", CAT_BUILDING_FIRE, 3);           pq_insert(pq, &r);   /* sev 3 */
    r = mk("D", CAT_STRUCTURE_FIRE_TRAPPED, 4);  pq_insert(pq, &r);   /* sev 5 */
    r = mk("E", CAT_ANIMAL_RESCUE, 5);
    CHECK(pq_insert(pq, &r) == PQ_OK && pq_is_full(pq), "fill to capacity (boundary)");
    r = mk("F", CAT_CARDIAC_ARREST, 6);
    CHECK(pq_insert(pq, &r) == PQ_FULL && pq_size(pq) == 5, "insert when full -> OVERFLOW");
    CHECK(pq_contains_id(pq, "C") && !pq_contains_id(pq, "Z"), "contains_id");
    CHECK(pq_peek(pq, &out) == PQ_OK && strcmp(out.id, "B") == 0 && pq_size(pq) == 5,
          "peek returns top without removing");
    {
        const char *expect[] = { "B", "D", "C", "A", "E" };
        int ok = 1;
        for (i = 0; i < 5; i++)
            if (pq_extract(pq, &out) != PQ_OK || strcmp(out.id, expect[i]) != 0) ok = 0;
        CHECK(ok, "dispatch order B,D,C,A,E (severity, then FIFO)");
    }
    CHECK(pq_extract(pq, &out) == PQ_EMPTY, "drained queue -> UNDERFLOW");
    r = mk("G", CAT_HAZMAT, 7);
    CHECK(pq_insert(pq, &r) == PQ_OK && pq_size(pq) == 1, "queue reusable after draining");
    pq_destroy(pq);

    /* capacity 1 boundary */
    pq = pq_create(kind, 1);
    r = mk("ONE", CAT_HAZMAT, 1);
    CHECK(pq_insert(pq, &r) == PQ_OK, "capacity-1 insert ok");
    CHECK(pq_insert(pq, &r) == PQ_FULL, "capacity-1 second insert overflows");
    CHECK(pq_extract(pq, &out) == PQ_OK && pq_extract(pq, &out) == PQ_EMPTY,
          "capacity-1 extract then underflow");
    pq_destroy(pq);

    /* all equal severity -> strict FIFO */
    pq = pq_create(kind, 50);
    for (i = 0; i < 50; i++) {
        char id[ID_MAX];
        snprintf(id, sizeof id, "S%d", i);
        r = mk(id, CAT_HAZMAT, (unsigned long)i);
        pq_insert(pq, &r);
    }
    {
        int ok = 1;
        for (i = 0; i < 50; i++)
            if (pq_extract(pq, &out) != PQ_OK || out.seq != (unsigned long)i) ok = 0;
        CHECK(ok, "50 equal-severity requests come out FIFO");
    }
    pq_destroy(pq);

    /* merge */
    a = pq_create(kind, 4);
    b = pq_create(kind, 4);
    r = mk("M1", CAT_ANIMAL_RESCUE, 1);  pq_insert(a, &r);
    r = mk("M2", CAT_CARDIAC_ARREST, 2); pq_insert(b, &r);
    r = mk("M3", CAT_HAZMAT, 3);         pq_insert(a, &r);
    CHECK(pq_merge(a, b) == PQ_OK && pq_size(a) == 3 && pq_is_empty(b), "merge sizes");
    CHECK(pq_extract(a, &out) == PQ_OK && strcmp(out.id, "M2") == 0, "merged top correct");
    CHECK(pq_merge(a, a) == PQ_BADARG, "merge with itself rejected");
    for (i = 0; i < 4; i++) { r = mk("X", CAT_SMALL_FIRE, 10 + i); pq_insert(b, &r); }
    CHECK(pq_merge(a, b) == PQ_FULL && pq_size(a) == 2 && pq_size(b) == 4,
          "merge exceeding capacity -> OVERFLOW, nothing changed");
    pq_destroy(a);
    pq_destroy(b);
}

static void test_history(void)
{
    History h;
    Request r = mk("H1", CAT_HAZMAT, 1);
    printf("History tests\n");
    history_init(&h);
    CHECK(h.count == 0 && h.head == NULL, "history starts empty");
    CHECK(!history_contains_id(&h, "H1"), "empty history contains nothing");
    CHECK(history_add(&h, &r) && h.count == 1, "add to history");
    r = mk("H2", CAT_HAZMAT, 2);
    history_add(&h, &r);
    CHECK(strcmp(h.head->req.id, "H1") == 0 && strcmp(h.tail->req.id, "H2") == 0,
          "history keeps dispatch order");
    CHECK(history_contains_id(&h, "H2"), "history contains_id");
    history_free(&h);
    CHECK(h.count == 0 && h.head == NULL && h.tail == NULL, "history freed");
}

static void test_cross_check(void)
{
    printf("Cross-check heap vs leftist tree (random 20000)\n");
    CHECK(run_benchmark(20000), "both structures give identical, correct order");
    CHECK(!run_benchmark(0), "benchmark size 0 rejected");
}


/* ---------------- aging ---------------- */
static void test_aging(void)
{
    Request low = mk("L", CAT_ANIMAL_RESCUE, 1), crit = mk("C", CAT_CARDIAC_ARREST, 2);
    Request sev = mk("S", CAT_HAZMAT, 3);
    printf("Aging tests\n");
    CHECK(request_effective_priority(&low, 0) == 1,   "no wait -> base priority");
    CHECK(request_effective_priority(&low, 14) == 1,  "14 min (just below interval) -> unchanged");
    CHECK(request_effective_priority(&low, 15) == 2,  "15 min (boundary) -> +1");
    CHECK(request_effective_priority(&low, 45) == 4,  "45 min -> 1 + 3 = 4");
    CHECK(request_effective_priority(&low, 600) == AGING_CAP, "long wait capped at SEVERE");
    CHECK(request_effective_priority(&crit, 600) == 5, "critical stays critical");
    CHECK(request_effective_priority(&sev, 600) == 4,  "severe does not age to critical");
    low.received = 100;
    CHECK(request_effective_priority(&low, 50) == 1,  "clock before receive time -> base");
}

static void age_cb(Request *r, void *ctx)
{
    r->priority = request_effective_priority(r, *(long *)ctx);
}

static void test_reprioritize(PQKind kind)
{
    PQueue *pq = pq_create(kind, 20);
    Request r, out;
    long now = 60;
    int i, ok = 1;
    printf("Reprioritize (%s)\n", pq_kind_name(kind));
    /* 5 old LOW requests, then a fresh SERIOUS and a fresh CRITICAL */
    for (i = 0; i < 5; i++) {
        char id[ID_MAX];
        snprintf(id, sizeof id, "OLD%d", i);
        r = mk(id, CAT_ANIMAL_RESCUE, (unsigned long)i + 1);
        pq_insert(pq, &r);
    }
    r = mk("NEWSER", CAT_BUILDING_FIRE, 10); r.received = 60; pq_insert(pq, &r);
    r = mk("NEWCRIT", CAT_CARDIAC_ARREST, 11); r.received = 60; pq_insert(pq, &r);
    CHECK(pq_reprioritize(pq, age_cb, &now) == PQ_OK, "reprioritize returns OK");
    CHECK(pq_size(pq) == 7, "size unchanged after reprioritize");
    pq_extract(pq, &out);
    CHECK(strcmp(out.id, "NEWCRIT") == 0, "critical still first after aging");
    for (i = 0; i < 5; i++) {
        pq_extract(pq, &out);
        if (out.priority != 4 || out.seq != (unsigned long)i + 1) ok = 0;
    }
    CHECK(ok, "aged LOW requests (now 4) come next, in FIFO order");
    pq_extract(pq, &out);
    CHECK(strcmp(out.id, "NEWSER") == 0, "fresh SERIOUS (3) now after aged ones");
    CHECK(pq_reprioritize(pq, age_cb, &now) == PQ_OK, "reprioritize on empty queue is OK");
    CHECK(pq_reprioritize(NULL, age_cb, &now) == PQ_BADARG, "reprioritize NULL -> BADARG");
    pq_destroy(pq);
}

/* ---------------- vehicles ---------------- */
static void test_fleet(void)
{
    Fleet f;
    Vehicle *v;
    Request r;
    int d = -1, i;
    printf("Fleet tests\n");
    fleet_init(&f);
    CHECK(fleet_nearest_available(&f, VT_AMBULANCE, 0, 0, &d) == NULL, "empty fleet -> no vehicle");
    CHECK(fleet_add(&f, "amb-1", VT_AMBULANCE, 10, 10) == FL_OK, "add vehicle");
    CHECK(fleet_add(&f, "AMB-1", VT_AMBULANCE, 0, 0) == FL_DUP, "duplicate vehicle ID (case-insensitive)");
    CHECK(fleet_add(&f, "X", 9, 0, 0) == FL_INVALID, "bad vehicle type");
    CHECK(fleet_add(&f, "X", VT_FIRE, 101, 0) == FL_INVALID, "bad vehicle coordinate");
    CHECK(fleet_add(&f, "", VT_FIRE, 1, 1) == FL_INVALID, "empty vehicle ID");
    fleet_add(&f, "AMB-2", VT_AMBULANCE, 80, 80);
    fleet_add(&f, "FIRE-1", VT_FIRE, 50, 50);
    v = fleet_nearest_available(&f, VT_AMBULANCE, 70, 75, &d);
    CHECK(v && strcmp(v->id, "AMB-2") == 0 && d == 15, "nearest ambulance chosen (distance 15)");
    CHECK(fleet_nearest_available(&f, VT_POLICE, 0, 0, &d) == NULL, "no police car in fleet");
    request_init(&r, "R1", "Road", CAT_MAJOR_ACCIDENT, 70, 75, 1, 100);
    fleet_assign(v, &r, 100, d);
    CHECK(v->status == VS_BUSY && v->busy_until == 100 + 15 + ON_SCENE_MIN, "assign sets busy until arrival + on-scene");
    v = fleet_nearest_available(&f, VT_AMBULANCE, 70, 75, &d);
    CHECK(v && strcmp(v->id, "AMB-1") == 0, "busy unit skipped, next nearest used");
    CHECK(fleet_release_completed(&f, 134, 0) == 0, "not released one minute early");
    CHECK(fleet_release_completed(&f, 135, 0) == 1, "released exactly at finish time");
    v = fleet_find(&f, "AMB-2");
    CHECK(v->status == VS_AVAILABLE && v->x == 70 && v->y == 75, "released unit is at incident location");
    for (i = f.count; i < MAX_VEHICLES; i++) {
        char id[ID_MAX];
        snprintf(id, sizeof id, "V%d", i);
        fleet_add(&f, id, VT_POLICE, 1, 1);
    }
    CHECK(f.count == MAX_VEHICLES, "fleet filled to maximum (boundary)");
    CHECK(fleet_add(&f, "ONEMORE", VT_POLICE, 1, 1) == FL_FULL, "fleet overflow rejected");
    fleet_free(&f);
    CHECK(f.count == 0 && f.v == NULL, "fleet freed");
    CHECK(category_vehicle(CAT_CARDIAC_ARREST) == VT_AMBULANCE &&
          category_vehicle(CAT_HAZMAT) == VT_FIRE &&
          category_vehicle(CAT_VIOLENT_CRIME) == VT_POLICE, "category -> vehicle type mapping");
    CHECK(grid_distance(0, 0, 100, 100) == 200 && grid_distance(5, 5, 5, 5) == 0, "city-block distance");
}

/* ---------------- dispatch with vehicles ---------------- */
static void test_dispatch_logic(void)
{
    App app;
    Request out;
    printf("Dispatch logic tests\n");
    app_init(&app, PQ_LEFTIST_TREE, 10, 0);
    CHECK(app_dispatch(&app) == 0, "dispatch on empty queue -> underflow");
    fleet_add(&app.fleet, "POL-1", VT_POLICE, 0, 0);
    app_add_request(&app, "CRIT", "A", CAT_CARDIAC_ARREST, 1, 1, 0);   /* needs ambulance: none */
    app_add_request(&app, "CRIME", "B", CAT_VIOLENT_CRIME, 2, 2, 0);   /* police: available   */
    CHECK(app_dispatch(&app) == 1 && app.hist.count == 1 &&
          strcmp(app.hist.tail->req.id, "CRIME") == 0, "skips CRITICAL with no ambulance, sends police");
    CHECK(pq_size(app.pq) == 1 && pq_peek(app.pq, &out) == PQ_OK && strcmp(out.id, "CRIT") == 0,
          "skipped CRITICAL stays at the front");
    CHECK(app_dispatch(&app) == 0, "nothing dispatchable -> no vehicle message");
    fleet_add(&app.fleet, "AMB-1", VT_AMBULANCE, 3, 3);
    CHECK(app_dispatch(&app) == 1 && strcmp(app.hist.tail->req.vehicle, "AMB-1") == 0 &&
          app.hist.tail->req.distance == 4, "ambulance added later -> CRITICAL dispatched, 4 km");
    CHECK(app_add_request(&app, "crit", "C", 1, 1, 1, 0) == 0, "reusing a dispatched ID rejected");
    app_free(&app);

    app_init(&app, PQ_BINARY_HEAP, 2, 1);
    app_add_request(&app, "A1", "A", CAT_ANIMAL_RESCUE, 1, 1, 0);
    app_add_request(&app, "A2", "B", CAT_SEVERE_MEDICAL, 1, 1, 0);
    CHECK(app_add_request(&app, "A3", "C", CAT_HAZMAT, 1, 1, 0) == 0, "register when full -> overflow");
    app_advance_clock(&app, 30);
    CHECK(pq_extract(app.pq, &out) == PQ_OK && strcmp(out.id, "A2") == 0,
          "after 30 min SEVERE is still ahead of the aged LOW request");
    CHECK(pq_extract(app.pq, &out) == PQ_OK && strcmp(out.id, "A1") == 0 && out.priority == 3,
          "LOW request aged from 1 to 3 after 30 minutes");
    app_free(&app);
}

/* ---------------- save / load ---------------- */
static void test_storage(void)
{
    App a, b;
    Request out;
    FILE *fp;
    const char *path = "tests/tmp_roundtrip.txt", *bad = "tests/tmp_bad.txt";
    printf("Storage tests\n");
    app_init(&a, PQ_BINARY_HEAP, 10, 1);
    app_load_samples(&a);
    app_dispatch(&a);
    app_advance_clock(&a, 20);
    CHECK(storage_save(&a, path), "save succeeds");

    app_init(&b, PQ_LEFTIST_TREE, 10, 0);
    CHECK(storage_load(&b, path), "load succeeds (into the other structure)");
    CHECK(b.clock == a.clock && b.next_seq == a.next_seq, "clock and sequence restored");
    CHECK(pq_size(b.pq) == pq_size(a.pq) && b.hist.count == a.hist.count &&
          b.fleet.count == a.fleet.count, "counts restored");
    CHECK(fleet_find(&b.fleet, "AMB-1")->status == fleet_find(&a.fleet, "AMB-1")->status,
          "vehicle status restored");
    {
        Request x, y;
        int same = 1;
        while (pq_extract(a.pq, &x) == PQ_OK) {
            if (pq_extract(b.pq, &y) != PQ_OK || strcmp(x.id, y.id) || x.priority != y.priority) same = 0;
        }
        CHECK(same && pq_is_empty(b.pq), "same dispatch order after reload");
    }
    CHECK(!storage_load(&b, "tests/does_not_exist.txt"), "missing file rejected");

    /* corrupt files must be rejected and leave current data unchanged */
    app_add_request(&b, "KEEP", "Here", 1, 1, 1, 0);
    fp = fopen(bad, "w"); fputs("HELLO\n", fp); fclose(fp);
    CHECK(!storage_load(&b, bad), "bad header rejected");
    fp = fopen(bad, "w"); fputs("EVDMS 1\nCLOCK 10 5\nPENDING X1|Road|99|1|1|1|0\nEND\n", fp); fclose(fp);
    CHECK(!storage_load(&b, bad), "invalid category rejected");
    fp = fopen(bad, "w"); fputs("EVDMS 1\nCLOCK 10 5\nPENDING X1|Road|1|1|1|1|0\n", fp); fclose(fp);
    CHECK(!storage_load(&b, bad), "missing END (truncated file) rejected");
    fp = fopen(bad, "w"); fputs("EVDMS 1\nCLOCK 10 5\nPENDING X1|Road|1|1|1|1|0\nPENDING X1|Road|1|1|1|2|0\nEND\n", fp); fclose(fp);
    CHECK(!storage_load(&b, bad), "duplicate ID in file rejected");
    fp = fopen(bad, "w"); fputs("", fp); fclose(fp);
    CHECK(!storage_load(&b, bad), "empty file rejected");
    CHECK(pq_size(b.pq) == 1 && pq_peek(b.pq, &out) == PQ_OK && strcmp(out.id, "KEEP") == 0,
          "after failed loads the current data is unchanged");
    app_free(&a);
    app_free(&b);
    remove(path);
    remove(bad);
}

int main(void)
{
    test_validation();
    test_rule();
    test_structure(PQ_BINARY_HEAP);
    test_structure(PQ_LEFTIST_TREE);
    test_history();
    test_aging();
    test_reprioritize(PQ_BINARY_HEAP);
    test_reprioritize(PQ_LEFTIST_TREE);
    test_fleet();
    test_dispatch_logic();
    test_storage();
    test_cross_check();
    printf("\n==== %d passed, %d failed ====\n", passed, failed);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
```

## 22. `tests/run_sessions.sh`

```bash
#!/bin/sh
# Runs each scripted menu session and saves output to tests/<name>.out
cd "$(dirname "$0")/.." || exit 1
rm -f tests/saved_state.txt
./dispatch    < tests/session_normal.txt   > tests/session_normal.out   2>&1; echo "normal   exit=$?"
./dispatch 3  < tests/session_boundary.txt > tests/session_boundary.out 2>&1; echo "boundary exit=$?"
./dispatch    < tests/session_invalid.txt  > tests/session_invalid.out  2>&1; echo "invalid  exit=$?"
./dispatch 0  > tests/bad_capacity.out 2>&1;  echo "capacity 0   exit=$? (expected 1)"
./dispatch xyz > tests/bad_capacity2.out 2>&1; echo "capacity xyz exit=$? (expected 1)"
./dispatch < /dev/null > tests/empty_input.out 2>&1; echo "empty stdin  exit=$?"
```

## 23. `web/index.html`

```html
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Emergency dispatch console</title>
<meta name="claude:search" content="An emergency vehicle dispatch website for a city control centre. Operators register requests on a city grid map, dispatch the nearest free ambulance, fire engine or police car by severity, and watch a live simulated clock free vehicles and age waiting requests, and save or load the state as text. Red and white control-room design with fleet, pending queue and dispatch history.">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link href="https://fonts.googleapis.com/css2?family=Barlow+Condensed:wght@600;700&family=Barlow:wght@400;500;600&display=swap" rel="stylesheet">
<style>
:root{color-scheme:light dark;
--bg:light-dark(#ffffff,#121212);--ink:light-dark(#151515,#f1f1f1);--muted:light-dark(#5a5a5a,#a9a9a9);
--panel:light-dark(#f4f1ee,#1c1c1c);--line:light-dark(#ddd6cf,#333);--grid:light-dark(#e6e0da,#2a2a2a);
--red:light-dark(#d7261e,#c4221b);--hi:#ffd400;--hiInk:#151515;--blue:#2f6fd0}
:root[data-theme=light]{color-scheme:light}:root[data-theme=dark]{color-scheme:dark}
*{box-sizing:border-box;min-width:0}
html,body{margin:0}
html{scroll-padding-top:80px;scroll-behavior:smooth}
@media(prefers-reduced-motion:reduce){html{scroll-behavior:auto}}
body{background:var(--bg);color:var(--ink);font:16px/1.55 Barlow,system-ui,sans-serif;overflow-x:clip}
h1,h2,h3,.big{font-family:"Barlow Condensed",Barlow,sans-serif;line-height:1.05;margin:0}
h1{font-size:clamp(34px,5vw,52px);font-weight:700}
h2{font-size:clamp(28px,3vw,36px);font-weight:700}
h3{font-size:24px;font-weight:700}
p{margin:0}
.band{padding-block:clamp(24px,3.5vw,52px);padding-left:max(5vw,16px);padding-right:max(5vw,16px)}
.in{max-width:1240px;margin:0 auto}
.scroll{overflow-x:auto}
button,input,select,textarea{font:inherit;font-size:16px}
button{min-height:44px;padding:0 16px;border-radius:10px;border:1.5px solid var(--ink);background:transparent;color:var(--ink);cursor:pointer;font-weight:600}
button:hover{background:var(--panel)}
button:disabled{opacity:.45;cursor:default}
:focus-visible{outline:3px solid var(--hi);outline-offset:2px}
input,select,textarea{min-height:46px;width:100%;padding:8px 12px;border-radius:10px;border:1.5px solid var(--line);background:var(--bg);color:var(--ink)}
input:focus,select:focus,textarea:focus{border-color:var(--ink)}
textarea{font-family:ui-monospace,Menlo,Consolas,monospace;font-size:14px;min-height:190px;resize:vertical}
label{display:block;font-weight:600;font-size:15px;margin:12px 0 4px}
.two{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);gap:12px}
.hint{font-size:14px;color:var(--muted);margin-top:4px}
.err-t{color:var(--red);font-size:15px;font-weight:600;margin-top:8px}
.err-t:empty{display:none}

nav{position:sticky;top:0;z-index:5;background:var(--red);color:#fff}
nav .in{display:flex;flex-wrap:wrap;align-items:center;gap:4px 20px;min-height:60px;padding-block:8px}
.brand{font-family:"Barlow Condensed",sans-serif;font-weight:700;font-size:24px;display:flex;align-items:center;gap:10px;margin-right:auto}
nav a{color:#fff;text-decoration:none;font-weight:600;padding:8px 2px;border-bottom:2px solid transparent}
nav a:hover{border-bottom-color:#fff}
.clock{font-family:"Barlow Condensed",sans-serif;font-size:22px;font-weight:700;background:rgba(0,0,0,.22);border-radius:8px;padding:2px 12px}

.hero{background:var(--red);color:#fff;padding-top:8px}
.hero p.sub{opacity:.92;margin-top:8px;max-width:64ch}
.stats{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:12px;margin-top:22px}
@media(max-width:900px){.stats{grid-template-columns:repeat(3,minmax(0,1fr))}}
@media(max-width:520px){.stats{grid-template-columns:repeat(2,minmax(0,1fr))}}
.stat{background:rgba(0,0,0,.2);border-radius:14px;padding:12px 16px}
.stat b{display:block;font-family:"Barlow Condensed",sans-serif;font-size:38px;line-height:1.05}
.stat span{font-size:15px;opacity:.92}

.main{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);gap:28px;align-items:start}
@media(max-width:860px){.main{grid-template-columns:minmax(0,1fr)}}
.next{background:var(--ink);color:var(--bg);border-radius:18px;padding:22px}
.next .lab{font-size:15px;opacity:.75}
.next .big{font-size:clamp(42px,6vw,60px);font-weight:700;margin:6px 0 8px;overflow-wrap:anywhere}
.next dl{display:grid;grid-template-columns:auto minmax(0,1fr);gap:4px 14px;margin:12px 0 0}
.next dt{opacity:.7}.next dd{margin:0;font-weight:500;overflow-wrap:anywhere}
.go{width:100%;min-height:60px;margin-top:18px;background:var(--hi);color:var(--hiInk);border:0;font-size:22px;font-family:"Barlow Condensed",sans-serif;font-weight:700}
.go:hover{background:#ffe14d}
.row{display:flex;flex-wrap:wrap;gap:10px;margin-top:12px;align-items:center}
.row button{flex:1 1 auto}
.clockrow{background:var(--panel);border-radius:14px;padding:12px 14px;margin-top:12px}
.clockrow .row{margin-top:8px}
.seg2{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:6px;margin-top:10px}
.seg2 button{border-color:var(--line);padding:0 8px}
.seg2 button[aria-pressed=true]{background:var(--ink);color:var(--bg);border-color:var(--ink)}
.status{margin-top:12px;padding:12px 14px;border-radius:10px;background:var(--panel);font-weight:500}
.status.err{background:var(--red);color:#fff}
.status.warn{background:#f06a1d;color:#fff}
.status p+p{margin-top:4px}
.card{background:var(--panel);border-radius:18px;padding:22px}
.prio{margin-top:12px;display:flex;gap:10px;align-items:center;flex-wrap:wrap}
.submit{margin-top:16px;width:100%;min-height:52px;background:var(--ink);color:var(--bg);font-size:17px}
.submit:hover{background:var(--ink);opacity:.88}

.chip{display:inline-block;border-radius:999px;padding:2px 11px;font-size:14px;font-weight:600;white-space:nowrap}
.tag{display:inline-block;margin-left:6px;font-size:13px;font-weight:600;color:var(--muted)}
.sechead{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:end;gap:10px 20px;margin-bottom:14px}
.sechead input{max-width:280px}
.filters{display:flex;flex-wrap:wrap;gap:8px}
.filters button{min-height:40px;padding:0 14px;border-color:var(--line);font-size:15px}
.filters button[aria-pressed=true]{background:var(--ink);color:var(--bg);border-color:var(--ink)}
table{width:100%;border-collapse:collapse;font-size:15px}
th{text-align:left;font-weight:600;color:var(--muted);border-bottom:2px solid var(--ink);padding:8px}
td{border-bottom:1px solid var(--line);padding:9px 8px;vertical-align:middle}
tr.first td{background:color-mix(in srgb,var(--hi) 28%,transparent)}
td.id{font-weight:600}
td .x{min-height:36px;padding:0 12px;font-size:14px;border-color:var(--line)}
.none{color:var(--muted);padding:22px;background:var(--panel);border-radius:14px;text-align:center}

.mapwrap{display:grid;grid-template-columns:minmax(0,1.1fr) minmax(0,1fr);gap:28px;align-items:start}
@media(max-width:960px){.mapwrap{grid-template-columns:minmax(0,1fr)}}
#map{background:var(--panel);border-radius:18px;padding:12px}
#map svg{display:block;margin:0 auto;cursor:crosshair;touch-action:manipulation}
#map text{font-family:Barlow,sans-serif;font-weight:600}
.vstat{font-weight:600}.vstat.busy{color:#f06a1d}
.addv{margin-top:18px}
.addv .four{display:grid;grid-template-columns:minmax(0,1.3fr) minmax(0,1.3fr) minmax(0,.7fr) minmax(0,.7fr);gap:10px;align-items:end}
@media(max-width:560px){.addv .four{grid-template-columns:minmax(0,1fr) minmax(0,1fr)}}
.addv label{margin-top:0}

.alt{background:var(--panel)}
.datawrap{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);gap:28px}
@media(max-width:860px){.datawrap{grid-template-columns:minmax(0,1fr)}}
.scale{display:grid;gap:10px;margin-top:16px}
.srow{display:grid;grid-template-columns:150px minmax(0,1fr);gap:14px;align-items:center;background:var(--bg);border-radius:12px;padding:14px 18px}
.srow .chip{font-size:16px;padding:4px 14px}
.srow p{font-weight:600}.srow span{color:var(--muted);font-size:15px}
@media(max-width:560px){.srow{grid-template-columns:minmax(0,1fr)}}
.rules{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:14px;margin-top:22px}
@media(max-width:860px){.rules{grid-template-columns:minmax(0,1fr)}}
.rules div{background:var(--bg);border-radius:14px;padding:16px}
.rules h3{font-size:22px;margin-bottom:6px}

footer{background:var(--ink);color:var(--bg)}
footer .in{display:flex;flex-wrap:wrap;gap:10px 30px;justify-content:space-between}
footer p{max-width:70ch;opacity:.85}
dialog{border:0;border-radius:16px;padding:24px;max-width:420px;width:calc(100% - 32px);background:var(--bg);color:var(--ink)}
dialog::backdrop{background:rgba(0,0,0,.5)}
dialog .row{justify-content:flex-end}
.danger{background:var(--red);border-color:var(--red);color:#fff}
.danger:hover{background:var(--red);opacity:.9}
@media(max-width:600px){table{font-size:14px}.stack thead{display:none}.stack tr{display:grid;padding-block:10px;border-bottom:1px solid var(--line)}.stack td{display:flow-root;border:0;padding:3px 0;padding-inline-start:7em;text-align:start}.stack td::before{content:attr(data-l);float:inline-start;width:6.5em;margin-inline-start:-7em;color:var(--muted);font-weight:500}.stack td:empty{display:none}}
</style>
<script>new MutationObserver(()=>{for(const c of document.querySelectorAll('.stack td:not([data-l])')){let i=0,p=c;while(p=p.previousElementSibling)i+=p.colSpan;c.dataset.l=c.closest('table').rows[0].cells[i]?.textContent||''}}).observe(document,{childList:true,subtree:true})</script>
</head>
<body>

<nav>
  <div class="in">
    <div class="brand">
      <svg width="30" height="30" viewBox="0 0 30 30" aria-hidden="true"><rect x="3" y="3" width="24" height="24" rx="6" fill="#fff"/><rect x="12.5" y="7" width="5" height="16" rx="1" fill="#d7261e"/><rect x="7" y="12.5" width="16" height="5" rx="1" fill="#d7261e"/></svg>
      City Dispatch
    </div>
    <a href="#console">Console</a>
    <a href="#city">Map &amp; fleet</a>
    <a href="#pending">Pending</a>
    <a href="#history">History</a>
    <a href="#data">Save / load</a>
    <a href="#rules">Rules</a>
    <span class="clock" id="clock" title="Simulated time"></span>
  </div>
</nav>

<header class="band hero">
  <div class="in">
    <h1>Emergency dispatch console</h1>
    <p class="sub">The highest-priority request that has a suitable free vehicle is served, using the nearest unit. Requests that wait too long gain priority.</p>
    <div class="stats">
      <div class="stat"><b id="sPend">0</b><span id="sCap">pending</span></div>
      <div class="stat"><b id="sCrit">0</b><span>critical waiting</span></div>
      <div class="stat"><b id="sFree">0</b><span>vehicles free</span></div>
      <div class="stat"><b id="sDone">0</b><span>dispatched</span></div>
      <div class="stat"><b id="sWait">—</b><span>average wait</span></div>
    </div>
  </div>
</header>

<section class="band" id="console">
  <div class="in main">
    <div>
      <div class="next" aria-live="polite">
        <div class="lab">Top of the queue</div>
        <div class="big" id="nId">—</div>
        <div id="nChip"></div>
        <dl id="nInfo"></dl>
        <button class="go" id="go" type="button">Dispatch vehicle</button>
      </div>
      <div class="clockrow">
        <div class="row" style="margin-top:0;justify-content:space-between"><b>Simulated clock</b><span class="hint" id="spdTxt" style="margin:0"></span></div>
        <div class="seg2" role="group" aria-label="Clock speed">
          <button type="button" data-spd="0">Pause</button>
          <button type="button" data-spd="1">Live 1×</button>
          <button type="button" data-spd="10">10×</button>
          <button type="button" data-spd="60">60×</button>
        </div>
        <div class="row">
          <button type="button" data-adv="5">Skip +5 min</button>
          <button type="button" data-adv="15">Skip +15 min</button>
          <button type="button" data-adv="60">Skip +1 hour</button>
        </div>
      </div>
      <div class="row">
        <button id="undo" type="button">Undo last action</button>
        <button id="samp" type="button">Load sample requests</button>
      </div>
      <div class="status" id="status" role="status"></div>
    </div>

    <form class="card" id="f" novalidate>
      <h3>Register emergency request</h3>
      <label for="rid">Request ID</label>
      <input id="rid" maxlength="40" autocomplete="off" placeholder="e.g. R210">
      <div class="hint">1–15 characters: letters, digits, - or _</div>
      <label for="loc">Location</label>
      <input id="loc" maxlength="80" autocomplete="off" placeholder="e.g. Lake View Road, Block C">
      <div class="two">
        <div><label for="gx">Grid X (0–100 km)</label><input id="gx" type="number" min="0" max="100" inputmode="numeric"></div>
        <div><label for="gy">Grid Y (0–100 km)</label><input id="gy" type="number" min="0" max="100" inputmode="numeric"></div>
      </div>
      <div class="hint">Or click a point on the city map below.</div>
      <label for="cat">Emergency category</label>
      <select id="cat"></select>
      <div class="prio">Assigned priority: <span id="catChip"></span> <span class="hint" id="catVeh" style="margin:0"></span></div>
      <div class="err-t" id="fErr" role="alert"></div>
      <button class="submit" type="submit">Add to queue</button>
      <div class="hint" id="capHint" style="margin-top:10px"></div>
    </form>
  </div>
</section>

<section class="band" id="city" style="padding-top:0">
  <div class="in">
    <div class="sechead"><div><h2>City map &amp; fleet</h2><p class="hint">100 × 100 km grid, (0,0) at top left. Circles are pending requests and squares are vehicles. Dashed lines show vehicles on a job.</p></div></div>
    <div class="mapwrap">
      <div id="map"></div>
      <div>
        <div id="fleet"></div>
        <form class="addv card" id="vf" novalidate>
          <h3>Add vehicle</h3>
          <div class="four" style="margin-top:10px">
            <div><label for="vid">Vehicle ID</label><input id="vid" maxlength="40" placeholder="e.g. AMB-3" autocomplete="off"></div>
            <div><label for="vtype">Type</label><select id="vtype"><option value="1">Ambulance</option><option value="2">Fire engine</option><option value="3">Police car</option></select></div>
            <div><label for="vx">X</label><input id="vx" type="number" min="0" max="100" value="50"></div>
            <div><label for="vy">Y</label><input id="vy" type="number" min="0" max="100" value="50"></div>
          </div>
          <div class="err-t" id="vErr" role="alert"></div>
          <button class="submit" type="submit">Add to fleet</button>
        </form>
      </div>
    </div>
  </div>
</section>

<section class="band" id="pending" style="padding-top:0">
  <div class="in">
    <div class="sechead">
      <div><h2>Pending requests</h2><p class="hint">In priority order. The highlighted row is at the top of the queue.</p></div>
      <div class="filters" id="fl"></div>
    </div>
    <div class="scroll" id="pend"></div>
  </div>
</section>

<section class="band" id="history" style="padding-top:0">
  <div class="in">
    <div class="sechead">
      <div><h2>Dispatch history</h2><p class="hint">Oldest dispatch first.</p></div>
      <input id="q" type="search" placeholder="Search ID, location, vehicle" aria-label="Search dispatch history">
    </div>
    <div class="scroll" id="hist"></div>
  </div>
</section>

<section class="band alt" id="data">
  <div class="in">
    <h2>Save and load</h2>
    <p class="hint" style="font-size:16px;margin-top:6px;max-width:75ch">Your work is kept in this browser automatically. To keep a copy or move it to the C program, copy the saved data into <b>dispatch_data.txt</b> and load it with menu option 10. A file saved by the C program can be pasted here.</p>
    <div class="datawrap" style="margin-top:18px">
      <div>
        <h3>Save</h3>
        <textarea id="exp" readonly aria-label="Saved data" style="margin-top:8px"></textarea>
        <div class="row"><button id="copy" type="button">Copy saved data</button></div>
      </div>
      <div>
        <h3>Load</h3>
        <textarea id="imp" aria-label="Data to load" placeholder="Paste saved data here, starting with EVDMS 1" style="margin-top:8px"></textarea>
        <div class="err-t" id="iErr" role="alert"></div>
        <div class="row"><button id="load" type="button">Load data</button><button id="reset" type="button" class="danger">Start a new shift</button></div>
      </div>
    </div>
  </div>
</section>

<section class="band" id="rules">
  <div class="in">
    <h2>Severity scale and rules</h2>
    <p class="hint" style="font-size:16px;margin-top:6px">Operators choose only the category. The system assigns the severity and the vehicle type.</p>
    <div class="scale" id="scaleRows"></div>
    <div class="rules">
      <div><h3>Priority</h3><p>A higher priority is served first. When priorities are equal, the earlier arrival is served first.</p></div>
      <div><h3>Aging</h3><p>Every 15 minutes of waiting adds 1 to the priority, up to Severe. Aging can never make a request Critical, so life-threatening calls always come first.</p></div>
      <div><h3>Vehicles</h3><p>The nearest free vehicle of the required type is sent, by city-block distance. Vehicles drive 1 km per minute, spend 20 minutes on scene and are then free at the incident location.</p></div>
    </div>
  </div>
</section>

<footer class="band">
  <div class="in">
    <p><b>City Dispatch</b> · Emergency Vehicle Dispatch Management System</p>
    <p>In a real emergency, call your local emergency number (112, 911 or 999, depending on your country).</p>
  </div>
</footer>

<dialog id="dlg">
  <h3 id="dT"></h3>
  <p id="dB" style="margin-top:8px"></p>
  <div class="row"><button id="dNo" type="button">Keep</button><button id="dYes" class="danger" type="button"></button></div>
</dialog>

<script>
{
const CAP=50,FLEET_MAX=50,AGE=15,AGE_CAP=4,ON_SCENE=20,KEY='city-dispatch-v3';
const CATS=[
 [1,'Cardiac arrest / not breathing',5,1],[2,'Structure fire, persons trapped',5,2],
 [3,'Major road accident with injuries',4,1],[4,'Hazardous material leak',4,2],[5,'Severe bleeding / breathing difficulty',4,1],
 [6,'Building fire, nobody trapped',3,2],[7,'Violent crime in progress',3,3],
 [8,'Minor road accident, no injuries',2,3],[9,'Small outdoor fire',2,2],
 [10,'Non-urgent medical / minor injury',1,1],[11,'Animal rescue',1,2]];
const VT={1:['Ambulance','A','#ffffff','#d7261e'],2:['Fire engine','F','#d7261e','#ffffff'],3:['Police car','P','#2f6fd0','#ffffff']};
const SEV={5:['Critical','#d7261e','#fff','Immediate threat to life; respond at once'],
 4:['Severe','#f06a1d','#fff','Serious threat to life or health; respond urgently'],
 3:['Serious','#f2b400','#151515','Risk of escalation or injury; respond promptly'],
 2:['Moderate','#2f6fd0','#fff','Contained incident; respond after higher levels'],
 1:['Low','#8a8a8a','#fff','No immediate risk; respond when free']};
const FLEET0=[['AMB-1',1,20,20],['AMB-2',1,75,70],['FIRE-1',2,50,50],['FIRE-2',2,15,80],['POL-1',3,70,25],['POL-2',3,35,40]];
const SAMPLES=[['R101','MG Road, Sector 4',8,62,30],['R102','City Hospital Road',1,25,18],['R103','Old Market Lane',6,45,58],['R104','Riverside Park',11,10,90],
 ['R105','Highway NH-48, km 12',3,88,75],['R106','Green Towers, Flat 7B',2,55,45],['R107','Station Square',7,38,42],['R108','Industrial Area Phase 2',4,70,85]];
const SPEEDS={0:'Clock paused.',1:'Live: simulated time runs at real speed.',10:'10× faster: 1 real second = 10 simulated seconds.',60:'60× faster: 1 real second = 1 simulated minute.'};
const $=id=>document.getElementById(id);
const esc=s=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const catName=c=>CATS[c-1][1], needs=c=>CATS[c-1][3];
const chip=s=>`<span class="chip" style="background:${SEV[s][1]};color:${SEV[s][2]}">${s} · ${SEV[s][0]}</span>`;
const dist=(a,b,c,d)=>Math.abs(a-c)+Math.abs(b-d);
const p2=n=>String(n).padStart(2,'0');
/* all times are simulated SECONDS since Day 1, 08:00 */
const parts=s=>{const t=Math.floor(8*3600+s);return{d:Math.floor(t/86400)+1,h:Math.floor(t%86400/3600),m:Math.floor(t%3600/60),s:t%60}};
const fmtClock=s=>{const p=parts(s);return `Day ${p.d}, ${p2(p.h)}:${p2(p.m)}:${p2(p.s)}`};
const hhmm=s=>{const p=parts(s);return `${p2(p.h)}:${p2(p.m)}`};
const dur=sec=>{const s=Math.max(0,Math.floor(sec));if(s<60)return s+' s';if(s<3600)return `${Math.floor(s/60)} min ${p2(s%60)} s`;return `${Math.floor(s/3600)} h ${p2(Math.floor(s%3600/60))} min`};

/* priority rule + binary heap */
const before=(a,b)=>a.pri!==b.pri?a.pri>b.pri:a.seq<b.seq;
function push(h,x){h.push(x);let i=h.length-1;while(i>0){const p=(i-1)>>1;if(!before(h[i],h[p]))break;[h[i],h[p]]=[h[p],h[i]];i=p}}
function down(h,i){for(;;){let c=2*i+1;if(c>=h.length)break;if(c+1<h.length&&before(h[c+1],h[c]))c++;if(!before(h[c],h[i]))break;[h[i],h[c]]=[h[c],h[i]];i=c}}
function pop(h){const t=h[0],last=h.pop();if(h.length){h[0]=last;down(h,0)}return t}
const heapify=h=>{for(let i=(h.length>>1)-1;i>=0;i--)down(h,i)};
const effPri=(r,t)=>r.sev>=AGE_CAP||t<=r.rec?r.sev:Math.min(AGE_CAP,r.sev+Math.floor((t-r.rec)/60/AGE));

let S,undo=[],filter=0,pick=null,dlgAct=null;
const fresh=()=>({seq:1,t:0,speed:1,q:[],hist:[],fleet:FLEET0.map(([id,t,x,y])=>({id,t,x,y,busy:0,until:0,req:'',dx:0,dy:0})),msg:[]});
const store=()=>{try{localStorage.setItem(KEY,JSON.stringify(S))}catch(e){}};
const save=()=>{undo.push(JSON.stringify(S));if(undo.length>40)undo.shift()};
const say=(k,t)=>{S.msg=[{k,t}]};
const sayMore=(k,t)=>{S.msg.push({k,t})};
const sorted=()=>S.q.slice().sort((a,b)=>before(a,b)?-1:1);
const idRe=/^[A-Za-z0-9_-]{1,15}$/;
function validId(id,what){const W=what[0].toUpperCase()+what.slice(1);if(!id)return`Please enter a ${what} ID.`;if(id.length>15)return`${W} ID is too long (maximum 15 characters).`;if(!idRe.test(id))return`${W} ID may contain only letters, digits, '-' and '_'.`;return null}
function validLoc(l){if(!l||!l.trim())return'Please enter a location.';if(l.length>63)return'Location is too long (maximum 63 characters).';if(l.includes('|'))return"Location may not contain the '|' character.";if(/[\x00-\x1f]/.test(l))return'Location contains invalid characters.';return null}
const coord=v=>/^\d+$/.test(String(v).trim())&&+v>=0&&+v<=100?+v:null;
const reqExists=id=>S.q.some(r=>r.id===id)||S.hist.some(r=>r.id===id);
function nearest(t,x,y){let b=null,bd=0;for(const v of S.fleet){if(v.t!==t||v.busy)continue;const d=dist(v.x,v.y,x,y);if(!b||d<bd){b=v;bd=d}}return b?[b,bd]:null}
function add(id,loc,c,x,y){const r={id:id.toUpperCase(),loc,cat:c,sev:CATS[c-1][2],pri:CATS[c-1][2],x,y,seq:S.seq++,rec:S.t};push(S.q,r);return r}

/* Move time to 'target': release finished vehicles and apply aging. Returns event lines. */
function advanceTo(target){
  const ev=[];
  S.fleet.filter(v=>v.busy&&v.until<=target).sort((a,b)=>a.until-b.until).forEach(v=>{
    ev.push(`${hhmm(v.until)} · ${v.id} finished ${v.req} and is free again at (${v.dx},${v.dy}).`);
    v.busy=0;v.x=v.dx;v.y=v.dy;v.req=''});
  S.t=target;
  const aged=[];
  S.q.forEach(r=>{const p=effPri(r,S.t);if(p!==r.pri){aged.push(`${r.id} ${r.pri}→${p}`);r.pri=p}});
  if(aged.length){heapify(S.q);ev.push(`${hhmm(S.t)} · Priority raised after waiting: ${aged.join(', ')}.`)}
  return ev;
}

function register(e){
  e.preventDefault();
  const id=$('rid').value.trim(),loc=$('loc').value.trim(),c=+$('cat').value,x=coord($('gx').value),y=coord($('gy').value);
  let er=validId(id,'request')||validLoc(loc);
  if(!er&&(x===null||y===null))er='Grid X and Y must be whole numbers from 0 to 100. You can also click the map.';
  if(!er&&S.q.length>=CAP)er=`The queue is full (${CAP} pending). Dispatch a request first.`;
  if(!er&&reqExists(id.toUpperCase()))er=`Request ID ${id.toUpperCase()} already exists. Use a unique ID.`;
  if(er){$('fErr').textContent=er;return}
  $('fErr').textContent='';save();
  const r=add(id,loc,c,x,y),rank=sorted().findIndex(q=>q.id===r.id)+1,free=S.fleet.filter(v=>v.t===needs(c)&&!v.busy).length;
  say('ok',`${hhmm(S.t)} · ${r.id} added as ${SEV[r.sev][0].toLowerCase()}, number ${rank} in the queue. ${free} ${VT[needs(c)][0].toLowerCase()}${free===1?'':'s'} free now.`);
  ['rid','loc','gx','gy'].forEach(i=>$(i).value='');pick=null;$('rid').focus();render();
}

function dispatch(){
  if(!S.q.length){say('warn','There are no pending requests to dispatch.');render();return}
  save();const skipped=[];let r=null,hit=null;
  while(S.q.length){const c=pop(S.q);hit=nearest(needs(c.cat),c.x,c.y);if(hit){r=c;break}skipped.push(c)}
  skipped.forEach(c=>push(S.q,c));
  S.msg=[];
  if(!r){say('warn','No suitable vehicle is free for any pending request. Wait for a vehicle to finish, speed up the clock or add a vehicle.');render();return}
  const [v,d]=hit;
  v.busy=1;v.until=S.t+(d+ON_SCENE)*60;v.req=r.id;v.dx=r.x;v.dy=r.y;
  r.sent=S.t;r.veh=v.id;r.km=d;S.hist.push(r);
  sayMore('ok',`${hhmm(S.t)} · ${v.id} sent to ${r.id}, ${r.loc}: ${d} km, arrives ${hhmm(S.t+d*60)}, back in service ${hhmm(v.until)}.`);
  if(skipped.length)sayMore('warn',`Still waiting for a free vehicle: ${skipped.map(s=>`${s.id} (needs ${VT[needs(s.cat)][0].toLowerCase()})`).join(', ')}. They stay at the front of the queue.`);
  render();
}

function skip(min){
  save();const ev=advanceTo(S.t+min*60);
  S.msg=[{k:'ok',t:`Skipped ahead ${min} min to ${fmtClock(S.t)}.`},...ev.map(t=>({k:'ok',t}))];
  if(!ev.length)sayMore('ok','No vehicles finished and no priorities changed.');
  render();
}

function samples(){
  save();let n=0;
  SAMPLES.forEach(([id,l,c,x,y])=>{if(S.q.length<CAP&&!reqExists(id)){add(id,l,c,x,y);n++}});
  if(!n){undo.pop();say('warn','The sample requests are already loaded.')}else say('ok',`${n} sample requests added.`);
  render();
}

function addVehicle(e){
  e.preventDefault();
  const id=$('vid').value.trim().toUpperCase(),t=+$('vtype').value,x=coord($('vx').value),y=coord($('vy').value);
  let er=validId(id,'vehicle');
  if(!er&&S.fleet.some(v=>v.id===id))er=`Vehicle ${id} already exists.`;
  if(!er&&(x===null||y===null))er='X and Y must be whole numbers from 0 to 100.';
  if(!er&&S.fleet.length>=FLEET_MAX)er=`The fleet is full (${FLEET_MAX} vehicles).`;
  if(er){$('vErr').textContent=er;return}
  $('vErr').textContent='';save();S.fleet.push({id,t,x,y,busy:0,until:0,req:'',dx:0,dy:0});
  say('ok',`${id} (${VT[t][0].toLowerCase()}) added at (${x},${y}).`);$('vid').value='';render();
}

function ask(title,body,yes,fn){$('dT').textContent=title;$('dB').textContent=body;$('dYes').textContent=yes;dlgAct=fn;$('dlg').showModal()}
function cancelReq(id){
  const r=S.q.find(x=>x.id===id);if(!r)return;
  ask('Cancel request?',`${r.id} · ${catName(r.cat)} at ${r.loc} will be removed without sending a vehicle.`,'Cancel request',()=>{
    save();S.q=S.q.filter(x=>x.id!==id);heapify(S.q);say('ok',`${id} was cancelled. Use Undo to restore it.`);render()});
}

/* ---------- save format shared with the C program (whole minutes) ---------- */
const M=s=>Math.floor(s/60);
function exportText(){
  const L=['EVDMS 1',`CLOCK ${M(S.t)} ${S.seq}`];
  S.fleet.forEach(v=>L.push(`VEHICLE ${v.id}|${v.t}|${v.x}|${v.y}|${v.busy?1:0}|${v.busy?Math.ceil(v.until/60):0}|${v.busy?v.req:'-'}|${v.dx}|${v.dy}`));
  S.q.slice().sort((a,b)=>a.seq-b.seq).forEach(r=>L.push(`PENDING ${r.id}|${r.loc}|${r.cat}|${r.x}|${r.y}|${r.seq}|${M(r.rec)}`));
  S.hist.forEach(r=>L.push(`HISTORY ${r.id}|${r.loc}|${r.cat}|${r.x}|${r.y}|${r.seq}|${M(r.rec)}|${M(r.sent)}|${r.veh}|${r.km}|${r.pri}`));
  L.push('END');return L.join('\n')+'\n';
}
function importText(txt){
  if(!txt.trim())return'Paste saved data first.';
  const lines=txt.replace(/\r/g,'').split('\n');
  const T={seq:1,t:0,speed:S.speed,q:[],hist:[],fleet:[],msg:[]};let clk=false,end=false,clock=0;
  const int=(s,lo,hi)=>/^-?\d+$/.test(s)&&+s>=lo&&+s<=hi?+s:null;
  const ids=new Set();
  const req=f=>{
    const id=(f[0]||'').toUpperCase();
    if(validId(f[0],'request'))return'bad request ID';
    if(validLoc(f[1]))return'bad location';
    const c=int(f[2],1,11),x=int(f[3],0,100),y=int(f[4],0,100),seq=int(f[5],1,T.seq-1),rec=int(f[6],0,clock);
    if(c===null)return'bad category';if(x===null||y===null)return'bad coordinates';
    if(seq===null)return'bad arrival number';if(rec===null)return'bad received time';
    if(ids.has(id))return'duplicate request ID';ids.add(id);
    return{id,loc:f[1],cat:c,sev:CATS[c-1][2],pri:CATS[c-1][2],x,y,seq,rec:rec*60};
  };
  for(let i=0;i<lines.length;i++){
    const L=lines[i],n=i+1,fail=m=>`Line ${n}: ${m}. Current data kept unchanged.`;
    if(i===0){if(L.trim()!=='EVDMS 1')return fail('not dispatch data (the first line must be EVDMS 1)');continue}
    if(!L.trim())continue;
    if(end)return fail('data after END');
    if(L.startsWith('CLOCK ')){const p=L.slice(6).trim().split(/\s+/);if(clk||p.length!==2||int(p[0],0,1e8)===null||int(p[1],1,1e9)===null)return fail('bad CLOCK record');clock=+p[0];T.t=clock*60;T.seq=+p[1];clk=true;continue}
    if(L==='END'){end=true;continue}
    if(!clk)return fail('CLOCK record must come first');
    let m;
    if((m=L.match(/^VEHICLE (.*)$/))){const f=m[1].split('|');if(f.length!==9)return fail('VEHICLE needs 9 fields');
      const id=f[0].toUpperCase(),t=int(f[1],1,3),x=int(f[2],0,100),y=int(f[3],0,100),b=int(f[4],0,1),u=int(f[5],0,1e8),dx=int(f[7],0,100),dy=int(f[8],0,100);
      if(validId(f[0],'vehicle'))return fail('bad vehicle ID');
      if([t,x,y,b,u,dx,dy].includes(null))return fail('bad VEHICLE field');
      if(T.fleet.some(v=>v.id===id))return fail('duplicate vehicle ID');
      if(T.fleet.length>=FLEET_MAX)return fail('too many vehicles');
      if(b&&validId(f[6],'request'))return fail('busy vehicle without a valid request ID');
      T.fleet.push({id,t,x,y,busy:b,until:b?u*60:0,req:b?f[6].toUpperCase():'',dx:b?dx:0,dy:b?dy:0});continue}
    if((m=L.match(/^PENDING (.*)$/))){const f=m[1].split('|');if(f.length!==7)return fail('PENDING needs 7 fields');
      const r=req(f);if(typeof r==='string')return fail(r);if(T.q.length>=CAP)return fail('more pending requests than the queue capacity');
      r.pri=effPri(r,T.t);T.q.push(r);continue}
    if((m=L.match(/^HISTORY (.*)$/))){const f=m[1].split('|');if(f.length!==11)return fail('HISTORY needs 11 fields');
      const r=req(f);if(typeof r==='string')return fail(r);
      const sent=int(f[7],r.rec/60,clock),km=int(f[9],0,200),pri=int(f[10],1,5);
      if(sent===null)return fail('bad dispatch time');if(validId(f[8],'vehicle'))return fail('bad vehicle ID');
      if(km===null)return fail('bad distance');if(pri===null)return fail('bad priority');
      Object.assign(r,{sent:sent*60,veh:f[8].toUpperCase(),km,pri});T.hist.push(r);continue}
    return fail('unknown record type');
  }
  if(!end)return'The data is incomplete (missing END). Current data kept unchanged.';
  heapify(T.q);save();S=T;
  say('ok',`Loaded ${S.fleet.length} vehicles, ${S.q.length} pending and ${S.hist.length} dispatched requests. The clock continues from ${fmtClock(S.t)}.`);
  return null;
}

/* ---------- rendering ---------- */
function render(){
  const q=sorted(),t=q[0],free=S.fleet.filter(v=>!v.busy).length;
  $('sPend').textContent=q.length;$('sCap').textContent=`pending of ${CAP}`;
  $('sCrit').textContent=q.filter(r=>r.pri===5).length;
  $('sFree').textContent=`${free} / ${S.fleet.length}`;
  $('sDone').textContent=S.hist.length;
  $('sWait').textContent=S.hist.length?dur(S.hist.reduce((a,r)=>a+r.sent-r.rec,0)/S.hist.length):'—';
  $('nId').textContent=t?t.id:'All clear';
  $('nChip').innerHTML=t?chip(t.pri)+(t.pri!==t.sev?'<span class="tag" style="color:inherit;opacity:.8">raised by waiting</span>':''):'';
  if(t){const h=nearest(needs(t.cat),t.x,t.y);
    $('nInfo').innerHTML=`<dt>Category</dt><dd>${esc(catName(t.cat))}</dd><dt>Location</dt><dd>${esc(t.loc)} (${t.x},${t.y})</dd><dt>Waiting</dt><dd data-w="${t.rec}"></dd><dt>Will send</dt><dd>${h?`${esc(h[0].id)}, ${h[1]} km away`:`No ${VT[needs(t.cat)][0].toLowerCase()} free, so the next request that can be served goes first`}</dd>`}
  else $('nInfo').innerHTML='<dt></dt><dd>No pending requests right now.</dd>';
  $('go').disabled=!t;$('undo').disabled=!undo.length;
  $('capHint').textContent=`${CAP-q.length} of ${CAP} queue places free.`;
  const worst=S.msg.some(m=>m.k==='err')?'err':S.msg.length===1&&S.msg[0].k==='warn'?'warn':'';
  $('status').className='status'+(worst?' '+worst:'');
  $('status').innerHTML=S.msg.length?S.msg.map(m=>`<p>${esc(m.t)}</p>`).join(''):'<p>Ready.</p>';
  document.querySelectorAll('[data-spd]').forEach(b=>b.setAttribute('aria-pressed',+b.dataset.spd===S.speed));
  $('spdTxt').textContent=SPEEDS[S.speed];

  $('fl').innerHTML=[0,5,4,3,2,1].map(s=>`<button type="button" data-f="${s}" aria-pressed="${filter===s}">${s?SEV[s][0]:'All'} (${s?q.filter(r=>r.pri===s).length:q.length})</button>`).join('');
  const shown=q.map((r,i)=>[r,i]).filter(([r])=>!filter||r.pri===filter);
  $('pend').innerHTML=!q.length?'<p class="none">No pending requests. New requests appear here in priority order.</p>'
   :!shown.length?'<p class="none">No pending requests at this priority.</p>'
   :`<table class="stack"><thead><tr><th>Rank</th><th>ID</th><th>Priority</th><th>Needs</th><th>Category</th><th>Location</th><th>Grid</th><th>Received</th><th>Waiting</th><th></th></tr></thead><tbody>${
    shown.map(([r,i])=>`<tr${i?'':' class="first"'}><td>${i+1}</td><td class="id">${esc(r.id)}</td><td>${chip(r.pri)}${r.pri!==r.sev?`<span class="tag">was ${r.sev}</span>`:''}</td><td>${VT[needs(r.cat)][0]}</td><td>${esc(catName(r.cat))}</td><td>${esc(r.loc)}</td><td>(${r.x},${r.y})</td><td>${hhmm(r.rec)}</td><td data-w="${r.rec}"></td><td><button class="x" type="button" data-c="${esc(r.id)}">Cancel</button></td></tr>`).join('')}</tbody></table>`;

  $('fleet').innerHTML=!S.fleet.length?'<p class="none">No vehicles. Add one below.</p>':`<table class="stack"><thead><tr><th>Vehicle</th><th>Type</th><th>Status</th><th>Position</th><th>Job</th><th>Free in</th></tr></thead><tbody>${
    S.fleet.map(v=>`<tr><td class="id">${esc(v.id)}</td><td>${VT[v.t][0]}</td><td class="vstat${v.busy?' busy':''}">${v.busy?'On a job':'Available'}</td><td>(${v.x},${v.y})</td><td>${v.busy?`${esc(v.req)} at (${v.dx},${v.dy}), free at ${hhmm(v.until)}`:'—'}</td><td${v.busy?` data-u="${v.until}"`:''}>${v.busy?'':'—'}</td></tr>`).join('')}</tbody></table>`;

  renderHist();drawMap();
  const ex=exportText();if($('exp').value!==ex)$('exp').value=ex;
  tickText();store();
}
/* cheap per-second update of every time-dependent text */
function tickText(){
  $('clock').textContent=fmtClock(S.t);
  document.querySelectorAll('[data-w]').forEach(el=>{el.textContent=dur(S.t-+el.dataset.w)});
  document.querySelectorAll('[data-u]').forEach(el=>{el.textContent=dur(+el.dataset.u-S.t)});
}
function renderHist(){
  const s=$('q').value.trim().toLowerCase();
  const h=S.hist.map((r,i)=>[r,i]).filter(([r])=>!s||(r.id+' '+r.loc+' '+catName(r.cat)+' '+r.veh).toLowerCase().includes(s));
  $('hist').innerHTML=!S.hist.length?'<p class="none">No vehicles dispatched yet.</p>':!h.length?'<p class="none">No dispatches match your search.</p>'
   :`<table class="stack"><thead><tr><th>#</th><th>ID</th><th>Priority</th><th>Category</th><th>Location</th><th>Received</th><th>Sent</th><th>Waited</th><th>Vehicle</th><th>Km</th></tr></thead><tbody>${
    h.map(([r,i])=>`<tr><td>${i+1}</td><td class="id">${esc(r.id)}</td><td>${chip(r.pri)}</td><td>${esc(catName(r.cat))}</td><td>${esc(r.loc)}</td><td>${hhmm(r.rec)}</td><td>${hhmm(r.sent)}</td><td>${dur(r.sent-r.rec)}</td><td>${esc(r.veh)}</td><td>${r.km}</td></tr>`).join('')}</tbody></table>`;
}
function drawMap(){
  const box=$('map'),W=Math.max(280,Math.min(box.clientWidth-24,700)),Mg=26,k=(W-2*Mg)/100,P=v=>Mg+v*k;
  let g='';
  for(let i=0;i<=100;i+=10){g+=`<line x1="${P(i)}" y1="${P(0)}" x2="${P(i)}" y2="${P(100)}" stroke="var(--grid)" stroke-width="${i%50?1:2}"/><line x1="${P(0)}" y1="${P(i)}" x2="${P(100)}" y2="${P(i)}" stroke="var(--grid)" stroke-width="${i%50?1:2}"/>`;
    if(i%20===0)g+=`<text x="${P(i)}" y="${Mg-8}" text-anchor="middle" font-size="13" fill="var(--muted)">${i}</text><text x="${Mg-6}" y="${P(i)+4}" text-anchor="end" font-size="13" fill="var(--muted)">${i}</text>`}
  S.fleet.filter(v=>v.busy).forEach(v=>{g+=`<line x1="${P(v.x)}" y1="${P(v.y)}" x2="${P(v.dx)}" y2="${P(v.dy)}" stroke="var(--ink)" stroke-width="2" stroke-dasharray="5 4" opacity=".6"/>`});
  const top=sorted()[0];
  S.q.forEach(r=>{const s=SEV[r.pri];
    if(top&&r.id===top.id)g+=`<circle cx="${P(r.x)}" cy="${P(r.y)}" r="15" fill="none" stroke="var(--hi)" stroke-width="4"/>`;
    g+=`<g><title>${esc(r.id)} · ${esc(catName(r.cat))} · ${esc(r.loc)} (${r.x},${r.y})</title><circle cx="${P(r.x)}" cy="${P(r.y)}" r="10" fill="${s[1]}" stroke="var(--bg)" stroke-width="2"/><text x="${P(r.x)+14}" y="${P(r.y)+5}" font-size="13" fill="var(--ink)">${esc(r.id)}</text></g>`});
  S.fleet.forEach(v=>{const c=VT[v.t],x=P(v.x),y=P(v.y);
    g+=`<g opacity="${v.busy?.55:1}"><title>${esc(v.id)} · ${c[0]} · ${v.busy?'on a job':'available'} (${v.x},${v.y})</title><rect x="${x-11}" y="${y-11}" width="22" height="22" rx="5" fill="${c[2]}" stroke="${v.t===1?'#d7261e':'var(--bg)'}" stroke-width="2"/><text x="${x}" y="${y+5}" text-anchor="middle" font-size="13" fill="${c[3]}">${c[1]}</text><text x="${x}" y="${y+27}" text-anchor="middle" font-size="13" fill="var(--muted)">${esc(v.id)}</text></g>`});
  if(pick)g+=`<circle cx="${P(pick[0])}" cy="${P(pick[1])}" r="9" fill="none" stroke="var(--ink)" stroke-width="2" stroke-dasharray="3 3"/><text x="${P(pick[0])+13}" y="${P(pick[1])-8}" font-size="13" fill="var(--ink)">new (${pick[0]},${pick[1]})</text>`;
  box.innerHTML=`<svg id="msvg" width="${W}" height="${W}" viewBox="0 0 ${W} ${W}" role="img" aria-label="City grid with ${S.q.length} pending requests and ${S.fleet.length} vehicles">${g}</svg>`;
  $('msvg').addEventListener('click',e=>{const b=e.currentTarget.getBoundingClientRect();
    const x=Math.round((e.clientX-b.left-Mg)/k),y=Math.round((e.clientY-b.top-Mg)/k);
    if(x<0||x>100||y<0||y>100)return;pick=[x,y];$('gx').value=x;$('gy').value=y;$('fErr').textContent='';drawMap();});
}

/* ---------- live clock ---------- */
let last=performance.now(),lastStore=0;
function tick(){
  const now=performance.now(),dt=(now-last)/1000;last=now;
  if(!S||!S.speed)return;
  const ev=advanceTo(S.t+dt*S.speed);
  if(ev.length){
    S.msg=[...ev.map(t=>({k:'ok',t})),...S.msg].slice(0,5);
    render();
  }else{
    tickText();
    if(now-lastStore>5000){store();lastStore=now}
  }
}
function setSpeed(v){S.speed=v;last=performance.now();render()}

/* ---------- static parts and events ---------- */
$('cat').innerHTML=CATS.map(([c,n])=>`<option value="${c}">${n}</option>`).join('');
const catInfo=()=>{const c=CATS[$('cat').value-1];$('catChip').innerHTML=chip(c[2]);$('catVeh').textContent=`· needs ${VT[c[3]][0].toLowerCase()}`};
$('scaleRows').innerHTML=[5,4,3,2,1].map(s=>`<div class="srow"><div>${chip(s)}</div><div><p>${SEV[s][3]}</p><span>${CATS.filter(c=>c[2]===s).map(c=>`${c[1]} (${VT[c[3]][0].toLowerCase()})`).join(' · ')}</span></div></div>`).join('');

$('f').addEventListener('submit',register);
$('vf').addEventListener('submit',addVehicle);
$('go').onclick=dispatch;
$('samp').onclick=samples;
document.querySelectorAll('[data-adv]').forEach(b=>b.onclick=()=>skip(+b.dataset.adv));
document.querySelectorAll('[data-spd]').forEach(b=>b.onclick=()=>setSpeed(+b.dataset.spd));
$('undo').onclick=()=>{if(!undo.length)return;const t=S.t,spd=S.speed;S=JSON.parse(undo.pop());S.speed=spd;if(t>S.t)advanceTo(t);say('ok','Last action undone. The clock keeps running from where it was.');render()};
$('cat').addEventListener('change',catInfo);
$('q').addEventListener('input',renderHist);
$('fl').addEventListener('click',e=>{const b=e.target.closest('[data-f]');if(b){filter=+b.dataset.f;render()}});
$('pend').addEventListener('click',e=>{const b=e.target.closest('[data-c]');if(b)cancelReq(b.dataset.c)});
$('dYes').onclick=()=>{$('dlg').close();if(dlgAct)dlgAct();dlgAct=null};
$('dNo').onclick=()=>{dlgAct=null;$('dlg').close()};
['rid','loc','gx','gy'].forEach(i=>$(i).addEventListener('input',()=>{$('fErr').textContent=''}));
$('copy').onclick=async()=>{const t=$('exp');try{await navigator.clipboard.writeText(t.value);$('copy').textContent='Copied'}catch(e){t.focus();t.select();$('copy').textContent='Selected, press Ctrl+C or Cmd+C'}setTimeout(()=>$('copy').textContent='Copy saved data',2500)};
$('load').onclick=()=>{const er=importText($('imp').value);$('iErr').textContent=er||'';if(!er){$('imp').value='';render();location.hash='console'}};
$('reset').onclick=()=>ask('Start a new shift?','All pending requests and history are cleared and the default fleet returns to its stations. You can still undo this.','Start new shift',()=>{save();const spd=S.speed;S=fresh();S.speed=spd;say('ok','New shift started at Day 1, 08:00:00.');render()});
const ro=new ResizeObserver(()=>{if(S)drawMap()});ro.observe($('map'));
document.addEventListener('visibilitychange',()=>{last=performance.now()});

function start(d){
  let saved=null;
  if(d&&Array.isArray(d.fleet)&&'t' in d)saved=d;else{try{saved=JSON.parse(localStorage.getItem(KEY)||'null')}catch(e){}}
  if(saved&&Array.isArray(saved.q)&&Array.isArray(saved.hist)&&Array.isArray(saved.fleet)&&typeof saved.t==='number'){
    S=saved;if(![0,1,10,60].includes(S.speed))S.speed=1;heapify(S.q);say('ok',`Welcome back. Your shift continues from ${fmtClock(S.t)}; the clock was paused while the page was closed.`)}
  else{S=fresh();samples();dispatch();dispatch();S.msg=[{k:'ok',t:'Sample shift loaded: 8 requests, two already dispatched. The clock is running live. Use 10× or 60× to watch vehicles return and waiting requests gain priority.'}]}
  undo=[];catInfo();render();last=performance.now();
  setInterval(tick,1000);
}
window.claude?.hot?.snapshot?.(()=>S);
window.claude?.hot?.ready?window.claude.hot.ready(start):start(window.claude?.hot?.data??{});
}
</script>
</body>
</html>
```

