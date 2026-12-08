/* njRollCameraInterest: roll c by ang about its view vector. the port
 * compiles this in place of sdk/ninja/njRollCameraInterest.c, whose body
 * is SH-4 assembly: ang added to roll, _nj_camera_matrix_ made a unit
 * matrix turned by ang about (vx, vy, vz), then lx and ly each turned by
 * it and made unit length, each from a copy on the stack. each call names
 * its function in parentheses, so that it reaches the function, as the
 * body's JSRs do */
#include <ninja.h>

extern NJS_MATRIX _nj_camera_matrix_;

void(njRollCameraInterest)(NJS_CAMERA *c, Angle ang)
{
    NJS_VECTOR v;

    c->roll += ang;
    (njUnitMatrix)(&_nj_camera_matrix_);
    v.x = c->vx;
    v.y = c->vy;
    v.z = c->vz;
    (njRotate)(&_nj_camera_matrix_, &v, ang);
    v = c->lx;
    (njCalcVector)(&_nj_camera_matrix_, &v, &c->lx);
    (njUnitVector)(&c->lx);
    v = c->ly;
    (njCalcVector)(&_nj_camera_matrix_, &v, &c->ly);
    (njUnitVector)(&c->ly);
}
