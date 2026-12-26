// Disc reads from an image on a card when boot.dol started the game from one (geckokit's iso.h): in the Wii's slot,
// on a USB drive or over SPI. As in Deluxe, a read finishes before the call returns, and the game accepts the callback
// that early. IOS reads run on the caller's thread (ios_run in wii.c), SPI reads on thread.c's.

#define ISO_RETRY 1                     // seconds before a failed read is tried again

IsoRuns boot_iso STATE;                 // filled in by boot.dol before it starts the game (dol_patch.py)
static unsigned char s_iso_bounce[SECTOR_SIZE] STATE;  // for SPI, used on thread.c's thread
static unsigned long long s_iso_bytes STATE, s_iso_ticks STATE;    // read from the image, for debug builds

static bool booted_by_dol(void)
{
    return boot_iso.magic == ISO_MAGIC;
}

// Whether we can read this card in the current mode
static bool card_known(const IsoCard* const card)
{
    switch (card->storage)
    {
    case ISO_SDIO:
    case ISO_USB:
        return wii_mode();
    case ISO_SPI:
        return sd_port_at(card->channel, card->device) != 0;
    case ISO_GC_LOADER:
        return !wii_mode();
    default:
        return 0;
    }
}

static bool disc_is_iso(void)
{
    return booted_by_dol() && boot_iso.count && boot_iso.count <= ISO_RUNS && card_known(&boot_iso.image);
}

// Whether boot.dol's card, which has our files, is one we can read
static bool dol_on_card(void)
{
    return booted_by_dol() && card_known(&boot_iso.dol);
}

// Port of the SPI card boot.dol read the image from, 0 for none
static const SdPort* iso_port(void)
{
    const IsoCard* const card = &boot_iso.image;
    return disc_is_iso() && card->storage == ISO_SPI ? sd_port_at(card->channel, card->device) : 0;
}

// Port of boot.dol's card if it's on SPI
static const SdPort* dol_port(void)
{
    const IsoCard* const card = &boot_iso.dol;
    return dol_on_card() && card->storage == ISO_SPI ? sd_port_at(card->channel, card->device) : 0;
}

// On thread.c's thread; shares the card state with our files if they're on the same card
static _Bool iso_spi_sectors(const unsigned int sector, const unsigned int count, unsigned char* const to)
{
    return spi_sd_get(sd_card(iso_port()), sector, count, to);
}

typedef struct
{
    void* to;
    int size, offset;
} IsoAsk;

// The image's size in sectors
static unsigned int iso_sectors(void)
{
    unsigned int sectors = 0;
    for (unsigned int i = 0; i < boot_iso.count; ++i)
    {
        sectors += boot_iso.runs[i].count;
    }
    return sectors;
}

static bool iso_read_once(const IsoAsk* const ask)
{
    if (boot_iso.image.storage == ISO_SDIO)
    {
        return sdio_open() &&
               iso_read(&boot_iso, sdio_read, ISO_BOUNCE, ISO_BOUNCE_SIZE, 0, ask->to, ask->size, ask->offset);
    }
    if (boot_iso.image.storage == ISO_USB)
    {
        return usb_open() &&
               iso_read(&boot_iso, usb_read, ISO_BOUNCE, ISO_BOUNCE_SIZE, 0, ask->to, ask->size, ask->offset);
    }
    return iso_read(&boot_iso, iso_spi_sectors, s_iso_bounce, SECTOR_SIZE, 1, ask->to, ask->size, ask->offset);
}

// Retries until the read works, as Deluxe does, since the game stops for good after a failed read, music included.
// Sleeps a second between tries and reopens the Wii's slot or the USB drive; a replugged drive gets a new id, which
// only boot.dol can look up. Gives up once IOS stops answering or the game is going back to the Homebrew Channel.
static bool iso_job(void* const argument)
{
    while (!iso_read_once(argument))
    {
        if (s_ios_lost || s_wii_leaving)
        {
            return 0;
        }
        ios_pause(ISO_RETRY * 1000);
        if (boot_iso.image.storage == ISO_SDIO)
        {
            sdio_close();
        }
        if (boot_iso.image.storage == ISO_USB)
        {
            usb_close();
        }
    }
    return 1;
}

ENTRY_HOOK(0x800AD9FC, 0x7C0802A6, DVDReadAbsAsyncPrio, disc_read_ex)  // mflr r0
int disc_read_ex(DVDCommandBlock* const block, void* const to, const int size, const int offset,
                 const DVDCallback callback, const int priority)
{
    // Card reads in the window go to the drive
    if (!disc_is_iso() || (unsigned int)offset >= WINDOW_AT)
    {
        return DVDReadAbsAsyncPrio(block, to, size, offset, callback, priority);
    }
    dvd_begin(block, to, size, offset, callback);
    const unsigned long long started = OSGetTime();
    // Fail reads outside the image
    const unsigned int bytes = iso_sectors() * ISO_SECTOR;
    IsoAsk ask = {to, size, offset};
    const bool read = offset >= 0 && size >= 0 && (unsigned int)offset <= bytes &&
                      (unsigned int)size <= bytes - offset &&
                      (boot_iso.image.storage == ISO_SPI ? sd_run : ios_run)(iso_job, &ask);
    s_iso_ticks += OSGetTime() - started;
    s_iso_bytes += read ? size : 0;
    dvd_end(block, read);
    return 1;
}

// With an image the drive is always ready
ENTRY_HOOK(0x800ADE98, 0x7C0802A6, DVDGetDriveStatus, disc_status_ex)  // mflr r0
int disc_status_ex(void)
{
    return disc_is_iso() ? 0 : DVDGetDriveStatus();
}

ENTRY_HOOK(0x800AE2F8, 0x7C0802A6, DVDCheckDisk, disc_check_ex)  // mflr r0
int disc_check_ex(void)
{
    return disc_is_iso() || DVDCheckDisk();
}

ENTRY_HOOK(0x800ADFA4, 0x7C0802A6, DVDCancelAsync, disc_cancel_ex)  // mflr r0
int disc_cancel_ex(DVDCommandBlock* const block, const DVDCallback callback)
{
    if (!disc_is_iso())
    {
        return DVDCancelAsync(block, callback);
    }
    if (callback)
    {
        callback(0, block);
    }
    return 1;
}
