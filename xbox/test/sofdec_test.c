/* the MPEG audio decoder's synthesis filter, which AHX's voices play
 * through: xbox/sdk/sofdec/mpeg_window.c's matrix and sixteen windows
 * against the shipped mpeg_matrix.src and mpeg_window.src, on random
 * subband samples, rings and tables. each window's ring argument sits at
 * its phase's 64 floats, so the taps of each wrap as the decoder's do */
#include "harness.h"

typedef void window_fn(const float *ring, const float *window, short *pcm);
void mpeg_matrix(const float *samples, const float *matrix, float *ring);
#define WINDOWS(X) X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) X(12) X(13) X(14) X(15)
#define DECLARE(k) window_fn mpeg_window_##k;
WINDOWS(DECLARE)
#define ENTRY(k) mpeg_window_##k,
static window_fn *const windows[16] = {WINDOWS(ENTRY)};

/* the matrix and the window each with room for the cache line past them
 * that the shipped code prefetches */
static float samples[32] __attribute__((aligned(32)));
static float matrix[64 * 32 + 8] __attribute__((aligned(32)));
static float ring[1024] __attribute__((aligned(32)));
static float table[512 + 8] __attribute__((aligned(32)));
static short pcm[32];

int main(void)
{
    unsigned i;
    int k;

    harness_fpu();
    for (i = 0; i < 40; i++) {
        for (k = 0; k < 32; k++) {
            samples[k] = harness_value(1.0F);
        }
        for (k = 0; k < 64 * 32; k++) {
            matrix[k] = harness_value(1.0F);
        }
        for (k = 0; k < 1024; k++) {
            ring[k] = harness_value(1.0F);
        }
        /* the window is D times 2^31: sums near and past full scale, so
         * that FTRC saturates now and then */
        for (k = 0; k < 512; k++) {
            table[k] = harness_value(i % 4 == 0 ? 3.0e8F : 1.0e8F);
        }
        mpeg_matrix(samples, matrix, &ring[64 * (i % 16)]);
        harness_begin("matrix", i);
        for (k = 0; k < 64; k++) {
            harness_float(ring[64 * (i % 16) + k]);
        }
        harness_end();
        for (k = 0; k < 16; k++) {
            int j;

            windows[k](&ring[64 * k], table, pcm);
            harness_begin("window", i * 16 + (unsigned)k);
            for (j = 0; j < 32; j++) {
                harness_hex((unsigned)(unsigned short)pcm[j]);
            }
            harness_end();
        }
    }
    return 0;
}
