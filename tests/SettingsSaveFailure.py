"""Windows: failed settings replacement, cleanup and retry in a private bundle copy."""
from contextlib import contextmanager, ExitStack
import ctypes as c
from ctypes import wintypes as w
import json
from pathlib import Path
import sys
import tempfile
import zipfile

from Preferences import field, launch, user


@contextmanager
def lock(path, share):
    kernel = c.windll.kernel32
    kernel.CreateFileW.restype = w.HANDLE
    handle = w.HANDLE(kernel.CreateFileW(str(path), 0x80000000, share, None, 3, 0, None))
    if handle.value == w.HANDLE(-1).value:
        raise c.WinError()
    try:
        yield
    finally:
        if not kernel.CloseHandle(handle):
            raise c.WinError()


def snapshot(config):
    return {p.name: p.read_bytes() for p in config.iterdir() if p.is_file()}


def check(root, slot, title, document, remember):
    config = root.parent / "Nesora/NesoraFuru"
    prefs = config / (slot + ".json")
    prefs.write_bytes(json.dumps(dict(version=1, rememberText=remember, rememberRecent=False)).encode())
    targets = [prefs]
    if not document:
        location = config / "location.txt"
        location.write_bytes(b"1\nC:/previous\n")
        targets.append(location)
    before = snapshot(config)
    dummy = "設定保存の試験文です。"

    def run(collide=False):
        with launch(root, slot, title, document) as frame:
            if collide:
                # Occupy the first candidate before the window saves on close.
                pid = w.DWORD()
                user.GetWindowThreadProcessId(frame, c.byref(pid))
                assert pid.value
                name = f"{prefs.name}.{pid.value}.0.tmp"
                before[name] = b"another file with the same name"
                with (config / name).open("xb") as other:
                    other.write(before[name])
            if document:
                edit = field(frame, "こんにちは。音諳です。")
                user.SendMessageW(edit, 12, 0, c.c_wchar_p(dummy))
                field(frame, dummy)

    # Deny both write and delete, then allow in-place writes but deny replacement.
    for share in (1, 3):
        with ExitStack() as locks:
            for target in targets:
                locks.enter_context(lock(target, share))
            run()
        after = snapshot(config)
        assert before.keys() == after.keys(), (slot, share, before.keys() ^ after.keys())
        assert before == after, (slot, share, "locked settings or unrelated files changed")

    run(collide=True)
    after = snapshot(config)
    assert before.keys() == after.keys(), (slot, "residue after retry")
    for name in before.keys() - {p.name for p in targets}:
        assert before[name] == after[name], (slot, name)
    saved = json.loads(prefs.read_bytes())
    assert saved["version"] == 1 and "window" in saved
    if document:
        assert saved["rememberText"] == remember
        if remember:
            assert saved["normalText"] == dummy
        else:
            assert "normalText" not in saved and "aquesText" not in saved
    else:
        version, folder = location.read_text(encoding="utf8").splitlines()
        assert version == "1" and Path(folder) == root
    print("PASS", slot, "rememberText", remember, "locks, cleanup, restart and retry", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraSettings-") as tmp:
        base = Path(tmp) / "設定 テスト"
        with zipfile.ZipFile(sys.argv[1]) as archive:
            archive.extractall(base)
        config = base / "Nesora/NesoraFuru"
        config.mkdir(parents=True)
        for name in ("man1234.tmp", "voi1234.tmp", "pro1234.tmp", "loc1234.tmp", "other.txt"):
            (config / name).write_bytes(b"unrelated data")
        root = base / "NesoraFuru"
        style = root / "voices/Nesora Furu/voices/default"
        for remember in (True, False):
            check(root, "voice-maker", "声制作器", style, remember)
            check(root, "prosody-maker", "韻律制作器", style / "prosody.json", remember)
        check(root, "manager", "ボイスマネージャー", None, False)
