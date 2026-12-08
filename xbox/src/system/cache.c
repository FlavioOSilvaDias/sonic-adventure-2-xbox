/* operand-cache control and the parent of Ninja's current matrix. the port
 * compiles this in place of src/system/cache.c, whose bodies are SH-4
 * assembly. x86's caches keep memory coherent on their own, so emptying
 * the operand cache writes nothing back; what stays is the body's other
 * effect, which leaves every interrupt unmasked, whatever the mask was */
#include <machine.h>
#include <ninja.h>

#include "system/cache.h"
#include "xbox/include/sh4.h"

void fun_8c0187a0(void)
{
}

void fun_8c0187b4(void)
{
}

void fun_8c018818(void)
{
}

void cache_empty(void)
{
    set_imask(0);
}

Bool matrix_load_parent(void)
{
    sh4_xmtrx_set((const Float *)(_nj_current_matrix_ptr_ - 1));
    return TRUE;
}
