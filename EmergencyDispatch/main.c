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
