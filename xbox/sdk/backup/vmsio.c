/* the memory card file system's block I/O, for the port: the port compiles
 * this in place of sdk/backup/vmsio.c, which talks to the cards over the
 * Maple bus by Kaede. here each drive's card is a host file of its 256
 * blocks, a dump of a 128 KB card as the console's tools write one, which
 * the host's card calls read and write a block at a time. the file system
 * above, vmsphys.c and the rest, is the console's.
 *
 * drive A1 holds a card of one bank, and the others none. a card the host
 * has no file for starts formatted and empty, as a new card comes: the
 * game never formats one */
#include <sg_bup.h>
#include <sg_xpt.h>

#include "sdk/backup/vms.h"
#include "xbox/port/host.h"
#include "xbox/port/port.h"

#define BLOCK_SIZE 512
#define LAST_BLOCK 255
#define FAT_BLOCK 254
#define DIR_BLOCK 253
#define DIR_SIZE 13
#define USER_BLOCKS 200
#define SPARE_SIZE 31
#define EXEC_BLOCKS 128
#define FAT_FREE 0xfffc
#define FAT_LAST 0xfffa
/* the drives that hold a card: A1 alone */
#define CARD_DRIVES 1

Sint32 (*vmsio_sim_error)(Sint32 drive, Sint32 block, Uint8 *response, Sint32 *error) = NULL;

static void put_le(Uint8 *at, Uint16 value)
{
    at[0] = (Uint8)value;
    at[1] = (Uint8)(value >> 8);
}

static Uint8 bcd(int value)
{
    return (Uint8)(((value / 10) << 4) | (value % 10));
}

/* write a formatted, empty card to drive's file, block by block */
static void format_card(Sint32 drive)
{
    Uint8 block[BLOCK_SIZE];
    int date[7];
    int k;
    int b;

    for (b = 0; b <= LAST_BLOCK; b++) {
        for (k = 0; k < BLOCK_SIZE; k++) {
            block[k] = 0;
        }
        if (b == LAST_BLOCK) {
            for (k = 0; k < 16; k++) {
                block[k] = 0x55;
            }
            HOST->get_date(date);
            block[48] = bcd(date[0] / 100);
            block[49] = bcd(date[0] % 100);
            block[50] = bcd(date[1]);
            block[51] = bcd(date[2]);
            block[52] = bcd(date[3]);
            block[53] = bcd(date[4]);
            block[54] = bcd(date[5]);
            block[55] = bcd(date[6]);
            put_le(block + 64, LAST_BLOCK);
            put_le(block + 66, 0);
            put_le(block + 68, LAST_BLOCK);
            put_le(block + 70, FAT_BLOCK);
            put_le(block + 72, 1);
            put_le(block + 74, DIR_BLOCK);
            put_le(block + 76, DIR_SIZE);
            put_le(block + 80, USER_BLOCKS);
            put_le(block + 82, SPARE_SIZE);
            put_le(block + 84, 0);
            put_le(block + 86, EXEC_BLOCKS);
        } else if (b == FAT_BLOCK) {
            /* every block free but the directory's chain, from its first
             * block down, the FAT's and the system block's */
            for (k = 0; k <= LAST_BLOCK; k++) {
                Uint16 next = FAT_FREE;

                if (k == FAT_BLOCK || k == LAST_BLOCK || k == DIR_BLOCK - DIR_SIZE + 1) {
                    next = FAT_LAST;
                } else if (k > DIR_BLOCK - DIR_SIZE + 1 && k <= DIR_BLOCK) {
                    next = (Uint16)(k - 1);
                }
                put_le(block + k * 2, next);
            }
        }
        HOST->card_write(drive, (unsigned)b, block);
    }
}

void vmsio_init(void)
{
    Sint32 drive;

    vmsio_sim_error = NULL;
    for (drive = 0; drive < CARD_DRIVES; drive++) {
        if (!HOST->card_exists(drive)) {
            format_card(drive);
        }
    }
}

void vmsio_exit(void)
{
}

Sint32 vmsio_isready(Sint32 drive)
{
    return drive >= 0 && drive < CARD_DRIVES;
}

Sint32 vmsio_ismount(Sint32 drive)
{
    return vmsio_isready(drive);
}

/* a 128 KB card's layout, as its media information gives it. the port's
 * cards read and write a block in one phase */
/* a 128 KB card's layout, as its media information gives it. the port's
 * cards read and write a block in one phase */
Sint32 vmsio_get_media_info(Sint32 drive, VMS_MEDIA *media)
{
    if (!vmsio_isready(drive)) {
        vmsfb_sleep();
        return BUD_ERR_NO_DISK;
    }
    media->last_block = LAST_BLOCK;
    media->partition = 0;
    media->system_block = LAST_BLOCK;
    media->fat_block = FAT_BLOCK;
    media->fat_blocks = 1;
    media->directory_block = DIR_BLOCK;
    media->directory_blocks = DIR_SIZE;
    media->extra_block = USER_BLOCKS;
    media->extra_blocks = SPARE_SIZE;
    media->exec_block = 0;
    media->exec_blocks = EXEC_BLOCKS;
    media->icon = 0;
    media->sort = 0;
    media->last_byte = BLOCK_SIZE - 1;
    media->read_count = 1;
    media->write_count = 1;
    media->read_bytes = BLOCK_SIZE;
    media->write_bytes = BLOCK_SIZE;
    return 0;
}

Sint32 vmsio_block_read(Sint32 drive, Sint32 block, void *buf)
{
    if (!vmsio_ismount(drive)) {
        vmsfb_sleep();
        return BUD_ERR_NO_DISK;
    }
    if (HOST->card_read(drive, (unsigned)block, buf) != 0) {
        return BUD_ERR_GENERIC;
    }
    return 0;
}

Sint32 vmsio_block_write(Sint32 drive, Sint32 block, const void *buf)
{
    if (!vmsio_ismount(drive)) {
        vmsfb_sleep();
        return BUD_ERR_NO_DISK;
    }
    if (HOST->card_write(drive, (unsigned)block, buf) != 0) {
        return BUD_ERR_WRITE_ERROR;
    }
    return 0;
}

/* sdk/backup/vmsio.c's, as it is: whether two blocks differ, 0 where they
 * are alike and -1 where not */
Sint32 vmsfs_memcmp(const Uint8 *first, const Uint8 *second)
{
    Sint32 i;
    Sint32 result;

    result = 0;
    for (i = 0; i < VMS_BLOCK_SIZE; i++, first++, second++) {
        if (*first != *second) {
            result = -1;
        }
    }
    return result;
}

/* the banks of a card that has several. the port's card has one, which is
 * how the console answers a card whose product name isn't BANK's: bank 0,
 * unlocked, of 1. a command queues nothing */
Sint32 vmsio_kd_bank_command(Sint32 device, Sint32 set_lock, Sint32 locked,
                             Sint32 set_bank, Sint32 bank)
{
    (void)device;
    (void)set_lock;
    (void)locked;
    (void)set_bank;
    (void)bank;
    return 0;
}

Sint32 vmsio_bank_change(Sint32 drive, Sint32 bank)
{
    if (!vmsio_isready(drive)) {
        vmsfb_sleep();
        return BUD_ERR_NO_DISK;
    }
    return bank == 0 ? 0 : BUD_ERR_GENERIC;
}

Sint32 vmsio_bank_lock(Sint32 drive, Sint32 locked)
{
    (void)locked;
    if (!vmsio_isready(drive)) {
        vmsfb_sleep();
        return BUD_ERR_NO_DISK;
    }
    return 0;
}

Sint32 vmsio_bank_info(Sint32 drive, Sint32 *current, Sint32 *locked,
                       Sint32 *count)
{
    if (!vmsio_isready(drive)) {
        vmsfb_sleep();
        return BUD_ERR_NO_DISK;
    }
    if (current != NULL) {
        *current = 0;
    }
    if (locked != NULL) {
        *locked = 0;
    }
    if (count != NULL) {
        *count = 1;
    }
    return 0;
}
