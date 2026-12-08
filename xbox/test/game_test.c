/* the game's own assembly against the port's C: src/system/vector.c's
 * vector_dot_from, vector_distance and matrix_push_unit,
 * src/system/matrix.c's products, loads and stores of XMTRX,
 * modules/chao/pose_matrix.src's two, and modules/shared/vertex_colors.c's
 * colors and midpoint */
#include "harness.h"

typedef float Matrix[16];
typedef struct {
    float x, y, z;
} Vector;

/* njGlobal.c's, which the harness defines on both runs */
int _nj_stack_size_;
int _nj_max_stack_size_;
Matrix *_nj_current_matrix_ptr_;

float vector_dot_from(Vector *from, Vector *a, Vector *b);
float vector_distance(Vector *from, Vector *to);
int matrix_push_unit(void);
void matrix_multiply_before(Matrix *m);
void matrix_multiply_after(Matrix *m);
void matrix_multiply_after_pairs(Matrix *m);
void matrix_set(Matrix *m);
void matrix_get(Matrix *m);
void garden_subtract_matrix(Matrix *m, Matrix *previous);
void garden_clear_translation(Matrix *m);
int vlist_set_color(int *vlist, unsigned color);
int vlist_shade(int *vlist, unsigned color);
int vlist_copy_shaded(int *dst, int *vlist, unsigned color, unsigned mask);
void point_midpoint(Vector *from, Vector *to, Vector *mid);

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

/* an NJD_CV_D8 chunk of count vertices, then NJD_CE */
static void chunk(int *vlist, int count)
{
    int k;

    vlist[0] = 0x2b; /* the chunk's head word, which the functions skip */
    vlist[1] = (count << 16) | (count * 4 + 1);
    for (k = 0; k < count; k++) {
        fill((float *)&vlist[2 + 4 * k], 3, 100.0F);
        vlist[2 + 4 * k + 3] = (int)harness_random();
    }
    vlist[2 + 4 * count] = 255;
}

static void put_words(const int *words, int count)
{
    int k;

    for (k = 0; k < count; k++) {
        harness_hex((unsigned)words[k]);
    }
}

int main(void)
{
    /* the matrix stack lies on a cache line, as src/main.c's does */
    static Matrix stack[8] __attribute__((aligned(32)));
    unsigned i;

    harness_fpu();
    for (i = 0; i < 1000; i++) {
        Matrix m, x, previous;
        Vector a, b, c, mid;
        int vlist[2 + 4 * 6 + 1], copy[2 + 4 * 6 + 1];
        int count = 1 + (int)(i % 6);
        unsigned color = harness_random();

        fill(&a.x, 3, 1000.0F);
        fill(&b.x, 3, 1000.0F);
        fill(&c.x, 3, 1000.0F);
        if (i % 7 == 0) {
            b = a;
        }
        harness_begin("vectors", i);
        harness_float(vector_dot_from(&c, &a, &b));
        harness_float(vector_distance(&a, &b));
        harness_end();

        _nj_max_stack_size_ = 4;
        _nj_stack_size_ = (int)(i % 5);
        _nj_current_matrix_ptr_ = &stack[i % 5];
        fill((float *)stack, 16 * 8, 5.0F);
        fill(x, 16, 4.0F);
        harness_load_xmtrx(x);
        harness_begin("push_unit", i);
        harness_hex((unsigned)matrix_push_unit());
        harness_hex((unsigned)_nj_stack_size_);
        harness_hex((unsigned)(_nj_current_matrix_ptr_ - stack));
        put((float *)stack, 16 * 8);
        put_xmtrx();
        harness_end();

        fill(m, 16, 4.0F);
        fill(x, 16, 4.0F);
        harness_load_xmtrx(x);
        matrix_multiply_before(&m);
        harness_begin("before", i);
        put_xmtrx();
        harness_end();
        harness_load_xmtrx(x);
        matrix_multiply_after(&m);
        harness_begin("after", i);
        put_xmtrx();
        harness_end();
        harness_load_xmtrx(x);
        matrix_multiply_after_pairs(&m);
        harness_begin("after_pairs", i);
        put_xmtrx();
        harness_end();
        matrix_set(&m);
        matrix_get(&previous);
        harness_begin("set_get", i);
        put(previous, 16);
        harness_end();

        fill(m, 16, 4.0F);
        fill(previous, 16, 4.0F);
        fill(x, 16, 4.0F);
        harness_load_xmtrx(x);
        garden_subtract_matrix(&m, &previous);
        garden_subtract_matrix(0, &previous);
        harness_begin("subtract", i);
        put(m, 16);
        put_xmtrx();
        harness_end();
        garden_clear_translation(&m);
        garden_clear_translation(0);
        harness_begin("clear", i);
        put(m, 16);
        put_xmtrx();
        harness_end();

        chunk(vlist, count);
        harness_begin("copy_shaded", i);
        harness_hex((unsigned)vlist_copy_shaded(copy, vlist, color, 0xffff));
        put_words(copy, 2 + 4 * count + 1);
        harness_end();
        harness_begin("shade", i);
        harness_hex((unsigned)vlist_shade(vlist, color));
        put_words(vlist, 2 + 4 * count + 1);
        harness_end();
        harness_begin("set_color", i);
        harness_hex((unsigned)vlist_set_color(vlist, color));
        put_words(vlist, 2 + 4 * count + 1);
        harness_end();

        point_midpoint(&a, &c, &mid);
        harness_begin("midpoint", i);
        put(&mid.x, 3);
        harness_end();
    }
    return 0;
}
