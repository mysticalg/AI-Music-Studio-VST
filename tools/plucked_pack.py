"""Recorded guitar and bass banks. Each downloaded asset is verified against
its pinned Git tree. The middle dynamics and upright piano are test-only.
"""

import collections
import concurrent.futures
import json
import re
import struct
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

from acoustic_pack import filename, measure, rate, record, verify
from acoustic_sources import root

sources = {
    "Meta-open-sound": ("facebookincubator", "514c926efecdb3c7812bf00eedf8e5c8d61dd681"),
    "electric-guitar-FSBS-direct": ("freepats", "4c1d54601836c3e1a262b0bb0f3dea0c0a881ad3"),
    "electric-bass-YR": ("freepats", "8dcb7ea9116f417273ef8c030d15e7b3aa654301"),
}
names = {
    "CleanGuitar": ["Nylon strings", "Steel strings", "Electric bridge"],
    "BassGuitar": ["Fingered electric", "Picked electric"],
}


def catalogue(repo):
    owner, rev = sources[repo]
    path = root / (repo + ".json")
    if not path.exists():
        root.mkdir(exist_ok=True)
        url = f"https://api.github.com/repos/{owner}/{repo}/git/trees/{rev}?recursive=1"
        path.write_bytes(urllib.request.urlopen(url, timeout=60).read())
    data = json.loads(path.read_text(encoding="utf8"))
    if data["sha"] != rev or data["truncated"]:
        raise ValueError("Invalid input index")
    return {d["path"]: dict(repo=repo, **d) for d in data["tree"] if d["type"] == "blob"}


def download(e):
    dest = filename(e)
    if dest.exists() and verify(e, dest.read_bytes()):
        return dest
    repo = e["repo"]
    owner, rev = sources[repo]
    url = f"https://raw.githubusercontent.com/{owner}/{repo}/{rev}/" + urllib.parse.quote(e["path"])
    for tries in range(4):
        try:
            with urllib.request.urlopen(url, timeout=62) as r:
                data = r.read(e["size"] + 1)
            if not verify(e, data):
                raise OSError("Invalid Git blob")
            dest.write_bytes(data)
            return dest
        except OSError:
            if tries == 3:
                raise
            time.sleep(0.57 * (tries + 1))


def regions(e):
    text = download(e).read_text(encoding="utf8")
    return re.findall(r"<region>\s*key=(\d+) sample=(\S+)", text)


def entries(include_test):
    files = catalogue("Meta-open-sound")
    for bank, slug in enumerate(("nylon-guitar", "steel-guitar", "piano"), 1):
        if bank == 3 and not include_test:
            continue
        base = "systems/instruments/meta-" + slug + "/"
        seen = set()
        for key, path in regions(files[base + "meta-" + slug + ".sfz"]):
            key = int(key)
            dynamic = int(re.search(r"Vel(\d+)", path)[1])
            if (key, dynamic) in seen:
                continue
            seen.add((key, dynamic))
            test = bank == 3 or dynamic == 2
            if test and not include_test:
                continue
            if bank == 3 and (key < 31 or key > 92 or dynamic not in (2, 4)):
                continue
            if not test and key % 2 and key < 83:
                continue
            if test and bank != 3 and key % 2 == 0:
                continue
            e = files[base + "ogg/" + path]
            yield dict(
                e,
                bank=bank,
                key=key,
                layer=51 if dynamic in (1, 2) else 109,
                family="HeldOut" if test else "CleanGuitar",
                name=slug if test else names["CleanGuitar"][bank - 1],
            )
    files = catalogue("electric-guitar-FSBS-direct")
    sfz = next(e for p, e in files.items() if p.endswith(".sfz"))
    content = download(sfz).read_text(encoding="utf8")
    groups = collections.defaultdict(list)
    for group in content.split("<group>")[1:]:
        key = int(re.search(r"(?:^|\s)(?:key|pitch_keycenter)=(\d+)", group)[1])
        paths = re.findall("sample=(\\S+)", group)
        if not paths:
            continue
        groups[key].append(paths)
    for key, voices in groups.items():
        for j, paths in enumerate(voices):
            e = files[paths[0]]
            yield dict(
                e,
                bank=3,
                key=key,
                layer=84 if len(voices) == 1 else (52 if j == 0 else 109),
                family="CleanGuitar",
                name=names["CleanGuitar"][2],
            )
            if include_test and len(paths) > 1:
                yield dict(
                    files[paths[-1]],
                    bank=3,
                    key=key,
                    layer=52 if j == 0 else 109,
                    family="HeldOut",
                    name="electric",
                )
    files = catalogue("electric-bass-YR")
    for bank, prefix in enumerate(("Finger", "Picked"), 1):
        f = next(e for p, e in files.items() if p.endswith(".sfz") and p.startswith(prefix))
        for row in download(f).read_text(encoding="utf8").split("<region>")[1:]:
            key = int(re.search(r"(?:^|\s)(?:key|pitch_keycenter)=(\d+)", row)[1])
            e = files[re.search(r"sample=(\S+)", row)[1]]
            yield dict(
                e, bank=bank, key=key, layer=84, family="BassGuitar", name=names["BassGuitar"][bank - 1]
            )


def fetch(inputs):
    start = time.time()
    print(
        "Cache",
        len(inputs),
        sum(e["size"] for e in inputs) // 1048576,
        "MiB",
        collections.Counter(e["name"] for e in inputs),
        flush=True,
    )
    with concurrent.futures.ThreadPoolExecutor(5) as pool:
        for i, f in enumerate(pool.map(download, inputs)):
            if i % 25 == 0:
                print(i, len(inputs), round(time.time() - start, 2), flush=True)


def build(folder, inputs):
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        metadata = list(pool.map(measure, inputs))
    if not all(metadata):
        raise ValueError("Incomplete cache")
    (root / "plucked.json").write_text(json.dumps(metadata, indent=1))
    tests = {e["sha"] for e in metadata if e["family"] == "HeldOut"}
    for family, descriptions in names.items():
        recorded = [e for e in metadata if e["family"] == family]
        assert all(e["sha"] not in tests for e in recorded)
        for j, desc in enumerate(descriptions, 1):
            voices = [e for e in recorded if e["bank"] == j]
            assert voices
            print(family, desc, len(voices), collections.Counter(e["root"] - e["key"] for e in voices))
        dest = folder / ("AI" + family)
        dest.mkdir(parents=True, exist_ok=True)
        with (dest / "Recital.mtg").open("wb") as out:
            out.write(b"MRC1" + struct.pack("<III", rate, len(descriptions), len(recorded)))
            for name in descriptions:
                out.write(name.encode("utf8") + b"\0")
            for entry in recorded:
                out.write(record(entry)[0])
        print(family, "bytes", (dest / "Recital.mtg").stat().st_size)


if __name__ == "__main__":
    inputs = list(entries("--test" in sys.argv))
    fetch(inputs)
    if len(sys.argv) > 1 and not sys.argv[1].startswith("-"):
        build(Path(sys.argv[1]), inputs)
