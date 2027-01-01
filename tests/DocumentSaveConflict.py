"""Windows integration tests for concurrent saves in private copies of the makers."""
from contextlib import contextmanager
import ctypes as c
from ctypes import wintypes as w
import json
from pathlib import Path
import sys
import tempfile
import time
import zipfile

from MakerBackups import click, dialog, post, wait_for
from Preferences import callback, command, field, launch, menu_entry, user

SAVE = "保存\tCtrl+S"


@contextmanager
def hold_save_lock(folder):
    # Match DirectoryLock using the volume and directory ID, even before a file exists.
    kernel = c.windll.kernel32
    kernel.CreateFileW.restype = kernel.CreateMutexW.restype = w.HANDLE
    handle = w.HANDLE(kernel.CreateFileW(str(folder), 128, 7, None, 3, 0x02000000, None))
    if handle.value == w.HANDLE(-1).value:
        raise c.WinError()
    try:
        info = (w.DWORD * 13)()  # BY_HANDLE_FILE_INFORMATION
        if not kernel.GetFileInformationByHandle(handle, c.byref(info)):
            raise c.WinError()
    finally:
        kernel.CloseHandle(handle)
    name = f"Global\\NesoraFuru.DocumentSave.{info[7]}.{info[11]}.{info[12]}"
    mutex = w.HANDLE(kernel.CreateMutexW(None, False, name))
    if not mutex:
        raise c.WinError()
    try:
        assert kernel.WaitForSingleObject(mutex, 2000) == 0
        try:
            yield
        finally:
            kernel.ReleaseMutex(mutex)
    finally:
        kernel.CloseHandle(mutex)


def race(a, b):
    # Resolve both menu IDs before posting either save. Menu lookup is synchronous.
    commands = []
    for frame in (a, b):
        menu, i = menu_entry(frame, 0, SAVE)
        commands.append((frame, user.GetMenuItemID(menu, i) & 65535))
    for frame, msg in commands:
        assert user.PostMessageW(frame, 0x111, msg, 0)
    loser = wait_for(lambda: next((f for f in (a, b) if not user.IsWindowEnabled(f)), None))
    window = dialog(loser, "外部での変更")
    winner = b if loser is a else a
    user.SendMessageW(winner, 0, 0, 0)
    assert user.IsWindowEnabled(winner)
    return loser, window


def ready(frame):
    wait_for(lambda: user.IsWindowEnabled(frame))
    user.SendMessageW(frame, 0, 0, 0)


def folder_field(picker):
    found = []

    @callback
    def visit(handle, _):
        hwnd = w.HWND(handle)
        name = c.create_unicode_buffer(64)
        user.GetClassNameW(hwnd, name, len(name))
        if name.value == "Edit" and user.GetDlgCtrlID(hwnd) == 1152:
            found.append(hwnd)
        return True

    user.EnumChildWindows(picker, visit, 0)
    return found and found[0]


def prepare_voice_copy(frame, destination):
    picker = dialog(frame, "名前を付けて保存 — 話し方のフォルダーを選択または作成")
    time.sleep(.4)
    edit = wait_for(lambda: folder_field(picker))
    user.SendMessageW(edit, 12, 0, c.c_wchar_p(str(destination)))
    field(picker, str(destination))
    user.PostMessageW(picker, 0x111, 1, 0)

    def navigated():
        text = c.create_unicode_buffer(260)
        user.SendMessageW(edit, 13, len(text), c.byref(text))
        return text.value == destination.name or not user.IsWindow(picker)

    wait_for(navigated)
    return picker


def check(root, kind, title, backups, save_as):
    slot = kind + "-maker"
    config = root.parent / "Nesora/NesoraFuru"
    config.mkdir(parents=True, exist_ok=True)
    (config / (slot + ".json")).write_text(json.dumps(dict(version=1, autoBackup=backups)))
    store = config / "backups" / kind
    history = set(store.glob("*/*.json"))
    style = root / "voices/NesoraYura/voices/default"
    path = style / (kind + ".json")
    voice = kind == "voice"
    prefix = "試作" if voice else ""
    if voice:
        data = json.loads(path.read_bytes())
        data["version"] = "試作311"
    else:
        data = dict(type="rule", formatVersion=1, pitch=dict(baseHz=311))
    original = json.dumps(data, ensure_ascii=False).encode() + b"\n"
    path.write_bytes(original)
    before = set(style.iterdir())

    def value(file):
        doc = json.loads(file.read_bytes())
        return doc["version"] if voice else str(int(doc["pitch"]["baseHz"]))

    alias = style.with_name("DEFAULT") / path.name if save_as else path
    assert alias.samefile(path)
    with launch(root, slot, title, path) as a, launch(root, slot, title, alias) as b:
        for frame, number in ((a, "312"), (b, "313")):
            user.SendMessageW(field(frame, prefix + "311"), 12, 0, c.c_wchar_p(prefix + number))
            field(frame, prefix + number)
        loser, window = race(a, b)
        saved = prefix + ("313" if loser is a else "312")
        draft = prefix + ("312" if loser is a else "313")
        assert value(path) == saved
        committed = path.read_bytes()
        created = set(store.glob("*/*.json")) - history
        assert [f.read_bytes() for f in created] == ([original] if backups else [])
        click(window, "キャンセル")
        ready(loser)
        field(loser, draft)
        user.PostMessageW(loser, 16, 0, 0)
        click(dialog(loser, "未保存の変更"), "キャンセル")
        ready(loser)
        post(loser, SAVE)
        conflict = dialog(loser, "外部での変更")
        if save_as:
            click(conflict, "名前を付けて保存…")
            destination = root / ("声の別名保存" if voice else "別名の韻律.json")
            if voice:
                destination.mkdir()
                picker = prepare_voice_copy(loser, destination)
            else:
                picker = dialog(loser, "名前を付けて保存")
                time.sleep(.4)
                user.SendMessageW(field(picker, path.name), 12, 0, c.c_wchar_p(str(destination)))
                field(picker, str(destination))
            if user.IsWindow(picker):
                user.PostMessageW(picker, 0x111, 1, 0)
            copy = destination / path.name if voice else destination
            wait_for(copy.is_file)
            ready(loser)
            assert value(copy) == draft
        else:
            click(conflict, "再読み込み")
            ready(loser)
            field(loser, saved)
        assert path.read_bytes() == committed
        assert set(store.glob("*/*.json")) == history | created
        assert set(style.iterdir()) == before
    print("PASS", kind, "backup", backups, "cancel, dirty,",
          "save as" if save_as else "reload", flush=True)


def check_voice_creation(root):
    path = root / "voices/NesoraYura/voices/default/voice.json"
    original = path.read_bytes()
    data = json.loads(original)
    dest = root / "声の同時作成"
    dest.mkdir()
    copy = dest / "voice.json"
    store = root.parent / "Nesora/NesoraFuru/backups/voice"
    history = set(store.glob("*/*.json"))
    with launch(root, "voice-maker", "声制作器", path) as a, launch(root, "voice-maker", "声制作器", path) as b:
        pickers = []
        for frame, value in ((a, "試作411"), (b, "試作412")):
            user.SendMessageW(field(frame, data["version"]), 12, 0, c.c_wchar_p(value))
            post(frame, "名前を付けて保存…\tCtrl+Shift+S")
            pickers.append(prepare_voice_copy(frame, dest))
        # Hold both saves at the same still-empty destination before publishing.
        with hold_save_lock(dest):
            for picker in pickers:
                assert user.PostMessageW(picker, 0x111, 1, 0)
            wait_for(lambda: all(not user.IsWindow(picker) for picker in pickers))
            time.sleep(.25)
            assert not copy.exists()
        wait_for(copy.is_file)
        saved = json.loads(copy.read_bytes())
        assert saved["ID"] != data["ID"] and saved["version"] in ("試作411", "試作412")
        loser = b if saved["version"] == "試作411" else a
        click(dialog(loser, "保存先の変更"), "キャンセル")
        ready(loser)
        field(loser, "試作412" if loser is b else "試作411")
        assert path.read_bytes() == original and set(store.glob("*/*.json")) == history
        command(loser, 0, SAVE)
        assert json.loads(copy.read_bytes()) == saved
    print("PASS voice first save, independent ID, conflict and draft", flush=True)


def check_creation(root):
    fresh = root / "新しい話し方"
    fresh.mkdir()
    (fresh / "voice.json").write_bytes((root / "voices/NesoraYura/voices/default/voice.json").read_bytes())
    store = root.parent / "Nesora/NesoraFuru/backups/prosody"
    history = set(store.glob("*/*.json"))
    with launch(root, "prosody-maker", "韻律制作器", fresh) as a, \
            launch(root, "prosody-maker", "韻律制作器", fresh) as b:
        loser, window = race(a, b)
        json.loads((fresh / "prosody.json").read_bytes())
        click(window, "再読み込み")
        ready(loser)
        assert set(store.glob("*/*.json")) == history
    print("PASS prosody first save", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraConflict-") as tmp:
        with zipfile.ZipFile(sys.argv[1]) as archive:
            archive.extractall(tmp)
        root = Path(tmp) / "NesoraFuru"
        for kind, title in (("voice", "声制作器"), ("prosody", "韻律制作器")):
            check(root, kind, title, True, False)
            check(root, kind, title, False, False)
            check(root, kind, title, True, True)
        check_voice_creation(root)
        check_creation(root)
