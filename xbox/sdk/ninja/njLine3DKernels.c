/* njCalcPoint3DLine, njCalcLine3D and njCalcLine3DClip for the port, in place
 * of sdk/ninja/njLine3DKernels.src: engine/dc/line.c's C without SH4ZAM. each
 * float comes from the shipped operations on the same operands, in the same
 * order, but two that the shipped kernels leave infinite or not a number: a
 * point at a view z of 0 lands at the screen's centre with a depth of 0, and a
 * line whose ends project to one point has no width */
#include <kamui.h>
#include <machine.h>
#include <ninja.h>
#include <nj_km.h>
#include <nj_line.h>
#include <sg_xpt.h>

#include "engine/dc/draw_transform.h"


Int njCalcPoint3DLine(const NJS_POINT3 *points, struct line_point *out,
                      Int count)
{
    Int at_or_behind = 0;
    Int i;

    for (i = 0; i < count; ++i) {
        struct vector4 view =
            xmtrx_transform(points[i].x, points[i].y, points[i].z, 1.0F);
        Float inverse_depth;

        /* w is 1 where XMTRX is affine. a point whose z isn't above w is
         * then at or behind the near plane */
        if (!(view.z > view.w)) {
            ++at_or_behind;
        }
        if (view.z == 0.0F) {
            out[i].screen_x = line_projection.center_x;
            out[i].screen_y = line_projection.center_y;
            out[i].depth = 0.0F;
            out[i].inverse_depth = 0.0F;
            continue;
        }
        inverse_depth = view.w / view.z;
        out[i].screen_x = ((view.x * line_projection.scale_x) * inverse_depth) +
                          line_projection.center_x;
        out[i].screen_y = ((view.y * line_projection.scale_y) * inverse_depth) +
                          line_projection.center_y;
        out[i].depth = view.z;
        out[i].inverse_depth = inverse_depth;
    }
    return at_or_behind;
}

/* write the line from start to end as a sprite at line_cursor, a store queue
 * address. the sprite reaches line_half_width to each side of the line.
 * line_cursor moves past the sprite. each prefetch writes out one store queue,
 * half the sprite */
static void send_line(const struct line_point *start,
                      const struct line_point *end)
{
    Float delta_x = end->screen_x - start->screen_x;
    Float delta_y = end->screen_y - start->screen_y;
    Float length2 = (delta_y * delta_y) + (delta_x * delta_x);
    Float inverse_length = length2 > 0.0F ? fsrra(length2) : 0.0F;
    Float offset_x = (delta_x * inverse_length) * line_half_width;
    Float offset_y = (delta_y * inverse_length) * line_half_width;
    KMVERTEX16 *sprite = (KMVERTEX16 *)line_cursor;

    sprite->ParamControlWord = KM_VERTEXPARAM_ENDOFSTRIP;
    sprite->fAX = start->screen_x + offset_y;
    sprite->fAY = start->screen_y - offset_x;
    sprite->fAZ = start->inverse_depth;
    sprite->fBX = end->screen_x + offset_y;
    sprite->fBY = end->screen_y - offset_x;
    sprite->fBZ = end->inverse_depth;
    sprite->fCX = end->screen_x - offset_y;
    prefetch(sprite);
    sprite->fCY = end->screen_y + offset_x;
    sprite->fCZ = end->inverse_depth;
    sprite->fDX = start->screen_x - offset_y;
    sprite->fDY = start->screen_y + offset_x;
    prefetch((Uint32 *)sprite + SQ_WORDS);
    line_cursor = (Uint32 *)(sprite + 1);
}

void njCalcLine3D(const struct line_point *points, Int count, Int stride)
{
    Int i;

    for (i = 0; i < count; ++i) {
        send_line(points, points + 1);
        points = (const struct line_point *)((const Uint8 *)points + stride);
    }
}

void njCalcLine3DClip(const struct line_point *points)
{
    Bool first_behind = points[0].depth < NEAR_Z;
    Bool second_behind = points[1].depth < NEAR_Z;

    if (first_behind != second_behind) {
        njCalcLine3DNearClip((const Float *)points);
    } else if (!first_behind) {
        send_line(points, points + 1);
    }
}
