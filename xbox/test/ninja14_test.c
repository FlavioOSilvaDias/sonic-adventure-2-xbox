/* the second game's Ninja bodies the first's port has no C of, against
 * xbox/sdk/ninja/: njRotateEx, njCalcPoints, njPushMatrixEx and
 * njPopMatrixEx, njTranslateEx and njScaleEx, njRoundUp, njSetCameraAngle
 * and njRollCameraInterest. the SH-4 run takes the original bodies as
 * all.sh splits them from SHC's side, with the bodies they call */
#include "harness.h"

typedef float Matrix[16];
typedef struct {
    float x, y, z;
} Vector;
typedef struct {
    float px, py, pz;
    float vx, vy, vz;
    int roll;
    int ang;
    float n_clip;
    float f_clip;
    Vector lx, ly;
} Camera;

/* njGlobal.c's and njCamera's, which the harness defines on both runs */
int _nj_stack_size_;
int _nj_max_stack_size_;
int _nj_matrix_flag_;
Matrix *_nj_current_matrix_ptr_;
Matrix _nj_camera_matrix_;
__attribute__((aligned(32))) Matrix _nj_unit_matrix_ = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

void njRotateEx(int *ang, int lv);
void njCalcPoints(Matrix *m, Vector *ps, Vector *pd, int num);
int njPushMatrixEx(void);
int njPopMatrixEx(void);
void njTranslateEx(Vector *v);
void njScaleEx(Vector *v);
float njRoundUp(float n);
void njSetCameraAngle(Camera *c, int ang);
void njRollCameraInterest(Camera *c, int ang);

/* the runtime's ceilf, the same C on both runs: the test checks njRoundUp's
 * use of it */
float ceilf(float x)
{
    float whole;

    if (!(x < 8388608.0F && x > -8388608.0F)) {
        return x;
    }
    whole = (float)(int)x;
    return whole < x ? whole + 1.0F : whole;
}

static void put(const float *m, int count)
{
    int k;

    for (k = 0; k < count; k++) {
        harness_float(m[k]);
    }
}

static void put_xmtrx(void)
{
    Matrix x;

    harness_store_xmtrx(x);
    put(x, 16);
}

static void fill(float *m, int count, float range)
{
    int k;

    for (k = 0; k < count; k++) {
        m[k] = harness_value(range);
    }
}

int main(void)
{
    static Matrix stack[8];
    unsigned i;

    harness_fpu();
    for (i = 0; i < 1000; i++) {
        Matrix m, x;
        Vector points[5], out[5], v;
        Camera c;
        int ang[3];
        int k;

        /* the turns, each angle 0 in a quarter of the cases, which the
         * body skips */
        fill(x, 16, 4.0F);
        for (k = 0; k < 3; k++) {
            ang[k] = (harness_random() % 4 == 0) ? 0 : (int)(harness_random() & 0xffff);
        }
        harness_load_xmtrx(x);
        njRotateEx(ang, (int)(i % 3) - 1);
        harness_begin("rotate_ex", i);
        put_xmtrx();
        harness_end();

        /* points by XMTRX and by a matrix, the output over the input in a
         * third of the cases */
        fill(m, 16, 3.0F);
        fill((float *)points, 15, 100.0F);
        for (k = 0; k < 15; k++) {
            ((float *)out)[k] = 0.0F;
        }
        harness_load_xmtrx(x);
        njCalcPoints(0, points, (i % 3 == 0) ? points : out, 1 + (int)(i % 5));
        harness_begin("points_x", i);
        put((i % 3 == 0) ? (float *)points : (float *)out, 15);
        harness_end();
        fill((float *)points, 15, 100.0F);
        for (k = 0; k < 15; k++) {
            ((float *)out)[k] = 0.0F;
        }
        njCalcPoints(&m, points, out, 1 + (int)(i % 5));
        harness_begin("points_m", i);
        put((float *)out, 15);
        harness_end();

        /* the stack's push and pop, at its depths' edges */
        _nj_max_stack_size_ = 4;
        _nj_stack_size_ = (int)(i % 5);
        _nj_current_matrix_ptr_ = &stack[i % 5];
        fill((float *)stack, 16 * 8, 5.0F);
        harness_load_xmtrx(x);
        harness_begin("push_ex", i);
        harness_hex((unsigned)njPushMatrixEx());
        harness_hex((unsigned)_nj_stack_size_);
        harness_hex((unsigned)(_nj_current_matrix_ptr_ - stack));
        put((float *)stack, 16 * 8);
        harness_end();
        harness_begin("pop_ex", i);
        harness_hex((unsigned)njPopMatrixEx());
        harness_hex((unsigned)_nj_stack_size_);
        harness_hex((unsigned)(_nj_current_matrix_ptr_ - stack));
        put_xmtrx();
        harness_end();

        /* the move and the scale of XMTRX */
        fill(x, 16, 4.0F);
        fill(&v.x, 3, 50.0F);
        harness_load_xmtrx(x);
        njTranslateEx(&v);
        njScaleEx(&v);
        harness_begin("move_scale_ex", i);
        put_xmtrx();
        harness_end();

        /* rounding away from 0 */
        harness_begin("round_up", i);
        harness_float(njRoundUp(harness_value(1000.0F)));
        harness_float(njRoundUp(harness_value(2.0F)));
        harness_end();

        /* the camera's angle and roll */
        fill(&c.px, 6, 1.0F);
        c.roll = (int)(harness_random() & 0xffff);
        fill(&c.n_clip, 8, 1.0F);
        njSetCameraAngle(&c, (int)(harness_random() & 0xffff));
        njRollCameraInterest(&c, (int)(harness_random() & 0xffff));
        harness_begin("camera", i);
        harness_hex((unsigned)c.roll);
        harness_hex((unsigned)c.ang);
        put(&c.n_clip, 8);
        put((float *)_nj_camera_matrix_, 16);
        harness_end();
    }
    return 0;
}
