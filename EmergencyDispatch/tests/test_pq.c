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
