"""Verify opt-out and history clearing across two processes of the same maker."""
import ctypes as c
import json
from pathlib import Path
import sys
import tempfile
import zipfile

from MakerSettings import settings, finish
from MakerBackups import click
from Preferences import command, field, launch, user


def check(root, kind, title):
    slot = kind + "-maker"
    docs = [root / "voices" / name / "voices/default" / (kind + ".json")
            for name in ("Nesora Furu", "NesoraYura")]
    original = [doc.read_bytes() for doc in docs]
    prefs = root.parent / "Nesora/NesoraFuru" / (slot + ".json")
    prefs.parent.mkdir(parents=True, exist_ok=True)
    sample = "試験の文章です。"
    toggle = "試聴文を次回も使う"
    history = "最近使用したファイルを記憶する（最大9件）"

    def seed():
        # Version 1 before the introduction of per-setting revisions.
        prefs.write_bytes(json.dumps(dict(version=1, link=False, rememberText=True,
                                          normalText=sample, aquesText="カ'タカナ")).encode())

    def read():
        return json.loads(prefs.read_bytes())

    def check_off():
        data = read()
        assert not data["rememberText"] and not data["rememberRecent"]
        assert not {"normalText", "aquesText", "directory", "voice", "recent"} & data.keys()

    seed()
    with launch(root, slot, title, docs[0]) as first:
        field(first, sample)
        with launch(root, slot, title, docs[1]) as second:
            box = settings(second)
            click(box, toggle)
            click(box, history)
            finish(second, box)
            check_off()
            field(second, sample)
        check_off()
        field(first, sample)
    check_off()

    seed()
    with launch(root, slot, title, docs[0]) as first:
        with launch(root, slot, title, docs[1]) as second:
            box = settings(second)
            click(box, "履歴を消去")
            finish(second, box)
            assert read()["rememberRecent"] and not read().get("recent")
            command(second, 2, toggle)
            assert not read()["rememberText"] and not {"normalText", "aquesText"} & read().keys()
            replacement = "変更した試聴文です。"
            user.SendMessageW(field(second, sample), 12, 0, c.c_wchar_p(replacement))
            command(second, 2, toggle)
            assert read()["normalText"] == replacement
        field(first, sample)
    data = read()
    assert data["rememberText"] and data["normalText"] == replacement
    assert data["rememberRecent"] and not data.get("recent")
    assert original == [doc.read_bytes() for doc in docs]
    print("PASS", slot, "two processes, opt-out, clear, menu, re-enable, documents intact", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraRetention-") as temp:
        with zipfile.ZipFile(sys.argv[1]) as archive:
            archive.extractall(temp)
        for args in (("voice", "声制作器"), ("prosody", "韻律制作器")):
            check(Path(temp) / "NesoraFuru", *args)
