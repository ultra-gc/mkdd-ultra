// When ResMgr mounts MRAM.arc into the keep heap, it's grown so each place a skin replaces has room for the biggest
// skin, and the files after it move up. The kart balloons, which only the battle stage archives have, are added from
// Cookie Land's.
#define ARC_SIZE 0x04                   // header offsets: file size
#define ARC_INFO 0x08                   // folder and file tables; ARC_DATA is relative to it
#define ARC_DATA 0x0C
#define ARC_DATA_SIZE 0x10
#define ARC_FOLDERS 0x04                // after ARC_INFO
#define ARC_FILES 0x0C
#define ARC_NAMES 0x14
#define ARC_FOLDER 2                    // file kind flag for a folder; its offset is then the folder index
#define GROWN_MOST 64                   // places that grow
#define BALLOON_ARCHIVE "/Course/Mini1.arc"
static const char* const BALLOON_FILES[] = {"/mini1/objects/minigame_balloon.bmd",
                                            "/mini1/objects/minigame_balloon.brk"};
static void* s_balloons[COUNT(BALLOON_FILES)] STATE;
// Where the files moved, to find the originals on the disc again
static unsigned int s_mram_data_at STATE;
static int s_grown STATE;
static unsigned int s_grown_at[GROWN_MOST] STATE;
static unsigned int s_grown_room[GROWN_MOST] STATE;    // before it grew
static unsigned int s_grown_more[GROWN_MOST] STATE;

typedef struct
{
    unsigned int kind;
    unsigned int name;
    unsigned short hash;
    unsigned short files;
    unsigned int first;
} ArchiveFolder;

static unsigned int arc_word(const unsigned char* const at)
{
    return *(const unsigned int*)at;
}

// Finds a file by path (/root/folder/name) in an archive's header and folders
static ArchiveFile* arc_find(unsigned char* const arc, const char* path)
{
    unsigned char* const info = arc + arc_word(arc + ARC_INFO);
    const ArchiveFolder* const folders = (const ArchiveFolder*)(info + arc_word(info + ARC_FOLDERS));
    ArchiveFile* const files = (ArchiveFile*)(info + arc_word(info + ARC_FILES));
    const char* const names = (const char*)(info + arc_word(info + ARC_NAMES));
    const ArchiveFolder* folder = folders;
    path = __builtin_strchr(path + 1, '/');
    while (path)
    {
        const char* const name = path + 1;
        const char* const end = __builtin_strchr(name, '/');
        const int length = end ? end - name : (int)__builtin_strlen(name);
        ArchiveFile* found = 0;
        for (int i = 0; !found && i < folder->files; ++i)
        {
            ArchiveFile* const file = &files[folder->first + i];
            const char* const file_name = names + (file->flags & 0xFFFFFF);
            found = !__builtin_memcmp(file_name, name, length) && !file_name[length] ? file : 0;
        }
        if (!found || !end)
        {
            return found;
        }
        if (!(found->flags >> 24 & ARC_FOLDER))
        {
            return 0;
        }
        folder = &folders[found->offset];
        path = end;
    }
    return 0;
}

static unsigned int arc_room(const ArchiveFile* const file)
{
    return (file->size + 31) & ~31;
}

// False if a place can't grow, or shares its bytes with another file (retail MRAM.arc has neither)
static bool mram_grow(unsigned char* const arc)
{
    ArchiveFile* grown[GROWN_MOST];
    unsigned int* const at = s_grown_at;
    unsigned int* const more = s_grown_more;
    unsigned int total = 0;
    int count = 0;

    // Sorted by offset, since the files after each one move up
    for (int i = 0; i < s_skin_index.place_count; ++i)
    {
        ArchiveFile* const file = arc_find(arc, s_skin_index.places[i].path);
        if (!file || (unsigned int)s_skin_index.places[i].size <= arc_room(file))
        {
            continue;
        }
        if (count == GROWN_MOST || s_skin_index.places[i].size - arc_room(file) > s_skin_index.growth - total)
        {
            return 0;
        }
        for (int k = 0; k < count; ++k)
        {
            if (at[k] == file->offset)
            {
                return 0;
            }
        }
        int k = count++;
        for (; k > 0 && at[k - 1] > file->offset; --k)
        {
            grown[k] = grown[k - 1];
            s_grown_room[k] = s_grown_room[k - 1];
            at[k] = at[k - 1];
            more[k] = more[k - 1];
        }
        grown[k] = file;
        s_grown_room[k] = arc_room(file);
        at[k] = file->offset;
        more[k] = s_skin_index.places[i].size - arc_room(file);
        total += more[k];
    }
    s_grown = count;
    s_mram_data_at = arc_word(arc + ARC_INFO) + arc_word(arc + ARC_DATA);
    unsigned char* const data = arc + s_mram_data_at;
    s_mram_data = data;
    const unsigned int size = arc_word(arc + ARC_DATA_SIZE);
    unsigned int shift = total;
    for (int i = count - 1; i >= 0; --i)
    {
        const unsigned int from = at[i] + arc_room(grown[i]), to = i + 1 < count ? at[i + 1] + arc_room(grown[i + 1])
                                                                                  : size;
        __builtin_memmove(data + from + shift, data + from, to - from);
        shift -= more[i];
        __builtin_memset(data + from + shift, 0, more[i]);
    }
    unsigned char* const info = arc + arc_word(arc + ARC_INFO);
    ArchiveFile* const files = (ArchiveFile*)(info + arc_word(info + ARC_FILES));
    for (int i = 0; i < (int)arc_word(info + 8); ++i)
    {
        unsigned int moved = 0;
        // Skip the item files, which are stored elsewhere (items_take)
        for (int k = 0; !(files[i].flags >> 24 & ARC_FOLDER) && !files[i].data && k < count; ++k)
        {
            moved += at[k] < files[i].offset ? more[k] : 0;
        }
        files[i].offset += moved;
    }
    *(unsigned int*)(arc + ARC_SIZE) += total;
    *(unsigned int*)(arc + ARC_DATA_SIZE) += total;
    return 1;
}

#define ITEMS_MOST 80                   // in MRAM.arc's /item folder, . and .. included

static struct
{
    unsigned int start, room;           // in MRAM.arc's data on the disc
    unsigned int aram;                  // their ARAM address outside a race
    const unsigned char* data;          // MRAM.arc's data; file offsets are relative to it
    ArchiveFile* files;                 // the /item folder's files
    int count;
    unsigned int at[ITEMS_MOST];        // each one's offset from start
    unsigned char* in;                  // in the App heap during a race
} s_items STATE;

// A file's original offset in MRAM.arc on the disc, undoing the growth and the removed item files
static int mram_disc_offset(const char* const file)
{
    const unsigned int at = (const unsigned char*)file - s_mram_data;
    unsigned int shift = 0;
    for (int k = 0; k < s_grown && at >= s_grown_at[k] + shift + s_grown_room[k] + s_grown_more[k]; ++k)
    {
        shift += s_grown_more[k];
    }
    const unsigned int was = at - shift;
    return s_mram_data_at + was + (s_items.room && was >= s_items.start ? s_items.room : 0);
}

// MRAM.arc's /item folder has the item and Lakitu models, which only races use (ItemObjMgr, GeographyObjMgr). It stays
// out of the keep heap: in ARAM after the mount, and in the App heap next to the race heap during a race (race_app_ex
// in fixes.c). Outside a race its files point at unmapped memory, so a stray use crashes instead of reading old data.
#define ITEMS_FOLDER "/mram/item"
#define ITEMS_NOWHERE ((void*)0x7F000000)
#define ARAM_TAIL 1                     // JKRAramHeap::EAllocMode

// Sets data, which JKRMemArchive uses once a file is loaded, and offset, which it uses after a removeResource
static void items_point(unsigned char* const base)
{
    for (int i = 0; i < s_items.count; ++i)
    {
        ArchiveFile* const file = &s_items.files[i];
        if (!(file->flags >> 24 & ARC_FOLDER))
        {
            file->data = (base ? base : (unsigned char*)ITEMS_NOWHERE) + s_items.at[i];
            file->offset = (unsigned char*)file->data - s_items.data;
        }
    }
}

// Finds the /item files, which must be one ITEMS_ROOM block with no other files in it, and shifts the offsets of the
// files after them down; false if they aren't
static bool items_find(unsigned char* const arc)
{
    unsigned char* const info = arc + arc_word(arc + ARC_INFO);
    const ArchiveFolder* const folders = (const ArchiveFolder*)(info + arc_word(info + ARC_FOLDERS));
    ArchiveFile* const files = (ArchiveFile*)(info + arc_word(info + ARC_FILES));
    const int count = arc_word(info + 8);
    const ArchiveFile* const folder = arc_find(arc, ITEMS_FOLDER);
    if (!folder || !(folder->flags >> 24 & ARC_FOLDER))
    {
        return 0;
    }
    ArchiveFile* const items = &files[folders[folder->offset].first];
    const int item_count = folders[folder->offset].files;
    unsigned int start = ~0u, room = 0;
    if (item_count > ITEMS_MOST)
    {
        return 0;
    }
    for (int i = 0; i < item_count; ++i)
    {
        if (items[i].flags >> 24 & ARC_FOLDER)
        {
            // Only its . and .., no folders in it
            continue;
        }
        start = items[i].offset < start ? items[i].offset : start;
        room += arc_room(&items[i]);
    }
    for (int i = 0; i < count; ++i)
    {
        const bool item = &files[i] >= items && &files[i] < items + item_count;
        const bool inside = files[i].offset >= start && files[i].offset < start + room;
        if (!(files[i].flags >> 24 & ARC_FOLDER) && (item ? files[i].offset + arc_room(&files[i]) > start + room
                                                          : inside))
        {
            return 0;
        }
    }
    if (room != ITEMS_ROOM)
    {
        return 0;
    }
    for (int i = 0; i < item_count; ++i)
    {
        s_items.at[i] = items[i].offset - start;
    }
    for (int i = 0; i < count; ++i)
    {
        if (!(files[i].flags >> 24 & ARC_FOLDER) && files[i].offset >= start + room)
        {
            files[i].offset -= room;
        }
    }
    *(unsigned int*)(arc + ARC_SIZE) -= room;
    *(unsigned int*)(arc + ARC_DATA_SIZE) -= room;
    s_items.start = start;
    s_items.room = room;
    s_items.data = arc + arc_word(arc + ARC_INFO) + arc_word(arc + ARC_DATA);
    s_items.files = items;
    s_items.count = item_count;
    items_point(0);
    return 1;
}

// Reads MRAM.arc minus its item files (ITEMS_ROOM smaller) into arc, and the item files into the tail of the ARAM
// heap, which the ARAM.arc mount after it leaves free
static bool items_read(DVDFileInfo* const info, const int entry, unsigned char* const arc, const unsigned int size)
{
    DCInvalidateRange(arc, size - ITEMS_ROOM);
    if (DVDReadPrio(info, arc, 32, 0, DVD_PRIORITY) != 32)
    {
        return 0;
    }
    const unsigned int data = arc_word(arc + ARC_INFO) + arc_word(arc + ARC_DATA);
    if (data % 32 || data >= size || DVDReadPrio(info, arc, data, 0, DVD_PRIORITY) != (int)data)
    {
        return 0;
    }
    // Size before items_find removes the item files
    const unsigned int end = data + arc_word(arc + ARC_DATA_SIZE);
    if (end > size || !items_find(arc))
    {
        return 0;
    }
    const unsigned int from = data + s_items.start, after = from + s_items.room;
    if (DVDReadPrio(info, arc + data, from - data, data, DVD_PRIORITY) != (int)(from - data) ||
        DVDReadPrio(info, arc + from, size - after, after, DVD_PRIORITY) != (int)(size - after))
    {
        return 0;
    }
    // Never freed: without it MRAM.arc doesn't fit the smaller keep heap anyway
    JKRAramBlock* const block = JKRAram__sAramObject ? JKRAramHeap__alloc(JKRAram__sAramObject->heap, s_items.room,
                                                                          ARAM_TAIL) : 0;
    unsigned int got = 0;
    s_items.aram = block ? block->address : 0;
    return s_items.aram && JKRDvdAramRipper__loadToAram(entry, s_items.aram, 0, from, after, &got) &&
           got == s_items.room;
}

// At race start, before the race heap claims the free memory
static void items_in(void)
{
    s_items.in = s_items.aram ? operator_new(s_items.room, System__mspAppHeap, -32) : 0;
    if (s_items.in)
    {
        JKRAram__aramToMainRam(s_items.aram, s_items.in, s_items.room, 0, 0, 0, -1, 0);
        items_point(s_items.in);
    }
}

// Once the race is gone
static void items_out(void)
{
    items_point(0);
    if (s_items.in)
    {
        JKRHeap__free(s_items.in, System__mspAppHeap);
        s_items.in = 0;
    }
}

// Reads the balloon files from the disc, briefly using the heap's tail for the archive's folder and file tables
static void balloons_read(void* const heap)
{
    DVDFileInfo info;
    unsigned char head[32] __attribute__((aligned(32)));
    if (!DVDOpen(BALLOON_ARCHIVE, &info))
    {
        return;
    }
    if (DVDReadPrio(&info, head, sizeof(head), 0, DVD_PRIORITY) == sizeof(head))
    {
        const unsigned int data = arc_word(head + ARC_INFO) + arc_word(head + ARC_DATA);
        const unsigned int folders = (data + 31) & ~31;
        unsigned char* const arc = operator_new(folders, heap, -32);
        if (arc && DVDReadPrio(&info, arc, folders, 0, DVD_PRIORITY) == (int)folders)
        {
            for (int i = 0; i < COUNT(BALLOON_FILES); ++i)
            {
                const ArchiveFile* const file = arc_find(arc, BALLOON_FILES[i]);
                const unsigned int room = file ? arc_room(file) : 0;
                s_balloons[i] = room ? operator_new(room, heap, 32) : 0;
                if (s_balloons[i] &&
                    DVDReadPrio(&info, s_balloons[i], room, data + file->offset, DVD_PRIORITY) != (int)room)
                {
                    s_balloons[i] = 0;
                }
            }
        }
        if (arc)
        {
            JKRHeap__free(arc, heap);
        }
    }
    DVDClose(&info);
}

// 0 on failure, so the game mounts it itself
static void* mram_mount(const char* const path, void* const heap, const int direction)
{
    DVDFileInfo info;
    if (!DVDOpen(path, &info))
    {
        return 0;
    }
    const unsigned int size = (info.length + 31) & ~31;
    skins_index_read(heap);
    unsigned char* const arc = size > ITEMS_ROOM ? operator_new(size - ITEMS_ROOM + s_skin_index.growth, heap,
                                                                direction == MOUNT_HEAD ? 32 : -32) : 0;
    const bool read = arc && items_read(&info, DVDConvertPathToEntrynum(path), arc, size);
    DVDClose(&info);
    if (!read)
    {
        // Nothing points into arc then
        __builtin_memset(&s_items, 0, sizeof(s_items));
        if (arc)
        {
            JKRHeap__free(arc, heap);
        }
        return 0;
    }
    const bool grown = mram_grow(arc);
    balloons_read(heap);
    JKRMemArchive* const archive = JKRArchive__mountMemory(arc, heap, direction);
    if (archive)
    {
        archive->owns_file = 1;
    }
    else
    {
        __builtin_memset(&s_items, 0, sizeof(s_items));
        JKRHeap__free(arc, heap);
    }
    s_mram_grown = archive && grown;
    return archive;
}

ENTRY_HOOK(0x802255AC, 0x9421FFF0, ObjUtility__getPtrMainArc, main_file_ex)  // stwu r1,-0x10(r1)
void* main_file_ex(const char* const path)
{
    void* const file = ObjUtility__getPtrMainArc(path);
    // Case-insensitive like an archive lookup: TBalloon asks for MiniGame_Balloon.bmd
    const char* const name = file_part(path);
    for (int i = 0; !file && i < COUNT(BALLOON_FILES); ++i)
    {
        const char* const wanted = file_part(BALLOON_FILES[i]);
        const int length = __builtin_strlen(wanted);
        if ((int)__builtin_strlen(name) == length && same_name((const unsigned char*)name, wanted, length))
        {
            return s_balloons[i];
        }
    }
    return file;
}
