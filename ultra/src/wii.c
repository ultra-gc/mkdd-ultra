// Wii mode, when boot.dol starts the game from the Homebrew Channel. A Wii has no ARAM, so the game's ARAM is 16 MB
// of MEM2 (mapped at 0x90000000 by boot.dol), which the DSP reads at the same addresses, as in Double Dash Deluxe.

#define IOS_SLEEPS                      // ios_wait, ios_pause and ios_wake are ours, below
#define IPC_KEEP 0x30                   // IY1 and IY2: an interrupt at IPC_ANSWERED and IPC_TAKEN, as libogc sets them
#include "sdio.h"                       // geckokit's, and wii.h
#include "usb.h"
#include "wii_game.h"

#define PI ((volatile unsigned int*)0xCC003000)
#define PI_CAUSE 0
#define PI_MASK 1
#define PI_HOLLYWOOD 0x4000             // Hollywood's interrupt in both, which the game's SDK has no number for

typedef struct ArqRequest ArqRequest;
typedef void (*ArqDone)(ArqRequest* request);
struct ArqRequest                       // ARQRequest
{
    ArqRequest* next;
    unsigned int owner, type, priority, source, dest, length;
    ArqDone done;
};

static unsigned int s_aram_free STATE;  // the next ARAM block, from ARAM_MEM2 + ARAM_SYSTEM
static bool s_wii_leaving STATE;        // going back to the Homebrew Channel, so failed disc reads aren't retried
static OSMutex s_ios_mutex STATE;       // zeroed, as OSInitMutex leaves it
static OSThreadQueue s_ipc_queue STATE; // the threads waiting for IOS, woken by its interrupt or their alarm
static int s_ipc_waiting STATE;         // how many, while Hollywood's interrupt is unmasked

// A sleep until its alarm, or until someone wakes queue
typedef struct
{
    OSAlarm alarm;                      // first, as nap_ring gets the alarm
    OSThreadQueue queue;
    bool rang;
} Nap;

static void nap_ring(OSAlarm* const alarm, void* const context)
{
    (void)context;
    Nap* const nap = (Nap*)alarm;
    nap->rang = 1;
    OSWakeupThread(&nap->queue);
}

// With interrupts off
static void nap_start(Nap* const nap, const unsigned int milliseconds)
{
    nap->rang = 0;
    OSInitThreadQueue(&nap->queue);
    OSCreateAlarm(&nap->alarm);
    OSSetAlarm(&nap->alarm, (long long)(OS_TICKS / 1000) * milliseconds, nap_ring);
}

// The calling thread sleeps
static void ios_pause(const unsigned int milliseconds)
{
    Nap nap;
    const int interrupts = OSDisableInterrupts();
    nap_start(&nap, milliseconds);
    while (!nap.rang)
    {
        OSSleepThread(&nap.queue);
    }
    OSRestoreInterrupts(interrupts);
}

// A wait for IOS whose alarm wakes all of them, as they share s_ipc_queue
typedef struct
{
    OSAlarm alarm;                      // first, as ipc_ring gets the alarm
    bool rang;
} IpcNap;

static void ipc_ring(OSAlarm* const alarm, void* const context)
{
    (void)context;
    ((IpcNap*)alarm)->rang = 1;
    OSWakeupThread(&s_ipc_queue);
}

// The calling thread sleeps on IOS's interrupt (interrupt_ex) until IOS has answered request or seconds pass (0 for no
// limit). IPC_CONTROL is left to ios.h: the interrupt is only let through in the PI's mask while a thread waits here.
// It's acknowledged before the check, so an answer after that raises it again; whoever takes an answer wakes the others
// (ios_tell), since that acknowledgement may have been the only sign of it.
static _Bool ios_wait(IosRequest* const request, const unsigned int seconds)
{
    IpcNap nap = {.rang = 0};
    const int interrupts = OSDisableInterrupts();
    if (seconds)
    {
        OSCreateAlarm(&nap.alarm);
        OSSetAlarm(&nap.alarm, (long long)OS_TICKS * seconds, ipc_ring);
    }
    ++s_ipc_waiting;
    for (;;)
    {
        *IPC_IRQ_FLAG = IPC_IRQ_IPC;
        PI[PI_MASK] |= PI_HOLLYWOOD;
        ios_drain();
        if (s_ios_taken)
        {
            ios_tell();
            continue;                   // which may have run another thread, so look again before sleeping
        }
        if (request->done || nap.rang)
        {
            break;
        }
        OSSleepThread(&s_ipc_queue);
    }
    if (!--s_ipc_waiting)
    {
        PI[PI_MASK] &= ~PI_HOLLYWOOD;
    }
    if (seconds)
    {
        OSCancelAlarm(&nap.alarm);
    }
    OSRestoreInterrupts(interrupts);
    return request->done;
}

static void ios_wake(void)
{
    OSWakeupThread(&s_ipc_queue);
}

// IOS's interrupt is Hollywood's, which the game's SDK has no number for (Deluxe replaces the SDK's dispatcher), so
// it's taken here first: masked again, and the threads in ios_wait woken with the scheduler calls the SDK makes around
// a handler.
ENTRY_HOOK(0x800E8C54, 0x7C0802A6, __OSDispatchInterrupt, interrupt_ex)  // mflr r0
void interrupt_ex(const int exception, void* const context)
{
    if (s_ipc_waiting && PI[PI_CAUSE] & PI[PI_MASK] & PI_HOLLYWOOD)
    {
        PI[PI_MASK] &= ~PI_HOLLYWOOD;
        *IPC_IRQ_FLAG = IPC_IRQ_IPC;
        OSDisableScheduler();
        OSWakeupThread(&s_ipc_queue);
        OSEnableScheduler();
        __OSReschedule();
    }
    __OSDispatchInterrupt(exception, context);
}

// The SDK writes the whole mask each time, without Hollywood's bit
ENTRY_HOOK(0x800E886C, 0x7C600034, OSInterrupt__SetInterruptMask, interrupt_mask_ex)  // cntlzw r0,r3
unsigned int interrupt_mask_ex(const unsigned int mask, const unsigned int masked)
{
    const unsigned int left = OSInterrupt__SetInterruptMask(mask, masked);
    if (s_ipc_waiting)
    {
        PI[PI_MASK] |= PI_HOLLYWOOD;
    }
    return left;
}

// Runs a job that asks IOS on the calling thread, one thread at a time. The thread sleeps until IOS answers, so the
// job runs at its caller's priority, like in Deluxe.
static bool ios_run(bool (*const job)(void*), void* const argument)
{
    OSLockMutex(&s_ios_mutex);
    const bool done = job(argument);
    OSUnlockMutex(&s_ios_mutex);
    return done;
}

ENTRY_HOOK(0x800B1520, 0x7C0802A6, ARInit, aram_init_ex)  // mflr r0
unsigned int aram_init_ex(unsigned int* const blocks, const unsigned int count)
{
    if (!wii_mode())
    {
        return ARInit(blocks, count);
    }
    s_aram_free = ARAM_MEM2 + ARAM_SYSTEM;
    return ARAM_SYSTEM;
}

ENTRY_HOOK(0x800B14B8, 0x7C0802A6, ARAlloc, aram_alloc_ex)  // mflr r0
unsigned int aram_alloc_ex(const unsigned int size)
{
    if (!wii_mode())
    {
        return ARAlloc(size);
    }
    const unsigned int block = s_aram_free;
    s_aram_free += size;
    return block;
}

ENTRY_HOOK(0x800B15E4, 0x806D9CD4, ARGetSize, aram_size_ex)  // lwz r3,-0x632C(r13)
unsigned int aram_size_ex(void)
{
    return wii_mode() ? ARAM_SIZE : ARGetSize();
}

ENTRY_HOOK(0x800B3028, 0x7C0802A6, ARQInit, aram_queue_init_ex)  // mflr r0
void aram_queue_init_ex(void)
{
    if (!wii_mode())
    {
        ARQInit();
    }
}

// The CPU does the copy before returning (JKRAramPiece invalidates the cache over main memory after a transfer)
ENTRY_HOOK(0x800B3098, 0x7C0802A6, ARQPostRequest, aram_request_ex)  // mflr r0
void aram_request_ex(ArqRequest* const request, const unsigned int owner, const unsigned int type,
                     const unsigned int priority, const unsigned int source, const unsigned int dest,
                     const unsigned int length, const ArqDone done)
{
    if (!wii_mode())
    {
        ARQPostRequest(request, owner, type, priority, source, dest, length, done);
        return;
    }
    *request = (ArqRequest){0, owner, type, priority, source, dest, length, done};
    aram_copy(source, dest, length);
    if (done)
    {
        done(request);
    }
}

// GXInitTlutObj leaves bits 26 to 28 of the palette's address as they were in the object, which J3DTexture::loadGX
// has on the stack. A GameCube ignores them; in Wii mode they point past MEM2. The address's own bits go there instead.
WORD_HOOK(0x800BF95C, 0x5085DAFE, 0x5085DA3E)  // rlwimi r5,r4,27,11,31 -> rlwimi r5,r4,27,8,31

// The unlock's DSP code keeps its data at ARAM 0
ENTRY_HOOK(0x800B5974, 0x7C0802A6, CARDInitCallback, card_unlock_ex)  // mflr r0
void card_unlock_ex(void* const task)
{
    if (wii_mode())
    {
        aram_card_unlock(task);
    }
    CARDInitCallback(task);
}

// The drive takes physical addresses in Wii mode, like Deluxe does
typedef void (*DVDLowCallback)(unsigned int interrupt);

ENTRY_HOOK(0x800AAACC, 0x7C0802A6, DVDLow__Read, dvd_read_ex)  // mflr r0
void dvd_read_ex(void* const to, const int size, const int offset, const DVDLowCallback done)
{
    DVDLow__Read(dvd_physical(to), size, offset, done);
}

ENTRY_HOOK(0x800AAFB4, 0x7C0802A6, DVDLowReadDiskID, dvd_disk_id_ex)  // mflr r0
int dvd_disk_id_ex(void* const id, const DVDLowCallback done)
{
    return DVDLowReadDiskID(dvd_physical(id), done);
}

ENTRY_HOOK(0x800AB170, 0x7C0802A6, DVDLowInquiry, dvd_inquiry_ex)  // mflr r0
int dvd_inquiry_ex(void* const info, const DVDLowCallback done)
{
    return DVDLowInquiry(dvd_physical(info), done);
}

// In ios_run, so no IOS request is in flight
static bool wii_back_job(void* const unused)
{
    (void)unused;
    wii_leave();
    return 0;
}

// A GameCube hot reset doesn't work in Wii mode, so return to the Homebrew Channel through its stub, or else restart
// the Wii through IOS
static void wii_back(void)
{
    s_wii_leaving = 1;
    ios_run(wii_back_job, 0);
}
