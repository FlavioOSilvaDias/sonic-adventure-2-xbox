/* the port's XMTRX (xbox/include/sh4.h), which 1ST_READ.BIN holds for every
 * image, and the Dreamcast engine's names for it and for the FPU's
 * instructions (engine/dc/fpu.h), which its kernels' C takes on x86:
 * dc_xmtrx is sh4_xmtrx itself, as the console has one register, and
 * dc_fipr, dc_ftrv and dc_fsca are sh4.h's models */
#include <stdint.h>

#include "engine/dc/fpu.h"
#include "xbox/include/sh4.h"

Float sh4_xmtrx[16] __attribute__((aligned(64)));
extern float dc_xmtrx[16] __attribute__((alias("sh4_xmtrx")));

float dc_fipr(const float fvm[4], const float fvn[4])
{
    return sh4_fipr(fvm[0], fvm[1], fvm[2], fvm[3], fvn[0], fvn[1], fvn[2], fvn[3]);
}

void dc_ftrv(const float xmtrx[16], float vector[4])
{
    sh4_ftrv(xmtrx, vector, vector);
}

dc_sincos_t dc_fsca(uint32_t angle)
{
    struct sh4_sincos pair = port_sincos16((unsigned short)angle);
    dc_sincos_t out;

    out.sin = pair.sin;
    out.cos = pair.cos;
    return out;
}

/* the C library's fused multiply-add, which the non-matching side calls
 * for an FMAC (XBOX.md#how-the-port-is-made): the SH-4's, as sh4.h models it */
float fmaf(float a, float b, float c)
{
    return sh4_fmac(a, b, c);
}
