"""Windows maker error handling, cleanup and retry using private bundle copies."""
from contextlib import contextmanager
import ctypes as c
from ctypes import wintypes as w
import json
from pathlib import Path
import stat
import sys
import tempfile
import time
import zipfile

from MakerBackups import click, dialog, post, wait_for
from DocumentSaveConflict import hold_save_lock
from Preferences import command, field, launch, user
from SettingsSaveFailure import lock


@contextmanager
def readonly(path):
    path.chmod(stat.S_IREAD)
    try:
        yield
    finally:
        path.chmod(stat.S_IWRITE)


def check(root, kind, label, backups):
    config = root.parent / "Nesora/NesoraFuru"
    config.mkdir(parents=True, exist_ok=True)
    slot = kind + "-maker"
    (config / (slot + ".json")).write_text(json.dumps(dict(version=1, autoBackup=backups)))
    store = config / "backups" / kind

    def history():
        return {p: p.read_bytes() for p in store.rglob("*") if p.is_file()}

    style = root / "voices/NesoraYura/voices/default"
    path = style / (kind + ".json")
    if kind == "voice":
        data = json.loads(path.read_bytes())
        data["version"] = "試作311"
    else:
        data = dict(type="rule", formatVersion=1, pitch=dict(baseHz=311))
    prefix = "試作" if kind == "voice" else ""
    original = json.dumps(data, ensure_ascii=False).encode() + b"\r\n"
    path.write_bytes(original)
    previous = history()
    save = "保存\tCtrl+S"
    with launch(root, slot, label + "制作器", path) as frame:
        pid = w.DWORD()
        user.GetWindowThreadProcessId(frame, c.byref(pid))
        collision = style / f".nesora-save-{pid.value}-0.tmp"
        with collision.open("xb") as out:
            out.write(b"unrelated")
        before = {p: p.read_bytes() for p in style.iterdir() if p.is_file()}
        user.SendMessageW(field(frame, prefix + "311"), 12, 0, c.c_wchar_p(prefix + "312"))
        for blocked in (readonly(path), lock(path, 1), lock(path, 3), hold_save_lock(style)):
            with blocked:
                stamp = path.stat().st_mtime_ns
                post(frame, save)
                window = dialog(frame, label + "を保存できません")
                click(window, "閉じる")
                wait_for(lambda: user.IsWindowEnabled(frame))
                # Let delayed wx log dialogs run before checking for a second modal.
                time.sleep(.3)
                assert user.IsWindowEnabled(frame)
                field(frame, prefix + "312")
                assert path.stat().st_mtime_ns == stamp
                assert {p: p.read_bytes() for p in style.iterdir() if p.is_file()} == before
                assert history() == previous
        user.PostMessageW(frame, 16, 0, 0)
        click(dialog(frame, "未保存の変更"), "キャンセル")
        wait_for(lambda: user.IsWindowEnabled(frame))
        command(frame, 0, save)
        result = json.loads(path.read_bytes())
        assert (result["version"] == "試作312" if kind == "voice" else result["pitch"]["baseHz"] == 312)
        assert collision.read_bytes() == b"unrelated"
        assert {p for p in style.iterdir() if p.is_file()} == set(before)
        saved = history()
        assert previous.items() <= saved.items()
        assert [saved[p] for p in saved.keys() - previous.keys()] == ([original] if backups else [])
    print("PASS", kind, "backups", backups, "read-only, write/replace locks, timeout, single error, cleanup, retry", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraSaveFailure-") as tmp:
        base = Path(tmp) / "保存 テスト"
        with zipfile.ZipFile(sys.argv[1]) as archive:
            archive.extractall(base)
        for kind, label in (("voice", "声"), ("prosody", "韻律")):
            for backups in (True, False):
                check(base / "NesoraFuru", kind, label, backups)
