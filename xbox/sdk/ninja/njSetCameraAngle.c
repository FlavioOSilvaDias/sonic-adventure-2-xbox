/* njSetCameraAngle: c's view angle becomes ang. the port compiles this in
 * place of sdk/ninja/njSetCameraAngle.c, whose body is one SH-4 store */
#include <ninja.h>

void(njSetCameraAngle)(NJS_CAMERA *c, Angle ang)
{
    c->ang = ang;
}
