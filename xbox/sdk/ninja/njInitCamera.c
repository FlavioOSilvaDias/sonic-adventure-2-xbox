/* njInitCamera: camera at the origin, looking down -z, a 60 degree view,
 * clipped from -1 to -60000. the port compiles this in place of
 * sdk/ninja/njInitCamera.c, whose shipped body is SH-4 assembly; this is
 * its non-matching side, which stores the same values in C */
#include <ninja.h>

void njInitCamera(NJS_CAMERA *camera)
{
    camera->px = 0.0F;
    camera->py = 0.0F;
    camera->pz = 0.0F;
    camera->vx = 0.0F;
    camera->vy = 0.0F;
    camera->vz = -1.0F;
    camera->roll = 0;
    camera->ang = NJM_DEG_ANG(60);
    camera->n_clip = -1.0F;
    camera->f_clip = -60000.0F;
    camera->lx.x = 1.0F;
    camera->lx.y = 0.0F;
    camera->lx.z = 0.0F;
    camera->ly.x = 0.0F;
    camera->ly.y = 1.0F;
    camera->ly.z = 0.0F;
}
