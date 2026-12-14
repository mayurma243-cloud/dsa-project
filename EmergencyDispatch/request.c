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
