"""Collect the exact CC0 performances used to build the offline voice banks."""

import collections
import concurrent.futures
import hashlib
import json
import os
import re
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

root = Path(
    os.environ.get(
        "MUTAGEN_ACOUSTIC_CACHE", Path(__file__).resolve().parents[1] / ".cache" / "acoustic"
    )
)
root.mkdir(parents=True, exist_ok=True)
sources = {
    "VCSL": "c1ea7bcc3c7309650ab0da9d15c9cd1fbc4a4c7e",
    "VSCO-2-CE": "440300901dfe9275fd84e0b7763af1f8443ae62e",
}
# Stable spelling and order matter for earlier music projects.
definitions = {
    "Piano": [
        ("Studio Grand", "Grand Piano, Kawai/Sustains"),
        ("Close Grand", "Grand Piano, Steinway B/NoSus"),
        ("Upright", "Upright Piano, Yamaha/Sustains"),
    ],
    "Organ": [
        ("Church Diapason", "Pipe Organ/Loud"),
        ("Quiet Chapel", "Pipe Organ/Quiet"),
        ("Renaissance 8 ft", "Renaissance Organ/8'"),
        ("Full Organ", "Renaissance Organ/Full"),
    ],
    "Strings": [
        ("Violin Section", "Violin Section/susVib"),
        ("Viola Section", "Viola Section/susvib"),
        ("Cello Section", "Cello Section/susvib"),
        ("Plucked Section", "Violin Section/Pizz"),
    ],
    "Violin": [("Solo Bow", "Solo Violin/Arco Vib"), ("Pizzicato", "Solo Violin/Pizz")],
    "Saxophone": [
        ("Tenor", "Tenor Saxophone/Non-Vibrato"),
        ("Tenor Vibrato", "Tenor Saxophone/Vibrato"),
        ("Saxello", "Saxello/Non-Vibrato"),
    ],
    "Flute": [
        ("Silver Flute", "Flute/susNV"),
        ("Flute Vibrato", "Flute/susvib"),
        ("Piccolo", "Piccolo/Sus"),
    ],
    "Reeds": [("Clarinet", "Clarinet/susLong"), ("Oboe", "Oboe/Sus"), ("Bassoon", "Bassoon/sus")],
    "Harp": [("Concert Harp", "Concert Harp"), ("Folk Harp", "Folk Harp")],
    "Mallets": [
        ("Marimba", "Struck Idiophones/Marimba"),
        ("Orchestral Bells", "Struck Idiophones/Glockenspiel"),
        ("Vibes", "Vibraphone/Hard Mallets"),
        ("Xylophone", "Xylophone/Medium Mallets"),
    ],
    "UprightBass": [
        ("Pizzicato Bass", "Solo Contrabass/Pizz"),
        ("Bowed Bass", "Solo Contrabass/SusNV"),
    ],
    "Brass": [
        ("Natural Trumpet", "Trumpet/sus"),
        ("Muted Trumpet", "Trumpet/harmonM-sus"),
        ("Tenor Trombone", "Tenor Trombone/sus"),
        ("French Horn", "F Horn/sus"),
        ("Tuba", "Tuba/sus"),
    ],
    "ElectricPiano": [("FM Tines", "TX81Z/FM Piano")],
    "HeldOut": [
        ("Piano", "Upright Piano, Knight/Sustains"),
        ("Organ", "Renaissance Organ/4'"),
        ("Brass", "Trumpet/straightM-sus"),
        ("Mallets", "Vibraphone/Soft Mallets"),
        ("UprightBass", "Solo Contrabass/SusVib"),
        ("Reeds", "Oboe/Vib"),
        ("Strings", "Cello Section/pizzT"),
    ],
}


def entries():
    catalog = collections.defaultdict(list)
    for repo, rev in sources.items():
        path = root / (repo + ".json")
        if not path.exists():
            root.mkdir(exist_ok=True)
            url = "https://api.github.com/repos/sgossner/" + repo + "/git/trees/" + rev + "?recursive=1"
            path.write_bytes(urllib.request.urlopen(url, timeout=80).read())
        obj = json.loads(path.read_text(encoding="utf8"))
        if obj["truncated"] or obj["sha"] != rev:
            raise ValueError("Unexpected instrument index version")
        for entry in obj["tree"]:
            if not entry["path"].lower().endswith(".wav"):
                continue
            d, filename = entry["path"].rsplit("/", 1)
            m = re.search("(?:^|_)([A-G])([#b]?)(-?[0-8])(?:_|[.])", filename)
            if not m:
                continue
            note = (
                "C D EF G A B".index(m[1]) + int(m[2] == "#") - int(m[2] == "b") + 12 * (2 + int(m[3]))
            )
            v = re.search("_(?:vl?|dyn)([1-9])", filename)
            tag = re.search("_(loud|medium|soft|ff|mf|pp|p|f)[0-9]?(?:_|[.])", filename, re.I)
            dyn = (
                int(v[1])
                if v
                else {"loud": 3, "medium": 2, "soft": 1, "pp": 1, "p": 1, "mf": 2, "f": 3, "ff": 3}.get(
                    tag[1].lower(), 2
                )
                if tag
                else 2
            )
            catalog[d].append(
                dict(
                    key=note,
                    velocity=dyn,
                    repo=repo,
                    sha=entry["sha"],
                    size=entry["size"],
                    path=entry["path"],
                )
            )
    for family, banks in definitions.items():
        for index, (name, substr) in enumerate(banks, 1):
            group = [c for d, c in catalog.items() if d == substr or d.endswith("/" + substr)]
            if len(group) > 1:
                group = [group[0]]
            if not group:
                raise ValueError(substr)
            bynote = collections.defaultdict(list)
            for e in group[0]:
                bynote[e["key"]].append(e)
            keys = sorted(bynote)
            stride = 6 if family == "HeldOut" else 4 if family == "Piano" else 3
            keep = [keys[0]]
            for k in keys[1:]:
                if k - keep[-1] >= stride or k == keys[-1]:
                    keep.append(k)
            for k in keep:
                options = sorted(bynote[k], key=lambda e: e["velocity"])
                dynamic = family in (
                    "Piano",
                    "Mallets",
                    "Harp",
                    "ElectricPiano",
                    "UprightBass",
                    "Brass",
                    "Reeds",
                    "Violin",
                    "Strings",
                    "Flute",
                    "Saxophone",
                )
                if dynamic and options[-1]["velocity"] > options[0]["velocity"]:
                    pick = [
                        (options[0], 54),
                        (next(e for e in options if e["velocity"] == options[-1]["velocity"]), 106),
                    ]
                else:
                    pick = [(options[len(options) // 2], 84)]
                for e, velocity in pick:
                    yield dict(e, family=family, name=name, bank=index, layer=velocity)


def filename(e):
    return root / (e["sha"] + ".wav")


def verify(e, b):
    return (
        len(b) == e["size"]
        and hashlib.sha1(b"blob " + str(len(b)).encode() + b"\0" + b).hexdigest() == e["sha"]
    )


def fetch(e):
    dest = filename(e)
    if dest.exists() and verify(e, dest.read_bytes()):
        return True
    last = None
    for i in range(3):
        try:
            url = (
                "https://raw.githubusercontent.com/"
                + e.get("owner", "sgossner")
                + "/"
                + e["repo"]
                + "/"
                + (e.get("revision") or sources[e["repo"]])
                + "/"
                + urllib.parse.quote(e["path"])
            )
            with urllib.request.urlopen(url, timeout=65) as resp:
                b = resp.read(e["size"] + 1)
            if not verify(e, b):
                raise ValueError(("wrong digest", len(b)))
            dest.write_bytes(b)
            return True
        except OSError as exc:
            last = exc
            time.sleep(0.5 + 1.5 * i)
    print("failed:", e["path"], last, flush=True)
    return False


if __name__ == "__main__":
    a = list(entries())
    print(
        len(a),
        round(sum(e["size"] for e in a) / 2**20),
        "MB",
        collections.Counter(e["family"] for e in a),
        flush=True,
    )
    if "download" in sys.argv:
        t = time.monotonic()
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            done = 0
            for i, v in enumerate(pool.map(fetch, a)):
                done += v
                if (i + 1) % 25 == 0:
                    print(i + 1, done, round(time.monotonic() - t, 1), flush=True)
        print("downloaded", done, len(a), flush=True)
        if done != len(a):
            raise SystemExit("Incomplete performance cache")
    else:
        for family, voices in definitions.items():
            for i, (name, d) in enumerate(voices, 1):
                q = [e["key"] for e in a if e["family"] == family and e["bank"] == i]
                print(family, name, len(q), min(q), max(q))
