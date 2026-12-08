/* njScaleEx: put a scale by v's x, y and z before the current matrix,
 * XMTRX. the port compiles this in place of sdk/ninja/njScaleEx.c, whose
 * body is SH-4 assembly: XMTRX's rows 0, 1 and 2 times x, y and z, one FMUL
 * a float, as njscale.h's nj_scale forms them for a null matrix */
#include <ninja.h>

#include "xbox/sdk/ninja/njscale.h"

void(njScaleEx)(NJS_VECTOR *v)
{
    nj_scale(NULL, v->x, v->y, v->z);
}
