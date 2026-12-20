"""Measure the new section profiles directly from each packed 32 kHz voice."""
import argparse
import io
import struct
from pathlib import Path

import numpy as np
import soundfile as sf

source = Path(__file__).resolve().parents[1] / "Source"


def samples(instrument):
    if instrument == "Violin":
        # Measure the stereo solo takes, skipping their tuning trajectories.
        data = (source / "Recitals" / "AIViolin" / "Soloist.mtg").read_bytes()
        if struct.unpack_from("<4sII", data) != (b"MST2", 32000, 22):
            raise ValueError("Unexpected solo header")
        offset = 12
        for _ in range(22):
            key, vel, root, start, end, tail, size, count = struct.unpack_from("<BBfIIIII", data, offset)
            offset += 26
            speed = np.frombuffer(data, dtype="<f4", offset=offset, count=count)
            offset += count * 4
            audio, rate = sf.read(io.BytesIO(data[offset:offset+size]), always_2d=True)
            if (not 0 < key < 128 or not 0 < vel < 128 or not root > 0 or rate != 32000
                    or not 0 < start < end <= tail < len(audio) or audio.shape[1] != 2
                    or count != (len(audio)+159)//160 or not np.all((speed > .97) & (speed < 1.03))
                    or not np.isfinite(audio).all()):
                raise ValueError("Invalid stereo bow mapping")
            yield 1, "Solo Violin", root, False, audio.mean(axis=1)
            offset += size
        if offset != len(data):
            raise ValueError("Trailing solo data")
        return
    blob = (source / "Recitals" / ("AI" + instrument) / "Recital.mtg").read_bytes()
    signature, rate, voices, layers = struct.unpack_from("<4sIII", blob)
    expected = (3, 58) if instrument == "Choir" else (6, 133)
    if signature != b"MRC1" or rate != 32000 or (voices, layers) != expected:
        raise ValueError(f"Unexpected {instrument} bank header")
    names = blob[16:].split(b"\0", voices)
    data = names.pop()
    offset = 0
    for _ in range(layers):
        patch, key, velocity, shot, loop, root, n = struct.unpack_from("<BBBBIfI", data, offset)
        offset += 16
        if not 1 <= patch <= voices or not 1 <= velocity <= 127 or not 0 < key <= 127 or not root > 0:
            raise ValueError(f"Invalid sample mapping in {instrument}")
        if instrument == "Choir" or patch != 4:
            audio, sr = sf.read(io.BytesIO(data[offset:offset+n]))
            if (sr != rate or not 0 <= loop < len(audio) or bool(loop) == bool(shot)
                    or not np.isfinite(audio).all() or not .001 < np.max(np.abs(audio)) <= 1.):
                raise ValueError(f"Bad audio or loop at {instrument} voice {patch} key {key}")
            yield patch, names[patch-1].decode(), root, shot, audio
        offset += n
    if offset != len(data):
        raise ValueError(f"Unexpected end of {instrument} payload")


def response(audio, root, short):
    # Five millisecond envelopes, with quiet pre-roll retained. Measure
    # the body separately from the contact transient of a spiccato bow.
    env = np.sqrt(np.mean(audio[:len(audio)//160*160].reshape(-1, 160)**2, axis=1))
    env = np.convolve(env, [0.2, 0.6, 0.2], mode="same")
    peak = np.max(env[:100])
    attack = int(np.argmax(env >= .70 * peak))
    hold = np.clip(np.mean(env[min(attack + 35, len(env)//2):160]) / peak, 0., 1.)
    start = min(attack * 160, len(audio)//4)
    frames = []
    for p in range(start, min(40000, len(audio)-2048), 1400):
        frame = audio[p:p+4096]
        y = abs(np.fft.rfft(frame * np.hanning(len(frame)), 8192))
        peaks = []
        for ratio in [.5, *range(1, 13), 16, 20]:
            centre = root * ratio * 8192 / 32000
            radius = min(root * .32 * 8192 / 32000, max(2., .022 * centre))
            a, b = max(1, int(centre-radius)), min(len(y), int(centre+radius)+1)
            peaks.append(np.linalg.norm(y[a:b]))
        if max(peaks) > 1.e-7:
            frames.append(np.array(peaks) / max(peaks))
    if not frames:
        raise ValueError("No harmonics in recorded voice")
    partials = np.median(frames, axis=0)
    partials /= np.max(partials)
    return np.r_[partials, 5*attack, hold, (120 if short else 210)]


def profiles():
    rows = ["// Measured by tools/section_profiles.py from the embedded banks."]
    for instrument in ("Choir", "Strings", "Violin"):
        table = {}
        for patch, name, hz, short, y in samples(instrument):
            table.setdefault((patch, name), []).append(response(y, hz, short))
        # Keep all earlier profiles in their existing order.
        for (patch, name), examples in sorted(table.items(), key=lambda p: instrument == "Strings" and p[0][0] <= 3):
            features = np.median(examples, axis=0)
            levels = ",".join(str(int(round(v*100))) for v in features[:15])
            attack, hold, tail = features[-3:]
            preset = {"Choir": "Mixed Choir", "Strings": "Chamber Ensemble", "Violin": "Solo Legato"}[instrument]
            title = {"Ah short": "Short Ah", "Ah sustain": "Sustained Ah",
                     "Section spiccato": "Spiccato Section", "Section tremolo": "Tremolo Section"}.get(name, name)
            legato = instrument == "Strings" and patch <= 3
            profile = ("Adagio " + ("Violins", "Violas", "Cellos")[patch-1]) if legato else "Recorded " + title
            rows += [
                f'        add("{profile}","AI {instrument}","{preset}",',
                f'            {{{levels}}},{attack:.1f}f,{hold:.3f}f,{int(tail)},',
                '            .04f,.07f,.04f,.03f,0.f,.23f,.4f);',
                f'        v.back().recordings={len(examples)};',
            ]
            if instrument == "Violin":
                rows.append('        v.back().soloVoice=.5f;')
            elif legato:
                rows.append(f'        v.back().adagioVoice={patch}.f/4.f;')
            elif instrument == "Choir":
                rows.append(f'        v.back().recordedVoice={patch}.f/3.f;')
            else:
                rows.append(f'        v.back().bowing={patch-4}.f/2.f;')
    return "\n".join(rows) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="verify existing fingerprints without writing")
    path = source / "SectionProfiles.inc"
    if parser.parse_args().check:
        if profiles() != path.read_text(encoding="utf-8"):
            raise SystemExit("Run tools/section_profiles.py to refresh the bank fingerprints.")
        print("Verified recorded choir and string performance profiles.")
    else:
        path.write_text(profiles(), encoding="utf-8")
