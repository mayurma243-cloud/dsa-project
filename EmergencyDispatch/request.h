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
