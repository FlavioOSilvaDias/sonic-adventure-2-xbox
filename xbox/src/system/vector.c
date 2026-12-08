/* vector arithmetic, and matrix_push_unit, which matrix.h declares. the
 * port compiles this in place of src/system/vector.c, which lies under
 * DREAMCAST: vector_sum and vector_diff are its non-matching side, the rest
 * its SH-4 assembly as C, each FMUL, FSUB, FMAC and FIPR one of sh4.h's
 * models or C's operator in the body's order */
#include <ninja.h>

#include "system/matrix.h"
#include "system/vector.h"
#include "xbox/include/sh4.h"

void vector_sum(const NJS_VECTOR *first, const NJS_VECTOR *second,
                NJS_VECTOR *out)
{
    NJS_VECTOR result;

    result.x = first->x + second->x;
    result.y = first->y + second->y;
    result.z = first->z + second->z;
    *out = result;
}

void vector_diff(const NJS_VECTOR *first, const NJS_VECTOR *second,
                 NJS_VECTOR *out)
{
    NJS_VECTOR result;

    result.x = first->x - second->x;
    result.y = first->y - second->y;
    result.z = first->z - second->z;
    *out = result;
}

/* FIPR of (first - from, 0) and (second - from, 0) */
Float vector_dot_from(const NJS_POINT3 *from, const NJS_POINT3 *first,
                      const NJS_POINT3 *second)
{
    return sh4_fipr(second->x - from->x, second->y - from->y,
                    second->z - from->z, 0.0F, first->x - from->x,
                    first->y - from->y, first->z - from->z, 0.0F);
}

/* njPushMatrixEx's push, then the unit matrix made current and stored in
 * the new slot. FALSE, with nothing pushed, where the stack is full */
Bool matrix_push_unit(void)
{
    static const Float unit[16] = {1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F,
                                   0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F,
                                   0.0F, 0.0F, 0.0F, 1.0F};

    if (!(njPushMatrixEx)()) {
        return FALSE;
    }
    sh4_xmtrx_set(unit);
    sh4_xmtrx_get((Float *)_nj_current_matrix_ptr_);
    return TRUE;
}

/* the distance from from to to: x's square, then y's and z's by FMAC, and
 * FSQRT of the sum, +0 where the sum is 0 */
Float vector_distance(const NJS_POINT3 *from, const NJS_POINT3 *to)
{
    Float x = from->x - to->x;
    Float y = from->y - to->y;
    Float z = from->z - to->z;
    Float sum = sh4_fmac(z, z, sh4_fmac(y, y, x * x));

    if (sum == 0.0F) {
        return 0.0F;
    }
    return __builtin_sqrtf(sum);
}
