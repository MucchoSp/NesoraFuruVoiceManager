"""Exercise the engine as an external caller, with no application directory layout."""
import argparse
import ctypes as c
import json
import os
from pathlib import Path
import tempfile
import wave


def run(library, dictionary, template):
    dll = c.CDLL(str(library.resolve()))
    ptr, text = c.c_void_p, c.c_char_p

    def api(name, result, *params):
        fn = getattr(dll, "nesora_" + name)
        fn.restype, fn.argtypes = result, params
        return fn

    def path(file):
        return str(file).encode("utf8")

    def verify(file):
        with wave.open(str(file)) as audio:
            assert audio.getframerate() == 48000 and audio.getnframes() > 0

    dictionary = dictionary.resolve()
    data = json.loads(template.read_bytes())
    sentence = "こんにちは。".encode()
    handle = api("create", ptr)()
    assert handle
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        voice = root / "任意の声.json"
        voice.write_text(json.dumps(data), encoding="utf8")
        # A caller that did not select this file must be unaffected by it.
        (root / "prosody.json").write_bytes(b"{broken")
        rules = root / "unrelated" / "intonation.json"
        rules.parent.mkdir()
        rules.write_bytes(b'{"formatVersion":1,"pitch":{"baseHz":220}}')
        before = Path.cwd()
        try:
            os.chdir(root)
            load = api("load_voice", c.c_int, ptr, text)
            analyze = api("set_rule_analyzer_from_file", c.c_int, ptr, text, text)
            render = api("synthesize_to_wav", text, ptr, text, text)
            assert load(handle, path(voice)) == 0
            assert analyze(handle, path(dictionary), path(rules)) == 0
            assert render(handle, sentence, b"explicit.wav") is None
            verify("explicit.wav")
            assert analyze(handle, path(dictionary), b"prosody.json") != 0
            for suffix, phrase in [("", sentence), ("_aques", "テ'スト".encode())]:
                direct = api("synthesize_wav" + suffix, text, text, text, text, text, text)
                target = root / ("direct" + suffix + ".wav")
                assert direct(path(dictionary), None, path(voice), phrase, path(target)) is None
                verify(target)
            # The old, argument-less dictionary lookup accepts the directory itself.
            legacy = api("synthesize_wav_from_default_dictionary", text, text, text, text)
            os.chdir(dictionary)
            output = root / "default.wav"
            assert legacy(path(voice), sentence, path(output)) is None
            verify(output)
            assert json.loads(voice.read_bytes()) == data
        finally:
            os.chdir(before)
            api("destroy", None, ptr)(handle)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("library", "dictionary", "voice"):
        parser.add_argument(key, type=Path)
    options = parser.parse_args()
    run(options.library, options.dictionary, options.voice)
    print("PASS standalone synthesis, explicit prosody and legacy exports")
