"""Windows preview workers must accept Unicode install paths and external dictionaries."""
import json
from pathlib import Path
import shutil
import sys
import tempfile
from zipfile import ZipFile

from PreviewChannel import call


def exercise(base, external=None):
    root = base / "NesoraFuru"
    scratch = base / "作業 🎙"
    scratch.mkdir()
    style = root / "voices/Nesora Furu/voices/default"
    voice = style / "voice.json"
    draft = voice.read_text(encoding="utf-8-sig")
    rules = json.loads((style / "prosody.json").read_bytes())
    dictionary = root / "dictionaries/open_jtalk_dic_utf_8-1.11"
    manager = root / "NesoraVoiceManager.exe"
    vm = root / "applications/VoiceMaker/NesoraFuruVoiceMaker.exe"
    pm = root / "applications/ProsodyMaker/NesoraFuruProsodyMaker.exe"
    lengths = []
    for text, aques in (("テストです。", False), ("カ'カ？", True)):
        request = dict(text=text, aques=aques, folder=str(style))
        graph = dict(request, dictionary=str(dictionary), voice=str(voice),
                     rules=rules, adjust=False, sound=True)
        for exe, job in ((manager, request), (vm, dict(request, voice=draft)), (pm, graph)):
            report, count = call(exe, job, scratch)
            assert report and count
            lengths.append(count)
    print("PASS", base.name, "normal and AquesTalk frames", lengths, flush=True)

    if external:
        # The last component also ends in a Shift-JIS trail byte of 0x5c.
        shutil.copytree(dictionary, external)
        custom = dict(graph, dictionary=str(external), text="テストです。", aques=False)
        report, count = call(pm, dict(custom, sound=False), scratch)
        data = json.loads(report)
        assert not count and data["f0"] and data["engineVersion"]
        assert call(pm, custom, scratch)[1] == lengths[2]
        # A bad selection must not silently fall back to the bundled dictionary.
        error, count = call(pm, dict(custom, dictionary=str(external / "missing")), scratch, 2)
        assert not count and "辞書" in error
        print("PASS external dictionary, graph, sound and missing dictionary", flush=True)

        # Both workers also support the built-in rules when prosody.json is absent.
        folder = base / "声 🎶"
        folder.mkdir()
        shutil.copyfile(voice, folder / "voice.json")
        plain = dict(request, folder=str(folder), text="テストです。", aques=False)
        assert call(manager, plain, scratch)[1]
        assert call(vm, dict(plain, voice=draft), scratch)[1]
        assert call(vm, dict(plain, voice=draft, rules=json.dumps(rules), adjust=False), scratch)[1]
        print("PASS built-in rules and linked voice preview", flush=True)
    assert not list(scratch.iterdir())
    return lengths


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraDictionary-") as tmp:
        base = Path(tmp)
        normal, unicode = base / "音諳 テスト", base / "音諳 🎧"
        with ZipFile(sys.argv[1]) as archive:
            for folder in (normal, unicode):
                archive.extractall(folder)
        baseline = exercise(normal)
        assert exercise(unicode, base / "外部 📚" / "辞書 表") == baseline
        print("PASS unchanged frame counts across both installation paths", flush=True)
