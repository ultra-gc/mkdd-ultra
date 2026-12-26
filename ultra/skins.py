"""Skins for the karts and characters, recolors or mods in MKDD Patcher format, written to mkddu/skins.bin on the disc
as an index and then the skins' files. MRAM.arc stays in memory whole, so src/menus/skins.c reads a skin over the
original's place in it, and src/mram.c grows each place to the biggest skin when the game mounts the archive.
Originals are read back from MRAM.arc on the disc. skins.bin also holds a character mod's voices (voices.py).

The index is big endian words: INDEX_VERSION, its size, how much MRAM.arc grows, the row count of each table and the
byte count of the names; then the tables in the order src/menus/skins.c reads them (a target per kart and character,
the places, the skins' files, the skins, the voice regions, blobs and waves), with each name as an offset into the
names. The files follow, aligned to 32 bytes, with offsets counted from there.

Run: skins.py <retail iso> <layer> <out>   (ultra.sh build, after menus.py)
"""
import hashlib
import math
import struct
import sys
from io import BytesIO
from pathlib import Path

import numpy as np
from PIL import Image

import scrn
import voices
from geckokit.graphics import bti, gx
from geckokit.disc.rarc import Archive
from geckokit.disc import Disc

MODS = Path(__file__).resolve().parents[1] / "mods" / "skins"
INDEX_VERSION = 1                       # SKIN_INDEX_VERSION in src/menus/skins.c
SKINS_ROOM = 0x3C000                    # least keep heap for the index and MRAM.arc's growth (dol_patch.py)
ITEMS_ROOM = 464032                     # MRAM.arc's /item, which src/mram.c keeps out of the keep heap

# Per kart ID (EKartID): its folder in MRAM.arc/kart (ResMgr::getKartName) and its icon in race2d.arc (cpaKartName)
KARTS = [("mario", "mario"), ("dk", "donkey"), ("yoshi", "yoshi"), ("noko", "nokonoko"), ("peach", "peach"),
         ("baby", "babymario"), ("wario", "wario"), ("koopa", "koopa"), ("luigi", "luigi"), ("diddy", "diddy"),
         ("cathy", "catherine"), ("pata", "patapata"), ("daisy", "daisy"), ("bblui", "babyluigi"),
         ("walui", "waluigi"), ("jr", "koopajr"), ("kpio", "kinopio"), ("kpico", "kinopico"), ("teres", "teresa"),
         ("pakku", "pakkun"), ("extra", "extra")]
# Every character (ECharID, from 1): its folder in MRAM.arc/driver, its icon in the race (cpaCharName) and on the map
CHARACTERS = [("babymario", "baby_mario", "babymario"), ("babyluigi", "baby_luigi", "babyluigi"),
              ("patapata", "pata", "patapata"), ("nokonoko", "noko", "nokonoko"), ("peach", "peach", "peach"),
              ("daisy", "daisy", "daisy"), ("mario", "mario", "mario"), ("luigi", "luigi", "luigi"),
              ("wario", "wario", "wario"), ("waluigi", "waluigi", "waluigi"), ("yoshi", "yoshi", "yoshi"),
              ("catherine", "catherine", "catherine"), ("dk", "donky", "donkeykong"),
              ("dkjr", "diddy", "diddykong"), ("koopa", "koopa", "koopa"), ("koopajr", "koopa_jr", "koopajr"),
              ("kinopio", "kinopio", "kinopio"), ("kinopico", "kinopico", "kinopico"),
              ("kingteresa", "teresa", "teresa"), ("bosspakkun", "pakkun", "pakkun")]
CMPR = 0x0E
GRAYS = {0x0, 0x1, 0x2, 0x3}           # I4, I8, IA4 and IA8 have no color to change
POSITION = 9                           # GX_VA_POS in the VTX1 formats
FLOAT = 4
VERTEX_TYPES = {0: "B", 1: "b", 2: "H", 3: "h", FLOAT: "f"}


def hues(changes):
    """A recolor: pixels whose hue (0 to 255, as in PIL) lies in a range are shifted by its shift. Gray pixels stay."""
    def recolor(image):
        rgba = np.asarray(image.convert("RGBA"))
        hsv = np.asarray(image.convert("RGB").convert("HSV")).astype(int)
        hue, saturation = hsv[..., 0].copy(), hsv[..., 1]
        moved = np.zeros(hue.shape, bool)
        for low, high, shift in changes:
            inside = (hue >= low) & (hue <= high) if low <= high else (hue >= low) | (hue <= high)
            inside &= saturation > 16
            hsv[..., 0] = np.where(inside, (hue + shift) % 256, hsv[..., 0])
            moved |= inside
        # Only the moved pixels, since the round trip through HSV changes the others slightly
        rgb = np.asarray(Image.fromarray(hsv.astype(np.uint8), "HSV").convert("RGB"))
        out = rgba.copy()
        out[..., :3] = np.where(moved[..., None], rgb, rgba[..., :3])
        return Image.fromarray(out, "RGBA")
    return recolor


CROW = "crow8028-character-textures"
# Per kart and character, the skins after the original: a label short enough for a four player split, and a recolor
# or the mod it comes from (mkdd.org)
KART_SKINS = {
    "mario": [("BLUE", hues([(240, 14, 160), (140, 175, -160)])), ("ROBO", "thijsfire-robo-mario-kart")],
    "luigi": [("ROBO", "thijsfire-robo-luigi-kart")],
    "diddy": [("THOMAS", "tarsa129-thomas-barrel-train"), ("MAID", "tarsa129-maid-toadette-barrel-train"),
              ("SLEIGH", "tarsa129-sleigh-barrel-train"), ("CRAFTY", "tarsa129-crafty-barrel-train"),
              ("DK JR.", "some-crappy-edits-donkey-kong-jr")],
    "kpio": [("STD. MR", "nsbwdx-standard-mr"), ("STD. SG", "ezksupernova-shy-guy"),
             ("GOOMBA", "tarsa129-goomba"), ("FUNKY", "tarsa129-funky-kong-goomba")],
    "kpico": [("MAID", "tarsa129-maid-toadette")],
    "noko": [("BOLT BUGGY", "m64-bolt-buggy"), ("DRY BONES", "tarsa129-dry-bones"), ("POSTMAN", "tarsa129-postmen")],
    "pata": [("POSTMAN", "tarsa129-postmen")],
    "baby": [("BABY PEACH", "tarsa129-baby-peach")],
    "bblui": [("LANDSHIP", "m64-landship"), ("BABY DAISY", "tarsa129-baby-daisy")],
    "cathy": [("BIRTHDAY", "m64-birthday-girl")],
    "wario": [("DELOREAN", "rain-weatherly-delorean")],
    "daisy": [("BUMBLE V", "thijsfire-bumble-v"), ("ROSALINA", "tarsa129-rosalina")],
    "yoshi": [("MINECART", "thijsfire-minecart-yoshi")],
    "koopa": [("HOMIE", "whipinsnapper-homie-bowser")],
    "jr": [("DRY", "insidious-dry-bowser-jr")],
    "extra": [("CROWN", "crow8028-crown-kart")],
}
CHARACTER_SKINS = {
    "mario": [("METAL", CROW), ("ROBO", "thijsfire-robo-mario"), ("SM64", "ngt-sm64-mario")],
    "luigi": [("GOOIGI", CROW), ("ROBO", "thijsfire-robo-luigi"), ("SM64", "ngt-sm64-luigi")],
    "peach": [("BRIDE", CROW)],
    "daisy": [("HOLIDAISY", CROW), ("ROSALINA", "tarsa129-rosalina"), ("MALON", "luvrosiv-malon")],
    "yoshi": [("BLUE", CROW), ("RAINBOW", "crow8028-rainbow-yoshi"), ("TOM NOOK", "luvrosiv-tom-nook-isabelle")],
    "catherine": [("YELLOW", CROW), ("ISABELLE", "luvrosiv-tom-nook-isabelle")],
    "babymario": [("BABY PEACH", "tarsa129-baby-peach")],
    "babyluigi": [("WALUIGI", CROW), ("BABY DAISY", "tarsa129-baby-daisy")],
    "kinopio": [("BLUE", CROW), ("KIRBY", "crow8028-kirby"), ("GOOMBA", "tarsa129-goomba"),
                ("SHY GUY", "ezksupernova-shy-guy"), ("FUNKY", "tarsa129-funky-kong-goomba")],
    "kinopico": [("PURPLE", CROW), ("MAID", "tarsa129-maid-toadette")],
    "nokonoko": [("GOLD", CROW), ("DRY BONES", "tarsa129-dry-bones"), ("SAILOR", "thijsfire-sailor-koopa"),
                 ("POSTMAN", "tarsa129-postmen")],
    "patapata": [("BLUE", CROW), ("POSTMAN", "tarsa129-postmen")],
    "dk": [("WHITE", CROW)],
    "dkjr": [("BLACK", CROW), ("DK JR.", "some-crappy-edits-donkey-kong-jr")],
    "koopa": [("DARK LAVA", CROW), ("HOMIE", "whipinsnapper-homie-bowser")],
    "koopajr": [("DRY", "insidious-dry-bowser-jr")],
    "wario": [("BULL", CROW)],
    "waluigi": [("BUS DRIVER", CROW)],
    "bosspakkun": [("PUTRID", CROW), ("BOB-OMB", "insidious-king-bob-omb")],
    "kingteresa": [("PINK", CROW)],
}


def chunks(model):
    """The sections of a J3D file: tag, start and size."""
    count, = struct.unpack_from(">I", model, 0xC)
    at = 0x20
    for _ in range(count):
        tag, size = struct.unpack_from(">4sI", model, at)
        yield tag.decode(), at, size
        at += size


def recolored(model, recolor):
    """Recolors every CMPR texture, re-encoding only the 4x4 blocks that change so the layout stays the same."""
    data = bytearray(model)
    tex1 = next(start for tag, start, _ in chunks(model) if tag == "TEX1")
    count, headers = struct.unpack_from(">H2xI", model, tex1 + 8)
    for i in range(count):
        header = tex1 + headers + 0x20 * i
        image_format, width, height = struct.unpack_from(">BxHH", model, header)
        mipmaps, offset = model[header + 0x18], struct.unpack_from(">I", model, header + 0x1C)[0]
        if image_format in GRAYS:
            continue
        assert image_format == CMPR, f"texture {i} is in format {image_format:#x}, only CMPR can be recolored"
        at = header + offset
        for level in range(mipmaps):
            w, h = max(8, width >> level), max(8, height >> level)
            size = w * h // 2
            original = bti.decode_image(BytesIO(model[at:at + size]), None, bti.ImageFormat.CMPR, None, 0, w, h)
            old, new = gx.blocks(original), gx.blocks(recolor(original))
            touched = np.flatnonzero((old != new).any((1, 2)))
            level_data = bytearray(model[at:at + size])
            gx.store(level_data, touched, w, new[touched])
            data[at:at + size] = level_data
            at += size
    return bytes(data)


def original_scaling(model, original):
    """A mod character with the original's joint scaling flags (INF1 and JNT1), which the model tools drop and the
    animations rely on. Without them an arm comes out long in the character select. Skipped if a joint is scaled at
    rest."""
    joints = {}
    for name, data in (("model", model), ("original", original)):
        at = next(start for tag, start, _ in chunks(data) if tag == "JNT1")
        count, entries = struct.unpack_from(">H2xI", data, at + 8)
        joints[name] = [at + entries + 0x40 * i for i in range(count)]
    if len(joints["model"]) != len(joints["original"]) or any(
            abs(scale - 1) > 0.001 for joint in joints["model"]
            for scale in struct.unpack_from(">3f", model, joint + 4)):
        return model
    data = bytearray(model)
    inf1 = next(start for tag, start, _ in chunks(model) if tag == "INF1")
    original_inf1 = next(start for tag, start, _ in chunks(original) if tag == "INF1")
    data[inf1 + 9] = data[inf1 + 9] & 0xF0 | original[original_inf1 + 9] & 0x0F
    for joint, original_joint in zip(joints["model"], joints["original"]):
        data[joint + 2] = original[original_joint + 2]
    return bytes(data)


def vertices(model):
    """A model's VTX1 positions, without the padding text the tools write after them."""
    vtx1, size = next((start, size) for tag, start, size in chunks(model) if tag == "VTX1")
    formats, = struct.unpack_from(">I", model, vtx1 + 8)
    offsets = struct.unpack_from(">13I", model, vtx1 + 0xC)
    at = vtx1 + formats
    while struct.unpack_from(">I", model, at)[0] != POSITION:
        at += 0x10
    kind, shift = struct.unpack_from(">IB", model, at + 8)
    code, scale = VERTEX_TYPES[kind], 1.0 if kind == FLOAT else 1.0 / (1 << shift)
    end = min([offset for offset in offsets if offset > offsets[0]] + [size])
    count = (end - offsets[0]) // struct.calcsize(code) // 3
    values = struct.unpack_from(f">{3 * count}{code}", model, vtx1 + offsets[0])
    points = [tuple(value * scale for value in values[i:i + 3]) for i in range(0, len(values), 3)]
    # The padding is less than 32 bytes and starts with a capital, a huge float
    for i in range(max(0, len(points) - 3), len(points)):
        if not all(abs(value) < 1e5 for value in points[i]):
            return points[:i]
    return points


def root_sphere(model, original, kart):
    """A mod model with a root joint sphere and box when its tool left them out. Without them the game hides it as soon
    as its center is off screen (ExModel::clipBySphere), and hold_items.c places held items around the kart's box. A
    character gets the original's, since it hangs from many joints."""
    def root(data):
        jnt1 = next(start for tag, start, _ in chunks(data) if tag == "JNT1")
        return jnt1 + struct.unpack_from(">I", data, jnt1 + 0xC)[0] + 0x24

    radius, *box = struct.unpack_from(">7f", model, root(model))
    if 0 < radius < 1e6 and all(low <= high for low, high in zip(box[:3], box[3:])):
        return model
    data = bytearray(model)
    if kart:
        points = vertices(model)
        low, high = [min(p[k] for p in points) for k in range(3)], [max(p[k] for p in points) for k in range(3)]
        radius = max(math.sqrt(sum(value * value for value in p)) for p in points)
        struct.pack_into(">7f", data, root(model), radius, *low, *high)
    else:
        data[root(model):root(model) + 0x1C] = original[root(original):root(original) + 0x1C]
    return bytes(data)


def icon(original, picture):
    """A mod's image as an icon in the original's size and format, which is CMPR without mipmaps."""
    image_format, width, height = struct.unpack_from(">BxHH", original, 0)
    assert image_format == CMPR and original[0x18] == 1, "the icons of race2d.arc are CMPR without mipmaps"
    image = bti.BTI(BytesIO(picture)).render().convert("RGBA").resize((width, height), Image.LANCZOS)
    return original[:0x20] + gx.cmpr(image)


def layout(data):
    """A hash of what an on-screen model keeps pointers into. A skin with the same layout as the loaded one can be read
    over it while the menu shows it."""
    signature = bytearray(data)
    if data[:4] == b"J3D2":
        for tag, at, size in chunks(data):
            if tag == "TEX1":
                count, headers, names = struct.unpack_from(">H2xII", data, at + 8)
                signature[at + headers + 0x20 * count:at + names] = bytes(names - headers - 0x20 * count)
                # Not the alpha flag and the byte after the mipmaps, which tools write differently, or the LOD bias,
                # which the game sets itself (ExModel::setLODBias)
                for header in range(at + headers, at + headers + 0x20 * count, 0x20):
                    for field in (0x01, 0x19, 0x1A, 0x1B):
                        signature[header + field] = 0
            elif tag == "VTX1":
                arrays = [offset for offset in struct.unpack_from(">13I", data, at + 0xC) if offset]
                signature[at + min(arrays):at + size] = bytes(size - min(arrays))
    elif len(data) > 0x20 and data[0] == CMPR:
        signature[0x20:] = bytes(len(data) - 0x20)
    return hashlib.sha1(signature).digest()


def mod_files(slug, folder, icons):
    """A kart or character mod's files: {path in MRAM.arc or race2d.arc: data}."""
    found = {}
    for path in (MODS / slug).rglob("*"):
        rel = path.as_posix().lower()
        for arc, prefix in (("mram.arc/", folder + "/"), ("race2d.arc/", "mram_race2d/timg/")):
            at = rel.find(arc + prefix if arc == "race2d.arc/" else arc + "mram/" + prefix)
            if at >= 0 and path.is_file():
                inner = rel[at + len(arc):]
                if arc == "mram.arc/" or inner.rsplit("/", 1)[1] in icons:
                    found[inner] = path.read_bytes()
    assert found, f"{slug} has nothing for {folder}"
    return found


def padded(blob):
    return blob + bytes(-len(blob) % 32)


def targets():
    """Every kart and character with skins: its index for src/menus/skins.c, folder, icon names and skins."""
    assert set(KART_SKINS) <= {folder for folder, _ in KARTS} and set(CHARACTER_SKINS) <= {c[0] for c in CHARACTERS}
    found = [(target, f"kart/{folder}_all", [f"indexkart{name}.bti"], KART_SKINS.get(folder, []))
             for target, (folder, name) in enumerate(KARTS)]
    found += [(len(KARTS) + i, f"driver/{folder}", [f"{race}.bti", f"{map_icon}_mapicon32.bti"],
               CHARACTER_SKINS.get(folder, [])) for i, (folder, race, map_icon) in enumerate(CHARACTERS)]
    return [target for target in found if target[3]]


def looks_of(folder, icons, skins, original):
    """The original and every skin as (name, {path: data}) of the files it changes."""
    looks = [("ORIGINAL", {})]
    for name, source in skins:
        if callable(source):
            assert folder.startswith("kart/"), "only the body of a kart can be recolored"
            body = f"mram/{folder}/{folder.split('/')[1].removesuffix('_all')}_k_body.bmd"
            looks.append((name, {body: recolored(original(body), source)}))
            continue
        changed = mod_files(source, folder, icons)
        for path in list(changed):
            try:
                stock = original(path)
            except (KeyError, FileNotFoundError):
                print(f"{source}: {path} isn't in the game, left out")
                del changed[path]
                continue
            if path.startswith("mram_race2d/"):
                changed[path] = icon(stock, changed[path])
            elif path.endswith(".bmd"):
                data = original_scaling(changed[path], stock) if folder.startswith("driver/") else changed[path]
                changed[path] = root_sphere(data, stock, folder.startswith("kart/"))
        looks.append((name, changed))
    return looks


def stored(blob, blobs, offsets):
    """[offset, length] of blob in skins.bin, which stores each distinct file once."""
    if blob not in offsets:
        offsets[blob] = sum(map(len, blobs))
        blobs.append(blob)
    return [offsets[blob], len(blob)]


def file_entry(data, original, blobs, offsets):
    """[offset in skins.bin, length] of a skin's file. An unchanged file is read back from MRAM.arc on the disc (offset
    -1). A file with the original's size that is mostly the same, like a recolor, is stored as its changes (offset -2
    minus theirs): their size, a count, then each change's offset, length and bytes, padded to words."""
    if data == original:
        return [-1, len(padded(data))]
    if len(data) == len(original):
        runs = scrn.changes(original, data)
        changes = struct.pack(">I", len(runs)) + b"".join(struct.pack(">II", at, len(run)) + run + bytes(-len(run) % 4)
                                                          for at, run in runs)
        changes = padded(struct.pack(">I", len(padded(changes + bytes(4)))) + changes)
        if len(changes) < len(data) // 2:
            return [-2 - stored(changes, blobs, offsets)[0], len(padded(data))]
    return stored(padded(data), blobs, offsets)


def target_entry(target, folder, looks, original, blobs, offsets):
    """A kart's or character's entry for the index, and how much its places grow in MRAM.arc."""
    paths = sorted({path for _, changed in looks for path in changed})
    originals = {path: original(path) for path in paths}
    slots, growth = [], 0
    for path in paths:
        size = max(len(padded(changed.get(path, originals[path]))) for _, changed in looks)
        growth += max(size - len(originals[path]), 0)
        slots.append({"path": "/" + path, "size": size})
    layouts, skins = [], []
    far = f"mram/{folder}/driver_200.bmd"
    for name, changed in looks:
        files = [changed.get(path, originals[path]) for path in paths]
        signature = tuple(layout(data) for data in files)
        if signature not in layouts:
            layouts.append(signature)
        # A character skin without its own distance model (driver_200.bmd) uses its driver.bmd there as well
        own_far = far in changed and changed[far] != originals[far]
        skins.append({"name": name, "layout": layouts.index(signature),
                      "blobs": [file_entry(data, originals[path], blobs, offsets) for path, data in zip(paths, files)],
                      "far": int(folder.startswith("driver/") and bool(skins) and not own_far)})
    return {"target": target, "slots": slots, "skins": skins}, growth


def skin_index(targets, growth):
    """The index of the karts' and characters' entries."""
    names = bytearray()

    def name(text):
        names.extend(text.encode("ascii") + b"\0")
        return len(names) - len(text) - 1

    tables = [[[0] * 6 for _ in range(len(KARTS) + len(CHARACTERS))], [], [], [], [], [], []]
    kinds, places, files, skins, regions, blobs, waves = tables
    for target in targets:
        kinds[target["target"]] = [len(places), len(target["slots"]), len(skins), len(target["skins"]), len(regions),
                                   len(target["regions"])]
        places += [[name(slot["path"]), slot["size"]] for slot in target["slots"]]
        regions += [[region["bank"], region["start"], region["size"]] for region in target["regions"]]
        for skin in target["skins"]:
            voices_at = len(blobs) if skin["voices"] else -1
            for region in skin["voices"] or []:
                blobs.append([region["blob"][0] if region["blob"] else -1, len(waves), len(region["waves"])])
                waves += [list(wave) for wave in region["waves"]]
            skins.append([name(skin["name"]), skin["layout"], skin["far"], len(files), voices_at])
            files += skin["blobs"]
    words = [len(table) for table in tables] + [len(names)]
    words += [value for table in tables for row in table for value in row]
    size = 4 * (len(words) + 3) + len(names)
    return struct.pack(f">{len(words) + 3}I", INDEX_VERSION, size, growth,
                       *(value & 0xFFFFFFFF for value in words)) + bytes(names)


def main():
    iso, layer, path = (Path(arg).resolve() for arg in sys.argv[1:4])
    disc = Disc(iso, layer)
    mram = Archive.from_bytes(disc.read("files/MRAM.arc"))
    items = mram["mram/item"]
    room = sum(-(-len(file.getvalue()) // 32) * 32 for file in items.files.values())
    assert not items.subdirs and room == ITEMS_ROOM, f"MRAM.arc's /item takes {room:,} bytes, not ITEMS_ROOM"
    race2d = Archive.from_bytes(mram["mram/race2d.arc"].getvalue())

    def original(path):
        return (race2d if path.startswith("mram_race2d/") else mram)[path].getvalue()

    blobs, offsets, out, growth = [], {}, [], 0
    for target, folder, icons, skins in targets():
        entry, grown = target_entry(target, folder, looks_of(folder, icons, skins, original), original, blobs, offsets)
        # Only a character has voices, not the kart of the same mod
        regions, voiced = voices.character(disc, folder.removeprefix("driver/"),
                                           [None] + [MODS / source for _, source in skins]) \
            if folder.startswith("driver/") else ([], [None] * len(entry["skins"]))
        entry["regions"] = regions
        for skin, look in zip(entry["skins"], voiced):
            skin["voices"] = look and [{"blob": image and stored(image, blobs, offsets), "waves": waves}
                                       for image, waves in look]
            # The DVD read and the ARAM transfer need 32 bytes
            assert all(v["blob"] is None or v["blob"][0] % 32 == v["blob"][1] % 32 == 0 for v in skin["voices"] or [])
        out.append(entry)
        growth += grown
    index = skin_index(out, growth)
    assert growth + len(index) + 64 <= SKINS_ROOM, f"the skins need {growth + len(index):,} bytes, over SKINS_ROOM"
    path.parent.mkdir(parents=True, exist_ok=True)
    # skins.c reads the first 256 bytes of a file's changes, which may be near the end
    path.write_bytes(index + bytes(-len(index) % 32) + b"".join(blobs) + bytes(256))
    print(f"ok: {sum(len(t['skins']) - 1 for t in out)} skins for {len(out)} karts and characters, MRAM.arc "
          f"{growth:,} bytes bigger, skins.bin {sum(map(len, blobs)):,} bytes")


if __name__ == "__main__":
    main()
