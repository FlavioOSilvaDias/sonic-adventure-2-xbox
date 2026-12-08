/* the Direct drawer's D8 models for the host to transform: Ninja's
 * njDirectDrawD8 (sdk/ninja/njDirectDraw.src) puts each vertex of a
 * compiled model through XMTRX, projects it, and sends it to the list as a
 * vertex parameter, which the renderer reads back, vertex by vertex, and
 * the host copies to its ring: the stages' land, the console's largest
 * cost (City Escape: the drawer 10 to 19% of the game's thread, and much
 * of the renderer's 20 to 25%). here such a model is one run of the
 * renderer's (render.c's port_run_begin): its records' vertices as the
 * model holds them, a point, its base and offset colors and its uv, and
 * their strips' triangles' indices, which the host draws through the
 * model's transform, XMTRX with the drawer's projection folded in. each
 * record still sends its header to the list, as the drawer does, followed
 * by one model parameter (render.c's PARA_MODEL) for its own indices, so
 * that it draws in the list's order with its header's state.
 *
 * the land doesn't change: a model's run is written once to the host's
 * store (render.c's kept models), with each record's count of indices in
 * KEPT_COUNTS beside it, and each frame then sends only its headers, its
 * model parameters and its transform. a model is known by its records'
 * address, and a sum over each record's size and first vertex (a scrolled
 * uv, a changed color) tells a model whose data changed: it is written
 * again, after a wait that doubles each time it changes, so a model that
 * changes every frame goes to the arena each frame, as before.
 *
 * the drawer projects x * sx / |z| + cx, y * sy / |z| + cy and 1 / |z|
 * (FSRRA of z * z); a model it takes lies wholly past the near plane, z = 1
 * (njDirectClip's 1), so z is positive there and the transform's rows give
 * x and y on the screen times z, and z. the vertex program takes rhw as
 * 1 / z, as FSRRA gives it.
 *
 * the host draws a run's vertices without the guard band's clip of the
 * lists' (a real NV2A draws a triangle with a vertex far off the screen as
 * a spike), so a model is taken only where its sphere's projection lies
 * within DIRECT_GUARD_X and DIRECT_GUARD_Y pixels of the screen, as the
 * first game's port took its models. a model that isn't, a translucent
 * list's records, whose strips the list sorts one by one, and a frame whose
 * arena or tables are full go through the drawer as before */
#include <nj_direct.h>
#include <nj_direct_draw.h>
#include <nj_km.h>
#include <ninja.h>
#include <sg_xpt.h>

#include "xbox/include/sh4.h"
#include "xbox/port/host.h"
#include "xbox/port/port.h"

/* render.c's run tables and kept models */
int port_run_begin(struct host_vertex **vertices, int *vertex_room, unsigned short **indices, int *index_room);
void port_run_end(int run, int vertices, int indices, int part_total, const float transform[12], float rhw_near,
                  float rhw_mid, unsigned serial);
unsigned port_keep_frame(void);
int port_keep_next(const void *model, int after);
struct keep_info *port_keep_info(int id);
int port_keep_note(const void *model);
int port_keep_begin(const void *model, int reuse, int vertices, struct host_vertex **out, unsigned short **indices);
void port_keep_drop(int id);
int port_keep_first(int id);
int port_run_kept(int id, int set, int part_total, const float transform[12], float rhw_near, float rhw_mid,
                  unsigned serial);

/* 1 sends a model the host can take as a run, 0 every model through the
 * drawer, as the console does; poked by name (HOST_POKE) to compare */
volatile int port_direct_runs = 1;
/* 1 keeps a model's run in the host's store from frame to frame, 0 writes
 * it to the arena each frame; poked the same way */
volatile int port_direct_keep = 1;
/* the models drawn from the store, those written to it, those whose data
 * had changed since, those written to the arena, and those left to the
 * drawer, for the report */
unsigned port_direct_kept, port_direct_built, port_direct_changed, port_direct_taken, port_direct_left;

/* how far past the screen a model's sphere may reach, in the game's pixels:
 * less across, where 720p and antialiasing double x on the NV2A */
#define DIRECT_GUARD_X 256.0F
#define DIRECT_GUARD_Y 512.0F
#define SCREEN_W 640.0F
#define SCREEN_H 480.0F

/* a vertex parameter's control word, as the compile writes each record's
 * vertices' param: the strip ends with the vertex that has this bit */
#define END_OF_STRIP 0x10000000u

/* the PowerVR's header that njDirectDrawD8 sends for a record: GLOBALPARAM,
 * ISPPARAM, TSPPARAM and TEXTUREADDR, then four words it leaves unwritten,
 * here 0 */
static Uint32 *send_header(Uint32 *queue, const NJS_DIRECT_GLOBAL_D8 *record)
{
    queue[0] = record->GLOBALPARAM;
    queue[1] = record->ISPPARAM;
    queue[2] = record->TSPPARAM;
    queue[3] = record->TEXTUREADDR;
    queue[4] = queue[5] = queue[6] = queue[7] = 0;
    return queue + SQ_WORDS;
}

/* a model parameter for indices first to first + count of the run */
static Uint32 *send_part(Uint32 *queue, int run, int first, int count)
{
    queue[0] = 6u << 29; /* render.c's PARA_MODEL */
    queue[1] = (Uint32)run;
    queue[2] = (Uint32)first;
    queue[3] = (Uint32)count;
    queue[4] = queue[5] = queue[6] = queue[7] = 0;
    return queue + SQ_WORDS;
}

/* the model's sphere in view space, as njDirectClip takes it through XMTRX:
 * TRUE where its projection lies within the guard band, with the largest
 * 1/z it may hold and its center's */
static Bool direct_fits(const NJS_DIRECT_HEAD *head, const struct direct_lighting *light, Float *rhw_near,
                        Float *rhw_mid)
{
    const Float *m = sh4_xmtrx;
    Float px = head->center.x, py = head->center.y, pz = head->center.z;
    Float x = m[0] * px + m[4] * py + m[8] * pz + m[12];
    Float y = m[1] * px + m[5] * py + m[9] * pz + m[13];
    Float z = m[2] * px + m[6] * py + m[10] * pz + m[14];
    Float r = head->r;
    Float inv;

    /* njDirectClip's NO_NEAR_CLIP holds z - r past 1 already; a NaN fails */
    if (!(z - r >= 1.0F)) {
        return FALSE;
    }
    inv = 1.0F / (z - r);
    if (!((x - r) * light->scale_x * inv + light->center_x > -DIRECT_GUARD_X) ||
        !((x + r) * light->scale_x * inv + light->center_x < SCREEN_W + DIRECT_GUARD_X) ||
        !((y - r) * light->scale_y * inv + light->center_y > -DIRECT_GUARD_Y) ||
        !((y + r) * light->scale_y * inv + light->center_y < SCREEN_H + DIRECT_GUARD_Y)) {
        return FALSE;
    }
    *rhw_near = inv;
    *rhw_mid = 1.0F / z;
    return TRUE;
}

/* XMTRX's rows with the drawer's projection folded in: a point's x and y on
 * the screen times its z, and z (render.c's run transform, as the first
 * game's gpu_transform makes it). XMTRX's column j is its floats 4j to
 * 4j + 3, where it puts the axes and the origin */
static void direct_rows(const struct direct_lighting *light, float rows[12])
{
    const Float *m = sh4_xmtrx;
    Float sx = light->scale_x, sy = light->scale_y, cx = light->center_x, cy = light->center_y;
    int j;

    for (j = 0; j < 4; j++) {
        rows[j] = m[4 * j] * sx + m[4 * j + 2] * cx;
        rows[4 + j] = m[4 * j + 1] * sy + m[4 * j + 2] * cy;
        rows[8 + j] = m[4 * j + 2];
    }
}

/* each record's count of indices, for a kept model at its vertices' place
 * in the store, its first record's at the first (render.c's
 * port_keep_first): a model kept has no more records than vertices. for a
 * run of the arena's, SCRATCH_COUNTS */
static Uint16 kept_counts[PORT_STORE_MAX];
#define SCRATCH_RECORDS 2048
static Uint16 scratch_counts[SCRATCH_RECORDS];
/* a record's vertices at the most, so its count of indices fits 16 bits */
#define RECORD_VERTICES 21845u

static inline const NJS_DIRECT_GLOBAL_D8 *next_record(const NJS_DIRECT_GLOBAL_D8 *record)
{
    return (const NJS_DIRECT_GLOBAL_D8 *)((const NJS_DIRECT_VERTEX_D8 *)(record + 1) + record->num);
}

/* the records' vertices, and a sum over each one's size and first vertex,
 * which changes where the model's data does: FALSE for a record too large */
static Bool direct_scan(const NJS_DIRECT_GLOBAL_D8 *record, Uint32 count, int *vertices, Uint32 *probe)
{
    Uint32 sum = count * 0x9e3779b1u;
    int v = 0;

    while (count-- != 0) {
        Uint32 n = record->num;

        if (n > RECORD_VERTICES) {
            return FALSE;
        }
        sum = (sum ^ n) * 0x01000193u;
        if (n != 0) {
            const Uint32 *w = (const Uint32 *)(record + 1);
            int j;

            for (j = 0; j < 8; j++) {
                sum = (sum ^ w[j]) * 0x01000193u;
            }
        }
        v += (int)n;
        record = next_record(record);
    }
    *vertices = v;
    *probe = sum;
    return TRUE;
}

/* the records' vertices to out, as the model holds them, their strips'
 * triangles' indices to indices, and each record's count of them to
 * counts: the indices in all */
static int direct_fill(const NJS_DIRECT_GLOBAL_D8 *record, Uint32 count, struct host_vertex *out,
                       unsigned short *indices, Uint16 *counts)
{
    int sent = 0, index_count = 0;
    Uint32 k;

    for (k = 0; k < count; k++) {
        const NJS_DIRECT_VERTEX_D8 *v = (const NJS_DIRECT_VERTEX_D8 *)(record + 1);
        int first_index = index_count;
        int strip_first = sent;
        Uint32 n;

        for (n = 0; n < record->num; n++, v++) {
            struct host_vertex *o = &out[sent];
            union {
                Uint32 u;
                float f;
            } u, w;

            u.u = v->uv & 0xffff0000u;
            w.u = v->uv << 16;
            o->x = v->px;
            o->y = v->py;
            o->rhw = v->pz;
            o->u = u.f;
            o->v = w.f;
            o->base = v->base;
            o->offset = v->off;
            sent++;
            if (v->param & END_OF_STRIP) {
                /* the strip's triangles, as render.c's flush_strip takes a
                 * list's: they turn alternately, the odd ones swapped, so
                 * every one turns as the first */
                int length = sent - strip_first;
                int j;

                for (j = 2; j < length; j++) {
                    int ia = strip_first + j - 2 + (j & 1);
                    int ib = strip_first + j - 1 - (j & 1);

                    indices[index_count++] = (unsigned short)ia;
                    indices[index_count++] = (unsigned short)ib;
                    indices[index_count++] = (unsigned short)(strip_first + j);
                }
                strip_first = sent;
            }
        }
        /* a strip the record leaves open draws as the drawer's would: the
         * list's next header ends it, and the renderer drops it */
        counts[k] = (Uint16)(index_count - first_index);
        record = (const NJS_DIRECT_GLOBAL_D8 *)v;
    }
    return index_count;
}

/* each record's header, and a model parameter for its indices in run:
 * the queue past them, and the cursor past the records */
static Uint32 *direct_send(void **cursor, Uint32 count, Uint32 *queue, int run, const Uint16 *counts)
{
    const NJS_DIRECT_GLOBAL_D8 *record = (const NJS_DIRECT_GLOBAL_D8 *)*cursor;
    int first = 0;
    Uint32 k;

    for (k = 0; k < count; k++) {
        queue = send_header(queue, record);
        if (counts[k] != 0) {
            queue = send_part(queue, run, first, counts[k]);
            first += counts[k];
        }
        record = next_record(record);
    }
    *cursor = (void *)record;
    return queue;
}

/* the model from the store, written there first where it isn't: null where
 * it can't be, as when its data has just changed, the store is full, or the
 * runs' table is */
static Uint32 *direct_keep(void **cursor, Uint32 *queue, Uint32 count, int vertices, Uint32 probe,
                           const float rows[12], Float rhw_near, Float rhw_mid, unsigned serial)
{
    const void *model = *cursor;
    unsigned now = port_keep_frame();
    int id = port_keep_next(model, -1);
    struct keep_info *info;
    struct host_vertex *out;
    unsigned short *indices;
    int first, run, total;

    if (id >= 0) {
        info = port_keep_info(id);
        first = port_keep_first(id);
        if (first >= 0) {
            if (info->signature == probe && info->full == (Uint32)vertices && info->set[0].mesh_words == count) {
                run = port_run_kept(id, 0, 0, rows, rhw_near, rhw_mid, serial);
                if (run < 0) {
                    return NULL;
                }
                port_direct_kept++;
                return direct_send(cursor, count, queue, run, kept_counts + first);
            }
            /* its data changed: its vertices go, and a note of the change
             * stays, to wait before it is written again */
            {
                unsigned strikes = info->strikes < 255 ? info->strikes + 1u : 255u;

                port_direct_changed++;
                port_keep_drop(id);
                id = port_keep_note(model);
                if (id >= 0) {
                    info = port_keep_info(id);
                    info->strikes = (Uint8)strikes;
                    info->quiet_until = now + (30u << (strikes < 6 ? strikes : 6));
                }
            }
            return NULL;
        }
        if (now < info->quiet_until) {
            return NULL;
        }
    }
    id = port_keep_begin(model, id, vertices, &out, &indices);
    if (id < 0 || out == NULL) {
        return NULL;
    }
    first = port_keep_first(id);
    total = direct_fill((const NJS_DIRECT_GLOBAL_D8 *)model, count, out, indices, kept_counts + first);
    info = port_keep_info(id);
    info->signature = probe;
    info->full = (Uint32)vertices;
    info->built = now;
    info->sets = 1;
    info->set[0].first = 0;
    info->set[0].count = (Uint16)vertices;
    info->set[0].indices = (Uint32)total;
    info->set[0].mesh_words = count;
    port_direct_built++;
    run = port_run_kept(id, 0, 0, rows, rhw_near, rhw_mid, serial);
    if (run < 0) {
        return NULL;
    }
    return direct_send(cursor, count, queue, run, kept_counts + first);
}

static unsigned direct_serial;

/* njDirectDrawD8's place in njDirectDrawObject (sdk/ninja/njDirectClipLit.c)
 * for a model it draws without the near clip: the model as a run where the
 * host can take it, from the store or the arena, else the drawer's. opaque
 * is TRUE for the model's opaque records, which alone go as a run */
Uint32 *port_direct_draw_d8(const struct direct_lighting *light, void **cursor, Uint32 *queue, Uint32 count,
                            const NJS_DIRECT_HEAD *head, Bool opaque)
{
    struct host_vertex *out;
    unsigned short *indices;
    int vertex_room, index_room, vertices, run, total;
    Uint32 probe;
    Float rhw_near, rhw_mid;
    float rows[12];
    unsigned serial;
    Uint32 *sent;

    if (!port_direct_runs || !opaque || count == 0 || !direct_fits(head, light, &rhw_near, &rhw_mid) ||
        !direct_scan((const NJS_DIRECT_GLOBAL_D8 *)*cursor, count, &vertices, &probe) || vertices == 0) {
        port_direct_left++;
        return njDirectDrawD8(light, cursor, queue, count);
    }
    direct_rows(light, rows);
    serial = ++direct_serial;
    if (port_profile) {
        port_counts.drawer_vertices += (unsigned)vertices;
        port_counts.gpu_vertices += (unsigned)vertices;
    }
    if (port_direct_keep && count <= (Uint32)vertices && vertices <= PORT_STORE_MAX) {
        sent = direct_keep(cursor, queue, count, vertices, probe, rows, rhw_near, rhw_mid, serial);
        if (sent != NULL) {
            return sent;
        }
    }
    run = count <= SCRATCH_RECORDS ? port_run_begin(&out, &vertex_room, &indices, &index_room) : -1;
    if (run < 0 || vertices > vertex_room || 3 * vertices > index_room) {
        /* begun, not ended: the run's slot stays free */
        port_direct_left++;
        return njDirectDrawD8(light, cursor, queue, count);
    }
    port_direct_taken++;
    total = direct_fill((const NJS_DIRECT_GLOBAL_D8 *)*cursor, count, out, indices, scratch_counts);
    port_run_end(run, vertices, total, 0, rows, rhw_near, rhw_mid, serial);
    return direct_send(cursor, count, queue, run, scratch_counts);
}
