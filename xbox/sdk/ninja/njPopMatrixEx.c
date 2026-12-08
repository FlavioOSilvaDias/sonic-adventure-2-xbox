/* njPopMatrixEx: pop one matrix off Ninja's stack, and load the one then on
 * top into XMTRX. FALSE where the stack holds one. the port compiles this in
 * place of sdk/ninja/njPopMatrixEx.c, whose pop is SH-4 assembly. the test
 * is the shipped one, of the decremented depth as a signed word */
#include <ninja.h>

#include "xbox/include/sh4.h"
#include "xbox/sdk/ninja/njstack.h"

Bool(njPopMatrixEx)(void)
{
    Uint32 depth = (Uint32)_nj_stack_size_ - 1;

    if ((Sint32)depth <= 0) {
        return FALSE;
    }
    _nj_stack_size_ = (Sint32)depth;
    _nj_current_matrix_ptr_--;
    sh4_xmtrx_set((const Float *)_nj_current_matrix_ptr_);
    return TRUE;
}
