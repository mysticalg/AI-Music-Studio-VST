"""Build the optional Concert Percussion voices from a pinned CC0 corpus.
All sample loading, slicing and conversion happens before compiling the VST.
"""

import concurrent.futures
import json
import re
import struct
import sys
from pathlib import Path

import acoustic_sources as ac
import numpy as np
import soundfile as sf
from scipy import signal

# Order is saved in projects. Pairs are alternate performances at one
# dynamic layer. A moving roll uses one of two individual performances.
pads = [
    ("Orchestra Bass", "BDrumNew_hit_v[237]_rr[12]"),
    ("Deep Bass", "bassdrum_hit_pp[12]"),
    ("Snare Wires", "Snare3M_HitSN_v[235]_rr[12]"),
    ("Snare Dry", "Snare2_HitNS_v[26]_rr[12]"),
    ("Press Roll", "Snare(3M|4)_rollSN_v[34]_rr1"),
    ("Side Stick", "Snare3M_Xstick_v2_rr[12]"),
    ("Closed Hat", "HiHat_HitC_v2_rr[12]"),
    ("Open Hat", "HiHat_HitOC_rr5|susCymb2_hit_stick_pp1"),
    ("Ride Bell", "susCymb2_hit_bell_p1|susCymb2_hit_bell_f1"),
    ("Crash", "susCymb2_hit_m[pf]1|susCymb[12]_hit_f1"),
    ("Pedal Hat", "HiHat_Close_rr[12]"),
    ("Shaker", "Mid_ShakerHighFaster_Down_rr[12]|Mid_ShakerDouble_Down_rr[12]"),
    ("Cowbell", "Cowbell[12]_Normal_v[23]"),
    ("Floor Tom", "TomL_HitM_v[24]_rr[12]"),
    ("Mid Tom", "TomL_HitS_v[24]_rr[12]"),
    ("High Tom", "TomH_HitS_v[24]_rr[12]"),
    ("Low Frame", "HDrumL_HitMuted_v[23]_rr[12]"),
    ("High Frame", "HDrumS_HitMuted_v[23]_rr[12]"),
    ("Tumba", "Tumba_HitN_v[14]_rr[12]"),
    ("Conga", "Conga_HitN_v1_rr[12]"),
    ("Claves", "Claves[12]_Hit_v1|Claves2_Hit_v[23]"),
    ("Tambourine", "Tamb[12]_Hit_v[12]"),
    ("Claps", "SoloClap_vl[1234]"),
]
types = [0, 0, 2, 2, 2, 1, 4, 5, 10, 9, 4, 13, 11, 6, 7, 8, 7, 8, 15, 15, 12, 14, 3]


def catalogue():
    ac.root.mkdir(parents=True, exist_ok=True)
    path = ac.root / "VCSL.json"
    if not path.exists():
        next(ac.entries())
    tree = json.loads(path.read_text())
    assert not tree["truncated"] and tree["sha"] == ac.sources["VCSL"]
    for entry in tree["tree"]:
        if entry["path"].endswith(".wav"):
            yield dict(repo="VCSL", sha=entry["sha"], path=entry["path"], size=entry["size"])


def voices():
    entries = list(catalogue())
    for i, (name, regex) in enumerate(pads):
        matches = [
            e for e in entries if re.match("(?:" + regex + ")(?:_|[.])", e["path"].split("/")[-1])
        ]
        if len(matches) not in [2, 4, 6]:
            raise ValueError((i, name, len(matches)))

        def order(e):
            path = e["path"]
            match = re.search("_vl?([0-9])", path)
            if match:
                return int(match[1])
            if "_bell_p" in path or "_hit_m" in path:
                return 0
            return 1

        for j, take in enumerate(sorted(matches, key=order)):
            yield dict(take, slot=i, kind=types[i], variation=j, name=name, count=len(matches))


def download(entries):
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        print("Fetched", sum(pool.map(ac.fetch, entries)), "of", len(entries), flush=True)


def extract(item, rate=32000):
    file = ac.filename(item)
    if not ac.verify(item, file.read_bytes()):
        raise ValueError(file)
    stereo, fs = sf.read(file, always_2d=True)
    x = stereo.mean(1)
    if fs != rate:
        x = signal.resample_poly(x, rate, fs, window=("kaiser", 8.5))
    threshold = np.max(abs(x)) * 0.036
    index = np.flatnonzero(abs(x) > threshold)[0]
    x = x[max(0, index - round(rate * 0.0014)) :]
    pad = item["slot"]
    duration = {0: 2.3, 1: 2.6, 4: 2.18, 7: 0.58, 8: 2.3, 9: 3.45}.get(pad, 1.23)
    x = x[: round(rate * duration)]
    x = signal.sosfilt(signal.butter(2, 21, fs=rate, output="sos", btype="high"), x)
    if pad == 7:
        x = x * np.exp(-np.arange(len(x)) / (rate * 0.165))
        # A light stick and a closing cymbal have different lengths.
        x += signal.sosfilt(signal.butter(1, 5800, fs=rate, btype="high", output="sos"), x) * 0.72
    if pad == 14:
        x = np.interp(np.arange(0, len(x) - 1, 1.17), np.arange(len(x)), x)
    quiet = np.flatnonzero(abs(x) > abs(x).max() * 0.00073)
    x = x[: quiet[-1] + round(rate * 0.035)]
    n = min(int(0.089 * rate), len(x) // 5)
    x[-n:] *= np.cos(np.linspace(0, np.pi / 2, n)) ** 2
    x[:8] *= np.linspace(0, 1, 8)
    assert len(x) > 80 and np.isfinite(x).all() and abs(x).max() > 0.0001
    return x * 0.88 / abs(x).max()


def pack(entries, dest):
    header = struct.pack("<4sHHI", b"MTG1", len(entries), len(entries), 32000)
    details = []
    audio = []
    for j, item in enumerate(entries):
        x = extract(item)
        wave = np.rint(x * 32767).astype("<i2").tobytes()
        dynamic = {2: ["Take"], 4: ["Soft", "Loud"], 6: ["Soft", "Medium", "Loud"]}[item["count"]][
            item["variation"] // 2
        ]
        title = (dynamic + " " + str(1 + item["variation"] % 2)).encode("ascii")
        details.append(
            struct.pack("<BBH", 12, item["slot"] + 36, j)
            + item["name"].encode("ascii")
            + b"\0"
            + title
            + b"\0"
        )
        audio.append(struct.pack("<I", len(x)) + wave)
    dest.write_bytes(header + b"".join(details + audio))
    print("wrote", len(entries), dest.stat().st_size)


if __name__ == "__main__":
    entries = list(voices())
    print(len(entries), round(sum(e["size"] for e in entries) / 2**20, 2), "MB", flush=True)
    if "--download" in sys.argv:
        download(entries)
    if "--pack" in sys.argv:
        pack(entries, Path(sys.argv[sys.argv.index("--pack") + 1]))
