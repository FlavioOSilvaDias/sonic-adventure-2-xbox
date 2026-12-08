/* the matrix stack's room and depth, in matrices, and njInitMatrix's flag:
 * njGlobal.c's and njGlobalMotion.c's, which only ninja_zam.h declares for
 * make dc, as njInitMatrix, njPushMatrix, njPopMatrix and njCalcVector keep
 * them. ninja.h declares _nj_stack_size_ */
#ifndef XBOX_NJSTACK_H
#define XBOX_NJSTACK_H
#include <ninja.h>

extern Sint32 _nj_max_stack_size_;
/* while it isn't 0, njCalcVector scales each vector it writes to unit
 * length */
extern Int _nj_matrix_flag_;

#endif
