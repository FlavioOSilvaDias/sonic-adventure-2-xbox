/* njMirror: set m to a reflection in pl followed by m, or the current
 * matrix, XMTRX, where m is null. the port compiles this in place of
 * sdk/ninja/njMirror.c, whose body is SH-4 assembly: the reflection's
 * matrix built on the stack, I - 2nn' with the translation 2(p.n)n, n
 * being pl's vector and p its point, then njMultiMatrix(m, it).
 *
 * each product and sum here is one of the body's FMULs or FADDs, in its
 * order: no FMAC, and each -2 a product of its own */
#include <ninja.h>

#include "xbox/include/sh4.h"

void(njMirror)(NJS_MATRIX *m, NJS_PLANE *pl)
{
    Float vx = pl->vx;
    Float vy = pl->vy;
    Float vz = pl->vz;
    /* the body sums z's product with x's, then y's, and doubles that */
    Float twice = ((pl->pz * vz + pl->px * vx) + pl->py * vy) * 2.0F;
    Float xy = vy * vx * -2.0F;
    Float xz = vx * vz * -2.0F;
    Float yz = vy * vz * -2.0F;
    NJS_MATRIX r;
    Float *c = (Float *)&r;

    c[0] = vx * vx * -2.0F + 1.0F;
    c[1] = xy;
    c[2] = xz;
    c[3] = 0.0F;
    c[4] = xy;
    c[5] = vy * vy * -2.0F + 1.0F;
    c[6] = yz;
    c[7] = 0.0F;
    c[8] = xz;
    c[9] = yz;
    c[10] = vz * vz * -2.0F + 1.0F;
    c[11] = 0.0F;
    c[12] = vx * twice;
    c[13] = vy * twice;
    c[14] = vz * twice;
    c[15] = 1.0F;
    (njMultiMatrix)(m, &r);
}
