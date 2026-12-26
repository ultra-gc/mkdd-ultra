// An SD card over SPI, in a memory card slot or a serial port (SD Gecko, SD2SP2), through geckokit's spi_sd.h. Its
// transfers run on thread.c's thread.

#include "exi.h"
#define SPI_SD_LOCK(card) exi_take((card)->channel, (card)->device)
#define SPI_SD_UNLOCK(card) exi_give((card)->channel)
#include "spi_sd.h"
#include "iso.h"

struct SdPort
{
    unsigned char channel, device;
    const char* name;
};

// The serial port and slot B first: slot A shares its channel with the network adapter and the clock
static const SdPort SD_PORTS[] = {{2, 0, "SD2SP2"}, {1, 0, "SLOT B"}, {0, 0, "SLOT A"}, {0, 2, "SP1"}};

static SpiCard s_sd_cards[COUNT(SD_PORTS)] STATE;     // one per port, as the image and our files can be on two cards
static const SdPort* s_sd_port STATE;   // the port sd_find tries, then the one it found

static bool swiss_uses(int channel);    // swiss.c
extern IsoRuns boot_iso;                // disc_image.c
static const SdPort* iso_port(void);
static const SdPort* dol_port(void);

// Port at channel and device, or 0
static const SdPort* sd_port_at(const int channel, const int device)
{
    for (int i = 0; i < COUNT(SD_PORTS); ++i)
    {
        if (SD_PORTS[i].channel == channel && SD_PORTS[i].device == device)
        {
            return &SD_PORTS[i];
        }
    }
    return 0;
}

static SpiCard* sd_card(const SdPort* const port)
{
    return &s_sd_cards[port - SD_PORTS];
}

// Whether the port is that memory card slot
static bool sd_in_slot(const SdPort* const port, const int slot)
{
    return port && port->channel == slot && !port->device;
}

// Runs once when thread.c's thread starts. The cards boot.dol already started, the image's and its own, keep the
// speed and addressing boot.dol found.
static void sd_adapter_start(void)
{
    for (int i = 0; i < COUNT(SD_PORTS); ++i)
    {
        s_sd_cards[i] = (SpiCard){SD_PORTS[i].channel, SD_PORTS[i].device, SPI_SD_SLOW, 0, 0, 0};
    }
    if (iso_port())
    {
        sd_card(iso_port())->speed = SPI_SD_FAST;
        sd_card(iso_port())->blocks = boot_iso.image.blocks;
    }
    if (dol_port())
    {
        sd_card(dol_port())->speed = SPI_SD_FAST;
        sd_card(dol_port())->blocks = boot_iso.dol.blocks;
    }
}

// Adds the port's answer at the failed step to disk_report
static bool sd_failed(const char* const step, const unsigned int answer)
{
    s_report_at += snprintf_(disk_report + s_report_at, sizeof(disk_report) - s_report_at, "%s %s %X. ",
                             s_sd_port->name, step, answer);
    s_report_at = s_report_at < (int)sizeof(disk_report) ? s_report_at : (int)sizeof(disk_report) - 1;
    return 0;
}

// One sector at a time, since each can keep the card busy for a while. Some cards work at 32 MHz but reject written
// blocks on their CRC, so fall back to 16, then 8.
static bool sd_put(SpiCard* const card, const unsigned int sector, const unsigned int count,
                   const unsigned char* const from)
{
    bool written = 1;
    for (unsigned int i = 0; written && i < count; ++i)
    {
        exi_take(card->channel, card->device);
        // Two tries at each speed
        written = spi_sd_write(card, sector + i, 1, from + i * SECTOR_SIZE) ||
                  spi_sd_write(card, sector + i, 1, from + i * SECTOR_SIZE);
        while (!written && card->speed > SPI_SD_FAST - 2)
        {
            --card->speed;
            written = spi_sd_write(card, sector + i, 1, from + i * SECTOR_SIZE) ||
                      spi_sd_write(card, sector + i, 1, from + i * SECTOR_SIZE);
        }
        exi_give(card->channel);
    }
    return written;
}

// Finds the first port with an SD card that starts, or only boot.dol's card if it's on one, used as boot.dol left it.
// Skips Swiss's device and any port with another EXI ID, such as the network adapter.
static bool sd_find(void* const unused)
{
    (void)unused;
    for (int i = 0; i < COUNT(SD_PORTS); ++i)
    {
        unsigned int id = 0;
        s_sd_port = &SD_PORTS[i];
        if (dol_port() && s_sd_port != dol_port())
        {
            continue;
        }
        SpiCard* const card = sd_card(s_sd_port);
        if (swiss_uses(s_sd_port->channel))
        {
            sd_failed("SWISS", 0);
            continue;
        }
        // An SD card and an empty serial port both answer all ones
        const bool adopted = s_sd_port == iso_port() || s_sd_port == dol_port();
        if (!adopted && (!EXIGetID(s_sd_port->channel, s_sd_port->device, &id) || id != ~0u))
        {
            sd_failed("ID", id);
            continue;
        }
        bool started = adopted;
        if (!started)
        {
            exi_take(s_sd_port->channel, s_sd_port->device);
            started = spi_sd_start(card);
            exi_give(s_sd_port->channel);
        }
        if (started && spi_sd_get(card, 0, 1, s_sector_bounce))
        {
            const char* const kind = card->blocks ? "SDHC" : "SD";
            snprintf_(disk_report, sizeof(disk_report), "%s %s %d MHZ", s_sd_port->name, kind, 1 << card->speed);
            return 1;
        }
        sd_failed(started ? "READ" : card->failed, card->answer);
    }
    s_sd_port = 0;
    return 0;
}

static bool sd_open(void)
{
    return sd_run(sd_find, 0);
}

static bool spi_get(const DiskSectors* const sectors)
{
    return spi_sd_get(sd_card(s_disk.port), sectors->sector, sectors->count, sectors->data);
}

static bool spi_put(const DiskSectors* const sectors)
{
    return sd_put(sd_card(s_disk.port), sectors->sector, sectors->count, sectors->data);
}

static bool disk_open_spi(void)
{
    if (!sd_open())
    {
        return 0;
    }
    s_disk = (Disk){s_sd_port->name, spi_get, spi_put, sd_run, s_sd_port, 0};
    return 1;
}
