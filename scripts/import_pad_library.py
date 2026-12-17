"""Import private drum one-shots without changing source files or existing slot numbers.

Use an empty destination for a new collection. Subsequent imports only append.
Restart the host to refresh the shared catalogue. Keep index.tsv with the audio.
"""
import argparse
from collections import Counter, defaultdict
import hashlib
import os
from pathlib import Path
import re
import struct
import tempfile


def route(path):
    """Match drum directories first, so an ambiguous filename cannot swap hats."""
    name = path.stem.lower()
    parent = path.parent.as_posix().lower()
    label = parent + "/" + name
    if re.search(r'(?:loops?|breakbeats?|offbeat|vocals?|synths?|melody kits?|bpm\s+.+kit|song kits?)\b', parent):
        return ()
    if "drumfills" in parent:
        return (49,)
    if "multis" in parent and "bassdrum" in parent:
        return (55,)
    if re.search(r'\btoms?\b', label):
        return (47, 49, 50, 51, 52, 53)
    if re.search(r'\b(shakers?|cabasa|tamb(?:ourine)?s?|maracas?)\b', label):
        return (47, 56, 58)
    if "sub perc" in parent:
        return (47,)
    if "percussive fx" in parent:
        return (48,)
    if re.search(r'\b(bongos?|congas?)\b', label):
        return (47, 50, 54, 57)
    if "rimshot" in label:
        return (47, 50)
    if re.search(r'\b(kicks?|bassdrums?|bass drums?)\b', parent) or "reverbkicks" in parent or "hallkicks" in parent:
        return (36, 37)
    if "snare" in parent and "clap" in parent:
        return (38, 39, 40, 41)
    if "snare" in parent:
        return (38, 39)
    if "clap" in parent:
        return (40, 41)
    if "cymbal" in parent or re.search(r'\b(hats?|hi[- ]?hats?|hh)\b', parent):
        if "reverse" in label or "revcr" in label:
            return (46,)
        if "ride" in label:
            return (44,)
        if "crash" in label:
            return (45,)
        if "close" in parent or "special hihat" in parent:
            return (42,)
        if "open" in label:
            return (43,)
        return (42,)
    if "percussion" in parent or "percussive" in parent:
        return (47,)
    if "drum kits" in parent or "samples" in parent or len(path.parts) == 1:
        for pattern, pads in ((r'kick|\bbd\b', (36, 37)), (r'snare|\bsd\b', (38, 39)), (r'clap', (40, 41)),
                              (r'ride', (44,)), (r'crash', (45,)), (r'open.*hat', (43,)),
                              (r'hat|\bhh\b', (42,)), (r'perc', (47,))):
            if re.search(pattern, name):
                return pads
    return ()


def is_oneshot(data):
    """Limit the private cache to short uncompressed mono and stereo RIFF WAVs."""
    if data[:4] != b'RIFF' or data[8:12] != b'WAVE':
        return False
    fmt = None
    size = 0
    pos = 12
    while pos + 8 <= len(data):
        kind, length = struct.unpack_from('<4sI', data, pos)
        pos += 8
        if pos + length > len(data):
            return False
        if kind == b'fmt ' and length >= 16:
            fmt = struct.unpack_from('<HHIIHH', data, pos)
            if fmt[0] == 65534 and length >= 40:
                fmt = (struct.unpack_from('<H', data, pos + 24)[0], *fmt[1:])
        elif kind == b'data':
            size = length
        if fmt and size:
            break
        pos += length + (length & 1)
    if not fmt or not size:
        return False
    kind, channels, hz, _, stride, bits = fmt
    return ((kind == 1 and bits in (8, 16, 24, 32) or kind == 3 and bits == 32)
            and channels in (1, 2) and 8000 <= hz <= 192000 and stride == channels * bits // 8
            and size % stride == 0 and 0.004 <= size / (hz * stride) <= 10)


def clean(s):
    return ' '.join(s.replace('\x00', '').split())[:120]


def load_index(index):
    rows, hashes = defaultdict(list), defaultdict(set)
    if index.exists():
        for line in index.read_text(encoding='utf-8').splitlines():
            key, slot, digest, group, title = line.split('\t')
            key = int(key)
            if (not 36 <= key <= 58 or int(slot) != len(rows[key]) + 1 or int(slot) > 4095 or not group or not title
                    or not re.fullmatch('[0-9a-f]{64}', digest) or digest in hashes[key]):
                raise ValueError('Invalid slot in ' + str(index))
            rows[key].append((digest, group, title))
            hashes[key].add(digest)
    return rows, hashes


def replace_file(file, data):
    with tempfile.NamedTemporaryFile(dir=file.parent, delete=False) as f:
        f.write(data)
    try:
        os.replace(f.name, file)
    finally:
        Path(f.name).unlink(missing_ok=True)


def import_library(root, dest, packs=None):
    root, dest = root.resolve(strict=True), dest.resolve()
    if not root.is_dir():
        raise NotADirectoryError(str(root))
    if dest == root or root in dest.parents or dest in root.parents:
        raise ValueError('The source and the private pad library must be separate folders.')
    audio, index = dest / 'Audio', dest / 'index.tsv'
    audio.mkdir(parents=True, exist_ok=True)
    rows, hashes = load_index(index)
    stats = Counter()
    seen = set()
    paths = []
    for here, dirs, files in os.walk(root):
        if packs and Path(here) == root:
            dirs[:] = [d for d in dirs if d in packs]
            files = []
        dirs[:] = [d for d in dirs if not d.startswith('.') and not getattr(Path(here) / d, 'is_junction', lambda: False)()]
        for name in files:
            if name.lower().endswith('.wav') and not name.startswith('.'):
                path = (Path(here) / name).relative_to(root)
                pads = route(path)
                if pads:
                    paths.append((path, pads))
    print(f'{len(paths)} matching WAVs', flush=True)
    for i, (path, pads) in enumerate(sorted(paths, key=lambda p: (p[0].as_posix().casefold(), p[0].as_posix()))):
        if i and not i % 1000:
            print(f'{i} processed, {len(seen)} distinct sounds', flush=True)
        file = root / path
        if file.is_symlink() or file.stat().st_size > 12 * 1024 * 1024:
            stats['skipped'] += 1
            continue
        data = file.read_bytes()
        if not is_oneshot(data):
            stats['skipped'] += 1
            continue
        digest = hashlib.sha256(data).hexdigest()
        group = clean(path.parts[0] if len(path.parts) > 1 else root.name) or 'Personal'
        title = clean(path.stem) or 'One-shot'
        needed = [p for p in pads if digest not in hashes[p] and len(rows[p]) < 4095]
        stats['full'] += sum(digest not in hashes[p] and len(rows[p]) >= 4095 for p in pads)
        if not needed and not any(digest in hashes[p] for p in pads):
            continue
        target = audio / (digest + '.wav')
        if digest not in seen and (not target.exists() or hashlib.sha256(target.read_bytes()).hexdigest() != digest):
            replace_file(target, data)
            stats['copied'] += 1
            stats['bytes'] += len(data)
        seen.add(digest)
        for key in needed:
            rows[key].append((digest, group, title))
            hashes[key].add(digest)
            stats['appended'] += 1
    lines = (f'{key}\t{i}\t{digest}\t{group}\t{title}\n' for key in sorted(rows)
             for i, (digest, group, title) in enumerate(rows[key], 1))
    contents = ''.join(lines).encode('utf-8')
    if contents and (not index.exists() or contents != index.read_bytes()):
        replace_file(index, contents)
    print({p: len(rows[p]) for p in sorted(rows)})
    print(f'{len(set().union(*hashes.values()))} distinct sounds in catalogue. {dict(stats)}')
    return stats


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, help='Root of your sample packs')
    parser.add_argument('--output', type=Path, required=True, help='Private Pad Library folder')
    parser.add_argument('--pack', action='append', help='Only import this named subfolder, repeat for several packs')
    options = parser.parse_args()
    import_library(options.source, options.output, options.pack)
