/* njPushMatrixEx: push the current matrix, XMTRX, onto Ninja's stack, which
 * keeps it as the current one. FALSE where the stack is full. the port
 * compiles this in place of sdk/ninja/njPushMatrixEx.c, whose body is SH-4
 * assembly: njPushMatrix's first store alone, XMTRX at the stack's top,
 * which moves up one */
#include <ninja.h>

#include "xbox/include/sh4.h"
#include "xbox/sdk/ninja/njstack.h"

Bool(njPushMatrixEx)(void)
{
    NJS_MATRIX *top = _nj_current_matrix_ptr_;

    if (_nj_stack_size_ >= _nj_max_stack_size_) {
        return FALSE;
    }
    _nj_stack_size_++;
    _nj_current_matrix_ptr_ = top + 1;
    sh4_xmtrx_get((Float *)top);
    return TRUE;
}
