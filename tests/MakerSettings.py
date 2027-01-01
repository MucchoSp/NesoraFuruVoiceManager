"""Exercise preview diagnostics and per-maker preferences in a throwaway full ZIP."""
import ctypes as c
from ctypes import wintypes as w
import json
from pathlib import Path
import sys
import tempfile
import zipfile

from Preferences import user, callback, launch, field, command, menu_entry, bounds
from MakerBackups import click, dialog, wait_for


def status(frame):
    labels = []

    @callback
    def visit(h, _):
        text = c.create_unicode_buffer(300)
        user.GetWindowTextW(w.HWND(h), text, len(text))
        if text.value.startswith(("ファイル確認済み", "要確認")):
            labels.append(text.value)
        return True

    user.EnumChildWindows(frame, visit, 0)
    return labels and labels[0]


def check_link(root):
    # Use only a custom dictionary. Both makers should resolve the same engine
    # but only the prosody editor is configured to use this dictionary.
    custom = root / "試聴用の辞書"
    (root / "dictionaries/open_jtalk_dic_utf_8-1.11").rename(custom)
    prefs = root.parent / "Nesora/NesoraFuru/prosody-maker.json"
    prefs.write_text(json.dumps(dict(version=1, dictionary=str(custom))), encoding="utf8")
    style = root / "voices/Nesora Furu/voices/default"
    with launch(root, "voice-maker", "声制作器", style) as voice, \
         launch(root, "prosody-maker", "韻律制作器", style) as prosody:
        wait_for(lambda: "韻律 連携中" in (status(voice) or ""))
        wait_for(lambda: "声 連携中" in (status(prosody) or ""))
        assert "辞書 不足" in status(voice) and "辞書 あり" in status(prosody)
        def loaded():
            try:
                return field(prosody, "直近の本体　0-4.0.6.0")
            except AssertionError:
                return False
        wait_for(loaded)
        # Both the recommended and minimum versions use the same string here.
        # Change both, then undo the edits without saving the test voice.
        fields = []
        @callback
        def visit(h, _):
            name = c.create_unicode_buffer(64)
            user.GetClassNameW(w.HWND(h), name, 64)
            if name.value == "Edit":
                user.SendMessageW(w.HWND(h), 13, 64, c.byref(name))
                if name.value == "0-4.0.4.0":
                    fields.append(w.HWND(h))
            return True
        user.EnumChildWindows(voice, visit, 0)
        assert len(fields) == 2
        for edit in fields:
            user.SendMessageW(edit, 12, 0, c.c_wchar_p("0-4.99.0.0"))
        for frame in (voice, prosody):
            wait_for(lambda: "対応本体なし" in (status(frame) or ""))
        for edit in fields:
            user.SendMessageW(edit, 12, 0, c.c_wchar_p("0-4.0.4.0"))
        for frame in (voice, prosody):
            wait_for(lambda: "本体候補 0-4.0.6.0" in (status(frame) or ""))
    print("PASS paired changes, minimum engine, custom dictionary and loaded version", flush=True)


def settings(frame):
    menu, index = menu_entry(frame, 3, "制作器の設定…")
    user.PostMessageW(frame, 0x111, user.GetMenuItemID(menu, index) & 65535, 0)
    return dialog(frame, "制作器の設定")


def finish(frame, window, label="適用"):
    click(window, label)
    wait_for(lambda: user.IsWindowEnabled(frame))
    user.SendMessageW(frame, 0, 0, 0)


def check(root, kind, title):
    config = root.parent / "Nesora/NesoraFuru"
    slot = kind + "-maker"
    prefs = config / (slot + ".json")
    config.mkdir(parents=True, exist_ok=True)
    voice = kind == "voice"
    path = root / "voices/Nesora Furu/voices/default" / (kind + ".json")
    if not voice:
        path.write_bytes(b'{"formatVersion":1,"type":"rule","pitch":{"baseHz":311}}')
    original = path.read_bytes()
    label = "保存前に自動バックアップを作成する"
    value = json.loads(original)["version"] if voice else "311"
    versions = config / "backups" / kind
    with launch(root, slot, title, path) as frame:
        line = wait_for(lambda: status(frame))
        assert "本体候補 0-4.0.6.0" in line and "辞書 あり" in line, line
        click(frame, "試聴環境…")
        info = dialog(frame, "試聴環境")
        field(info, "ボイスマネージャーを開く")
        finish(frame, info, "キャンセル")
        opts = settings(frame)
        click(opts, label)
        finish(frame, opts, "キャンセル")
        opts = settings(frame)
        assert user.SendMessageW(field(opts, label), 0xf0, 0, 0) == 1
        user.SendMessageW(field(opts, "10"), 12, 0, c.c_wchar_p("2"))
        click(opts, "試聴文を次回も使う")
        click(opts, "ウィンドウの位置とサイズを記憶する")
        finish(frame, opts)
        data = json.loads(prefs.read_bytes())
        assert data["backupGenerations"] == 2 and data["rememberText"] and "window" not in data, data
        assert Path(data["recent"][0]) == path
        edit = field(frame, value)
        for n in range(312, 316):
            user.SendMessageW(edit, 12, 0, c.c_wchar_p(str(n)))
            command(frame, 0, "保存\tCtrl+S")
        copies = sorted(versions.glob("*/*.json"))
        assert len(copies) == 2
        opts = settings(frame)
        click(opts, label)
        click(opts, "履歴を消去")
        finish(frame, opts)
        user.SendMessageW(edit, 12, 0, c.c_wchar_p("316"))
        command(frame, 0, "保存\tCtrl+S")
        assert sorted(versions.glob("*/*.json")) == copies
    data = json.loads(prefs.read_bytes())
    assert not data["autoBackup"] and not data["rememberWindow"] and "window" not in data
    before = path.read_bytes()
    other = root / "voices/NesoraYura/voices/default" / path.name
    other.write_bytes(original)
    with launch(root, slot, title, other) as frame:
        menu, pos = menu_entry(frame, 0, "最近使用したファイル")
        submenu = w.HANDLE(user.GetSubMenu(menu, pos))
        assert user.GetMenuItemCount(submenu) == 2
        user.SendMessageW(frame, 0x111, user.GetMenuItemID(submenu, 1) & 65535, 0)
        field(frame, "316")
        opts = settings(frame)
        assert user.SendMessageW(field(opts, label), 0xf0, 0, 0) == 0
        click(opts, "最近使用したファイルを記憶する（最大9件）")
        finish(frame, opts)
        data = json.loads(prefs.read_bytes())
        assert not data["rememberRecent"] and "recent" not in data
        user.MoveWindow(frame, 30, 40, 640, 520, True)
        old = bounds(frame)
        opts = settings(frame)
        click(opts, "ウィンドウ位置をリセット")
        finish(frame, opts)
        wait_for(lambda: old != bounds(frame))
        edit = field(frame, "316")
        user.SendMessageW(edit, 12, 0, c.c_wchar_p("330"))
        opts = settings(frame)
        click(opts, "設定を初期化…")
        finish(frame, dialog(frame, "設定の初期化"), "初期化")
        field(frame, "330")
        command(frame, 1, "元に戻す\tCtrl+Z")
        field(frame, "316")
    data = json.loads(prefs.read_bytes())
    assert data["autoBackup"] and data["backupGenerations"] == 10 and "window" in data
    assert data["rememberRecent"] and not data["rememberText"] and "normalText" not in data
    assert not data.get("recent") and path.read_bytes() == before and sorted(versions.glob("*/*.json")) == copies
    print("PASS", slot, "status, dialog, retention, off, persistence, recent, reset", flush=True)

    dictionary = root / "dictionaries/open_jtalk_dic_utf_8-1.11/sys.dic"
    dll = next((root / "nesora").glob("*/NesoraFuruLib.dll"))
    for source in (dictionary, dll):
        source.rename(source.with_suffix(".disabled"))
    try:
        with launch(root, slot, title, path) as frame:
            line = wait_for(lambda: status(frame))
            assert "対応本体なし" in line and "辞書 不足" in line, line
            user.SendMessageW(field(frame, "316"), 12, 0, c.c_wchar_p("317"))
            command(frame, 0, "保存\tCtrl+S")
            assert path.read_bytes() != before
    finally:
        for source in (dictionary, dll):
            source.with_suffix(".disabled").rename(source)
    print("PASS", slot, "missing DLL and dictionary do not prevent saving", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraSettings-") as tmp:
        with zipfile.ZipFile(sys.argv[1]) as bundle:
            bundle.extractall(tmp)
        for args in (("voice", "声制作器"), ("prosody", "韻律制作器")):
            check(Path(tmp) / "NesoraFuru", *args)
        check_link(Path(tmp) / "NesoraFuru")
