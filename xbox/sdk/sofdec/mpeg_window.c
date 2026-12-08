/* the synthesis filter's matrixing and windowing of the MPEG audio decoder,
 * which AHX data, the voices, plays through: make pc compiles this in place
 * of sdk/sofdec/mpeg_matrix.src and mpeg_window.src, whose comments give
 * each call's contract. the sums take the shipped code's order: FIPR's four
 * products at a time (sh4.h's model), each added in turn to a sum that
 * starts at 0 */
#include <sg_xpt.h>
#include <sh4.h>

/* the matrix's rows and a row's subband samples, the window's samples a
 * call makes, a sample's taps, and the ring's floats */
#define ROWS 64
#define SUBBANDS 32
#define SAMPLES 32
#define TAPS 16
#define RING 1024
/* the floats from an even tap to the next, and from an odd one, and the
 * ring's floats from one phase to the next */
#define LONG_STEP 96
#define SHORT_STEP 32
#define PHASE_STEP 64

static inline Float fipr4(const Float *a, const Float *b)
{
    return sh4_fipr(a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3]);
}

void mpeg_matrix(const Float *samples, const Float *matrix, Float *ring)
{
    int i, k;

    for (i = 0; i < ROWS; i++) {
        Float sum = 0.0F;

        for (k = 0; k < SUBBANDS; k += 4) {
            sum += fipr4(&samples[k], &matrix[SUBBANDS * i + k]);
        }
        ring[i] = sum;
    }
}

/* phase k's window: ring points at float PHASE_STEP * k of the ring, and a
 * tap past the ring's end wraps to its start. pcm[j] is the high 16 bits
 * of FTRC's 32-bit integer, the integer divided by 65536 rounded toward
 * minus infinity */
static void window(int k, const Float *ring, const Float *table, Sint16 *pcm)
{
    const Float *base = ring - PHASE_STEP * k;
    int j, i;

    for (j = 0; j < SAMPLES; j++) {
        Float taps[TAPS];
        int at = PHASE_STEP * k + j;
        Float sum = 0.0F;

        for (i = 0; i < TAPS; i++) {
            taps[i] = base[at % RING];
            at += i % 2 == 0 ? LONG_STEP : SHORT_STEP;
        }
        for (i = 0; i < TAPS; i += 4) {
            sum += fipr4(&table[TAPS * j + i], &taps[i]);
        }
        pcm[j] = (Sint16)(sh4_ftrc(sum) >> 16);
    }
}

#define WINDOW(k)                                                              \
    void mpeg_window_##k(const Float *ring, const Float *table, Sint16 *pcm)  \
    {                                                                          \
        window(k, ring, table, pcm);                                           \
    }
WINDOW(0)
WINDOW(1)
WINDOW(2)
WINDOW(3)
WINDOW(4)
WINDOW(5)
WINDOW(6)
WINDOW(7)
WINDOW(8)
WINDOW(9)
WINDOW(10)
WINDOW(11)
WINDOW(12)
WINDOW(13)
WINDOW(14)
WINDOW(15)
