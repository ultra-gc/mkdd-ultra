"""Course music re-encoded to ADPCM, since the packages' PCM doesn't fit on the disc. That takes a while, so the result
is cached under the md5 of the file and the encoder (key).
"""
import hashlib
import inspect
import tempfile
import wave
from pathlib import Path

import numpy as np

from geckokit.audio import stream

MUSIC_RATE = 32000


def resampled(samples, ratio, count):
    """count samples resampled to ratio times the rate, through the FFT."""
    if ratio == 1:
        return samples[:count]
    # Padded to a power of two so the end doesn't bleed into the start
    size = 1 << (len(samples) + 4096 - 1).bit_length()
    spectrum = np.fft.rfft(samples, size, axis=0)
    return np.fft.irfft(spectrum[:round(size * ratio) // 2 + 1], round(size * ratio), axis=0)[:count] * ratio


def encode(source, path):
    info = stream.info(source)
    assert info.looped and info.channels == 2, f"{source} isn't looped stereo"
    with tempfile.TemporaryDirectory(prefix="ultra_music_") as tmp:
        wav = Path(tmp) / "music.wav"
        stream.to_wav(source, wav)        # a few packages have their music in ADPCM already (N64 Luigi Raceway)
        with wave.open(str(wav), "rb") as f:
            samples = np.frombuffer(f.readframes(f.getnframes()), "<i2").reshape(-1, 2).astype(np.float64)
    start, end = info.loop_start, min(info.loop_end, len(samples))
    # The DSP loops on whole frames of 16. The pitch shifts by less than a thousandth of a semitone
    length = round((end - start) * MUSIC_RATE / info.rate / 16) * 16
    ratio = length / (end - start)
    start = round(start * ratio)
    samples = resampled(samples[:end], ratio, start + length)
    # Start the loop on a frame. It moves forward a little, so its first samples are repeated after its end
    shift = -start % 16
    samples = np.concatenate([samples, samples[start:start + shift]])
    start += shift
    stream.write_adpcm(path, np.clip(np.round(samples), -32768, 32767).astype(np.int16), MUSIC_RATE, start,
                       info.volume)


ENCODER = (inspect.getsource(resampled) + inspect.getsource(encode) + inspect.getsource(stream) + str(MUSIC_RATE) +
           np.__version__).encode()


def key(source):
    return hashlib.md5(source.read_bytes() + ENCODER).hexdigest()


def encoded(source, cached):
    if not cached.exists():
        # Through a .part file, so a stopped build leaves no half song
        part = cached.with_suffix(".part.ast")
        encode(source, part)
        part.replace(cached)
