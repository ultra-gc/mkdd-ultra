// Comparing names and texts, for the files on a card and in the packages.

static bool name_before(const char* a, const char* b)
{
    for (; *a && *a == *b; ++a, ++b)
    {
    }
    return *a < *b;
}

static bool same_text(const char* const a, const char* const b)
{
    return !name_before(a, b) && !name_before(b, a);
}

// Whether length letters of a and b are the same but for their case; a text's end stops it
static bool same_letters(const char* a, const char* b, int length)
{
    for (; length > 0; --length, ++a, ++b)
    {
        const char x = *a >= 'a' && *a <= 'z' ? *a + 'A' - 'a' : *a, y = *b >= 'a' && *b <= 'z' ? *b + 'A' - 'a' : *b;
        if (x != y || !x)
        {
            return 0;
        }
    }
    return 1;
}

static bool same_word(const char* const a, const char* const b)
{
    const int length = __builtin_strlen(b);
    return (int)__builtin_strlen(a) == length && same_letters(a, b, length);
}

static bool same_name(const unsigned char* name, const char* wanted, int length)
{
    for (; length > 0; --length, ++name, ++wanted)
    {
        const char a = *name >= 'A' && *name <= 'Z' ? *name + 'a' - 'A' : *name;
        if (a != *wanted)
        {
            return 0;
        }
    }
    return 1;
}

// A name without the folders it is in
static const char* file_part(const char* name)
{
    for (const char* slash; (slash = __builtin_strchr(name, '/'));)
    {
        name = slash + 1;
    }
    return name;
}
