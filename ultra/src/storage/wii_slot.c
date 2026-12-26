// The Wii's own SD slot in Wii mode, through geckokit's sdio.h, on the caller's thread (ios_run in wii.c)

// IOS only transfers to and from 32-byte aligned buffers, so others go a sector at a time through the bounce buffer
static bool wii_sectors(unsigned int sector, unsigned int count, unsigned char* to)
{
    bool read = 1;
    if (!((unsigned int)to & 31))
    {
        read = sdio_read(sector, count, to);
    }
    for (; read && ((unsigned int)to & 31) && count; --count, ++sector, to += SECTOR_SIZE)
    {
        read = sdio_read(sector, 1, s_sector_bounce);
        __builtin_memcpy(to, s_sector_bounce, SECTOR_SIZE);
    }
    return read;
}

static bool wii_write(unsigned int sector, unsigned int count, const unsigned char* from)
{
    bool written = 1;
    if (!((unsigned int)from & 31))
    {
        written = sdio_write(sector, count, from);
    }
    for (; written && ((unsigned int)from & 31) && count; --count, ++sector, from += SECTOR_SIZE)
    {
        __builtin_memcpy(s_sector_bounce, from, SECTOR_SIZE);
        written = sdio_write(sector, 1, s_sector_bounce);
    }
    return written;
}

static bool wii_open(void* const unused)
{
    (void)unused;
    return sdio_open();
}

static bool wii_get(const DiskSectors* const sectors)
{
    return wii_sectors(sectors->sector, sectors->count, sectors->data);
}

static bool wii_put(const DiskSectors* const sectors)
{
    return wii_write(sectors->sector, sectors->count, sectors->data);
}

static bool disk_open_wii(void)
{
    if (!wii_mode() || !ios_run(wii_open, 0))
    {
        return 0;
    }
    s_disk = (Disk){"SD CARD", wii_get, wii_put, ios_run, 0, 0};
    return 1;
}
