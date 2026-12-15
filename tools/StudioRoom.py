"""Render the CC0 live drum sessions. No downloader or Python runs in the plug-in."""
import hashlib
import json
import os
from pathlib import Path
import urllib.parse
import urllib.request

import numpy as np
import soundfile as sf
from scipy import signal


ROOT = Path(__file__).resolve().parent
CACHE = Path(os.getenv("MUTAGEN_SESSION_CACHE", ROOT.parent / ".cache" / "sessions"))
REPOS = {
    "virtuosity": "sfzinstruments/virtuosity_drums/9f04cf9a734527edfbb0a4eee1f674e45bbf71bc",
    "bassYR": "freepats/electric-bass-YR/8dcb7ea9116f417273ef8c030d15e7b3aa654301",
}
USED = {}


def source(library, path):
    key = library + "/" + path
    file = CACHE / key
    if not file.is_file():
        raise FileNotFoundError(f"Fetch the session sources with python {__file__} --download")
    actual = hashlib.sha256(file.read_bytes()).hexdigest()
    if actual != CHECKSUMS[key]:
        raise ValueError(f"Invalid sample {key}")
    USED[key] = actual
    x, hz = sf.read(file, always_2d=True)
    y = x.mean(axis=1)
    if hz != 48000:
        c = int(np.gcd(hz, 48000))
        y = signal.resample_poly(y, 48000 // c, hz // c)
    return y


def samples():
    def mic(take, name="oh"):
        path = "Samples/" + name + "/" + take.split("_")[0] + "/" + name + "_" + take + ".flac"
        return source("virtuosity", path)

    def drum(take):
        y = mic(take)
        kick = take.startswith("kick")
        snare = take.startswith("snare")
        if kick or snare:
            close = mic(take, "kickmic" if kick else "snaremic")
            # The microphones share a take and a timebase. Keep the early room reflections.
            y = y * (0.54 if kick else 0.71) + close * (0.94 if kick else 0.82)
        if take.startswith(("kick_snon", "snare_center", "snare_offcenter", "snare_rimshot")):
            y += mic(take, "room") * (0.25 if kick else 0.48)
        return y

    def render(pad, name, takes, seconds, highpass=39, trim=0.0):
        assert len(takes) in (2, 4, 6)
        dynamics = {2: ("Live",), 4: ("Soft", "Accent"), 6: ("Soft", "Body", "Accent")}
        for i, take in enumerate(takes):
            if "/" in take:
                x = source("virtuosity", "Samples/perc/oh/" + take + ".wav")
            else:
                x = drum(take)
            y = signal.sosfilt(signal.butter(2, highpass, btype="highpass", fs=48000, output="sos"), x)
            threshold = max(abs(y)) * 0.033
            start = max(0, int(np.argmax(abs(y) > threshold)) - 25)
            y = y[start: start + round(seconds * 48000)]
            fade = min(6500, len(y) // 3)
            y[-fade:] *= np.cos(np.linspace(0, np.pi / 2, fade)) ** 2
            y[:9] *= np.linspace(0, 1, 9)
            y = signal.resample_poly(y, 2, 3, window=("kaiser", 8.2))
            y *= (10 ** ((trim - 1.5) / 20)) / max(1.e-8, max(abs(y)))
            title = dynamics[len(takes)][i // 2] + (" A" if i % 2 == 0 else " B")
            yield pad, name, title, y

    def pairs(base, vs=(2, 3, 4)):
        return [f"{base}_vl{v}_rr{i}" for v in vs for i in [1, 2]]

    def layers(base, vs=(6, 9, 11, 12, 14, 16)):
        return [f"{base}_vl{v}" for v in vs]

    def per(folder, title):
        return [f"{folder}/{title}_rr{i}_Overhead" for i in [1, 2]]

    yield from render(36, "Kick", pairs("kick_snon"), .54, 28)
    yield from render(37, "Kick dry", pairs("kick_snoff"), .47, 29)
    yield from render(38, "Snare", layers("snare_center", (9, 16, 24, 27, 34, 36)), .62, 73)
    yield from render(39, "Rimshot", layers("snare_rimshot", (6, 9, 11, 12)), .56, 80)
    yield from render(40, "Off-centre", layers("snare_offcenter", (9, 16, 24, 27, 32, 35)), .64, 73)
    yield from render(41, "Side stick", layers("snare_crossstick"), .36, 92)
    yield from render(42, "Closed hat", pairs("hh_closed"), .35, 490, -3)
    yield from render(43, "Open hat", pairs("hh_half", (2, 3)) + pairs("hh_open", (3,)), 1.16, 420, -3)
    yield from render(44, "Ride", pairs("ride_ride", (2, 3)), 1.58, 275, -3)
    yield from render(45, "Crash", pairs("crash_crash", (2, 3)), 2.26, 179, -3)
    yield from render(46, "Foot hat", pairs("hh_pedal", (2, 3)), .37, 400, -3)
    yield from render(47, "Shaker", per("shaker", "LShaker_Shake1U") + per("shaker", "LShaker_Shake1D"), .33, 490, -4)
    yield from render(48, "Cowbell", per("cowbell", "Cowbell1_Normal_v1") + per("cowbell", "Cowbell1_Normal_v3"), .53, 170)
    yield from render(49, "Floor tom", layers("ltom_center"), .91)
    yield from render(50, "Rack tom", layers("htom_center"), .88)
    yield from render(51, "Muted snare", layers("snare_muted"), .42, 71)
    yield from render(52, "Loose snare", layers("snare_halfopen"), .62, 67)
    yield from render(53, "Ride bell", pairs("ride_bell", (2, 3)), 1.48, 310, -2.5)
    yield from render(54, "Tumba", per("tumba", "Tumba_24_HitN_41_70") + per("tumba", "Tumba_24_HitN_101_127"), .66, 67)
    yield from render(55, "Conga", per("conga", "Conga_22_HitN_51_100") + per("conga", "Conga_22_HitN_101_127"), .64, 68)
    yield from render(56, "Claves", per("claves", "Claves1_Hit_v2") + per("claves", "Claves1_Hit_v3"), .38, 200)
    yield from render(57, "Tambourine", per("tambourine", "Tamb1_Shake"), .51, 310, -2.5)
    yield from render(58, "Triangle", per("triangle", "Triangle1_Hit_v1") + per("triangle", "Triangle1_Hit_v2"), 1.7, 420, -4)


CHECKSUMS = json.loads((ROOT / "SessionSources.json").read_text(encoding="utf8"))


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument("--download", action="store_true", help="Fetch CC0 sources from pinned commits")
    if parser.parse_args().download:
        for key, checksum in CHECKSUMS.items():
            library, relative = key.split("/", 1)
            target = (CACHE / key).resolve()
            if not target.is_relative_to(CACHE.resolve()):
                raise ValueError(key)
            if target.exists():
                if hashlib.sha256(target.read_bytes()).hexdigest() != checksum:
                    raise ValueError(f"Unrecognised local file {target}")
                continue
            url = "https://raw.githubusercontent.com/" + REPOS[library] + "/" + urllib.parse.quote(relative)
            with urllib.request.urlopen(url, timeout=45) as remote:
                data = remote.read()
            if hashlib.sha256(data).hexdigest() != checksum:
                raise ValueError(key)
            target.parent.mkdir(exist_ok=True, parents=True)
            target.write_bytes(data)
    print(f"{sum(1 for _ in samples())} live strikes")
