// A character skin's voices. The game frees its voice bank in ARAM and loads another on every scene change, so the
// skin's voices are written over the character's regions of the bank after each load, and on X and Y into the select
// screen's bank.
#define SELECT_VOICE 0                // in VOICE_FILES
#define VOICE_WAVE_BANK 3             // the ws slot of the three voice banks in GCKart.baa
#define WAVE_LOADED 2                 // a JASWaveArc's state
#define VOICES_UNKNOWN (-2)           // a write failed, so the next refresh writes again

// JASSimpleWaveBank::TWaveHandle, with its JASWaveInfo from 0x04
typedef struct
{
    union
    {
        FIELD(0x08, unsigned int, rate);            // mInfo._04, a float
        FIELD(0x0C, unsigned int, offset);          // mInfo._08, in the .aw
        FIELD(0x10, unsigned int, bytes);           // mInfo._0c
        FIELD(0x1C, unsigned int, loop_end);        // mInfo._18
        FIELD(0x20, unsigned int, samples);         // mInfo._1c
        SIZE(0x30);
    };
} WaveHandle;

// With its JASWaveArc from 0x04
struct JASSimpleWaveBank
{
    union
    {
        FIELD(0x40, unsigned int, base);            // mHeap's ARAM address
        FIELD(0x50, int, state);                    // _4c
        FIELD(0x54, int, entry);                    // mEntryNum, of the .aw
        FIELD(0x5E, unsigned short, loading);       // _5a, popSection waits while it isn't 0
        FIELD(0x78, WaveHandle*, waves);            // mWaveTable, by wave ID
    };
};

void* JASDvd__getThreadPointer();
int JASTaskThread__sendCmdMsg(void* thread, void (*task)(void*), const void* message, unsigned int size);

static int s_voice_entries[VOICE_BANKS] STATE;      // disc entries of the .aw files, 0 until known
static short s_voices_written[TARGETS] STATE;       // what each character has in the loaded voice bank, -1 retail

// The first of the skin's voice blobs, or -1 for the retail voices
static int wanted_voices(const int target)
{
    const struct target* const t = skin_target(target);
    return t->skins ? s_skin_index.skins[t->first_skin + s_skin[target]].voices : -1;
}

static int voice_entry(const int file)
{
    if (!s_voice_entries[file])
    {
        s_voice_entries[file] = 1 + DVDConvertPathToEntrynum(VOICE_FILES[file]);
    }
    return s_voice_entries[file] - 1;
}

// The bank of the current section, if it's the one from that file
static JASSimpleWaveBank* voice_bank(const int file)
{
    const JAUSectionHeap* const heap = JAUSectionHeap__sInstance;
    JASSimpleWaveBank* const bank = heap && heap->wave_bank_count > VOICE_WAVE_BANK ?
                                    heap->wave_banks[VOICE_WAVE_BANK] : 0;
    return bank && bank->entry == voice_entry(file) ? bank : 0;
}

static bool skin_voices_read(const unsigned int aram, const unsigned int at, const unsigned int size)
{
    Content skins;
    if (!content_open(&skins, SKINS_FILE))
    {
        return 0;
    }
    const bool read = content_to_aram(&skins, aram, at, size);
    content_close(&skins);
    return read;
}

// The skin's bytes over each of the character's regions in the bank at base, and with retail the .aw's where it has
// none. A packed bank also gets the clips' places in its wave table.
static void write_voices(const int target, const int file, const unsigned int base, WaveHandle* const table,
                         const bool retail)
{
    const struct target* const t = skin_target(target);
    const int voices = wanted_voices(target);
    int written = voices;

    for (int i = 0; i < t->regions; ++i)
    {
        const struct voice_region* const region = &s_skin_index.regions[t->first_region + i];
        const struct voice_blob* const own = voices < 0 ? 0 : &s_skin_index.blobs[voices + i];
        const struct voice_blob* const blob = own && own->at >= 0 ? own : 0;
        if (region->bank != file || (!blob && !retail))
        {
            continue;
        }
        const unsigned int from = blob ? s_skin_index.files_at + blob->at : region->start;
        // Both need a system heap block of that size
        if (JKRHeap__getFreeSize(JKRHeap__sSystemHeap) < ARAM_STREAM_ROOM ||
            !(blob ? skin_voices_read(base + region->start, from, region->size)
                   : JKRDvdAramRipper__loadToAram(voice_entry(file), base + region->start, 0, from,
                                                  from + region->size, 0) != 0))
        {
            written = VOICES_UNKNOWN;
            continue;
        }
        for (int k = 0; table && blob && k < blob->waves; ++k)
        {
            const struct voice_wave* const wave = &s_skin_index.waves[blob->first_wave + k];
            WaveHandle* const handle = &table[wave->id];
            const int level = OSDisableInterrupts();
            handle->rate = wave->rate;
            handle->offset = wave->offset;
            handle->bytes = wave->bytes;
            handle->loop_end = handle->samples = wave->samples;
            OSRestoreInterrupts(level);
        }
    }
    s_voices_written[target] = written;
}

// In JASWaveArc::loadToAramCallback on JASDvd's thread, before the bank counts as loaded, so no retail voice slips
// through
CALL_HOOK(0x80098D34, JKRDvdAramRipper__loadToAram, wave_arc_load_ex)
void* wave_arc_load_ex(const int entry, const unsigned int aram, const int expand, const unsigned int offset,
                       const unsigned int end, unsigned int* const read)
{
    void* const done = JKRDvdAramRipper__loadToAram(entry, aram, expand, offset, end, read);

    for (int file = 0; done && file < VOICE_BANKS; ++file)
    {
        JASSimpleWaveBank* const bank = entry == voice_entry(file) ? voice_bank(file) : 0;
        for (int target = 0; bank && bank->base == aram && target < TARGETS; ++target)
        {
            write_voices(target, file, aram, bank->waves, 0);
        }
    }
    return done;
}

// On JASDvd's thread, so before or after a load of the bank, never during one. Only the select screen's bank changes,
// as the others are packed and only the load can set their wave tables.
static void refresh_voices(void* const unused)
{
    (void)unused;
    // The load reads the skins itself, and popSection waits while it's loading. If it got past its check before ours
    // went up, the bank may be freed during a write, so only its base is read, now, and the next load writes over it.
    const int level = OSDisableInterrupts();
    JASSimpleWaveBank* const bank = voice_bank(SELECT_VOICE);
    const bool loaded = bank && bank->state == WAVE_LOADED;
    const unsigned int base = loaded ? bank->base : 0;
    if (loaded)
    {
        ++bank->loading;
    }
    OSRestoreInterrupts(level);
    if (!loaded)
    {
        return;
    }
    for (int target = 0; target < TARGETS; ++target)
    {
        if (skin_target(target)->regions && s_voices_written[target] != wanted_voices(target))
        {
            write_voices(target, SELECT_VOICE, base, 0, 1);
        }
    }
    // A bank made in the same place since can't be loaded yet, as its load waits behind this task
    const int done = OSDisableInterrupts();
    if (voice_bank(SELECT_VOICE) == bank && bank->state == WAVE_LOADED && bank->base == base)
    {
        --bank->loading;
    }
    OSRestoreInterrupts(done);
}

static void queue_voices()
{
    const int unused = 0;
    s_voices_unsent = !JASTaskThread__sendCmdMsg(JASDvd__getThreadPointer(), refresh_voices, &unused, sizeof(unused));
}
