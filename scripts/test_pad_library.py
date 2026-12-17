"""Regression checks for the private pad cache. Python stdlib only."""
from contextlib import redirect_stdout
import hashlib
import io
from pathlib import Path
import tempfile
import unittest
import wave

from import_pad_library import import_library, is_oneshot, load_index, route


def make_wav(marker=0, frames=1000, rate=44100, channels=1):
    stream = io.BytesIO()
    with wave.open(stream, "wb") as w:
        w.setnchannels(channels)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(bytes((marker, 0)) * channels * frames)
    return stream.getvalue()


class PadLibraryTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name) / "source"
        self.root.mkdir()
        self.dest = Path(folder.name) / "private"
        self.index = self.dest / "index.tsv"

    def put(self, rel, data):
        src = self.root / rel
        src.parent.mkdir(parents=True, exist_ok=True)
        src.write_bytes(data)
        return src

    def run_import(self, packs=None):
        with redirect_stdout(io.StringIO()):
            return import_library(self.root, self.dest, packs)

    def test_successive_imports_keep_slots_and_audio(self):
        a, b = make_wav(1), make_wav(2, channels=2)
        original = self.put("Kit/Kicks/B.WAV", b)
        self.put("Kit/Kicks/Copy.wav", b)
        self.put("Kit/Loops/Kick.wav", a)
        added = self.run_import()
        self.assertEqual((added["copied"], added["appended"]), (1, 2))
        self.put("Kit/Kicks/A.wav", a)
        self.put("Second/Snares/C.wav", a)
        self.assertEqual(self.run_import(["Kit"])["appended"], 2)
        rows, _ = load_index(self.index)
        self.assertEqual(set(rows), {36, 37})
        self.assertEqual([x[2] for x in rows[36]], ["B", "A"])
        self.assertEqual(rows[36], rows[37])
        self.assertEqual(original.read_bytes(), b)
        self.assertEqual(self.run_import()["appended"], 2)
        before = self.index.read_bytes()
        self.assertEqual(self.run_import()["copied"], 0)
        self.assertEqual(before, self.index.read_bytes())
        self.assertEqual(len(list((self.dest / "Audio").glob("*.wav"))), 2)

    def test_repair_audio_without_changing_assignments(self):
        data = make_wav(2)
        self.put("Pack/Snares/Pop.wav", data)
        self.run_import()
        before = self.index.read_bytes()
        target = self.dest / "Audio" / (hashlib.sha256(data).hexdigest() + ".wav")
        target.write_bytes(b"broken")
        self.assertEqual(self.run_import()["copied"], 1)
        self.assertEqual(target.read_bytes(), data)
        self.assertEqual(before, self.index.read_bytes())

    def test_invalid_index_leaves_previous_contents(self):
        self.dest.mkdir()
        for row in ("36\t1\t../unsafe", "59\t1\t" + "0" * 64, "37\t2\t" + "0" * 64):
            invalid = (row + "\tPack\tHit\n").encode()
            self.index.write_bytes(invalid)
            with self.assertRaises(ValueError):
                self.run_import()
            self.assertEqual(self.index.read_bytes(), invalid)

    def test_invalid_sources_do_not_replace_an_index(self):
        for dest in [self.root, self.root / "Audio", self.root.parent]:
            with self.assertRaises(ValueError):
                import_library(self.root, dest)
        self.put("Pack/Snares/Not audio.wav", b"RIFF")
        self.assertEqual(self.run_import()["skipped"], 1)
        self.assertFalse(self.index.exists())
        with self.assertRaises(NotADirectoryError):
            import_library(self.root / "Pack/Snares/Not audio.wav", self.dest)

    def test_full_pad_keeps_its_last_slot(self):
        self.dest.mkdir()
        lines = [f"38\t{i}\t{i:064x}\tKit\tSnare {i}\n" for i in range(1, 4096)]
        self.index.write_bytes("".join(lines).encode())
        self.put("Pack/Snares/Fresh.wav", make_wav(1))
        stats = self.run_import()
        self.assertEqual(stats["full"], 1)
        self.assertEqual(stats["appended"], 1)
        rows, _ = load_index(self.index)
        self.assertEqual(len(rows[38]), 4095)
        self.assertEqual(rows[38][-1][2], "Snare 4095")
        self.assertEqual(rows[39][0][2], "Fresh")
        lines.append(f"38\t4096\t{4096:064x}\tKit\tOverflow\n")
        self.index.write_bytes("".join(lines).encode())
        with self.assertRaises(ValueError):
            self.run_import()

    def test_duration_and_format(self):
        self.assertTrue(is_oneshot(make_wav(channels=2)))
        self.assertFalse(is_oneshot(make_wav(channels=3)))
        self.assertFalse(is_oneshot(make_wav(frames=5)))
        self.assertFalse(is_oneshot(make_wav(frames=441001)))
        self.assertFalse(is_oneshot(make_wav(rate=5000)))
        self.assertFalse(is_oneshot(make_wav()[:-4]))

    def test_percussion_routes(self):
        self.assertEqual(route(Path("Kit/Loops/Kicks/Stem.wav")), ())
        self.assertEqual(route(Path("Kit/Closed Hats/Open.wav")), (42,))
        self.assertEqual(route(Path("Kit/Open Hats/Hit.wav")), (43,))
        self.assertEqual(route(Path("Pack/Cymbals/Reverse crash.wav")), (46,))
        self.assertIn(58, route(Path("Pack/Shakers/Dry.wav")))
        self.assertIn(51, route(Path("Pack/Toms/Mid.wav")))


if __name__ == "__main__":
    unittest.main()
