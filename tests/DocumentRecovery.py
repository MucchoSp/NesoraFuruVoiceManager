"""Windows regression tests for recovery without opening or overwriting the original."""
from contextlib import contextmanager
import ctypes as c
from ctypes import wintypes as w
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import zipfile

from DocumentSaveConflict import folder_field, ready
from LicenseViewer import children, read_text
from MakerBackups import click, dialog, post, post_button, wait_for
from Preferences import callback, command, enabled, field, launch, user
from SettingsSaveFailure import lock


@contextmanager
def failed_open(root, kind, label, path):
    manifest = json.loads((root / "packages" / (kind + "-maker.json")).read_bytes())
    exe = root / next(f["path"] for f in manifest["files"] if f["path"].endswith(".exe"))
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = subprocess.SW_HIDE
    temp = str(root.parent)
    proc = subprocess.Popen([exe, path], startupinfo=startup, cwd=root,
                            env=dict(os.environ, LOCALAPPDATA=temp, TEMP=temp, TMP=temp))

    def window(suffix):
        hits = []

        @callback
        def visit(handle, _):
            hwnd = w.HWND(handle)
            pid = w.DWORD()
            user.GetWindowThreadProcessId(hwnd, c.byref(pid))
            if pid.value == proc.pid and user.IsWindowEnabled(hwnd):
                title = c.create_unicode_buffer(256)
                user.GetWindowTextW(hwnd, title, len(title))
                if title.value.endswith(suffix):
                    hits.append(hwnd)
            return True

        user.EnumWindows(visit, 0)
        return hits and hits[0]

    try:
        err = wait_for(lambda: window(label + "を読み込めません"))
        user.SendMessageW(err, 0, 0, 0)
        click(err, "閉じる")
        wait_for(lambda: not user.IsWindow(err))
        frame = wait_for(lambda: window(label + "制作器"))
        ready(frame)
        yield frame
        user.PostMessageW(frame, 16, 0, 0)
        assert proc.wait(timeout=8) == 0
    finally:
        if proc.poll() is None:
            proc.terminate()
            proc.wait(timeout=5)


def pick(frame, title, dest, voice):
    picker = dialog(frame, title)
    time.sleep(.45)
    if voice:
        edit = wait_for(lambda: folder_field(picker))
        dest = dest.parent
        # Choosing the already open directory does not trigger navigation.
        if any(read_text(h).endswith(str(dest)) for h in children(picker, "ToolbarWindow32")):
            user.PostMessageW(picker, 0x111, 1, 0)
            return
    else:
        edit, = [h for h in children(picker, "Edit") if user.GetDlgCtrlID(h) == 1001]
    user.SendMessageW(edit, 12, 0, c.c_wchar_p(str(dest)))
    field(picker, str(dest))
    user.PostMessageW(picker, 0x111, 1, 0)
    if voice:
        def navigated():
            text = c.create_unicode_buffer(260)
            user.SendMessageW(edit, 13, len(text), c.byref(text))
            return text.value == dest.name or not user.IsWindow(picker)

        wait_for(navigated)
        if user.IsWindow(picker):
            user.PostMessageW(picker, 0x111, 1, 0)


def check_preset(frame, root):
    folder = root / "プリセット試験"
    folder.mkdir()
    path = folder / "調整.nesorapreset"
    preset = dict(format="NesoraFuruVoiceMaker.AbstractPreset", version=1, positions={})
    future = json.dumps(dict(preset, version=99)).encode()
    valid = json.dumps(preset).encode()
    command(frame, user.GetMenuItemCount(w.HANDLE(user.GetMenu(frame))) - 2, "抽象編集を開く")

    def choose():
        # BM_CLICK can be ignored by an inactive native picker owner.
        user.GetParent.restype = w.HWND
        button = field(frame, "プリセットを保存…")
        assert user.IsWindowEnabled(button)
        assert user.PostMessageW(w.HWND(user.GetParent(button)), 0x111, user.GetDlgCtrlID(button) & 65535, button)
        pick(frame, "調整プリセットを保存", path, False)

    path.write_bytes(future)
    choose()
    click(dialog(frame, "プリセットを上書きできません"), "閉じる")
    ready(frame)
    assert path.read_bytes() == future
    path.write_bytes(valid)
    with lock(path, 3):
        choose()
        click(dialog(frame, "上書きの確認"), "上書き")
        click(dialog(frame, "プリセットを保存できません"), "閉じる")
        ready(frame)
        assert path.read_bytes() == valid and list(folder.iterdir()) == [path]
    choose()
    click(dialog(frame, "上書きの確認"), "上書き")
    wait_for(lambda: path.read_bytes() != valid)
    ready(frame)
    assert json.loads(path.read_bytes())["version"] == 1 and list(folder.iterdir()) == [path]
    print("PASS preset future format, replacement lock and retry", flush=True)


def check(root, kind, label):
    path = root / "voices/NesoraYura/voices/default" / (kind + ".json")
    voice = kind == "voice"
    if voice:
        data = json.loads(path.read_bytes())
        data["version"] = "試作311"
    else:
        data = dict(type="rule", formatVersion=1, pitch=dict(baseHz=311))
    original = json.dumps(data, ensure_ascii=False).encode() + b"\r\n"
    path.write_bytes(original)
    store = root.parent / "Nesora/NesoraFuru/backups" / kind
    prefix = "試作" if voice else ""
    alternate = root / ("別の保存先-" + kind) / path.name
    alternate.parent.mkdir()
    future = json.dumps(dict(data, formatVersion=99, extension="future")).encode()
    alternate.write_bytes(future)
    with launch(root, kind + "-maker", label + "制作器", path) as frame:
        user.SendMessageW(field(frame, prefix + "311"), 12, 0, c.c_wchar_p(prefix + "312"))
        post(frame, "名前を付けて保存…\tCtrl+Shift+S")
        pick(frame, "名前を付けて保存 — 話し方のフォルダーを選択または作成" if voice else "名前を付けて保存",
             alternate, voice)
        click(dialog(frame, label + "を上書きできません"), "閉じる")
        ready(frame)
        field(frame, prefix + "312")
        assert alternate.read_bytes() == future and path.read_bytes() == original and not list(store.glob("*/*.json"))
        command(frame, 0, "保存\tCtrl+S")
        backup, = store.glob("*/*.json")
        assert backup.read_bytes() == original
        if voice:
            check_preset(frame, root)
    print("PASS", kind, "future save-as blocked before confirmation, draft retained", flush=True)

    # A more recent unreadable entry must not prevent selection of the valid one.
    bad = backup.with_name("backup-2099-12-31_23-59-59.999999-0000000001.json")
    bad.write_bytes(future)
    for case, damaged in (("broken", b'{"type":'), ("future", future), ("missing", None)):
        if damaged is None:
            path.unlink()
        else:
            path.write_bytes(damaged)
        dest = root / (case + "-" + kind) / path.name
        dest.parent.mkdir()
        with failed_open(root, kind, label, path) as frame:
            assert enabled(frame, 0, "バックアップ履歴…")
            if case == "missing":
                post(frame, "バックアップから復旧…")
                prompt = dialog(frame, "バックアップから復旧")
                field(prompt, str(path))
                click(prompt, "履歴を表示")
            else:
                post(frame, "バックアップ履歴…")
            history = dialog(frame, "バックアップ履歴")
            picker = "声の復元先フォルダーを選択または作成" if voice else "韻律の復元先を選択"
            if case in ("future", "missing"):
                post_button(history, "別の場所に復元…")
                pick(frame, picker, alternate if case == "future" else path, voice)
                click(dialog(frame, "バックアップを復元できません"), "閉じる")
                ready(history)
                assert alternate.read_bytes() == future
                if case == "missing":
                    assert not path.exists()
            if case == "broken":
                # A different process creates the chosen file during confirmation.
                collision = dest.parent / "競合" / path.name
                collision.parent.mkdir()
                post_button(history, "別の場所に復元…")
                pick(frame, picker, collision, voice)
                confirm = dialog(frame, "復元先の確認")
                collision.write_bytes(future)
                click(confirm, "復元")
                click(dialog(frame, "バックアップを復元できません"), "閉じる")
                ready(history)
                assert collision.read_bytes() == future
            post_button(history, "別の場所に復元…")
            pick(frame, picker, dest, voice)
            confirm = dialog(frame, "復元先の確認")
            if case == "missing":
                # The selected entry must still match the bytes shown for confirmation.
                backup.write_bytes(original + b" ")
                click(confirm, "復元")
                click(dialog(frame, "バックアップを復元できません"), "閉じる")
                ready(history)
                assert not dest.exists() and not path.exists()
                backup.write_bytes(original)
                post_button(history, "別の場所に復元…")
                pick(frame, picker, dest, voice)
                confirm = dialog(frame, "復元先の確認")
            click(confirm, "復元")
            wait_for(dest.is_file)
            ready(frame)
            assert dest.read_bytes() == original
            if voice:
                assert json.loads(dest.read_bytes())["ID"] == data["ID"]
            assert not path.exists() if damaged is None else path.read_bytes() == damaged
            assert backup.read_bytes() == original and bad.read_bytes() == future
        print("PASS", kind, case, "recovered exact bytes, source and history intact", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraRecovery-") as tmp:
        with zipfile.ZipFile(sys.argv[1]) as archive:
            archive.extractall(tmp)
        for kind, label in (("voice", "声"), ("prosody", "韻律")):
            check(Path(tmp) / "NesoraFuru", kind, label)
