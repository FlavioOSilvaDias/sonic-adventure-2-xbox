/* Kaede, the Maple bus's driver, as far as the game reaches it past the
 * port's pads (pads.c) and cards (xbox/sdk/backup/vmsio.c): the backup
 * library's sdk/backup/vmsapi.c installs its server by kdSetHandler, and
 * asks kdGetDeviceInfo what a drive's device does. the handlers of the 32
 * slots run at the end of each blank's Maple DMA, as Kaede calls them
 * (system.c's port_blank_handlers). drive A1's device is a Visual Memory,
 * its storage, LCD and timer; every other port holds none, as Kaede
 * describes a removed device */
#include <kaede.h>
#include <sg_xpt.h>
#include <string.h>

#include "xbox/port/port.h"

#define SLOTS 32

static void (*handlers[SLOTS])(void);

void kdSetHandler(Uint32 no, void (*handler)(void))
{
    if (no < SLOTS) {
        handlers[no] = handler;
    }
}

void port_kaede_handlers(void)
{
    Uint32 k;

    for (k = 0; k < SLOTS; k++) {
        if (handlers[k] != NULL) {
            handlers[k]();
        }
    }
}

const KDS_DEVICEINFO *kdGetDeviceInfo(Sint32 device)
{
    static KDS_DEVICEINFO memory;
    static KDS_DEVICEINFO none;
    static int made;

    if (!made) {
        made = 1;
        memory.function = KDD_FUNC_STORAGE | KDD_FUNC_LCD | KDD_FUNC_TIMER;
        strcpy(memory.product_name, "Visual Memory");
        strcpy(none.product_name, "(none)");
    }
    return device == KDD_DEV_A1 ? &memory : &none;
}
