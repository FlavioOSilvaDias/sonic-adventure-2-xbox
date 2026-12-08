/* njRotateEx: turn the current matrix, XMTRX, by ang's three angles, each
 * turn before the matrix: about y, x and z where lv is above 0, else about
 * z, y and x. a turn by 0 is skipped. the port compiles this in place of
 * sdk/ninja/njRotateEx.c, whose body is SH-4 assembly: each turn the two
 * FTRVs njRotateX, njRotateY and njRotateZ run for a null matrix, on the
 * same rows, so the calls give its bits */
#include <ninja.h>

void(njRotateEx)(Angle *ang, Sint32 lv)
{
    Angle x = ang[0];
    Angle y = ang[1];
    Angle z = ang[2];

    if (lv <= 0 && z != 0) {
        (njRotateZ)(NULL, z);
    }
    if (y != 0) {
        (njRotateY)(NULL, y);
    }
    if (x != 0) {
        (njRotateX)(NULL, x);
    }
    if (lv > 0 && z != 0) {
        (njRotateZ)(NULL, z);
    }
}
