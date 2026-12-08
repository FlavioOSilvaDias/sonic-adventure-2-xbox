/* prs_decompress, which prs.h declares. the port compiles this in place of
 * src/system/prs.src, SH-4 assembly, as its comment reads the stream: a
 * control bit at a time, from the low end of a byte read whenever none is
 * left, and each item one of
 *
 *   1 b        the byte b
 *   00 x y b   copy 2x+y+2 bytes (2-5) from 256-b back (1-256)
 *   01 w       copy (w&7)+2 bytes (3-9) from 8192-(w>>3) back (1-8192)
 *   01 w n     the same, with w&7 0: copy n+1 bytes (1-256)
 *   01 0       the end
 *
 * w a little-endian word. a copy runs a byte at a time, so it may read what
 * it writes. it checks nothing, as the body doesn't */
#include <sg_xpt.h>

#include "system/prs.h"

struct prs_bits {
    const Uint8 *from;
    Uint32 control;
    int left;
};

static int prs_bit(struct prs_bits *bits)
{
    int bit;

    if (bits->left == 0) {
        bits->control = *bits->from++;
        bits->left = 8;
    }
    bit = (int)(bits->control & 1);
    bits->control >>= 1;
    bits->left--;
    return bit;
}

Sint32 prs_decompress(const void *from, void *to)
{
    struct prs_bits bits;
    Uint8 *at = to;
    Uint8 *start = to;

    bits.from = from;
    bits.control = *bits.from++;
    bits.left = 8;
    for (;;) {
        const Uint8 *source;
        Uint32 count;

        if (prs_bit(&bits)) {
            *at++ = *bits.from++;
            continue;
        }
        if (!prs_bit(&bits)) {
            count = (Uint32)prs_bit(&bits) << 1;
            count |= (Uint32)prs_bit(&bits);
            count += 2;
            source = at + (Sint32)(*bits.from++ | 0xffffff00U);
        } else {
            Uint32 word = bits.from[0] | (Uint32)bits.from[1] << 8;

            bits.from += 2;
            if (word == 0) {
                break;
            }
            source = at + (Sint32)((word >> 3) | 0xffffe000U);
            if ((word & 7) != 0) {
                count = (word & 7) + 2;
            } else {
                count = (Uint32)*bits.from++ + 1;
            }
        }
        while (count-- != 0) {
            *at++ = *source++;
        }
    }
    return (Sint32)(at - start);
}
