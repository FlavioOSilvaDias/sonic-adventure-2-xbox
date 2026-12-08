/* collision meshes: their pools, the buckets that sort their polygons by z,
 * and the searches for their surfaces, which mesh.h declares. the port
 * compiles this in place of src/collision/mesh.src, SH-4 assembly, whose
 * comments say what each part does. each float operation here is one of
 * the body's, in its order: FIPR, FSRRA and FTRC are sh4.h's models, the
 * rest C's operators, and no product fuses into a sum.
 *
 * where the port differs:
 * - the first mesh in collision_mesh_list holds the list's address,
 *   negated, as its prev. the console tells that from a mesh by its sign,
 *   since its RAM's P1 addresses are negative as an Sint32. the port's RAM
 *   lies at 0x0c000000, where they are positive, so the port tells it by
 *   its value.
 * - a search whose walk reaches a null polygon ends. the console reads its
 *   boot ROM there and goes on (the @bug memory tags in mesh.src: a mesh
 *   that holds no polygon, and polygon_find_floor's skip past the mesh's
 *   last). the bugs the console runs to the end keep their results */
#include <math.h>
#include <mathf.h>
#include <ninja.h>
#include <sg_xpt.h>
#include <stdint.h>

#include "collision/mesh.h"
#include "collision/polygon.h"
#include "collision/surface.h"
#include "xbox/include/sh4.h"

/* the buckets a new mesh's polygons sort into by z, 1 << BUCKET_BITS whole
 * numbers to a bucket */
#define BUCKETS 128
#define BUCKET_BITS 4

struct mesh_bucket {
    struct polygon *first;
    struct polygon *last;
};

static struct polygon *free_polygons;
static struct collision_mesh *free_meshes;
struct collision_mesh *collision_mesh_list;
/* whether the search under way has taken a surface, which it returns */
static Bool mesh_found;
static struct mesh_bucket mesh_buckets[BUCKETS];

/* 30 squared: a search tests a polygon only where the probe's pos lies
 * within the polygon's radius2 plus this of its center */
static const Float mesh_margin2 = 900.0F;
/* Ninja angles a radian: 10430, where 65536 / 2 pi is 10430.38 */
static const Float mesh_angle_per_radian = 10430.0F;
/* a polygon is edge-on where its normal's y, squared, is at most this:
 * the long word 0x38d1b717, 0.0001 */
static const union {
    Uint32 bits;
    Float value;
} mesh_edge_on_y2 = {0x38d1b717};
/* how far under and over the probe's y a height search starts below's and
 * above's levels */
static const Float mesh_level_start = 220.0F;

/* the prev the first mesh in collision_mesh_list holds: the list's
 * address, negated */
static struct collision_mesh *list_mark(void)
{
    return (struct collision_mesh *)(0U - (uintptr_t)&collision_mesh_list);
}

void polygon_pool_init(struct polygon *polygons, int count)
{
    int i;

    free_polygons = polygons;
    for (i = 0; i < count - 1; i++) {
        polygons[i].next = &polygons[i + 1];
    }
    polygons[count - 1].next = NULL;
}

struct polygon *collision_mesh_add_polygon(struct collision_mesh *mesh)
{
    struct polygon *taken = free_polygons;

    if (taken->next == NULL) {
        return NULL;
    }
    free_polygons = taken->next;
    taken->next = mesh->polygons;
    if (mesh->polygons != NULL) {
        mesh->polygons->prev = taken;
    } else {
        mesh->last = taken;
    }
    mesh->polygons = taken;
    taken->prev = NULL;
    return taken;
}

void collision_mesh_pool_init(struct collision_mesh *meshes, int count)
{
    int i;

    free_meshes = meshes;
    for (i = 0; i < count - 1; i++) {
        meshes[i].next = &meshes[i + 1];
    }
    meshes[count - 1].next = NULL;
    collision_mesh_list = NULL;
}

struct collision_mesh *collision_mesh_alloc(void)
{
    struct collision_mesh *taken = free_meshes;

    if (taken->next == NULL) {
        return NULL;
    }
    free_meshes = taken->next;
    taken->next = collision_mesh_list;
    if (collision_mesh_list != NULL) {
        collision_mesh_list->prev = taken;
    }
    collision_mesh_list = taken;
    taken->prev = list_mark();
    return taken;
}

void collision_mesh_free(struct collision_mesh *mesh)
{
    struct collision_mesh *next;
    struct collision_mesh *prev;

    if (mesh->polygons != NULL && mesh->last != NULL) {
        mesh->last->next = free_polygons;
        free_polygons = mesh->polygons;
    }
    mesh->object = NULL;
    next = mesh->next;
    prev = mesh->prev;
    if (next != NULL) {
        next->prev = prev;
    }
    if (prev == list_mark()) {
        collision_mesh_list = next;
    } else {
        prev->next = next;
    }
    mesh->next = free_meshes;
    free_meshes = mesh;
}

Float vector_length2(Float x, Float y, Float z)
{
    return sh4_fipr_self(x, y, z, 0.0F);
}

Float mesh_point_distance2(const NJS_POINT3 *from, const NJS_POINT3 *to)
{
    return sh4_fipr_self(from->x - to->x, from->y - to->y, from->z - to->z,
                         0.0F);
}

Float mesh_point_distance2_across(const NJS_POINT3 *from,
                                  const NJS_POINT3 *to)
{
    return sh4_fipr_self(from->x - to->x, 0.0F, from->z - to->z, 0.0F);
}

void collision_mesh_clear_buckets(void)
{
    int i;

    for (i = 0; i < BUCKETS; i++) {
        mesh_buckets[i].first = NULL;
        mesh_buckets[i].last = NULL;
    }
}

struct polygon *polygon_alloc(Float z)
{
    Sint32 index = (sh4_ftrc(z) >> BUCKET_BITS) + BUCKETS / 2;
    struct mesh_bucket *bucket;
    struct polygon *taken;

    if (index < 0) {
        index = 0;
    }
    if (index > BUCKETS - 1) {
        index = BUCKETS - 1;
    }
    bucket = &mesh_buckets[index];
    taken = free_polygons;
    if (taken->next == NULL) {
        return NULL;
    }
    free_polygons = taken->next;
    taken->next = bucket->first;
    if (bucket->first != NULL) {
        bucket->first->prev = taken;
    } else {
        bucket->last = taken;
    }
    bucket->first = taken;
    taken->prev = NULL;
    return taken;
}

void collision_mesh_take_buckets(struct collision_mesh *mesh)
{
    struct polygon *last = NULL;
    int i = 0;

    while (i < BUCKETS && mesh_buckets[i].first == NULL) {
        i++;
    }
    if (i < BUCKETS) {
        mesh->polygons = mesh_buckets[i].first;
        last = mesh_buckets[i].last;
        for (i++; i < BUCKETS; i++) {
            struct polygon *first = mesh_buckets[i].first;

            if (first != NULL) {
                last->next = first;
                first->prev = last;
                last = mesh_buckets[i].last;
            }
        }
    }
    mesh->last = last;
}

/* (x - a.x)(b.z - a.z) - (z - a.z)(b.x - a.x): its sign says which side of
 * the line through a and b the point (x, z) lies on, 0 on the line. the
 * body adds x to -a.x, which is x - a.x */
static Float edge_side(const NJS_POINT3 *a, const NJS_POINT3 *b, Float x,
                       Float z)
{
    Float across = b->x - a->x;
    Float along = b->z - a->z;

    return (x - a->x) * along - (z - a->z) * across;
}

/* a surface a polygon gives at the probe's x and z: its level there, and
 * its normal, (b - a) x (c - a) */
struct mesh_level {
    Float level;
    Float nx, ny, nz;
};

/* whether the probe's x and z lie within the polygon's three edges or on
 * one, and the polygon isn't edge-on; its level and normal where so */
static Bool mesh_level_at(const struct polygon *polygon, Float x, Float z,
                          struct mesh_level *out)
{
    const NJS_POINT3 *a = &polygon->vertex[0];
    const NJS_POINT3 *b = &polygon->vertex[1];
    const NJS_POINT3 *c = &polygon->vertex[2];
    Float first = edge_side(a, b, x, z);
    Float second = edge_side(b, c, x, z);
    Float third;
    Float ux, uy, uz, vx, vy, vz;
    Float d;

    if (0.0F > first * second) {
        return FALSE;
    }
    third = edge_side(c, a, x, z);
    if (0.0F > second * third || 0.0F > first * third) {
        return FALSE;
    }
    ux = b->x - a->x;
    uy = b->y - a->y;
    uz = b->z - a->z;
    vx = c->x - a->x;
    vy = c->y - a->y;
    vz = c->z - a->z;
    out->nx = uy * vz - uz * vy;
    out->ny = uz * vx - ux * vz;
    out->nz = ux * vy - uy * vx;
    if (!(out->ny * out->ny > mesh_edge_on_y2.value)) {
        return FALSE;
    }
    d = -sh4_fipr(out->nx, out->ny, out->nz, 0.0F, a->x, a->y, a->z, 0.0F);
    out->level = -((x * out->nx + z * out->nz) + d) / out->ny;
    return TRUE;
}

/* the side takes the surface: its found, the mesh's flags, its level, its
 * normal made unit length, and the angles that turn y to it */
static void mesh_take(struct surface_side *side, Uint32 flags,
                      const struct mesh_level *at)
{
    Float scale;
    Float nx, ny, nz;

    mesh_found = TRUE;
    side->found = TRUE;
    side->flags = flags;
    side->pos = at->level;
    scale = _builtin_fsrra(sh4_fipr_self(at->nx, at->ny, at->nz, 0.0F));
    nz = at->nz * scale;
    ny = at->ny * scale;
    nx = at->nx * scale;
    side->normal.x = nx;
    side->normal.y = ny;
    side->normal.z = nz;
    side->ang_z = sh4_ftrc(-((Float)atan2(nx, ny) * mesh_angle_per_radian));
    side->ang_x = sh4_ftrc(asinf(side->normal.z) * mesh_angle_per_radian);
}

static void mesh_test_floor(const struct polygon *polygon,
                            struct floor_probe *probe, Uint32 flags)
{
    struct mesh_level at;

    if (!mesh_level_at(polygon, probe->pos.x, probe->pos.z, &at)) {
        return;
    }
    if (probe->floor.found) {
        /* @bug logic, as mesh.src tags it: each level measured from the
         * normal's y, not the point's, and the kept floor's difference
         * left signed */
        Float level = __builtin_fabsf(at.level - at.ny);
        Float kept = probe->floor.pos - at.ny;

        if (!(kept > level)) {
            return;
        }
    }
    mesh_take(&probe->floor, flags, &at);
}

static void mesh_test_heights(const struct polygon *polygon,
                              struct height_probe *probe, Uint32 flags)
{
    struct mesh_level at;

    if (!mesh_level_at(polygon, probe->pos.x, probe->pos.z, &at)) {
        return;
    }
    if (at.level > probe->pos.y) {
        if (probe->above.found && at.level > probe->above.pos) {
            return;
        }
        mesh_take(&probe->above, flags, &at);
    } else {
        if (probe->below.found && !(at.level > probe->below.pos)) {
            return;
        }
        mesh_take(&probe->below, flags, &at);
    }
}

/* whether the probe's pos lies within the polygon's radius2 plus
 * mesh_margin2 of its center, as a squared distance */
static Bool mesh_near(const struct polygon *polygon, const NJS_POINT3 *pos)
{
    Float reach = polygon->radius2 + mesh_margin2;
    Float x = polygon->center.x - pos->x;
    Float y;
    Float z;
    Float sum = x * x;

    if (sum > reach) {
        return FALSE;
    }
    y = polygon->center.y - pos->y;
    sum = y * y + sum;
    if (sum > reach) {
        return FALSE;
    }
    z = polygon->center.z - pos->z;
    sum = z * z + sum;
    return !(sum > reach);
}

static struct collision_mesh *mesh_of(NJS_OBJECT *object)
{
    struct collision_mesh *mesh;

    for (mesh = collision_mesh_list; mesh != NULL; mesh = mesh->next) {
        if (mesh->object == object) {
            return mesh;
        }
    }
    return NULL;
}

enum mesh_search { SEARCH_FLOOR, SEARCH_HEIGHTS };

/* walk the mesh's polygons in the window about probe's z, as mesh.src's
 * comment says, testing each near one */
static void mesh_walk(struct collision_mesh *mesh, void *probe,
                      const NJS_POINT3 *pos, enum mesh_search search)
{
    Float low = pos->z - mesh->span;
    Float high = pos->z + mesh->span;
    struct polygon *polygon = mesh->polygons;
    Bool backward = FALSE;

    if (polygon == NULL) {
        return;
    }
    if (low > polygon->center.z) {
        if (!(mesh->last->center.z > high)) {
            backward = TRUE;
        } else if (search == SEARCH_FLOOR) {
            /* @bug memory, as mesh.src tags it: the skip tests the center
             * of the polygon it leaves, so it passes, untested, the first
             * polygon at or past the window's low end */
            Float z = polygon->center.z;

            for (;;) {
                Bool before = low > z;

                polygon = polygon->next;
                if (polygon == NULL) {
                    return;
                }
                z = polygon->center.z;
                if (!before) {
                    break;
                }
            }
        } else {
            do {
                polygon = polygon->next;
                if (polygon == NULL) {
                    return;
                }
            } while (low > polygon->center.z);
        }
    }
    if (backward) {
        for (polygon = mesh->last; polygon != NULL; polygon = polygon->prev) {
            if (low > polygon->center.z) {
                break;
            }
            if (mesh_near(polygon, pos)) {
                if (search == SEARCH_FLOOR) {
                    mesh_test_floor(polygon, probe, mesh->flags);
                } else {
                    mesh_test_heights(polygon, probe, mesh->flags);
                }
            }
        }
        return;
    }
    for (; polygon != NULL; polygon = polygon->next) {
        if (!(high > polygon->center.z)) {
            break;
        }
        if (mesh_near(polygon, pos)) {
            if (search == SEARCH_FLOOR) {
                mesh_test_floor(polygon, probe, mesh->flags);
            } else {
                mesh_test_heights(polygon, probe, mesh->flags);
            }
        }
    }
}

Bool polygon_find_floor(struct floor_probe *probe, NJS_OBJECT *object,
                        Uint32 flags)
{
    struct collision_mesh *mesh;

    (void)flags;
    probe->floor.found = FALSE;
    mesh = mesh_of(object);
    if (mesh == NULL) {
        return FALSE;
    }
    mesh_found = FALSE;
    mesh_walk(mesh, probe, &probe->pos, SEARCH_FLOOR);
    return mesh_found;
}

Bool polygon_find_heights(struct height_probe *probe, NJS_OBJECT *object,
                          Uint32 flags)
{
    struct collision_mesh *mesh;

    (void)flags;
    probe->below.found = FALSE;
    probe->above.found = FALSE;
    mesh = mesh_of(object);
    if (mesh == NULL) {
        return FALSE;
    }
    mesh_found = FALSE;
    probe->below.pos = -mesh_level_start + probe->pos.y;
    probe->above.pos = mesh_level_start + probe->pos.y;
    mesh_walk(mesh, probe, &probe->pos, SEARCH_HEIGHTS);
    return mesh_found;
}

void matrix_calc_point(NJS_POINT3 *point)
{
    Float v[4] = {point->x, point->y, point->z, 1.0F};

    sh4_xmtrx_ftrv(v, v);
    point->z = v[2];
    point->y = v[1];
    point->x = v[0];
}
