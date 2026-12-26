// A custom course's music from its package, lap_music_normal.ast and lap_music_fast.ast, streamed out of its ZIP or
// folder. The course's streams get made-up entries that JASAramStream opens here, and its reads come from the package
// (zip_read_at). The stream thread (priority 4) waits while the lo task reads, as it does for the disc, since SD card
// reads poll and would hold up the game.

#define SONG_ENTRY 0x7FFF0000           // the made-up DVD entries, of the normal song and the fast one
#define SONG_CHUNK 0x8000               // read from the ZIP at a time, more than a block of the stream
#define SONG_HEADER 0x40                // an AST's

typedef struct
{
    ZipSeek seek;                       // its window is after read's chunk
    unsigned int loop;                  // where the block the stream loops back to starts, 0 without a loop
    DVDFileInfo* file;                  // the file of the stream that has it open
    ZipStream read;                     // its own handle on the ZIP or the song's file, last for its chunk
} Song;

static Song* s_songs[2] STATE;          // for the race of a custom course with music in its package
static bool s_song_failed STATE;        // a read failed, so the game stopped all streams
static OSMessageQueue s_song_done STATE;
static void* s_song_message STATE;
static bool s_song_queue STATE;         // s_song_done is made

// The stream thread's read for the lo task
static struct
{
    DVDFileInfo* file;                  // the song's, which may be gone by the time the lo task gets to it
    void* to;
    unsigned int size, offset;
    bool read;
} s_song_ask STATE;

// Back to the original streams, before the next course loads
static void songs_end(void)
{
    bool any = 0;
    for (int i = 0; i < 2; ++i)
    {
        if (s_songs[i])
        {
            JKRHeap__free(s_songs[i], JKRHeap__sSystemHeap);
            s_songs[i] = 0;
            any = 1;
        }
    }
    if (any)
    {
        restore_music();
    }
    // After a failed read the game keeps every stream stopped until this flag is cleared
    if (s_song_failed)
    {
        JASAramStream__sFatalErrorFlag = 0;
        s_song_failed = 0;
    }
}

// An AST the game's streams can play: 16 bits, at most stereo, in their blocks
static bool song_fits(const unsigned char* const head)
{
    const unsigned int channels = head[0x0C] << 8 | head[0x0D];
    const unsigned int block = head[0x20] << 24 | head[0x21] << 16 | head[0x22] << 8 | head[0x23];
    return !__builtin_memcmp(head, "STRM", 4) && (head[0x0A] << 8 | head[0x0B]) == 16 && channels && channels <= 2 &&
           block == JASAramStream__sBlockSize;
}

// One song of the package, if it's there and fits, on the system heap; a stored one needs no window
static Song* song_new(Package* const package, const char* const name)
{
    ZipEntry entry;
    if (!package_entry(package, name, &entry) || entry.size < SONG_HEADER)
    {
        return 0;
    }
    const unsigned int window = entry.method == ZIP_STORED ? 0 : ZIP_KEEP + ZIP_ROOM;
    Song* const song = operator_new(sizeof(Song) + SONG_CHUNK + window, JKRHeap__sSystemHeap, -32);
    if (!song)
    {
        return 0;
    }
    unsigned char head[SONG_HEADER];
    song->seek.entry = entry;
    song->seek.started = 0;
    song->seek.window = window ? song->read.chunk + SONG_CHUNK : 0;
    song->file = 0;
    song->read.file = package->read->file;
    song->read.room = SONG_CHUNK;
    if (zip_peek(&song->read, &entry, head, SONG_HEADER) != SONG_HEADER || !song_fits(head) ||
        !zip_open(&song->read, &entry))
    {
        JKRHeap__free(song, JKRHeap__sSystemHeap);
        return 0;
    }
    song->seek.data = song->read.at;
    // As JASAramStream finds its loop block, if that's inside the song
    const unsigned int block = JASAramStream__sBlockSize, channels = head[0x0D];
    const unsigned int samples = head[0x09] ? block / 2 : block * 16 / 9;
    const unsigned int start = head[0x18] << 24 | head[0x19] << 16 | head[0x1A] << 8 | head[0x1B];
    const unsigned int size = block * channels + 0x20;
    const bool loops = (head[0x0E] | head[0x0F]) && start / samples < (entry.size - SONG_HEADER) / size;
    song->loop = loops ? SONG_HEADER + start / samples * size : 0;
    return song;
}

// The package's songs take the place of its course's streams, while custom_mount has it open
static void songs_ready(const int music, Package* const package)
{
    static const char* const NAMES[] = {"lap_music_normal.ast", "lap_music_fast.ast"};
    int* const entries = stream_entries();
    // The streams of the course whose music it plays, as the bol's byte has it
    const int id = COURSE_IDS[music];
    const unsigned int streams[] = {Course__getCourseBGM(&id) & 0xFF, Course__getFinalLapBGM(&id) & 0xFF};
    if (!s_song_queue)
    {
        OSInitMessageQueue(&s_song_done, &s_song_message, 1);
        s_song_queue = 1;
    }
    // restore_music saves the game's own entries on its first call, which has to come before one of ours goes in
    restore_music();
    for (int i = 0; i < 2 && entries; ++i)
    {
        // One stream for both laps plays the normal song
        const bool free = streams[i] < COURSE_MUSIC && (!i || streams[1] != streams[0]);
        s_songs[i] = free ? song_new(package, NAMES[i]) : 0;
        // A package with one of the two plays it on both laps
        if (free && !s_songs[i])
        {
            s_songs[i] = song_new(package, NAMES[!i]);
        }
        if (s_songs[i])
        {
            entries[streams[i]] = SONG_ENTRY + i;
        }
    }
}

static Song* song_of(const DVDFileInfo* const file)
{
    for (int i = 0; i < 2; ++i)
    {
        if (s_songs[i] && s_songs[i]->file == file)
        {
            return s_songs[i];
        }
    }
    return 0;
}

// JASAramStream::prepare opens a song by its made-up entry, as DVDFastOpen would
CALL_HOOK(0x80099948, DVDFastOpen, song_open_ex)
int song_open_ex(const int entry, DVDFileInfo* const file)
{
    Song* const reopened = song_of(file);
    Song* const song = entry == SONG_ENTRY || entry == SONG_ENTRY + 1 ? s_songs[entry - SONG_ENTRY] : 0;
    if (reopened)
    {
        reopened->file = 0;
    }
    if (!song)
    {
        return DVDFastOpen(entry, file);
    }
    song->file = file;
    song->seek.started = 0;
    file->start = 0;
    file->length = song->seek.entry.size;
    file->callback = 0;
    file->state = 0;
    return 1;
}

static void song_task(void* const unused)
{
    (void)unused;
    Song* const song = song_of(s_song_ask.file);
    const bool read = s_song_ask.read = song && zip_read_at(&song->read, &song->seek, s_song_ask.to, s_song_ask.size,
                                                           s_song_ask.offset);
    const bool end = song && s_song_ask.offset + s_song_ask.size >= song->seek.entry.size;
    OSSendMessage(&s_song_done, 0, OS_MESSAGE_NOBLOCK);
    // The stream goes back to the loop next, so a deflated song unpacks up to it while the last block plays
    if (read && end && song->seek.window && song->loop)
    {
        zip_read_at(&song->read, &song->seek, 0, 1, song->loop);
    }
}

// JASAramStream::headerLoad and load read a song out of its ZIP. A read stays inside the entry and the stream's buffer,
// which the last block of a bad AST could overrun.
CALL_HOOK(0x80099D30, DVDReadPrio, song_read_ex)
CALL_HOOK(0x80099FA8, DVDReadPrio, song_read_ex)
int song_read_ex(DVDFileInfo* const file, void* const to, const int size, const int offset, const int priority)
{
    Song* const song = song_of(file);
    if (!song)
    {
        return DVDReadPrio(file, to, size, offset, priority);
    }
    const unsigned int room = (JASAramStream__sBlockSize + 0x20) * JASAramStream__sChannelMax;
    const unsigned int left = (unsigned int)offset <= song->seek.entry.size ? song->seek.entry.size - offset : 0;
    const unsigned int want = (unsigned int)size < room ? (unsigned int)size : room;
    s_song_ask.file = file;
    s_song_ask.to = to;
    s_song_ask.size = want < left ? want : left;
    s_song_ask.offset = offset;
    s_song_ask.read = 0;
    const bool fair = offset >= 0 && size >= 0 && left;
    // Interrupts off, since the main thread also queues lo task requests. The queue has 64 entries, and nothing else
    // reads the ZIPs while a song streams.
    const int interrupts = OSDisableInterrupts();
    const bool asked = fair && JKRTask__request(System__mspLoTask, song_task, 0, 0);
    OSRestoreInterrupts(interrupts);
    if (asked)
    {
        void* message;
        OSReceiveMessage(&s_song_done, &message, OS_MESSAGE_BLOCK);
    }
    s_song_failed |= !s_song_ask.read;
    return s_song_ask.read ? (int)s_song_ask.size : -1;
}
