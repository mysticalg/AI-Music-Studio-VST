"""Build the long stereo section and solo banks from pinned VSCO takes."""
from concurrent.futures import ThreadPoolExecutor
import io
import json
import math
from pathlib import Path
import struct
import sys

import numpy as np
import soundfile as sf
from scipy.signal import butter, resample_poly, sosfilt

from acoustic_pack import corrected, hz, rate
from acoustic_sources import entries, filename, root, verify


def pitch_correction(x, reference):
    """One speed adjustment per 5 ms. Only stored with a solo take."""
    # Estimate pitch from changes in the complex phase of the strongest
    # harmonics. Room reflections or a single moving partial can give a
    # false pitch. Combine phase increments across both microphones.
    hop = rate // 200
    span = 8 * hop
    signal = np.pad(x, ((span//2, span//2), (0, 0)))
    windows = np.lib.stride_tricks.sliding_window_view(signal, span, axis=0)[::hop]
    tones = reference * np.arange(1, min(8, int(rate * .42 / reference)) + 1)
    phase = np.exp(-2j * np.pi * np.outer(tones / rate, np.arange(span)))
    phasors = windows @ (phase * np.hanning(span)).T
    delta = np.sum(np.conj(phasors[:-1]) * phasors[1:], axis=1)
    angle = np.angle(delta * np.exp(-2j * np.pi * tones / 200))
    relative = angle * (200 / (2 * np.pi * tones))
    weight = np.abs(delta) * np.sqrt(tones / reference)
    score = np.sum(weight, axis=1)
    order = np.argsort(relative, axis=1)
    ordered = np.take_along_axis(weight, order, axis=1)
    middle = np.argmax(np.cumsum(ordered, axis=1) >= .5 * score[:, None], axis=1)
    drift = relative[np.arange(len(middle)), order[np.arange(len(middle)), middle]]
    trust = np.clip(score / max(1.e-12, .05 * np.median(score)), 0, 1)
    # Preserve the initial contact and leave the quiet release alone.
    trust *= np.clip((np.arange(len(drift)) - 5) / 8, 0, 1)
    drift = np.convolve(np.clip(drift, -.023, .023) * trust, [1, 2, 3, 2, 1], "same") / 9
    speed = (1. / (1. + drift)).astype("<f4")
    if not np.all(np.isfinite(speed)):
        raise ValueError("Invalid pitch track")
    return struct.pack("<I", len(speed)) + speed.tobytes()


def performance(e):
    data = filename(e).read_bytes()
    if not verify(e, data):
        raise ValueError("String recording checksum mismatch " + e["path"])
    x, sr = sf.read(io.BytesIO(data), always_2d=True, dtype="float32")
    if x.shape[1] != 2 or not np.isfinite(x).all():
        raise ValueError(e["path"])
    gcd = math.gcd(sr, rate)
    x = resample_poly(x, rate // gcd, sr // gcd, axis=0)
    x = sosfilt(butter(2, 25, btype="highpass", fs=rate, output="sos"), x, axis=0)

    # Locate the end of bow pressure independently of the decay in the
    # hall. Retain the original attack, both microphones and that decay.
    step = rate // 100
    rms = np.sqrt(np.mean(x[:len(x)//step*step].reshape(-1, 2*step)**2, axis=1))
    slow = np.convolve(rms, np.ones(12)/12, "same")
    level = np.median(slow[55:len(slow)//2])
    if level < 1.e-7:
        raise ValueError(e["path"])
    start = max(0, np.argmax(rms > .038*level)-2)
    stop = min(len(rms), len(rms)-np.argmax(rms[::-1] > .005*level)+10)
    release = min(stop-28, len(slow)-np.argmax(slow[::-1] > .63*level)-6)
    # A long note crosses into the earlier sustain only after playing
    # nearly the entire take. The plug-in crossfades the two locations.
    loop_end = release-31
    loop_start = min(170, (loop_end-start)//4)
    if not (90 <= loop_start < loop_end-start-180 and 0 < release < stop <= 1800):
        raise ValueError((e["path"], start, loop_start, loop_end, release, stop))

    x = x[start*step:stop*step]
    x *= min(.96/np.max(abs(x)), .155/level)
    x[:96] *= np.linspace(0., 1., 96)[:, None]
    x[-1600:] *= np.linspace(1., 0., 1600)[:, None]
    key, cents = corrected(e)
    with io.BytesIO() as out:
        sf.write(out, x, rate, format="FLAC", subtype="PCM_16")
        block = out.getvalue()
    decoded, sr = sf.read(io.BytesIO(block), always_2d=True, dtype="float32")
    if not (sr == rate and x.shape == decoded.shape and np.max(abs(x-decoded)) < .000032):
        raise ValueError("Stereo verification failed " + e["path"])
    reference = hz(key + cents*.01)
    pitch = pitch_correction(decoded, reference) if e["family"] == "Violin" else b""
    return struct.pack("<BBfIIII", key, e["layer"], reference,
                       loop_start*step, (loop_end-start)*step,
                       (release-start)*step, len(block)) + pitch + block


def build(folder, solo_only=False):
    metadata = json.loads((root / "measured.json").read_text(encoding="utf8"))
    if [e["sha"] for e in metadata] != [e["sha"] for e in entries()]:
        raise ValueError("Refresh the acoustic measurements first")
    packs = [("Violin", 1, "Soloist", 22)]
    if not solo_only:
        packs.extend([("Strings", 1, "Violins", 20), ("Strings", 2, "Violas", 24),
                      ("Strings", 3, "Cellos", 26)])
    for family, bank, name, count in packs:
        dest = folder / ("AI" + family)
        dest.mkdir(parents=True, exist_ok=True)
        rows = [e for e in metadata if e["family"] == family and e["bank"] == bank]
        if len(rows) != count:
            raise ValueError(name)
        with ThreadPoolExecutor(3) as pool:
            magic = b"MST2" if family == "Violin" else b"MST1"
            data = magic + struct.pack("<II", rate, count) + b"".join(pool.map(performance, rows))
        (dest / (name + ".mtg")).write_bytes(data)
        print(name, count, "stereo takes", len(data), "bytes", flush=True)


if __name__ == "__main__":
    build(Path(sys.argv[1]), "--solo-only" in sys.argv[2:])
