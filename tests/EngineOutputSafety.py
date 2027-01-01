"""Regression checks for the DLL's direct WAV outputs and failed voice loads."""
import argparse
import array
import ctypes as c
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
import wave


class OutputSafety(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.target = self.folder / "試験 音声.wav"
        self.source = self.folder / "試験 声.json"
        self.voice = json.loads(args.voice.read_bytes())
        # Use a steady vowel without random pitch, amplitude or noise variation.
        self.voice.update(phonation={}, fricative=0.0, matchVoiceF0=True)
        self.source.write_bytes(json.dumps(self.voice).encode())
        self.dll = c.CDLL(str(args.library.resolve()))

        def bind(name, result, *params):
            fn = getattr(self.dll, "nesora_" + name)
            fn.restype, fn.argtypes = result, params
            return fn

        handle, text, number = c.c_void_p, c.c_char_p, c.c_int
        self.engine = bind("create", handle)()
        self.addCleanup(bind("destroy", None, handle), self.engine)
        self.prosody = bind("create_prosody", handle)()
        self.addCleanup(bind("destroy_prosody", None, handle), self.prosody)
        self.assertTrue(self.engine and self.prosody)
        self.code = bind("get_last_error_code", number)
        self.error = bind("get_last_error", text)
        self.load = bind("load_voice", number, handle, text)
        self.load_json = bind("load_voice_json", number, handle, text)
        self.f0 = bind("get_voice_f0", c.c_double, handle)
        self.analyze = bind("analyze", number, handle, text, handle)
        self.frames = bind("prosody_get_frame_count", c.c_size_t, handle)
        self.resize = bind("prosody_set_phone_length", number, handle, c.c_size_t, c.c_size_t)
        self.direct = bind("synthesize_wav", text, text, text, text, text, text)
        self.render = bind("synthesize_to_wav", text, handle, text, text)
        self.render_prosody = bind("synthesize_prosody_to_wav", text, handle, handle, text)
        self.dictionary = str(args.dictionary.resolve()).encode()
        self.path = str(self.target).encode()
        self.file = str(self.source).encode()
        configure = bind("set_rule_analyzer", number, handle, text)
        self.assertEqual(configure(self.engine, self.dictionary), 0)
        self.assertEqual(self.load(self.engine, self.file), 0)

    def render_vowel(self):
        self.assertIsNone(self.render(self.engine, "あ。".encode(), self.path))
        self.assertEqual(self.code(), 0)
        with wave.open(str(self.target)) as f:
            self.assertEqual((f.getframerate(), f.getsampwidth(), f.getnchannels()), (48000, 2, 1))
            self.assertTrue(any(f.readframes(f.getnframes())))
        return self.target.read_bytes()

    def test_tail_survives_edit_and_wav_export(self):
        self.assertEqual(self.analyze(self.engine, "あっ！".encode(), self.prosody), 0)
        # sil, a, cl, sil. Make the closure and final silence different lengths.
        for closure, silence in [(7, 1), (13, 60)]:
            self.assertEqual(self.resize(self.prosody, 2, closure), 0)
            self.assertEqual(self.resize(self.prosody, 3, silence), 0)
            self.assertIsNone(self.render_prosody(self.engine, self.prosody, self.path))
            with wave.open(str(self.target)) as f:
                self.assertEqual(f.getnframes(), self.frames(self.prosody) * 240)
                data = f.readframes(f.getnframes())
            tail = (closure + silence) * 240 * 2
            self.assertEqual(data[-tail:], bytes(tail))
            # Also render the end of the vowel, not just zero-pad the former output.
            self.assertTrue(any(data[-tail-88:-tail]))

    def test_low_voice_uses_one_gain_without_boosting_quiet_audio(self):
        def vowel(level):
            harmonics = dict(self.voice.get("harmonics", {}), oddIntensity=level, evenIntensity=level)
            data = json.dumps(dict(self.voice, f0=80, harmonics=harmonics)).encode()
            self.assertEqual(self.load_json(self.engine, data), 0)
            self.render_vowel()
            with wave.open(str(self.target)) as f:
                return array.array("h", f.readframes(f.getnframes()))

        quiet, reference, loud = [vowel(g) for g in (0.03125, 0.0625, 8)]
        peak = max(map(abs, reference))
        self.assertGreater(peak * 128, 32767)
        self.assertLess(peak, 32767)
        self.assertLessEqual(max(abs(2*a-b) for a, b in zip(quiet, reference)), 1)
        self.assertEqual(max(map(abs, loud)), int(0.99 * 32767))
        # Compare after reversing the gain, with 16-bit truncation on both signals.
        gain = 0.99 * 32767 / peak
        self.assertLessEqual(max(abs(a-b/gain) for a, b in zip(reference, loud)), 2)

    def test_empty_audio_never_publishes(self):
        original = self.render_vowel()
        pause = "。".encode()
        self.assertEqual(self.analyze(self.engine, pause, self.prosody), 0)
        for name, call in (
            ("direct", lambda: self.direct(self.dictionary, None, self.file, b"   ", self.path)),
            ("text", lambda: self.render(self.engine, pause, self.path)),
            ("empty", lambda: self.render(self.engine, b"", self.path)),
            ("prosody", lambda: self.render_prosody(self.engine, self.prosody, self.path)),
        ):
            for existing in (False, True):
                with self.subTest(api=name, existing=existing):
                    if existing:
                        self.target.write_bytes(original)
                    elif self.target.exists():
                        self.target.unlink()
                    before = set(self.folder.iterdir())
                    result = call()
                    self.assertEqual(set(self.folder.iterdir()), before)
                    if existing:
                        self.assertEqual(self.target.read_bytes(), original)
                    self.assertTrue(result)
                    self.assertNotEqual(self.code(), 0)
                    self.assertTrue(self.error())

    def test_replace_failure_and_retry(self):
        # A directory is never a valid WAV destination.
        self.target.mkdir()
        before = set(self.folder.iterdir())
        self.assertTrue(self.render(self.engine, "あ。".encode(), self.path))
        self.assertEqual(self.code(), -21)
        self.assertEqual(set(self.folder.iterdir()), before)
        self.target.rmdir()
        self.target.write_bytes(b"original")
        if os.name == "nt":
            # A reader without FILE_SHARE_DELETE blocks the final replacement.
            with self.target.open("rb") as reader:
                self.assertTrue(self.render(self.engine, "あ。".encode(), self.path))
                self.assertEqual(self.code(), -21)
                self.assertEqual(reader.read(), b"original")
            self.assertEqual(self.target.read_bytes(), b"original")
            self.assertEqual(set(self.folder.iterdir()), before)
        self.render_vowel()
        self.assertEqual(set(self.folder.iterdir()), before)

    def test_failed_load_keeps_voice(self):
        original = self.render_vowel()
        pitch = self.f0(self.engine)
        for field in ("fricative", "consonants", "missing value"):
            for source in ("file", "json"):
                with self.subTest(field=field, source=source):
                    broken = dict(self.voice, f0=pitch + 30)
                    if field == "missing value":
                        broken["consonants"] = {"k": dict(volumes=[{"time": 0}], fricatives=[],
                                                         vowelVectors=[], frequencies=[])}
                    else:
                        broken[field] = None
                    data = json.dumps(broken).encode()
                    if source == "file":
                        self.source.write_bytes(data)
                        result = self.load(self.engine, self.file)
                    else:
                        result = self.load_json(self.engine, data)
                    self.assertEqual(result, -10)
                    self.assertEqual(self.code(), -10)
                    self.assertEqual(self.f0(self.engine), pitch)
                    self.assertEqual(self.render_vowel(), original)
        valid = json.dumps(dict(self.voice, f0=pitch + 30)).encode()
        self.assertEqual(self.load_json(self.engine, valid), 0)
        self.assertEqual(self.f0(self.engine), pitch + 30)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("library", "dictionary", "voice"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    unittest.main(argv=[__file__])
