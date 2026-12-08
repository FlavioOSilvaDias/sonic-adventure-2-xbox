/* the body pose's two matrix operations, which chao/body_pose.h declares.
 * the port compiles this in place of modules/chao/pose_matrix.src, SH-4
 * assembly. a null matrix stands for Ninja's current one, XMTRX */
#include <ninja.h>

#include "chao/body_pose.h"
#include "xbox/include/sh4.h"

/* matrix less previous, float by float. in memory the body stores the
 * first 15 differences: it forms the last in its RTS's delay slot and
 * never stores it */
void garden_subtract_matrix(NJS_MATRIX *matrix, NJS_MATRIX *previous)
{
    const Float *by = (const Float *)previous;
    Float *at = matrix != NULL ? (Float *)matrix : sh4_xmtrx;
    int count = matrix != NULL ? 15 : 16;
    int k;

    for (k = 0; k < count; k++) {
        at[k] -= by[k];
    }
}

/* the matrix's last row becomes (0, 0, 0, 1) */
void garden_clear_translation(NJS_MATRIX *matrix)
{
    Float *at = matrix != NULL ? (Float *)matrix : sh4_xmtrx;

    at[12] = 0.0F;
    at[13] = 0.0F;
    at[14] = 0.0F;
    at[15] = 1.0F;
}
