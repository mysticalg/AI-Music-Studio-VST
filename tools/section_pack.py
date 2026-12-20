"""Build the recorded Ah and string articulation banks from pinned CC0 performances.

Run after acoustic_pack.py. The string table must retain the original four
voices byte for byte. No recordings from a user's project are read here.
"""
import argparse
import concurrent.futures
import json
import math
from pathlib import Path
import re
import struct
import urllib.request

import numpy as np
from scipy.signal import correlate

from acoustic_pack import hz, measure, pack, rate, read, record
from acoustic_sources import fetch, root, sources

VOICE = "fac6461ee4c7f498b23246eced644616fa58d2ec"
STRINGS = sources["VSCO-2-CE"]


def entries(owner, repo, sha):
    path = root / (repo + ".json")
    if not path.exists():
        url = f"https://api.github.com/repos/{owner}/{repo}/git/trees/{sha}?recursive=1"
        with urllib.request.urlopen(url, timeout=60) as response:
            path.write_bytes(response.read())
    tree = json.loads(path.read_bytes())
    if tree["sha"] != sha or tree.get("truncated"):
        raise ValueError(f"Wrong tree for {repo}, refresh {path}")
    for item in tree["tree"]:
        folder, _, name = item["path"].rpartition("/")
        if not name.lower().endswith(".wav"):
            continue
        if owner == "sfzinstruments":
            if folder == "Samples/vowel_sustain/a":
                bank, patch = 1, "Ah sustain"
            elif folder == "Samples/vowel_short/a" and name.endswith("_rr1.wav"):
                bank, patch = 2, "Ah short"
            else:
                continue
            family = "Choir"
        else:
            if folder == "Strings/Violin Section/Spic" and name.endswith("_rr1.wav"):
                bank, patch = 5, "Section spiccato"
            elif folder == "Strings/Violin Section/Trem":
                bank, patch = 6, "Section tremolo"
            else:
                continue
            family = "Strings"
        match = re.search(r"_([a-g])([b#]?)([0-8])(?:_|\.)", name, re.I)
        if not match:
            raise ValueError(name)
        key = ("C D EF G A B".index(match[1].upper()) + int(match[2] == "#")
               - int(match[2] == "b") + 12 * (int(match[3]) + (0 if family == "Choir" else 2)))
        if family == "Choir" and key < 38:
            # Outside the mapped range of the published sustain program.
            continue
        velocity = 56 if "_v1" in name else 104
        yield dict(family=family, name=patch, key=key, layer=velocity, bank=bank, owner=owner,
                   path=item["path"], repo=repo, revision=sha, sha=item["sha"], size=item["size"])


def tune(entry):
    data = measure(entry)
    if data["family"] != "Choir":
        return data
    # The performer sings an octave below the note labels. Measure
    # the pitch of multiple cycles in the body, ignoring strong formants.
    samples, held = read(data)
    period = rate / hz(data["key"])
    first, last = int(.945 * period), int(1.06 * period)
    length = int(min(.22 * rate, held * .54))
    cents = []
    for start in np.linspace(int(.07 * rate), min(held - length, 2 * rate), 13).astype(int):
        y = samples[start:start + length]
        corr = correlate(y, y, "full", method="fft")[length-1:]
        lag = int(np.argmax(corr[first:last])) + first
        if lag in (first, last-1) or corr[lag] < .32 * corr[0]:
            continue
        a, b, c = corr[lag-1:lag+2]
        shift = .5 * (c - a) / max(2 * b - a - c, 1.e-14)
        cents.append(1200. * math.log2(period / (lag + shift)))
    if cents:
        data["cents"] = float(np.median(cents))
    return data


def pitch_marks(y, period):
    # Follow the carrier period even during vibrato. A local match to the
    # preceding cycle keeps an abrupt change of harmonic colour in phase.
    radius = int(period * .47)
    centre = int(period)
    marks = [centre]
    while centre + 2 * period < len(y):
        a, b = int(centre + .90 * period), int(centre + 1.10 * period)
        kernel = y[centre-radius:centre+radius]
        scan = y[a-radius:b+radius]
        energy = np.cumsum(np.r_[0., scan * scan])
        weight = np.sqrt(energy[len(kernel):] - energy[:-len(kernel)] + 1.e-12)
        match = np.correlate(scan, kernel, "valid") / weight
        centre = a + int(np.argmax(match))
        marks.append(centre)
    return np.array(marks)


def ensemble(rows):
    # Derive an additional, playable section from different real notes of
    # the same singer. Pitch-synchronous overlap-add preserves the vowel
    # through register changes. No song or neighbouring instrument is used.
    singers = {}
    length = round(2.6 * rate)
    for row in rows:
        if row["name"] != "Ah sustain":
            continue
        y, _ = read(row)
        y = y[:3*rate]
        y /= np.sqrt(np.mean(y * y)) + 1.e-10
        period = rate / hz(row["key"] + .01 * row["cents"])
        singers[row["key"]] = y, pitch_marks(y, period), period
    bank = []
    for key in range(42, 88, 3):
        group = sorted(singers, key=lambda midi: abs(midi - min(key, 58)))[:4]
        out = np.zeros(length)
        for seat, midi in enumerate(group):
            y, marks, period = singers[midi]
            size = np.clip(2. ** ((key-midi)/62.), .89, 1.43) * (.953 + .032 * seat)
            radius = int(max(period/size, rate/hz(key)) * 1.1)
            steps = np.arange(-radius, radius + 1)
            window = np.hanning(len(steps))
            total = np.zeros(length)
            weight = np.zeros(length)
            origin = .014 * seat
            sample = origin * rate
            while sample < length:
                t = sample / rate - origin
                where = (t * (.976 + .014 * seat) + .009) * rate
                take = min(len(marks)-1, int(np.searchsorted(marks, where)))
                if take and where < (marks[take] + marks[take-1]) / 2:
                    take -= 1
                on = (steps + round(sample) >= 0) & (steps + round(sample) < length)
                indices = (steps + round(sample))[on]
                points = marks[take] + size * (steps[on] + round(sample) - sample)
                ix = np.clip(points.astype(int), 0, len(y)-2)
                frac = np.clip(points - ix, 0., 1.)
                total[indices] += window[on] * ((1. - frac)*y[ix] + frac*y[ix+1])
                weight[indices] += window[on]
                bend = .0024 * (seat-1.5) + .0039 * math.sin(2*math.pi*(4.4+.41*seat)*t+seat)
                sample += rate / (hz(key) * (1. + bend))
            out += total / np.maximum(weight, .13)
        out[:640] *= np.linspace(0., 1., 640)
        layer = pack(3, key, 92, 0., "Choir", False, out, len(out))
        bank.append(layer)
    return bank


def build(folder, rows, family, labels):
    selected = [e for e in rows if e["family"] == family]
    dst = folder / ("AI" + family) / "Recital.mtg"
    dst.parent.mkdir(parents=True, exist_ok=True)
    audio = b""
    original = 0
    if family == "Strings":
        # Running this script twice produces the same file.
        old = dst.read_bytes()
        marker, sr, voices, layers = struct.unpack_from("<4sIII", old, 0)
        if marker != b"MRC1" or sr != rate or voices not in (4, 6):
            raise ValueError(f"Unexpected base string bank in {dst}")
        fields = old[16:].split(b"\0", voices)
        labels = [item.decode() for item in fields[:4]] + labels
        offset = 0
        for _ in range(layers):
            bank, _, _, _, _, _, size = struct.unpack_from("<BBBBIfI", fields[-1], offset)
            if bank > 4:
                break
            original += 1
            offset += 16 + size
        if original != 90:
            raise ValueError("Rebuild the original strings first")
        audio = fields[-1][:offset]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        samples = list(pool.map(record, selected))
    if family == "Choir":
        samples.extend(ensemble(selected))
        labels.append("Choral Ah")
    header = struct.pack("<4sIII", b"MRC1", rate, len(labels), original + len(samples))
    names = b"".join(name.encode("utf-8") + b"\0" for name in labels)
    dst.write_bytes(header + names + audio + b"".join(data for data, _ in samples))
    print(f"{family}  {len(labels)} voices, {len(samples)} new samples, {dst.stat().st_size} bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, nargs="?")
    args = parser.parse_args()
    files = list(entries("sfzinstruments", "legato_vocal_tutorial", VOICE))
    files += list(entries("sgossner", "VSCO-2-CE", STRINGS))
    with concurrent.futures.ThreadPoolExecutor(5) as pool:
        if not all(pool.map(fetch, files)):
            raise RuntimeError("Incomplete voice cache")
        measured = list(pool.map(tune, files))
    (root / "sections.json").write_text(json.dumps(measured, indent=2))
    for name in sorted({item["name"] for item in measured}):
        group = [r for r in measured if r["name"] == name]
        print(name, len(group), "keys", min(e["key"] for e in group), max(e["key"] for e in group),
              "octaves", sorted({e["root"] - e["key"] for e in group}))
    if args.destination:
        build(args.destination, measured, "Choir", ["Ah sustain", "Ah short"])
        build(args.destination, measured, "Strings", ["Section spiccato", "Section tremolo"])
