"""Windows integration check for the two makers in a private copy of the full ZIP."""
import ctypes as c
from ctypes import wintypes as w
import json
from pathlib import Path
import sys
import tempfile
import time
import zipfile

from Preferences import user, callback, launch, field, command, menu_entry


def wait_for(predicate):
    for _ in range(120):
        result = predicate()
        if result:
            return result
        time.sleep(.05)
    raise TimeoutError(predicate)


def dialog(frame, title):
    found = []
    pid = w.DWORD()
    user.GetWindowThreadProcessId(frame, c.byref(pid))

    @callback
    def visit(handle, _):
        other = w.DWORD()
        user.GetWindowThreadProcessId(w.HWND(handle), c.byref(other))
        if pid.value == other.value:
            text = c.create_unicode_buffer(128)
            user.GetWindowTextW(w.HWND(handle), text, len(text))
            if text.value == title and user.IsWindowEnabled(w.HWND(handle)):
                found.append(w.HWND(handle))
        return True

    def find():
        user.EnumWindows(visit, 0)
        return found and found[0]

    result = wait_for(find)
    user.SendMessageW(result, 0, 0, 0)
    return result


def click(window, label):
    control = field(window, label)
    assert user.IsWindowEnabled(control), label
    user.PostMessageW(control, 0xf5, 0, 0)


def post_button(window, label):
    # Use BN_CLICKED for push buttons on inactive windows after a modal dialog.
    # Checkboxes must still be toggled through their control or menu.
    button = field(window, label)
    assert user.IsWindowEnabled(window) and user.IsWindowEnabled(button), label
    user.GetParent.restype = w.HWND
    parent = w.HWND(user.GetParent(button))
    assert user.PostMessageW(parent, 0x111, user.GetDlgCtrlID(button) & 65535, button)


def post(frame, label):
    menu, pos = menu_entry(frame, 0, label)
    user.PostMessageW(frame, 0x111, user.GetMenuItemID(menu, pos) & 65535, 0)


def check(root, kind, title):
    style = root / "voices/NesoraYura/voices/default"
    path = style / (kind + ".json")
    voice = kind == "voice"
    data = json.loads(path.read_bytes()) if voice else dict(type="rule", formatVersion=1, pitch=dict(baseHz=311))
    if voice:
        data["version"] = "試作311"
    path.write_bytes(json.dumps(data, ensure_ascii=False).encode("utf-8") + b"\r\n")
    store = root.parent / "Nesora/NesoraFuru/backups" / kind
    history = lambda: sorted(store.glob("*/*.json"))
    save = "保存\tCtrl+S"
    if not voice:
        fresh = root / "新しい話し方"
        fresh.mkdir()
        (fresh / "voice.json").write_bytes((style / "voice.json").read_bytes())
        with launch(root, "prosody-maker", title, fresh) as frame:
            command(frame, 0, save)
            assert (fresh / "prosody.json").is_file() and not history()
    with launch(root, kind + "-maker", title, path) as frame:
        def open_history():
            post(frame, "バックアップ履歴…")
            return dialog(frame, "バックアップ履歴")

        def ready():
            wait_for(lambda: user.IsWindowEnabled(frame))
            user.SendMessageW(frame, 0, 0, 0)

        first = path.read_bytes()
        command(frame, 0, save)
        assert not history() and path.read_bytes() == first
        window = open_history()
        assert not user.IsWindowEnabled(field(window, "復元"))
        click(window, "閉じる")
        ready()
        edit = field(frame, "試作311" if voice else "311")
        # Fail backup creation by putting a regular file in the directory's place.
        store.parent.mkdir(parents=True, exist_ok=True)
        store.write_bytes(b"blocked")
        user.SendMessageW(edit, 12, 0, c.c_wchar_p("試作312" if voice else "312"))
        post(frame, save)
        click(dialog(frame, ("声" if voice else "韻律") + "を保存できません"), "閉じる")
        ready()
        assert path.read_bytes() == first
        store.unlink()
        path.write_bytes(first + b" ")
        post(frame, save)
        click(dialog(frame, "外部での変更"), "キャンセル")
        ready()
        assert not history() and path.read_bytes() == first + b" "
        path.write_bytes(first)
        print("PASS", kind, "backup failure and external changes", flush=True)
        versions = []
        for n in range(312, 324):
            versions.append(path.read_bytes())
            value = ("試作" if voice else "") + str(n)
            user.SendMessageW(edit, 12, 0, c.c_wchar_p(value))
            command(frame, 0, save)
            assert [f.read_bytes() for f in history()] == versions[-10:]
            current = json.loads(path.read_bytes())
            if voice:
                assert current["version"] == value and current["ID"] == data["ID"]
            else:
                assert current["pitch"]["baseHz"] == n
        latest = path.read_bytes()
        command(frame, 0, save)
        assert [f.read_bytes() for f in history()] == versions[-10:]
        click(open_history(), "復元")
        ready()
        field(frame, "試作322" if voice else "322")
        assert path.read_bytes() == latest
        window = open_history()
        click(window, "復元")
        click(dialog(frame, "未保存の変更"), "キャンセル")
        wait_for(lambda: user.IsWindowEnabled(window))
        click(window, "閉じる")
        ready()
        command(frame, 1, "元に戻す\tCtrl+Z")
        field(frame, "試作323" if voice else "323")
        command(frame, 1, "やり直す\tCtrl+Y")
        command(frame, 0, save)
        assert json.loads(path.read_bytes()) == json.loads(versions[-1])
        assert history()[-1].read_bytes() == latest
        window = open_history()
        click(window, "削除…")
        click(dialog(frame, "バックアップの削除"), "削除")
        wait_for(lambda: len(history()) == 9)
        click(window, "閉じる")
        ready()
        history()[-1].write_bytes(b"{")
        window = open_history()
        assert not user.IsWindowEnabled(field(window, "復元"))
        click(window, "閉じる")
        ready()
        assert json.loads(path.read_bytes()) == json.loads(versions[-1])
        print("PASS", kind, "unchanged, rotation, restore, cancel, undo/redo, save, deletion and invalid history", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraBackup-") as tmp:
        with zipfile.ZipFile(sys.argv[1]) as bundle:
            bundle.extractall(tmp)
        for args in (("voice", "声制作器"), ("prosody", "韻律制作器")):
            check(Path(tmp) / "NesoraFuru", *args)
