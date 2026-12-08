/* njPopMatrix: pop n matrices off Ninja's stack, and load the one then on
 * top into XMTRX. FALSE where that would leave no matrix. the port compiles
 * this in place of sdk/ninja/njPopMatrix.c, whose pop is SH-4 assembly.
 * the depth's subtraction is unsigned, so only a count equal to the depth
 * fails, as the shipped comparison with one does */
#include <ninja.h>

#include "xbox/include/sh4.h"
#include "xbox/sdk/ninja/njstack.h"

Bool(njPopMatrix)(Uint32 n)
{
    Uint32 depth = (Uint32)_nj_stack_size_ - n;

    if (depth < 1) {
        return FALSE;
    }
    _nj_stack_size_ = (Sint32)depth;
    _nj_current_matrix_ptr_ -= n;
    sh4_xmtrx_set((const Float *)_nj_current_matrix_ptr_);
    return TRUE;
}
