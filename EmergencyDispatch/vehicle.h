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
