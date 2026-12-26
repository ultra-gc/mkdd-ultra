// boot.dol's card in a GC Loader, through the disc window (disc_window.c). For an offset in the window the SDK's Read
// sends the GC Loader's own commands instead (as Swiss's driver does), so they queue with the game's disc reads. Two
// more spans follow the read span: one sends a sector to write, the next writes it. boot.dol reads the card the same
// way and tells us whether the firmware supports writes.

#include "gc_loader.h"                  // geckokit's command codes

#define GC_LOADER_BUFFER_AT (WINDOW_AT + WINDOW_SPAN)
#define GC_LOADER_WRITE_AT (WINDOW_AT + 2 * WINDOW_SPAN)
#define GC_LOADER_DMA_IN 3                  // DICR: start, DMA into memory
#define GC_LOADER_DMA_OUT 7                 // start, DMA out of memory
#define GC_LOADER_IMMEDIATE 1               // start, no DMA
#define GC_LOADER_WRITE_SIZE 32             // the SDK's smallest read, for the write
#define GC_LOADER_ANSWER (*(volatile unsigned int*)0xCC006020)  // an immediate command's answer, DI_IMMBUF

bool gc_loader_on STATE;                    // a GC Loader serves the window
unsigned int gc_loader_sector STATE;        // the card's sector at the window's start, or the one to write
static DVDCommandBlock s_gc_loader_block STATE;
static OSMessageQueue s_gc_loader_done STATE;
static void* s_gc_loader_message STATE;
static unsigned char s_gc_loader_sector[SECTOR_SIZE] __attribute__((aligned(32))) STATE;
static unsigned int s_gc_loader_answer STATE;     // DI_IMMBUF after the last step, read before the SDK's next command

// Read stores its command, then the offset in words, then the DMA control. For the window, the first stub stores the
// GC Loader's command and sector instead and leaves the control in r7 for the second. r30 holds the offset in bytes;
// cr0 and r0 are in use, r5 to r12 are free.
#define GC_LOADER_STRING(text) #text
#define GC_LOADER_NUMBER(text) GC_LOADER_STRING(text)
BRANCH_HOOK(0x800AAB38, 0x9064000C, gc_loader_command)  // stw r3,0xC(r4)
BRANCH_HOOK(0x800AAB50, 0x9004001C, gc_loader_control)  // stw r0,0x1C(r4)
asm("    .pushsection .text\n"
    "    .globl gc_loader_command\n"
    "gc_loader_command:\n"
    "    li      7, " GC_LOADER_NUMBER(GC_LOADER_DMA_IN) "\n"
    "    lis     5, gc_loader_on@ha\n"
    "    lbz     5, gc_loader_on@l(5)\n"
    "    cmpwi   7, 5, 0\n"
    "    beq     7, 9f\n"
    "    lis     5, (" GC_LOADER_NUMBER(WINDOW_AT) ")@h\n"
    "    subf    5, 5, 30\n"
    "    lis     6, (" GC_LOADER_NUMBER(WINDOW_SPAN) ")@h\n"
    "    lis     8, gc_loader_sector@ha\n"
    "    lwz     8, gc_loader_sector@l(8)\n"
    "    cmplw   7, 5, 6\n"
    "    blt     7, 1f\n"
    "    subf    5, 6, 5\n"
    "    cmplw   7, 5, 6\n"
    "    blt     7, 2f\n"
    "    subf    5, 6, 5\n"
    "    cmplw   7, 5, 6\n"
    "    blt     7, 3f\n"
    "    b       9f\n"
    "1:  srwi    5, 5, 9\n"
    "    add     3, 5, 8\n"
    "    lis     5, (" GC_LOADER_NUMBER(GC_LOADER_READ) ")@h\n"
    "    b       8f\n"
    "2:  li      7, " GC_LOADER_NUMBER(GC_LOADER_DMA_OUT) "\n"
    "    lis     5, (" GC_LOADER_NUMBER(GC_LOADER_BUFFER) ")@h\n"
    "    b       8f\n"
    "3:  li      7, " GC_LOADER_NUMBER(GC_LOADER_IMMEDIATE) "\n"
    "    mr      3, 8\n"
    "    lis     5, (" GC_LOADER_NUMBER(GC_LOADER_WRITE) ")@h\n"
    "8:  stw     5, 8(4)\n"
    "9:  stw     3, 0xC(4)\n"
    "    b       gc_loader_command_return\n"
    "\n"
    // Without a DMA nothing counts DILENGTH down, so it's zeroed here or the SDK would see a short transfer
    "    .globl gc_loader_control\n"
    "gc_loader_control:\n"
    "    cmpwi   7, 7, " GC_LOADER_NUMBER(GC_LOADER_IMMEDIATE) "\n"
    "    bne     7, 1f\n"
    "    li      5, 0\n"
    "    stw     5, 0x18(4)\n"
    "1:  stw     7, 0x1C(4)\n"
    "    b       gc_loader_control_return\n"
    "    .popsection\n");

static void gc_loader_aim(const unsigned int sector)
{
    gc_loader_sector = sector;
}

static void gc_loader_restore(void)
{
}

static void gc_loader_dvd_done(const int result, DVDCommandBlock* const block)
{
    (void)block;
    s_gc_loader_answer = GC_LOADER_ANSWER;
    OSSendMessage(&s_gc_loader_done, (void*)(result >= 0), OS_MESSAGE_NOBLOCK);
}

// One step of a write through the SDK, at offset in the window
static bool gc_loader_dvd(void* const data, const unsigned int size, const unsigned int offset)
{
    void* done = 0;
    if (!s_window_closed &&
        DVDReadAbsAsyncPrio(&s_gc_loader_block, data, size, offset, gc_loader_dvd_done, DVD_PRIORITY))
    {
        OSReceiveMessage(&s_gc_loader_done, &done, OS_MESSAGE_BLOCK);
    }
    return done != 0;
}

// A sector at a time, as Swiss writes: send the sector, then the write command, which answers 0 on success
static bool gc_loader_put(const DiskSectors* const sectors)
{
    const unsigned char* const from = sectors->data;
    for (unsigned int i = 0; i < sectors->count; ++i)
    {
        __builtin_memcpy(s_gc_loader_sector, from + i * SECTOR_SIZE, SECTOR_SIZE);
        DCFlushRange(s_gc_loader_sector, SECTOR_SIZE);
        gc_loader_sector = sectors->sector + i;
        if (!gc_loader_dvd(s_gc_loader_sector, SECTOR_SIZE, GC_LOADER_BUFFER_AT) ||
            !gc_loader_dvd(s_gc_loader_sector, GC_LOADER_WRITE_SIZE, GC_LOADER_WRITE_AT) || s_gc_loader_answer)
        {
            return 0;
        }
    }
    return 1;
}

static void gc_loader_open(void)
{
    window_open(gc_loader_aim, gc_loader_restore);
    OSInitMessageQueue(&s_gc_loader_done, &s_gc_loader_message, 1);
    gc_loader_on = 1;
}

static bool disk_open_gc_loader(void)
{
    gc_loader_open();
    s_disk = (Disk){"GC LOADER", window_get, boot_iso.dol.writes ? gc_loader_put : 0, 0, 0, 0};
    return 1;
}
