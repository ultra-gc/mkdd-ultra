// SPI transfers run on their own thread below every game thread's priority, since the CPU drives SPI itself. The
// caller sleeps meanwhile, so a slow card only takes idle time. The Wii's slot and USB don't use it: IOS does those
// transfers while the caller's thread waits (ios_run in wii.c).

#define SD_PRIORITY 31                  // the lowest
#define SD_ASKS 8

typedef struct
{
    bool (*job)(void*);
    void* argument;
    OSMessageQueue done;
    void* message;
} SdAsk;

static OSThread s_sd_thread STATE;
static unsigned long long s_sd_stack[0x2000 / 8] STATE;
static OSMessageQueue s_sd_asks STATE;
static void* s_sd_ask_room[SD_ASKS] STATE;
static bool s_sd_started STATE;

static void sd_adapter_start(void);     // sd_adapter.c

static void* sd_thread(void* const unused)
{
    (void)unused;
    for (;;)
    {
        SdAsk* ask;
        OSReceiveMessage(&s_sd_asks, (void**)&ask, OS_MESSAGE_BLOCK);
        OSSendMessage(&ask->done, (void*)(int)ask->job(ask->argument), OS_MESSAGE_BLOCK);
    }
    return 0;
}

// Runs job on the SD thread and waits for it
static bool sd_run(bool (*const job)(void*), void* const argument)
{
    const int interrupts = OSDisableInterrupts();
    if (!s_sd_started)
    {
        s_sd_started = 1;
        sd_adapter_start();
        OSInitMessageQueue(&s_sd_asks, s_sd_ask_room, SD_ASKS);
        OSCreateThread(&s_sd_thread, sd_thread, 0, s_sd_stack + COUNT(s_sd_stack), sizeof(s_sd_stack), SD_PRIORITY,
                       0);
        OSResumeThread(&s_sd_thread);
    }
    OSRestoreInterrupts(interrupts);
    if (OSGetCurrentThread() == &s_sd_thread)
    {
        return job(argument);
    }
    SdAsk ask = {.job = job, .argument = argument};
    OSInitMessageQueue(&ask.done, &ask.message, 1);
    OSSendMessage(&s_sd_asks, &ask, OS_MESSAGE_BLOCK);
    void* done;
    OSReceiveMessage(&ask.done, &done, OS_MESSAGE_BLOCK);
    return done != 0;
}
