/* Ninja's current matrix, XMTRX, against a matrix in memory. the port
 * compiles this in place of src/system/matrix.c, whose bodies are SH-4
 * assembly. each product row is one FTRV, a row vector times a matrix, as
 * sh4.h's sh4_ftrv forms it: so matrix_multiply_before's XMTRX becomes
 * matrix times XMTRX, and matrix_multiply_after's XMTRX times matrix. the
 * bodies' FSCHG pair moves and FRCHG swaps only move floats */
#include <ninja.h>

#include "system/matrix.h"
#include "xbox/include/sh4.h"

void matrix_multiply_before(const NJS_MATRIX *matrix)
{
    const Float *rows = (const Float *)matrix;
    Float xf[16];
    int i;

    sh4_xmtrx_get(xf);
    for (i = 0; i < 4; i++) {
        sh4_ftrv(xf, rows + 4 * i, sh4_xmtrx + 4 * i);
    }
}

void matrix_set(const NJS_MATRIX *matrix)
{
    sh4_xmtrx_set((const Float *)matrix);
}

void matrix_get(NJS_MATRIX *matrix)
{
    sh4_xmtrx_get((Float *)matrix);
}

void matrix_multiply_after(const NJS_MATRIX *matrix)
{
    const Float *by = (const Float *)matrix;
    int i;

    for (i = 0; i < 4; i++) {
        sh4_ftrv(by, sh4_xmtrx + 4 * i, sh4_xmtrx + 4 * i);
    }
}

/* matrix_multiply_after, with matrix loaded as pairs: the same products */
void matrix_multiply_after_pairs(const NJS_MATRIX *matrix)
{
    matrix_multiply_after(matrix);
}
