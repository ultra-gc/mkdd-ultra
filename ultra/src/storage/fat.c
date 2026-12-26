// FatFs (mods/fatfs, copied next to ffconf.h by dol_patch.py) on the card in s_disk (disk.c), and which card that is.
// Each kind of card has an opener in its own file; a new kind needs one more entry in DISK_OPENERS.

// In the order files_mount tries them when boot.dol isn't on a card
static bool (*const DISK_OPENERS[])(void) = {disk_open_wii, disk_open_usb, disk_open_spi, disk_open_swiss};

// boot.dol's card, the only one used when boot.dol runs from a card
static bool disk_open_dol(void)
{
    switch (boot_iso.dol.storage)
    {
    case ISO_SDIO:
        return disk_open_wii();
    case ISO_USB:
        return disk_open_usb();
    case ISO_GC_LOADER:
        return disk_open_gc_loader();
    default:
        return disk_open_spi();
    }
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wredundant-decls"
#include "ff.c"
#include "ffunicode.c"
#pragma GCC diagnostic pop

DSTATUS disk_initialize(const BYTE drive)
{
    return drive || !s_disk.get ? STA_NOINIT : 0;
}

DSTATUS disk_status(const BYTE drive)
{
    return disk_initialize(drive);
}

// Sectors past 32 bits (a partition beyond 2 TiB) can't be read or written
DRESULT disk_read(const BYTE drive, BYTE* const to, const LBA_t sector, const UINT count)
{
    DiskSectors sectors = {sector, count, to};
    return !drive && sector + count <= 0xFFFFFFFF && s_disk.get && disk_run(disk_get, &sectors) ? RES_OK : RES_ERROR;
}

DRESULT disk_write(const BYTE drive, const BYTE* const from, const LBA_t sector, const UINT count)
{
    DiskSectors sectors = {sector, count, (void*)from};
    if (sector + count > 0xFFFFFFFF)
    {
        return RES_PARERR;
    }
    const bool written = !drive && s_disk.put && disk_run(disk_put, &sectors);
    s_disk_unwritable |= !written;
    return written ? RES_OK : s_disk.put ? RES_ERROR : RES_WRPRT;
}

// Writes have finished by the time they return, but a USB drive may still cache them
DRESULT disk_ioctl(const BYTE drive, const BYTE command, void* const data)
{
    (void)data;
    if (drive || command != CTRL_SYNC)
    {
        return RES_PARERR;
    }
    if (s_disk.sync)
    {
        disk_run(s_disk.sync, 0);
    }
    return RES_OK;
}

static FATFS s_disk_fs STATE;
static bool s_disk_mounted STATE;       // the card has a FAT or exFAT file system

static bool card_has_folder(void)
{
    static DIR folder STATE;
    return f_opendir(&folder, CARD_FOLDER) == FR_OK && f_closedir(&folder) == FR_OK;
}

// Mounts a card once, for the course scan or earlier for an Ultra file the disc doesn't have: boot.dol's card if it's
// on one, else the first with our folder, else the last one that opened. Only call from the game's lo task.
static void files_mount(void)
{
    static bool tried STATE;
    if (tried)
    {
        return;
    }
    tried = 1;
    if (dol_on_card())
    {
        s_disk_mounted = disk_open_dol() && f_mount(&s_disk_fs, "", 1) == FR_OK;
        return;
    }
    for (int i = 0; i < COUNT(DISK_OPENERS) && !(s_disk_mounted && card_has_folder()); ++i)
    {
        if (DISK_OPENERS[i]())
        {
            s_disk_mounted = f_mount(&s_disk_fs, "", 1) == FR_OK;
        }
    }
}

#include "divide.h"
