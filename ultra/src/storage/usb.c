// A USB drive in Wii mode through geckokit's usb.h, using boot.dol's device list. Runs on the caller's thread
// (ios_run in wii.c).

static bool usb_job_open(void* const unused)
{
    (void)unused;
    return usb_open();
}

static bool usb_get(const DiskSectors* const sectors)
{
    return usb_read(sectors->sector, sectors->count, sectors->data);
}

static bool usb_put(const DiskSectors* const sectors)
{
    return usb_write(sectors->sector, sectors->count, sectors->data);
}

static bool usb_job_sync(void* const unused)
{
    (void)unused;
    usb_sync();
    return 1;
}

static bool disk_open_usb(void)
{
    if (!wii_mode() || !ios_run(usb_job_open, 0))
    {
        return 0;
    }
    s_disk = (Disk){"USB DRIVE", usb_get, usb_put, ios_run, 0, usb_job_sync};
    return 1;
}
