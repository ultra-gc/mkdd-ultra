// The text in a package and a pack: trackinfo.ini, minimap.json and a pack's ini.

#define CUSTOM_TEXT 32                  // the letters of a name or author
#define PACKAGE_TEXT 0x800              // the largest trackinfo.ini
#define MINIMAP_MOST 1000000.0f         // a minimap corner further out isn't a course's
#define CUSTOM_MARKS " '-.!?&:+"           // besides letters and digits, as dol_patch.py's CUSTOM_LETTERS

static bool custom_letter(const char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c && __builtin_strchr(CUSTOM_MARKS, c));
}

// A line's first length letters at most, in capitals and only with the letters the labels have, into to
static void label_text(const char* from, const int length, char* const to, const int room)
{
    int n = 0;
    for (int i = 0; i < length && from[i] && from[i] != '\r' && from[i] != '\n' && n < room - 1; ++i)
    {
        const char c = from[i] >= 'a' && from[i] <= 'z' ? from[i] + 'A' - 'a' : from[i];
        if (custom_letter(c))
        {
            to[n++] = c;
        }
    }
    while (n > 0 && to[n - 1] == ' ')
    {
        --n;
    }
    to[n] = 0;
}

// The value of key in an ini as label_text has it, into to
static void ini_value(const char* line, const char* const key, char* const to)
{
    const int length = __builtin_strlen(key);
    to[0] = 0;
    for (; *line; line = __builtin_strchr(line, '\n') ? __builtin_strchr(line, '\n') + 1 : "")
    {
        const char* value = line + length;
        if (!same_name((const unsigned char*)line, key, length))
        {
            continue;
        }
        while (*value == ' ' || *value == '\t')
        {
            ++value;
        }
        if (*value++ != '=')
        {
            continue;
        }
        while (*value == ' ' || *value == '\t')
        {
            ++value;
        }
        label_text(value, PACKAGE_TEXT, to, CUSTOM_TEXT);
        return;
    }
}

// The number after "key": in JSON into value; false if it isn't there or is too big for a course
static bool json_number(const char* text, const char* const key, float* const value)
{
    const int length = __builtin_strlen(key);
    for (; *text; ++text)
    {
        if (text[0] != '"' || !same_letters(text + 1, key, length) || text[length + 1] != '"')
        {
            continue;
        }
        text += length + 2;
        while (*text == ' ' || *text == ':' || *text == '\t' || *text == '\r' || *text == '\n')
        {
            ++text;
        }
        const bool minus = *text == '-';
        text += minus;
        float number = 0, scale = 0;    // of the next digit behind the point, 0 before it
        bool digits = 0;
        for (;; ++text)
        {
            if (*text == '.' && !scale)
            {
                scale = 0.1f;
            }
            else if (*text >= '0' && *text <= '9' && number < MINIMAP_MOST)
            {
                number = scale ? number + (*text - '0') * scale : number * 10 + (*text - '0');
                scale /= 10;
                digits = 1;
            }
            else
            {
                break;
            }
        }
        *value = minus ? -number : number;
        return digits && number < MINIMAP_MOST;
    }
    return 0;
}

// A pack's ini: [pack], [cup <name>] and [battle] with a ZIP's name on each line, and [course <ZIP>] with what to
// show of it. docs/custom-courses.md has the rules.
enum
{
    PACK_OTHER,
    PACK_PACK,
    PACK_CUP,
    PACK_BATTLE,
    PACK_COURSE
};

typedef struct
{
    char* at;                           // the next line of the text, which pack_line cuts up as it reads
    int section;                        // the one the line is in or opens
    bool opens;                         // a section's own line, with what follows its word in value
    const char* key;                    // null for a line without a =, which is whole in value
    const char* value;
} PackLine;

static char* trimmed(char* from, char* end)
{
    while (from < end && (*from == ' ' || *from == '\t'))
    {
        ++from;
    }
    while (end > from && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r'))
    {
        --end;
    }
    *end = 0;
    return from;
}

// The next line that says something, false at the text's end
static bool pack_line(PackLine* const line)
{
    static const char* const SECTIONS[] = {"", "pack", "cup", "battle", "course"};
    while (*line->at)
    {
        char* const start = line->at;
        char* end = __builtin_strchr(start, '\n');
        end = end ? end : start + __builtin_strlen(start);
        line->at = *end ? end + 1 : end;
        char* const text = trimmed(start, end);
        char* const close = text[0] == '[' ? __builtin_strchr(text, ']') : 0;
        char* const equals = __builtin_strchr(text, '=');
        if (!text[0] || text[0] == '#' || (text[0] == '[' && !close))
        {
            continue;
        }
        line->opens = close != 0;
        if (close)
        {
            char* const word = trimmed(text + 1, close);
            char* const space = __builtin_strchr(word, ' ');
            line->key = 0;
            line->value = space ? trimmed(space, word + __builtin_strlen(word)) : "";
            if (space)
            {
                *space = 0;
            }
            line->section = PACK_OTHER;
            for (int i = 1; i < COUNT(SECTIONS); ++i)
            {
                line->section = same_word(word, SECTIONS[i]) ? i : line->section;
            }
        }
        else
        {
            line->key = equals ? trimmed(text, equals) : 0;
            line->value = equals ? trimmed(equals + 1, equals + 1 + __builtin_strlen(equals + 1)) : text;
        }
        return 1;
    }
    return 0;
}
