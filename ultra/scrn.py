"""The game's 2D screens (SCRNblo2 BLO files, J2DScreen) as a list of chunks, with helpers to change their panes.
A pane's children sit between a BGN1 and an END1 after it.
"""
import struct

HEADER = 0x20
PANE_TAG = 0x10                                        # J2DPaneExBlock
PANE_ANIMATION = 0x0A                                  # the joint in the .bck, 0xFFFF for none
PANE_VISIBLE = 0x0C
PANE_BASE = 0x0D
PANE_FIELDS = 0x20                                     # width, height, scale x and y, angles x, y and z, x, y
PANE_SIZE = 0x48
TEXT_FONT_SIZE = 0x0A                                  # J2DTextBoxBlock, after the pane
TEXT_ALIGN = 0x0E                                      # J2DTextBoxHBinding: 0 in the middle, 2 on the left
TEXT_LENGTHS = 0x1C                                    # the length to reserve and the length of the text
TEXT_BLOCK = 0x20
WINDOW_AREA = 0x1E                                     # J2DWindowData, after the pane: the inside, 8 in from the edge
WINDOW_EDGE = 16


def read(data):
    chunks, at = [bytearray(data[:HEADER])], HEADER
    for _ in range(struct.unpack_from(">I", data, 12)[0]):
        size, = struct.unpack_from(">I", data, at + 4)
        chunks.append(bytearray(data[at:at + size]))
        at += size
    return chunks


def write(chunks):
    data = bytearray(b"".join(chunks))
    data += bytes(-len(data) % 32)
    struct.pack_into(">II", data, 8, len(data), len(chunks) - 1)
    return bytes(data)


def kind(chunk):
    return bytes(chunk[:4])


def start(chunk):
    """Offset of a pane's pan2 block in its chunk."""
    return 8 if chunk[8:12] == b"pan2" else 0


def tag(chunk):
    at = start(chunk) + PANE_TAG
    return bytes(chunk[at:at + 8]).lstrip(b"\0").decode("latin1")


def find(chunks, name):
    matches = [k for k, chunk in enumerate(chunks) if kind(chunk) in (b"PAN2", b"PIC2", b"WIN2", b"TBX2")
               and tag(chunk) == name]
    assert len(matches) == 1, f"{name} isn't once in the screen"
    return matches[0]


def pane(chunk, name=None, x=None, y=None, width=None, height=None, angle=None, base=None, visible=None):
    """Changes a pane and takes it out of the screen's .bck, which would reset it. base is 0 to 8, the anchor's
    corner or middle; angle is counterclockwise in degrees."""
    at = start(chunk)
    if name is not None:
        chunk[at + PANE_TAG:at + PANE_TAG + 8] = name.encode().rjust(8, b"\0")
    fields = list(struct.unpack_from(">9f", chunk, at + PANE_FIELDS))
    for k, value in ((0, width), (1, height), (6, angle), (7, x), (8, y)):
        if value is not None:
            fields[k] = value
    struct.pack_into(">9f", chunk, at + PANE_FIELDS, *fields)
    if base is not None:
        chunk[at + PANE_BASE] = base
    if visible is not None:
        chunk[at + PANE_VISIBLE] = visible
    struct.pack_into(">H", chunk, at + PANE_ANIMATION, 0xFFFF)
    return chunk


def text(chunk, words, size=None, left=False):
    """A TBX2 with different text and letter size, aligned left in its box instead of centered."""
    block = start(chunk) + PANE_SIZE
    head = bytearray(chunk[:block + TEXT_BLOCK])
    if size is not None:
        struct.pack_into(">HH", head, block + TEXT_FONT_SIZE, size, size)
    if left:
        head[block + TEXT_ALIGN] = 2
    struct.pack_into(">HH", head, block + TEXT_LENGTHS, 0xFFFF, len(words))
    data = head + words.encode("ascii")
    data += bytes(-len(data) % 8)
    struct.pack_into(">I", data, 4, len(data))
    return data


def window(chunk, width, height):
    pane(chunk, width=width, height=height)
    struct.pack_into(">HH", chunk, start(chunk) + PANE_SIZE + WINDOW_AREA, width - WINDOW_EDGE, height - WINDOW_EDGE)
    return chunk


def picture(name, left, top, width, height, texture, angle=0, base=0, black=0x00000000, white=0xFFFFFFFF,
            visible=True):
    """A PIC1 (J2DPicture::private_readStream), the first format's picture pane, which needs no material. Black with an
    alpha of 0 keeps the texture's alpha."""
    data = bytearray(b"PIC1\0\0\0\0")
    data += struct.pack(">BBH4shhhhHBBB", 10, visible, 0, name.encode().rjust(4, b"\0"), left, top, width, height,
                        angle, base, 0xFF, 1)
    data += bytes(-len(data) % 4)
    # The texture by name from any archive, no palette, stretched to the rectangle, not mirrored, then the colors
    data += struct.pack(">BBB", 7, 2, len(texture)) + texture.encode() + struct.pack(">BBBBBII", 0, 0, 15, 0, 0, black,
                                                                                   white)
    data += bytes(-len(data) % 8)
    struct.pack_into(">I", data, 4, len(data))
    return data


def delta(retail, new):
    """new as a delta of retail, which src/screens.c applies when the game reads retail: BLOD and the chunk count,
    then each chunk as a retail chunk of the same size plus its changed bytes, or whole."""
    old, chunks = read(retail), read(new)
    out = bytearray(b"BLOD" + struct.pack(">I", len(chunks) - 1))
    for chunk in chunks[1:]:
        assert len(chunk) % 4 == 0, "a chunk not in words"
        same = [(number, sum(a != b for a, b in zip(chunk, game))) for number, game in enumerate(old) if number
                and kind(game) == kind(chunk) and len(game) == len(chunk)]
        if not same:
            out += struct.pack(">HHI", 0, 0, len(chunk)) + chunk
            continue
        number, _ = min(same, key=lambda match: match[1])
        patches = changes(old[number], chunk)
        out += struct.pack(">HHI", number, len(patches), len(chunk))
        for at, data in patches:
            out += struct.pack(">HH", at, len(data)) + data + bytes(-len(data) % 4)
    return bytes(out)


def changes(old, new):
    """The runs of bytes that differ, joined across fewer than 4 equal ones, as (offset, bytes)."""
    runs = []
    for at, (a, b) in enumerate(zip(old, new)):
        if a == b:
            continue
        if runs and at - runs[-1][1] < 4:
            runs[-1][1] = at + 1
        else:
            runs.append([at, at + 1])
    return [(start, bytes(new[start:end])) for start, end in runs]
