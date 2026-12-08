/* G2 DMA: Shinobi's trigger, on the port's bus (g2.h). the transfer is a
 * copy, done at once, between root bus memory and sound RAM, and the
 * channel's end interrupt follows at the next blank, which runs
 * syG2DmaEndIntrruptHandler through the channel's chain as the console's
 * interrupt does (xbox/port/system.c). a transfer to the AICA's registers
 * goes through the host, a word at a time. the channel's start register,
 * which syG2DmaIsBusy reads, stays clear: the copy is over when the call
 * returns */
#include <machine.h>
#include <sg_syg2.h>
#include <sg_xpt.h>
#include <sy_g2_work.h>

#include "xbox/sdk/shinobi/g2.h"

volatile Uint32 port_g2_dma_ended;

SYE_G2_ERR syG2DmaTrigger(SYG2DMA handle, SYE_G2_DMA_TRIGGER trigger)
{
    struct sy_g2_dma *dma = (struct sy_g2_dma *)handle;
    Uint32 length = dma->sz & SY_G2_DMA_SZ_BYTES;
    Uint8 *root = (Uint8 *)((dma->root_bus_adr & 0x1fffffffu) | 0xa0000000u);
    Uint8 *g2 = (Uint8 *)((dma->g2_adr & 0x1fffffffu) | 0xa0000000u);
    Sint32 mask;
    Uint32 k;

    (void)trigger;
    mask = get_imask();
    set_imask(IMASK_ALL);
    if (dma->running == TRUE) {
        set_imask(mask);
        return SYE_G2_ERR_DMA_BUSY;
    }
    dma->running = TRUE;
    sygG2WrkPtr->transfers_started[dma->type]++;
    for (k = 0; k < length; k += 4) {
        if ((dma->dir & SY_G2_DMA_DIR_BITS) == 0) {
            g2_write(g2 + k, *(Uint32 *)(root + k), 4);
        } else {
            *(Uint32 *)(root + k) = g2_read(g2 + k, 4);
        }
    }
    port_g2_dma_ended |= 1u << dma->type;
    set_imask(mask);
    return SYE_G2_ERR_NOTHING;
}
