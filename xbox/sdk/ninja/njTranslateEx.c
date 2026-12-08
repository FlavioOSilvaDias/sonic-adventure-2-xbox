/* njTranslateEx: put a move by v before the current matrix, XMTRX. the port
 * compiles this in place of sdk/ninja/njTranslateEx.c, whose body is SH-4
 * assembly: XMTRX's row 3 becomes (v, 1) times XMTRX, by FTRV, as
 * njtranslate.h's nj_translate forms it for a null matrix */
#include <ninja.h>

#include "xbox/sdk/ninja/njtranslate.h"

void(njTranslateEx)(NJS_VECTOR *v)
{
    nj_translate(NULL, v->x, v->y, v->z);
}
