/* the second game's calls of Shinobi and its peripherals that the port's
 * system.c, pads.c and kaede.c don't make: the C library's heap, the system
 * configuration's language and console ID, the general-purpose timer, and
 * the devices the port has none of, the vibration pack, the memory card's
 * timer and LCD, the keyboard and the expansion port. the sources they take
 * the place of are config/pc.mk's PC_DROPPED */
#include <sg_chain.h>
#include <sg_exint.h>
#include <sg_pdkbd.h>
#include <sg_pdvib.h>
#include <shinobi.h>
#include <sg_xpt.h>
#include <stddef.h>
#include <string.h>

#include "xbox/port/host.h"
#include "xbox/port/port.h"

/* the C library's heap, which the game's middleware calls: Shinobi's */
void *malloc(size_t size)
{
    return syMalloc((Uint32)size);
}

void free(void *ptr)
{
    syFree(ptr);
}

void *syCalloc(Uint32 count, Uint32 size)
{
    void *at = syMalloc(count * size);

    if (at != NULL) {
        memset(at, 0, count * size);
    }
    return at;
}

/* the console's language, which sets the game's text and its voices
 * (src/main.c): English, or what the host sets, the Xbox dashboard's or
 * HOST_LANGUAGE (port_language, a SYD_CFG_ value). the disc holds Japanese, English,
 * German, French and Spanish text; Japanese takes the Japanese voices, and
 * every other the English ones */
volatile Sint32 port_language = SYD_CFG_ENGLISH;

Sint32 syCfgGetLanguage(Sint32 *language)
{
    *language = port_language;
    return SYD_CFG_OK;
}

/* the console's individual ID, six bytes, which the saves keep: one of the
 * port's own, the same on every host */
Sint32 syCfgGetIndividualID(Sint8 *id)
{
    static const Sint8 port_id[SYD_CFG_IID_SIZE] = {'X', 'B', 'O', 'X', 'S', '2'};

    memcpy(id, port_id, SYD_CFG_IID_SIZE);
    return SYD_CFG_IID_OK;
}

/* the cable: VGA's, as the port's picture is 640 by 480 progressive */
SYE_CBL syCblCheck(void)
{
    return SYE_CBL_VGA;
}

/* the general-purpose timer, TMU channel 2: it counts up from the count
 * syTmrGenSetCount gives, while it runs, at the 50 MHz peripheral clock
 * divided as syTmrGenSetClock says, from the host's microseconds */
static const Uint32 tmr_divisors[5] = {4, 16, 64, 256, 1024};
static Uint32 tmr_divisor = 64;
static Uint32 tmr_base; /* the count when the timer last started or was set */
static unsigned tmr_since; /* the host's microseconds then */
static int tmr_running;

static Uint32 tmr_now(void)
{
    if (!tmr_running) {
        return tmr_base;
    }
    return tmr_base + (Uint32)((unsigned long long)(HOST->time_us() - tmr_since) * 50 / tmr_divisor);
}

Uint32 syTmrGenGetCount(void)
{
    return tmr_now();
}

void syTmrGenSetCount(Uint32 count)
{
    tmr_base = count;
    tmr_since = HOST->time_us();
}

void syTmrGenSetClock(SY_TMR_CLOCK clock)
{
    Uint32 count = tmr_now();

    tmr_divisor = clock < 5 ? tmr_divisors[clock] : 64;
    syTmrGenSetCount(count);
}

void syTmrGenStart(void)
{
    if (!tmr_running) {
        tmr_since = HOST->time_us();
        tmr_running = 1;
    }
}

void syTmrGenStop(void)
{
    tmr_base = tmr_now();
    tmr_running = 0;
}

/* the fibers' stack, which the port's fibers take whole: nothing to set */
Sint32 syFbrPreInit(Sint32 *stack, int nword)
{
    (void)stack;
    (void)nword;
    return 0;
}

/* x86 keeps its caches coherent, so the cache's calls have nothing to do */
void syCacheOCBP(void *address, Uint32 size)
{
    (void)address;
    (void)size;
}

void syCacheOCBI(void *address, Uint32 size)
{
    (void)address;
    (void)size;
}

void syCacheInit_P2_(SY_CACHE_FORM form)
{
    (void)form;
}

/* the interrupt levels the port's mask orders (system.c): nothing to enable */
void syIntEnableInt(Uint32 level)
{
    (void)level;
}

/* the expansion port: nothing connected */
Sint32 syExtChkConnect(Uint32 type)
{
    (void)type;
    return 0;
}

SYCHAIN syExtIntAddHandler(SY_EXTINT_EVENT event, void (*usrIsr)(void *), Uint32 priority, void *arg)
{
    (void)event;
    (void)usrIsr;
    (void)priority;
    (void)arg;
    return 0;
}

void syExtIntDeleteHandler(SYEXTINT extint)
{
    (void)extint;
}

/* the peripherals the port has none of: every pad's vibration pack, the
 * memory card's timer and LCD, and the keyboard, absent. each call says
 * what the SDK says of a port without the device */
Sint32 pdVibMxIsReady(Uint32 port)
{
    (void)port;
    return FALSE;
}

Sint32 pdVibMxStart(Uint32 port, const PDS_VIBPARAM *param)
{
    (void)port;
    (void)param;
    return -1;
}

Sint32 pdVibMxStop(Uint32 port)
{
    (void)port;
    return -1;
}

Sint32 pdVibMxSetStopTime(Uint32 port, Uint32 time)
{
    (void)port;
    (void)time;
    return -1;
}

Sint32 pdTmrIsReady(Uint32 port)
{
    (void)port;
    return FALSE;
}

Sint32 pdTmrAlarm(Uint32 port, Uint8 *data)
{
    (void)port;
    (void)data;
    return -1;
}

Sint32 pdVmsLcdWrite1(Uint32 port, void *data)
{
    (void)port;
    (void)data;
    return -1;
}

void pdKbdInit(void)
{
}

void pdKbdExit(void)
{
}

const PDS_KEYBOARD *pdKbdGetData(Uint32 port)
{
    (void)port;
    return NULL;
}

/* the flash memory manager, which the network library's settings
 * (sdk/network/ntinf.c) read the console's flash by: the port has no
 * flash, so no bank opens, and the library finds no settings, as it does
 * on a console whose bank isn't a log's. a request the manager can't take
 * ends at once in its error */
#include <sg_fm.h>

Sint32 fmMngInit(Sint32 bank, void *workspace)
{
    (void)bank;
    (void)workspace;
    return FLASH_BAD_TYPE;
}

void fmMngFinish(void)
{
}

Sint32 fmMngFormat(Sint32 format)
{
    (void)format;
    return FLASH_NO_BANK;
}

Sint32 fmMngRead(Sint32 offset, void *buf)
{
    (void)offset;
    (void)buf;
    return FLASH_NO_BANK;
}

Sint32 fmMngExecServer(void)
{
    return FMD_STAT_ERR;
}
