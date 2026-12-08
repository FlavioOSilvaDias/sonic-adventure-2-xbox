/* vertex_colors.h's functions. the port compiles this in place of
 * modules/shared/vertex_colors.c: vlist_set_color is its non-matching side,
 * the other three its SH-4 assembly as C */
#include <ninja.h>
#include <sg_xpt.h>

#include "draw/chunk.h"
#include "shared/vertex_colors.h"

/* the plain form of the hacks tagged in the matching side. it sets nothing for
 * a list of no vertices, where the matching side's loop runs on past 0 */
#include <stddef.h>
#include <stdint.h>

Sint32 vlist_set_color(Sint32 *vlist, Uint32 color)
{
    Uint32 count = CHUNK_VERTEX_COUNT(vlist);
    uintptr_t address;
    Uint32 i;

    if (count == 0) {
        return 0;
    }
    address = (uintptr_t)(vlist + CHUNK_HEAD_WORDS);
    address += offsetof(struct chunk_vertex_d8, color);
    for (i = 0; i < count; i++) {
        *(Uint32 *)address = color;
        address += sizeof(struct chunk_vertex_d8);
    }
    return 0;
}

/* the chunk type that ends a chunk list */
#define VLIST_END 255

/* each byte of color times the same byte of by, the product's high byte, as
 * the bodies' MULU.Ws and masks form them */
static Uint32 shade(Uint32 color, Uint32 by)
{
    Uint32 out = 0;
    int i;

    for (i = 0; i < 32; i += 8) {
        Uint32 product = ((color >> i) & 0xff) * ((by >> i) & 0xff);

        out |= (product >> 8) << i;
    }
    return out;
}

/* the bodies wait for ever on a word that isn't NJD_CE */
static void wait_end(Sint32 word)
{
    if (word != VLIST_END) {
        for (;;) {
        }
    }
}

Sint32 vlist_copy_shaded(Sint32 *dst, Sint32 *vlist, Uint32 color, Uint32 mask)
{
    Uint32 remaining;
    Sint32 word;

    (void)mask;
    dst[0] = vlist[0];
    dst[1] = vlist[1];
    remaining = (Uint32)vlist[1] >> 16;
    dst += 2;
    vlist += 2;
    do {
        dst[0] = vlist[0];
        dst[1] = vlist[1];
        dst[2] = vlist[2];
        dst[3] = (Sint32)shade((Uint32)vlist[3], color);
        dst += 4;
        vlist += 4;
    } while (--remaining);
    word = *vlist;
    *dst = word;
    wait_end(word);
    return 0;
}

Sint32 vlist_shade(Sint32 *vlist, Uint32 color)
{
    Uint32 remaining = (Uint32)vlist[1] >> 16;

    vlist += 2;
    do {
        vlist[3] = (Sint32)shade((Uint32)vlist[3], color);
        vlist += 4;
    } while (--remaining);
    wait_end(*vlist);
    return 0;
}

void point_midpoint(NJS_POINT3 *from, NJS_POINT3 *to, NJS_POINT3 *mid)
{
    Float x = (from->x + to->x) * 0.5F;
    Float y = (from->y + to->y) * 0.5F;
    Float z = (from->z + to->z) * 0.5F;

    mid->x = x;
    mid->z = z;
    mid->y = y;
}
