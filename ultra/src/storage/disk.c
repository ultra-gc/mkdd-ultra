// The card our files are on. Each driver has an opener that fills in s_disk when it finds its card (sd_adapter.c,
// wii_slot.c, usb.c, swiss.c, gc_loader.c); fat.c tries them in order and mounts FatFs on the one it picks.

#define SECTOR_SIZE 512
#define CARD_FOLDER "mkddu"             // our folder on the card

typedef struct SdPort SdPort;           // sd_adapter.c

typedef struct
{
    unsigned int sector, count;
    void* data;
} DiskSectors;

typedef struct
{
    const char* name;                   // for the courses screen; 0 without a card
    bool (*get)(const DiskSectors* sectors);
    bool (*put)(const DiskSectors* sectors);  // 0 when the card is read-only
    bool (*run)(bool (*job)(void*), void* argument);    // sd_run or ios_run for get, put and sync; 0 calls them
    const SdPort* port;                 // an SD adapter's
    bool (*sync)(void* unused);         // after writes, if the card caches them
} Disk;

static Disk s_disk STATE;
static bool s_disk_unwritable STATE;    // a write to it failed
char disk_report[160] STATE;            // where the card is, or what each port answered, for debug builds
static int s_report_at STATE;
static unsigned char s_sector_bounce[SECTOR_SIZE] __attribute__((aligned(32))) STATE;     // for aligned DVD reads

static bool disk_get(void* const sectors)
{
    return s_disk.get(sectors);
}

static bool disk_put(void* const sectors)
{
    return s_disk.put(sectors);
}

static bool disk_run(bool (*const job)(void*), DiskSectors* const sectors)
{
    return s_disk.run ? s_disk.run(job, sectors) : job(sectors);
}
