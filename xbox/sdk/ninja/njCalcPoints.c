/* njCalcPoints: pd[i] = (ps[i], 1) times m, or the current matrix, XMTRX,
 * where m is null, for num points. the port compiles this in place of
 * sdk/ninja/njCalcPoints.c, whose body is SH-4 assembly: for a null m, an
 * FTRV a point, the next point read before the last one's result is
 * stored; for m in memory, a FIPR of (ps[i], 1) with each of m's first
 * three columns, each stored as it's made.
 *
 * the shipped null-m loop also reads ps[num], the point past the last
 * (@bug memory in the source); this reads only the num points */
#include <ninja.h>

#include "xbox/include/sh4.h"

void(njCalcPoints)(NJS_MATRIX *m, NJS_POINT3 *ps, NJS_POINT3 *pd, Int num)
{
    Int i;

    if (num <= 0) {
        return;
    }
    if (m == NULL) {
        Float in[4] = {ps[0].x, ps[0].y, ps[0].z, 1.0F};
        Float out[4];

        for (i = 0; i < num; i++) {
            sh4_xmtrx_ftrv(in, out);
            if (i + 1 < num) {
                in[0] = ps[i + 1].x;
                in[1] = ps[i + 1].y;
                in[2] = ps[i + 1].z;
            }
            pd[i].z = out[2];
            pd[i].y = out[1];
            pd[i].x = out[0];
        }
        return;
    }
    {
        const Float *c = (const Float *)m;

        for (i = 0; i < num; i++) {
            Float x = ps[i].x;
            Float y = ps[i].y;
            Float z = ps[i].z;

            pd[i].x = sh4_fipr(x, y, z, 1.0F, c[0], c[4], c[8], c[12]);
            pd[i].y = sh4_fipr(x, y, z, 1.0F, c[1], c[5], c[9], c[13]);
            pd[i].z = sh4_fipr(x, y, z, 1.0F, c[2], c[6], c[10], c[14]);
        }
    }
}
