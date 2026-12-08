/* Ninja's Chunk vertex kernels and njMem.src's copies, as tools/sh2c.py
 * translates them for the port (pc.mk), against the shipped assembly: each
 * kernel transforms a vertex list by XMTRX into its buffer and its queue,
 * sq, and the test compares the return and both whole, so it needs no
 * vertex format. the I kernels, whose vertices hold indices, and VNNF, which
 * takes a weight table's head, are left out.
 * the kernels named here read no global: the work record, the list and
 * XMTRX are all they take */
#include "harness.h"

/* nj_cnk.h's struct nj_cnk_easy_work and nj_cnk_simple_work, alike */
struct work {
    float light[3];
    float inten;
    float ambient;
    int nbvertex;
    void *vertices;
    void *buf;
    unsigned *sq;
    float dist_x, dist_y, cx, cy;
    unsigned reserved[3];
};

#define KERNELS(X)                                                             \
    X(njCnkEasyVertexV)                                                        \
    X(njCnkEasyVertexV1)                                                       \
    X(njCnkEasyVertexVD8)                                                      \
    X(njCnkEasyVertexVN)                                                       \
    X(njCnkEasyVertexVN1)                                                      \
    X(njCnkEasyVertexVND8)                                                     \
    X(njCnkEasyVertexVNX)                                                      \
    X(njCnkEasyVertexVNX1)                                                     \
    X(njCnkEasyVertexSHV)                                                      \
    X(njCnkEasyVertexSHVN)                                                     \
    X(njCnkSimpleVertexV)                                                      \
    X(njCnkSimpleVertexV1)                                                     \
    X(njCnkSimpleVertexVD8)                                                    \
    X(njCnkSimpleVertexVN)                                                     \
    X(njCnkSimpleVertexVN1)                                                    \
    X(njCnkSimpleVertexSHV)                                                    \
    X(njCnkSimpleVertexSHVN)

#define DECLARE(name) int name(struct work *work);
KERNELS(DECLARE)

void njMemCopy32(void *dst, const void *src, int num);
void njMemCopy16(void *dst, const void *src, int num);
void njMemCopy8(void *dst, const void *src, int num);

#define MAX_VERTICES 9
/* room for the largest vertex, 16 words, and the largest buffer entry */
static float vertices[MAX_VERTICES * 16] __attribute__((aligned(32)));
static float buf[MAX_VERTICES * 16 + 16] __attribute__((aligned(32)));
static float sq[MAX_VERTICES * 16 + 16] __attribute__((aligned(32)));

static void put(const float *at, int count)
{
    int k;

    for (k = 0; k < count; k++) {
        harness_float(at[k]);
    }
}

static void run(const char *name, int (*kernel)(struct work *), unsigned i)
{
    struct work w;
    float x[16];
    int k;

    for (k = 0; k < 16; k++) {
        x[k] = harness_value(2.0F);
    }
    /* z past the far plane in a quarter of the vertices, and never 0 */
    for (k = 0; k < MAX_VERTICES * 16; k++) {
        vertices[k] = harness_value(50.0F);
        if (k % 4 == 2 && vertices[k] > -1.0F && vertices[k] < 1.0F) {
            vertices[k] = 2.0F;
        }
    }
    for (k = 0; k < MAX_VERTICES * 16 + 16; k++) {
        buf[k] = 0.0F;
        sq[k] = 0.0F;
    }
    for (k = 0; k < 3; k++) {
        w.light[k] = harness_value(1.0F);
    }
    w.inten = harness_value(1.0F);
    w.ambient = harness_value(1.0F);
    w.nbvertex = 1 + (int)(i % MAX_VERTICES);
    w.vertices = vertices;
    w.buf = buf;
    w.sq = (unsigned *)sq;
    w.dist_x = harness_value(400.0F);
    w.dist_y = harness_value(400.0F);
    w.cx = harness_value(320.0F);
    w.cy = harness_value(240.0F);
    w.reserved[0] = w.reserved[1] = w.reserved[2] = 0;
    harness_load_xmtrx(x);
    harness_begin(name, i);
    harness_hex((unsigned)kernel(&w));
    put(buf, MAX_VERTICES * 16 + 16);
    put(sq, MAX_VERTICES * 16 + 16);
    harness_end();
}

int main(void)
{
    static unsigned from[96] __attribute__((aligned(32)));
    static unsigned to[96] __attribute__((aligned(32)));
    unsigned i;
    int k;

    harness_fpu();
    for (i = 0; i < 200; i++) {
#define RUN(name) run(#name, name, i);
        KERNELS(RUN)
        for (k = 0; k < 96; k++) {
            from[k] = harness_random();
            to[k] = 0;
        }
        njMemCopy32(to, from, 1 + (int)(i % 3));
        njMemCopy16(to + 32, from + 32, 1 + (int)(i % 4));
        njMemCopy8(to + 64, from + 64, 1 + (int)(i % 4));
        harness_begin("copies", i);
        for (k = 0; k < 96; k++) {
            harness_hex(to[k]);
        }
        harness_end();
    }
    return 0;
}
