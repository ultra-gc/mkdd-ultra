// Files out of a package ZIP (files.c): its central directory, then stored or deflated entries through inflate.c

#define ZIP_LOCAL 0x04034B50            // a local file header
#define ZIP_END 0x06054B50              // the end of the central directory
#define ZIP_CENTRAL 0x02014B50          // a file in it
#define ZIP_TAIL 1024                   // the last bytes searched for the end record, which a comment follows
#define ZIP_STORED 0
#define ZIP_DEFLATE 8
#define ZIP_STREAM_CHUNK 0x4000

static unsigned int little_endian(const unsigned char* const at, const int bytes)
{
    unsigned int value = 0;
    for (int i = bytes - 1; i >= 0; --i)
    {
        value = value << 8 | at[i];
    }
    return value;
}

// A file in a package. In an unpacked package it's stored data in a file of its own, with its date for a CRC.
typedef struct
{
    unsigned int header, packed, size, crc;     // header: the local header's offset in the ZIP
    int method;
    const char* folder;                 // an unpacked package's folder, as files.c names it; 0 in a ZIP
    const char* name;                   // and the file's name in it
} ZipEntry;

typedef struct
{
    Inflate inflate;                    // first, so zip_stream_more can cast it back
    CustomFile file;
    unsigned int at, left;              // where the entry's data goes on in the ZIP, and how much of it is left
    unsigned int room;                  // of chunk
    unsigned char chunk[] __attribute__((aligned(32)));  // so the disc and Swiss read straight into it
} ZipStream;

// With room bytes of chunk, on the system heap
static ZipStream* zip_stream_new(const unsigned int room)
{
    ZipStream* const read = operator_new(sizeof(ZipStream) + room, JKRHeap__sSystemHeap, -32);
    if (read)
    {
        __builtin_memset(&read->file, 0, sizeof(read->file));   // so closing it before it's opened does nothing
        read->room = room;
    }
    return read;
}

static bool zip_stream_more(Inflate* const inflate)
{
    ZipStream* const read = (ZipStream*)inflate;
    // From the start of a sector, so the next chunks are whole sectors
    const unsigned int skew = read->at % SECTOR_SIZE;
    const unsigned int want = read->left < read->room - skew ? read->left : read->room - skew;
    if (!want || !file_read(&read->file, read->at - skew, read->chunk, skew + want))
    {
        return 0;
    }
    read->at += want;
    read->left -= want;
    inflate->in = read->chunk + skew;
    inflate->in_end = inflate->in + want;
    return 1;
}

// The central directory of the open ZIP into to; its size, or 0 if it doesn't fit in room
static unsigned int zip_directory(CustomFile* const file, unsigned char* const to, const unsigned int room)
{
    const unsigned int size = file_size(file), tail = size < ZIP_TAIL ? size : ZIP_TAIL;
    if (tail < 22 || tail > room || !file_read(file, size - tail, to, tail))
    {
        return 0;
    }
    for (int at = tail - 22; at >= 0; --at)
    {
        if (little_endian(to + at, 4) == ZIP_END)
        {
            const unsigned int length = little_endian(to + at + 12, 4), offset = little_endian(to + at + 16, 4);
            return length <= room && file_read(file, offset, to, length) ? length : 0;
        }
    }
    return 0;
}

// The folder in the ZIP that a package's files are in; length -1 until the first entry is found
typedef struct
{
    const unsigned char* name;
    int length;
} ZipFolder;

// The entry named wanted (lowercase) in folder, in a central directory. A folder not found yet is that of the first
// entry ending in wanted.
static bool zip_entry(const unsigned char* const directory, const unsigned int size, ZipFolder* const folder,
                      const char* const wanted, ZipEntry* const entry)
{
    const int wanted_length = __builtin_strlen(wanted);
    for (unsigned int at = 0; at + 46 <= size && little_endian(directory + at, 4) == ZIP_CENTRAL;)
    {
        const unsigned char* const record = directory + at;
        const int length = little_endian(record + 28, 2);
        const unsigned char* const name = record + 46;
        const int before = folder->length < 0 ? length - wanted_length : folder->length;
        if (length > (int)(size - at - 46))
        {
            return 0;
        }
        if (before >= 0 && length == before + wanted_length && same_name(name + before, wanted, wanted_length) &&
            (before == 0 || name[before - 1] == '/') &&
            (folder->length < 0 || !__builtin_memcmp(name, folder->name, before)))
        {
            entry->method = little_endian(record + 10, 2);
            entry->crc = little_endian(record + 16, 4);
            entry->packed = little_endian(record + 20, 4);
            entry->size = little_endian(record + 24, 4);
            entry->header = little_endian(record + 42, 4);
            entry->folder = 0;
            entry->name = 0;
            folder->name = name;
            folder->length = before;
            // Not encrypted, and stored or deflated
            return !(little_endian(record + 8, 2) & 1) && (entry->method == ZIP_STORED || entry->method == ZIP_DEFLATE);
        }
        at += 46 + length + little_endian(record + 30, 2) + little_endian(record + 32, 2);
    }
    return 0;
}

// Opens an entry's data: false if its local header is wrong or its data isn't all in the file. An unpacked package's
// file opens in place of the one read had.
static bool zip_open(ZipStream* const read, const ZipEntry* const entry)
{
    unsigned char head[30];
    if (entry->folder)
    {
        file_close(&read->file);
        if (!file_open_in(&read->file, entry->folder, entry->name) || file_size(&read->file) != entry->size)
        {
            return 0;
        }
        read->at = 0;
    }
    else if (!file_read(&read->file, entry->header, head, sizeof(head)) || little_endian(head, 4) != ZIP_LOCAL)
    {
        return 0;
    }
    else
    {
        read->at = entry->header + 30 + little_endian(head + 26, 2) + little_endian(head + 28, 2);
    }
    const unsigned int size = file_size(&read->file);
    if (read->at < entry->header || read->at > size || entry->packed > size - read->at ||
        (entry->method == ZIP_STORED && entry->packed != entry->size))
    {
        return 0;
    }
    read->left = entry->packed;
    read->inflate.in = read->inflate.in_end = read->chunk;
    read->inflate.more = zip_stream_more;
    return 1;
}

// The next size bytes of a stored entry
static bool zip_stored(ZipStream* const read, unsigned char* to, unsigned int size)
{
    Inflate* const s = &read->inflate;
    while (size)
    {
        if (s->in == s->in_end && !zip_stream_more(s))
        {
            return 0;
        }
        const unsigned int have = s->in_end - s->in, part = size < have ? size : have;
        __builtin_memcpy(to, s->in, part);
        s->in += part;
        to += part;
        size -= part;
    }
    return 1;
}

// A whole entry into to, checked against its CRC if it has one
static bool zip_unpack(ZipStream* const read, const ZipEntry* const entry, unsigned char* const to)
{
    const bool stored = entry->method == ZIP_STORED;
    return zip_open(read, entry) &&
           (stored ? zip_stored(read, to, entry->size) : inflate(&read->inflate, to, entry->size)) &&
           (entry->folder || SaveFile__getCRC(0, to, to + entry->size) == entry->crc);
}

// Up to size bytes from the start of an entry; how many it got. A deflated one stops where the output is full,
// which inflate counts as an error.
static unsigned int zip_peek(ZipStream* const read, const ZipEntry* const entry, unsigned char* const to,
                             unsigned int size)
{
    size = size < entry->size ? size : entry->size;
    if (!zip_open(read, entry))
    {
        return 0;
    }
    if (entry->method == ZIP_STORED)
    {
        return zip_stored(read, to, size) ? size : 0;
    }
    inflate(&read->inflate, to, size);
    return read->inflate.out - to;
}

#define ZIP_KEEP 0x8000                 // deflate's window
#define ZIP_ROOM 0x1000                 // room after it to unpack into

// An entry read at any offset, as a song stream does. A deflated one unpacks through window (ZIP_KEEP plus ZIP_ROOM
// bytes), which holds the bytes unpacked last.
typedef struct
{
    ZipEntry entry;
    unsigned int data;                  // where its data starts in the ZIP
    unsigned int at;                    // how much of it inflate has unpacked, or where a stored one's read ended
    bool started;
    unsigned char* window;              // 0 for a stored entry
} ZipSeek;

// size bytes of the entry from offset into to, or without to only unpacked that far. An offset before what the window
// holds unpacks it again from the start.
static bool zip_read_at(ZipStream* const read, ZipSeek* const seek, unsigned char* const to, const unsigned int size,
                        const unsigned int offset)
{
    Inflate* const s = &read->inflate;
    if (offset > seek->entry.size || size > seek->entry.size - offset)
    {
        return 0;
    }
    if (seek->entry.method == ZIP_STORED)
    {
        if (!to)
        {
            return 1;
        }
        // Only a read that continues the last one goes on with the chunk
        if (!seek->started || offset != seek->at)
        {
            read->at = seek->data + offset;
            read->left = seek->entry.size - offset;
            s->in = s->in_end = read->chunk;
        }
        seek->started = 1;
        seek->at = offset + size;
        return zip_stored(read, to, size);
    }
    if (!seek->started || offset < seek->at - (s->out - s->start))
    {
        if (!zip_open(read, &seek->entry))
        {
            return 0;
        }
        inflate_begin(s, seek->window, ZIP_KEEP + ZIP_ROOM);
        seek->at = 0;
        seek->started = 1;
    }
    for (unsigned int done = 0;;)
    {
        // What the window holds of it
        const unsigned int from = seek->at - (s->out - s->start), end = offset + size;
        if (seek->at > offset + done)
        {
            const unsigned int until = seek->at < end ? seek->at : end;
            if (to)
            {
                __builtin_memcpy(to + done, s->start + (offset + done - from), until - offset - done);
            }
            done = until - offset;
        }
        if (done == size)
        {
            return 1;
        }
        if (s->out == s->out_end)
        {
            inflate_slide(s, ZIP_KEEP);
        }
        const unsigned char* const before = s->out;
        const int result = inflate_some(s);
        seek->at += s->out - before;
        if (result < 0 || (result == 1 && s->out == before))
        {
            return 0;
        }
    }
}
