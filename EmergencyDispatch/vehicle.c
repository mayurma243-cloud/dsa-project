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
