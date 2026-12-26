"""A character skin's voices, from the audio_waves of its mod (MKDD Patcher's layout). The game loads one of three voice
banks into ARAM on every scene change, so src/menus/skin_voices.c writes the skin's bytes over the character's regions
of a bank after each load. Called by skins.py.
"""
import struct
import wave
from pathlib import Path

import numpy as np

from geckokit.audio import stream
from geckokit.cache import cached
from music import resampled

ENCODER = Path(stream.__file__).read_bytes() + np.__version__.encode()      # in the cache keys
# In the order of the baac in GCKart.baa, which skin_voices.c numbers them by
BANKS = ("SelectVoice", "Voice", "CommendationVoice")
# Switching skins with X and Y rewrites the select screen's bank while it's loaded, so its clips keep their retail
# place and length. In the others they're packed whole, and skin_voices.c sets their places in the bank's wave table
# on load.
PACKED = ("Voice", "CommendationVoice")
# Per character in CHARACTERS, its wave IDs in each bank, from MKDD Patcher's README: the pre-selection and selection
# voices, those of the race and those of the end of the race
CHARACTER_VOICES = {
    "babymario": ((15, 1), range(25, 48), range(9, 17)),
    "babyluigi": ((14, 13), range(0, 25), range(1, 9)),
    "patapata": ((34, 10), range(270, 276), range(114, 119)),
    "nokonoko": ((33, 9), range(264, 270), range(110, 114)),
    "peach": ((35, 36), range(276, 298), range(51, 59)),
    "daisy": ((19, 7), range(74, 99), range(102, 110)),
    "mario": ((32, 3), range(237, 264), range(43, 51)),
    "luigi": ((30, 2), range(212, 237), range(35, 43)),
    "wario": ((39, 38), range(317, 337), range(81, 89)),
    "waluigi": ((37, 6), range(298, 317), range(73, 81)),
    "yoshi": ((40, 12), range(337, 357), range(89, 95)),
    "catherine": ((18, 11), range(54, 74), range(21, 28)),
    "dk": ((22, 21), range(121, 139), range(28, 35)),
    "dkjr": ((20, 8), range(99, 121), range(124, 129)),
    "koopa": ((27, 26), range(177, 192), range(17, 21)),
    "koopajr": ((28, 29), range(192, 212), ()),
    "kinopio": ((25, 4), range(163, 177), range(59, 66)),
    "kinopico": ((24, 5), range(143, 163), range(66, 73)),
    "kingteresa": ((23,), range(139, 143), range(119, 124)),
    "bosspakkun": ((17, 16), range(48, 54), range(95, 102)),
}
FASTEST = 32000     # the DSP's rate; a faster clip is resampled down
FADE = 0.01         # seconds at the end of a cut clip
LEAST_SNR = 15      # dB of an encoded clip against its samples
LOUDEST = 32767
for bank in range(len(BANKS)):
    ids = [i for voices in CHARACTER_VOICES.values() for i in voices[bank]]
    assert len(ids) == len(set(ids)), f"two characters share a wave in {BANKS[bank]}"


def align(value):
    return (value + 31) & ~31


def wsys(baa, name):
    """{wave ID: (rate, offset, bytes, looped, samples)} of the WSYS in GCKart.baa whose archive is name. The IDs are
    those of C-DF, by which the game and the Patcher number them, not the waves' order."""
    at = baa.find(b"WSYS")
    while at >= 0:
        size, _, _, winf, wbct = struct.unpack_from(">5I", baa, at + 4)
        data = baa[at:at + size]
        archive, = struct.unpack_from(">I", data, winf + 8)
        if data[archive:archive + 0x70].split(b"\0")[0].decode() == name:
            count, = struct.unpack_from(">I", data, archive + 0x70)
            scene, = struct.unpack_from(">I", data, wbct + 0xC)
            cdf, = struct.unpack_from(">I", data, scene + 0xC)
            assert struct.unpack_from(">I", data, cdf + 4)[0] == count, f"{name}: C-DF doesn't match its waves"
            ids = [struct.unpack_from(">I", data, entry)[0] & 0xFFFF
                   for entry in struct.unpack_from(f">{count}I", data, cdf + 8)]
            waves = {}
            for i, entry in zip(ids, struct.unpack_from(f">{count}I", data, archive + 0x74)):
                kind, rate, offset, size, loop, _, _, samples = struct.unpack_from(">xBxxfIIIIII", data, entry)
                assert kind == 0, f"{name}: wave {i} isn't ADPCM"
                waves[i] = (rate, offset, size, loop != 0, samples)
            return waves
        at = baa.find(b"WSYS", at + 4)
    raise KeyError(f"no WSYS for {name} in GCKart.baa")


def regions(waves, ids):
    """[start, size, wave IDs] of the spans the waves take in the .aw, 32-byte aligned and merged where they touch."""
    spans = []
    for i in sorted(ids, key=lambda i: waves[i][1]):
        _, offset, size, _, _ = waves[i]
        assert offset % 32 == 0, f"wave {i} doesn't start on 32 bytes"
        if spans and offset <= spans[-1][1]:
            spans[-1][1] = max(spans[-1][1], align(offset + size))
            spans[-1][2].append(i)
        else:
            spans.append([offset, align(offset + size), [i]])
    for start, end, inside in spans:
        assert not any(offset < end and start < offset + size
                       for i, (_, offset, size, _, _) in waves.items() if i not in inside), "a foreign wave in a region"
    return [[start, end - start, inside] for start, end, inside in spans]


def mod_clips(mod):
    """{(bank, wave ID): wav} of a mod's audio_waves"""
    clips = {}
    for path in sorted(mod.rglob("*")) if mod else ():
        folders = [part.lower() for part in path.parts[-3:-1]]
        if path.suffix.lower() == ".wav" and folders[0] == "audio_waves":
            bank = next((bank for bank in BANKS if bank.lower() == folders[1]), None)
            if bank is None or not path.stem.isdigit():
                print(f"{mod.name}: {path.parent.name}/{path.name} isn't a voice, left out")
                continue
            clips[bank, int(path.stem)] = path
    return clips


def read_wav(path):
    """Mono samples and their rate"""
    with wave.open(str(path), "rb") as wav:
        assert wav.getsampwidth() == 2, f"{path} isn't 16 bit"
        channels, rate = wav.getnchannels(), wav.getframerate()
        samples = np.frombuffer(wav.readframes(wav.getnframes()), "<i2").reshape(-1, channels)
    assert len(samples), f"{path} is empty"
    return samples.mean(axis=1), rate


def loudness(samples):
    return np.sqrt(np.mean(np.asarray(samples, float) ** 2))


def gain(baa, disc, clips, name):
    """The gain that brings a mod's clips to the median loudness of the retail voices they replace, since some mods
    are mastered much louder. Capped so no clip clips."""
    mine, retail, peak = [], [], 1
    for (bank, i), path in clips.items():
        samples, _ = read_wav(path)
        _, offset, size, _, count = wsys(baa, f"{bank}_0.aw")[i]
        aw = disc.read(f"files/AudioRes/Waves/{bank}_0.aw")
        mine.append(loudness(samples))
        retail.append(loudness(stream.adpcm(aw[offset:offset + size], [0, 0])[:count]))
        peak = max(peak, np.abs(samples).max())
    factor = min(np.median(retail) / max(np.median(mine), 1), LOUDEST / peak)
    if abs(20 * np.log10(factor)) >= 1:
        print(f"{name}: voices {20 * np.log10(factor):+.1f} dB to the retail ones")
    return factor


def at_rate(samples, rate, to):
    return resampled(samples, to / rate, round(len(samples) * to / rate))


def cut(samples, count, rate):
    """The first count samples, faded out over the last FADE seconds"""
    fade = min(count, round(FADE * rate))
    return np.concatenate([samples[:count - fade], samples[count - fade:count] * np.linspace(1, 0, fade)])


def encoded(samples, name):
    """The ADPCM of samples, checked against them"""
    pcm = np.clip(np.rint(samples), -32768, 32767).astype(np.int64)

    def make():
        data = stream.encode_adpcm(pcm)
        noise = np.sum((stream.adpcm(data, [0, 0])[:len(pcm)] - pcm) ** 2.0)
        assert not noise or 10 * np.log10(np.sum(pcm ** 2.0) / noise) >= LEAST_SNR, f"{name} encodes badly"
        return data

    return cached("voices", [ENCODER, str(LEAST_SNR).encode(), pcm.astype("<i2").tobytes()], make)


def round_trip(aw, waves, ids):
    """The encoder against the retail waves: decoded, encoded and decoded again they have to come out the same"""
    def check():
        for i in ids:
            _, offset, size, _, _ = waves[i]
            samples = stream.adpcm(aw[offset:offset + size], [0, 0])
            assert np.array_equal(stream.adpcm(stream.encode_adpcm(samples), [0, 0]), samples), \
                f"encoder fails on {i}"
        return b""

    # Once per encoder
    cached("round-trip", [ENCODER, *(aw[waves[i][1]:waves[i][1] + waves[i][2]] for i in ids)], check)


def in_place(image, start, waves, clips, name):
    """The clips over the image at their waves' places, resampled to their rate and cut to their length"""
    for i, (samples, rate) in clips.items():
        wave_rate, offset, size, looped, count = waves[i]
        assert not looped, f"{name}: wave {i} loops"
        samples = at_rate(samples, rate, round(wave_rate))
        if len(samples) > count:
            print(f"{name}: wave {i} cut from {len(samples) / wave_rate:.2f} s to {count / wave_rate:.2f} s")
            samples = cut(samples, count, wave_rate)
        data = encoded(np.concatenate([samples, np.zeros(count - len(samples))]), f"{name} wave {i}")
        assert len(data) <= align(offset + size) - offset, f"{name}: wave {i} grew"
        image[offset - start:offset - start + len(data)] = data
    return []


def packed(image, start, inside, waves, aw, clips, name):
    """The region's waves one after another, the clips whole at their own rate unless the region would overflow, and
    each wave's [ID, rate as float bits, offset, bytes, samples]"""
    clips = {i: (at_rate(samples, rate, FASTEST), FASTEST) if rate > FASTEST else (samples, rate)
             for i, (samples, rate) in clips.items()}
    lengths = {i: len(samples) for i, (samples, _) in clips.items()}

    def total():
        return sum(align((lengths[i] + 15) // 16 * 9) if i in clips else align(waves[i][2]) for i in inside)

    while total() > len(image):
        longest = max(lengths, key=lengths.get)
        over = (total() - len(image) + 8) // 9 * 16
        lengths[longest] -= min(max(over, 16), lengths[longest] // 2)
        print(f"{name}: wave {longest} cut to {lengths[longest] / clips[longest][1]:.2f} s to fit")
    image[:] = bytes(len(image))
    table, at = [], start
    for i in inside:
        rate, offset, size, looped, count = waves[i]
        if i in clips:
            samples, rate = clips[i]
            if lengths[i] < len(samples):
                samples = cut(samples, lengths[i], rate)
            data, count = encoded(samples, f"{name} wave {i}"), len(samples)
        else:
            data = aw[offset:offset + size]
        assert not looped, f"{name}: wave {i} loops"
        image[at - start:at - start + len(data)] = data
        table.append([i, struct.unpack(">I", struct.pack(">f", rate))[0], at, len(data), count])
        at = align(at + len(data))
    return table


def character(disc, folder, mods):
    """A character's regions [{bank, start, size}] and per look None or per region [image or None, wave table]. mods
    is the mod folder of each look, or None. A region a look doesn't change has no image, as skin_voices.c reads those
    bytes from the .aw."""
    looks = [mod_clips(mod) for mod in mods]
    if not any(looks):
        return [], [None] * len(mods)
    baa = disc.read("files/AudioRes/GCKart.baa")
    gains = [gain(baa, disc, clips, mod.name) if clips else 1 for clips, mod in zip(looks, mods)]
    out_regions, images = [], [[] for _ in mods]
    for bank, name in enumerate(BANKS):
        waves = wsys(baa, f"{name}_0.aw")
        ids = {i for clips in looks for (clip_bank, i) in clips if clip_bank == name}
        assert ids <= set(waves), f"{folder}: {name} has no wave {sorted(ids - set(waves))}"
        assert ids <= set(CHARACTER_VOICES[folder][bank]), \
            f"{folder}: {name} {sorted(ids - set(CHARACTER_VOICES[folder][bank]))} belong to another character"
        if not ids:
            continue
        aw = disc.read(f"files/AudioRes/Waves/{name}_0.aw")
        for start, size, inside in regions(waves, ids):
            round_trip(aw, waves, inside)
            out_regions.append({"bank": bank, "start": start, "size": size})
            for look, clips, mod, factor in zip(images, looks, mods, gains):
                mine = {i: (samples * factor, rate) for i in inside if (name, i) in clips
                        for samples, rate in [read_wav(clips[name, i])]}
                image = bytearray(aw[start:start + size])
                if not mine:
                    look.append([None, []])
                    continue
                label = f"{mod.name} {name}"
                table = packed(image, start, inside, waves, aw, mine, label) if name in PACKED else \
                    in_place(image, start, waves, mine, label)
                look.append([bytes(image), table])
    for clips, mod in zip(looks, mods):
        if clips:
            print(f"{mod.name}: {len(clips)} voices for {folder}")
    return out_regions, [look if any(image for image, _ in look) else None for look in images]
