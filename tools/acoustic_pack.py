"""Build the small lossless performance banks embedded in the corresponding VSTi."""

import collections
import concurrent.futures
import io
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np
import soundfile as sf
from acoustic_sources import definitions, entries, filename, root, verify
from scipy.signal import butter, correlate, resample_poly, sosfilt

rate = 32000


def hz(note):
    return 440.0 * 2 ** ((note - 69.0) / 12)


def read(e):
    x = filename(e).read_bytes()
    if not verify(e, x):
        raise ValueError("Instrument recording checksum mismatch " + e["path"])
    data, sr = sf.read(io.BytesIO(x), always_2d=True, dtype="float32")
    y = data.mean(-1)
    if np.std(y) < 0.34 * np.std(data):
        y = data[:, 0]
    gcd = math.gcd(sr, rate)
    y = resample_poly(y, rate // gcd, sr // gcd)
    y = sosfilt(butter(2, 22.0, btype="highpass", fs=rate, output="sos"), y)
    amp = (np.mean(y[: len(y) // 128 * 128].reshape(-1, 128) ** 2, axis=1) + 1.0e-16) ** 0.5
    peak = max(amp)
    threshold = 0.052 if e["family"] not in ("Harp", "Piano", "Mallets", "ElectricPiano") else 0.032
    first = max(0, np.argmax(amp > peak * threshold) - 2)
    last = len(amp) - np.argmax(amp[::-1] > peak * 0.14)
    y = y[first * 128 :]
    y[:128] *= 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, 128))
    return y, (last - first) * 128


def tuning(y, n):
    centre = hz(n)
    start = int(min(0.085 * rate, len(y) * 0.07))
    a = y[start : start + int(rate * 0.72)]
    x = abs(np.fft.rfft(np.hanning(len(a)) * a, 65536))
    x = x / (x.max() + 1e-12)
    ix = np.flatnonzero((x[1:-1] >= x[2:]) & (x[1:-1] > x[:-2]) & (x[1:-1] > 0.026)) + 1
    p = ix[np.argsort(-x[ix])[:36]]
    a, b, c = np.log(np.stack([x[p - 1], x[p], x[p + 1]]) + 1.0e-12)
    f = (p + 0.5 * (c - a) / np.maximum(2 * b - a - c, 1.0e-10)) * rate / 65536
    choices = []
    for octave in (-2, -1, 0, 1, 2):
        rel = f / (centre * 2**octave)
        k = np.maximum(1, np.rint(rel))
        cents = 1200 * np.log2(rel / k)
        mask = (abs(cents) < 46.0) & (k <= 12)
        if not mask.any():
            continue
        wt = x[p] * mask / k**0.74
        score = wt.sum() + 0.13 * float(octave == 0)
        seq = np.argsort(cents)
        offset = cents[seq[np.searchsorted(np.cumsum(wt[seq]), wt.sum() * 0.50)]]
        choices.append((score, octave, offset))
    if not choices:
        return n, 0.0, 0.0, f[0]
    best = max(choices)
    return n + 12 * best[1], best[2], best[0], f[0]


def measure(e):
    if not filename(e).exists():
        return {}
    y, duration = read(e)
    k, cents, score, peak = tuning(y, e["key"])
    return dict(
        e,
        root=k,
        cents=float(cents),
        score=float(score),
        dominant=float(peak),
        held=round(duration / rate, 3),
    )


def report():
    records = list(entries())
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        info = [e for e in pool.map(measure, records) if e]
    path = root / "measured.json"
    if len(info) != len(records):
        raise ValueError("Run acoustic_sources.py download before measuring")
    path.write_text(json.dumps(info, indent=1))
    for family, names in definitions.items():
        for i, (name, d) in enumerate(names, 1):
            q = [e for e in info if e["family"] == family and e["bank"] == i]
            if not q:
                continue
            print(
                family,
                name,
                len(q),
                dict(collections.Counter(e["root"] - e["key"] for e in q)),
                "cents",
                [int(x) for x in np.percentile([e["cents"] for e in q], [10, 50, 90])],
                "dur",
                min(e["held"] for e in q),
                "weak",
                sum(e["score"] < 0.65 for e in q),
                flush=True,
            )


if __name__ == "__main__" and len(sys.argv) == 1:
    report()


def corrected(e):
    # The published banks use both C3 and C4 for middle C. Choose a convention
    # per instrument after measurement; never move a single key because its
    # second harmonic was louder than its fundamental.
    shift = (
        -12 if e["name"] in ("Close Grand", "Solo Bow", "Pizzicato", "Concert Harp", "FM Tines") else 0
    )
    if e["family"] == "HeldOut" and e["name"] == "Organ":
        shift = 12
    key = e["key"] + shift
    correction = e["cents"] if abs(e["cents"]) < (86 if e["family"] == "Choir" else 31) else 0.0
    return key, correction


def sustain(y, m):
    # Select a correlated pair of steady-state windows instead of stretching
    # the attack. Crossfade only the tail, then pack one seamless loop.
    end = min(int(2.28 * rate), int(m - 0.16 * rate), len(y) - 32)
    assert end > rate, end
    size = int(0.145 * rate)
    a = y[end - size : end]
    start = max(int(0.35 * rate), int(0.21 * end))
    stop = min(end - int(0.54 * rate), start + int(0.83 * rate))
    search = y[start : stop + size]
    p = np.cumsum(np.r_[0.0, search * search])
    local = p[size:] - p[:-size]
    ref = np.dot(a, a)
    weights = correlate(search, a, "valid", method="fft") / np.sqrt(local * ref + 1e-10)
    weights -= 0.17 * abs(np.log((local + 1e-8) / (ref + 1e-8)))
    j = int(np.argmax(weights))
    blend = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, size))
    corr = float(np.clip(weights[j], 0.0, 1.0))
    y[end - size : end] = (a * (1 - blend) + search[j : j + size] * blend) / np.sqrt(
        1.0 - 2.0 * (1.0 - corr) * blend * (1.0 - blend)
    )
    return y[:end], start + j + size, corr


def record(e):
    key, cents = corrected(e)
    y, duration = read(e)
    family = e["family"]
    struck = family in ("Piano", "ElectricPiano", "Mallets", "Harp", "CleanGuitar", "BassGuitar") or e[
        "name"
    ] in ("Pizzicato Bass", "Plucked Section", "Pizzicato", "Ah short", "Section spiccato")
    return pack(e["bank"], key, e["layer"], cents, family, struck, y, duration)


def pack(bank, key, layer, cents, family, struck, y, duration):
    if struck:
        n = min(
            len(y),
            int(rate * max(1.24, min(5.75, 5.3 - 0.034 * (key - 32)))),
            max(duration * 3, duration + int(rate * 0.94)),
        )
        if family == "Piano":
            n = min(len(y), max(n, int(rate * 3.46)))
        y = y[:n]
        fade = min(len(y) // 4, 10400)
        y[-fade:] *= 0.5 + 0.5 * np.cos(np.linspace(0, np.pi, fade))
        loop = 0
        corr = 1.0
    else:
        y, loop, corr = sustain(y, duration)
    # Leave real dynamic/attack differences intact but keep usable gains at
    # every register. MIDI velocity still controls overall loudness in DSP.
    ref = y[: int(rate * (0.42 if struck else 1.2))]
    rms = np.sqrt(np.mean(ref**2))
    scale = min(0.968 / np.max(abs(y)), (0.161 if struck else 0.176) / max(rms, 0.00001))
    y *= scale
    with io.BytesIO() as buf:
        sf.write(buf, y, rate, format="FLAC", subtype="PCM_16")
        data = buf.getvalue()
    rootHz = hz(key + cents * 0.01)
    return struct.pack(
        "<BBBBIfI", bank, key, layer, int(struck), loop, rootHz, len(data)
    ) + data, corr


def build(folder):
    metadata = json.loads((root / "measured.json").read_text(encoding="utf8"))
    if [e["sha"] for e in metadata] != [e["sha"] for e in entries()]:
        raise ValueError("Stale pitch analysis, rerun acoustic_pack.py without arguments")
    allsizes = 0
    test = {e["sha"] for e in metadata if e["family"] == "HeldOut"}
    for family, names in definitions.items():
        if family == "HeldOut":
            continue
        recorded = [e for e in metadata if e["family"] == family]
        assert all(e["sha"] not in test for e in recorded)
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            bank = list(pool.map(record, recorded))
        dest = folder / ("AI" + family)
        dest.mkdir(parents=True, exist_ok=True)
        with (dest / "Recital.mtg").open("wb") as out:
            out.write(b"MRC1" + struct.pack("<III", rate, len(names), len(recorded)))
            for name, d in names:
                out.write(name.encode("utf8") + b"\0")
            for blob, _ in bank:
                out.write(blob)
        size = (dest / "Recital.mtg").stat().st_size
        allsizes += size
        print(
            family,
            len(bank),
            round(size / 2**20, 2),
            "MiB; loop similarity",
            np.round(np.percentile([a[1] for a in bank], [5, 50, 95]), 2),
            flush=True,
        )
    print("Total", round(allsizes / 2**20, 2), "MiB")


if __name__ == "__main__" and len(sys.argv) > 1:
    build(Path(sys.argv[1]))
