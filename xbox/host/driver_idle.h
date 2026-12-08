/* the sound drivers' idle loops, which the ARM7 spends most of its time in,
 * for the hosts (xbox/host/pc/sound.cpp, xbox/host/xbox/sound_xbox.cpp)
 * and xbox/host/pc/sndreplay.cpp: where driver_idle says the driver is
 * idle at DRIVER_IDLE_PC, the core passes the rest of the sample
 * (arm7.cpp's idle_wait). each driver's code at the places the test reads
 * is checked first, so that another driver runs as it is.
 *
 * the first game's masaru.drv: at 0x194 it polls the queue at 0xb000, whose
 * write index is at 0x13000 and read index at the address 0x1818 holds,
 * then two flags its interrupt handlers set, at 0x22e and 0x22c, and when
 * all are empty branches back to 0x194. a pass changes nothing then.
 *
 * the second game's MANATEE.DRV: its main loop, also at 0x194, calls some
 * ten routines a pass: it steps a counter of 64 (0xac0), which picks the
 * AICA channel its monitor reads (0x80280d), moves a command from the
 * game's queue at 0x15000 (indices at 0x1242c and 0x12428) to its own at
 * 0xb000 (0x2110; indices at 0x12000 and 0x12004), takes four commands from
 * that (0x1cfc, 0xd60), reads the monitored channel's state into its record
 * (0x93c), and then runs its timer's tick where the interrupt set the flag
 * at 0x228, or the one at 0x22a. with both queues empty and both flags
 * clear, a pass only steps the counter and reads one channel's state: a
 * pass the host leaves out polls the channels more slowly, each at worst 64
 * samples, some 1.5 ms, later, which nothing the driver does depends on */
#ifndef XBOX_HOST_DRIVER_IDLE_H
#define XBOX_HOST_DRIVER_IDLE_H

#include <stdint.h>
#include <string.h>

#define DRIVER_IDLE_PC 0x194u

enum driver_kind { DRIVER_UNKNOWN, DRIVER_MASARU, DRIVER_MANATEE, DRIVER_OTHER };

static inline uint32_t driver_ram32(const uint8_t *ram, uint32_t at)
{
    uint32_t word;

    memcpy(&word, ram + at, 4);
    return word;
}

/* which driver sound RAM holds, by its code at the test's places */
static inline enum driver_kind driver_identify(const uint8_t *ram)
{
    if (driver_ram32(ram, 0x194) == 0xeb000202u && driver_ram32(ram, 0x1b4) == 0xeafffff6u &&
        driver_ram32(ram, 0x1c0) == 0x0afffff3u && driver_ram32(ram, 0x1568) == 0xe3a03a13u &&
        driver_ram32(ram, 0x1570) == 0xe59f32a0u && driver_ram32(ram, 0x198) == 0xe5df908eu &&
        driver_ram32(ram, 0x1b8) == 0xe5df906cu) {
        return DRIVER_MASARU;
    }
    /* the loop's calls of 0xac0 and 0x2110, its flags' loads, its branch
     * back, and the two queue routines' heads */
    if (driver_ram32(ram, 0x194) == 0xeb000249u && driver_ram32(ram, 0x198) == 0xeb0007dcu &&
        driver_ram32(ram, 0x1c0) == 0xe5df9062u && driver_ram32(ram, 0x1d8) == 0xe5df9048u &&
        driver_ram32(ram, 0x220) == 0xeaffffdbu && driver_ram32(ram, 0x2110) == 0xe3a00a15u &&
        driver_ram32(ram, 0x2114) == 0xe59f1058u && driver_ram32(ram, 0x2174) == 0x0001242cu &&
        driver_ram32(ram, 0x2178) == 0x00012428u && driver_ram32(ram, 0x1cfc) == 0xe3a00a0bu &&
        driver_ram32(ram, 0x1c4c) == 0x00012004u) {
        return DRIVER_MANATEE;
    }
    return DRIVER_OTHER;
}

static inline int driver_idle(const uint8_t *ram, enum driver_kind kind)
{
    switch (kind) {
    case DRIVER_MASARU:
        return ram[0x22e] == 0 && ram[0x22c] == 0 &&
               driver_ram32(ram, 0x13000) == driver_ram32(ram, driver_ram32(ram, 0x1818) & 0x1ffffcu);
    case DRIVER_MANATEE:
        return ram[0x22a] == 0 && ram[0x228] == 0 && driver_ram32(ram, 0x1242c) == driver_ram32(ram, 0x12428) &&
               driver_ram32(ram, 0x12000) == driver_ram32(ram, 0x12004);
    default:
        return 0;
    }
}

#endif
