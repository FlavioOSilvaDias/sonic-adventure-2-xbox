/* njRoundUp: n rounded away from 0, by the runtime's ceilf of |n|, negated
 * where n is below 0. the port compiles this in place of
 * sdk/ninja/njRoundUp.c, whose body is SH-4 assembly, as njRoundOff is with
 * floorf. the call names ceilf in parentheses, so it reaches the runtime's,
 * as the body's does */
#include <mathf.h>
#include <ninja.h>
#include <sg_xpt.h>

Float(njRoundUp)(Float n)
{
    if (0.0F > n) {
        return -(ceilf)(__builtin_fabsf(n));
    }
    return (ceilf)(__builtin_fabsf(n));
}
