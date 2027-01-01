"""Windows UI regression tests for a local full ZIP. Use private copies and user settings."""
import argparse
import ctypes as c
from ctypes import wintypes as w
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
import zipfile
from contextlib import contextmanager

user = c.windll.user32
user.GetMenu.restype = user.GetSubMenu.restype = w.HANDLE
user.SetProcessDPIAware()
callback = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)


def find_frame(proc, title):
    found = []

    @callback
    def visit(handle, _):
        pid = w.DWORD()
        user.GetWindowThreadProcessId(w.HWND(handle), c.byref(pid))
        if pid.value == proc.pid:
            text = c.create_unicode_buffer(250)
            user.GetWindowTextW(w.HWND(handle), text, len(text))
            if text.value.endswith(title) and (title == "ボイスマネージャー" or " — " in text.value):
                found.append(w.HWND(handle))
        return True

    for _ in range(100):
        assert proc.poll() is None, (title, proc.returncode)
        user.EnumWindows(visit, 0)
        if found:
            user.SendMessageW(found[0], 0, 0, 0)
            time.sleep(.25)
            return found[0]
        time.sleep(.08)
    raise TimeoutError(title)


@contextmanager
def launch(root, slot, title, document):
    manifest = json.loads((root / "packages" / (slot + ".json")).read_bytes())
    exe = root / next(f["path"] for f in manifest["files"] if f["path"].endswith(".exe"))
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = subprocess.SW_HIDE
    temp = str(root.parent)
    proc = subprocess.Popen([exe] + ([document] if document else []), startupinfo=startup, cwd=root,
                            env=dict(os.environ, LOCALAPPDATA=temp, TEMP=temp, TMP=temp))
    try:
        frame = find_frame(proc, title)
        yield frame
        user.PostMessageW(frame, 16, 0, 0)
        assert proc.wait(timeout=8) == 0
    finally:
        if proc.poll() is None:
            proc.terminate()
            proc.wait(timeout=5)


def menu_entry(frame, menu_index, label):
    menu = w.HANDLE(user.GetSubMenu(w.HANDLE(user.GetMenu(frame)), menu_index))
    user.SendMessageW(frame, 0x117, menu, menu_index)
    for i in range(user.GetMenuItemCount(menu)):
        buf = c.create_unicode_buffer(100)
        user.GetMenuStringW(menu, i, buf, len(buf), 0x400)
        if buf.value == label:
            return menu, i
    raise ValueError(label)


def command(frame, menu_index, label):
    menu, i = menu_entry(frame, menu_index, label)
    user.SendMessageW(frame, 0x111, user.GetMenuItemID(menu, i) & 65535, 0)


def enabled(frame, menu_index, label):
    menu, i = menu_entry(frame, menu_index, label)
    return not (user.GetMenuState(menu, i, 0x400) & 3)


def field(frame, value):
    found = []

    @callback
    def visit(h, _):
        text = c.create_unicode_buffer(150)
        user.SendMessageW(w.HWND(h), 13, len(text), c.byref(text))
        if text.value == value:
            found.append(w.HWND(h))
        return True

    user.EnumChildWindows(frame, visit, 0)
    assert found, value
    return found[0]


def bounds(frame):
    r = w.RECT()
    assert user.GetWindowRect(frame, c.byref(r))
    return r.left, r.top, r.right - r.left, r.bottom - r.top


def check_character_search(frame, root):
    # wxSearchCtrl wraps a single-line Edit. The preview uses a multiline RichEdit.
    command(frame, 0, "キャラクターを検索\tCtrl+F")
    inputs = []
    modes = []

    @callback
    def find_edit(hwnd, _):
        name = c.create_unicode_buffer(64)
        handle = w.HWND(hwnd)
        user.GetClassNameW(handle, name, len(name))
        if name.value == "Edit" and not user.GetWindowLongW(handle, -16) & 0x800:
            inputs.append(handle)
        if name.value == "ComboBox":
            modes.append(handle)
        return True

    user.EnumChildWindows(frame, find_edit, 0)
    assert len(inputs) == 1

    def search(text):
        user.SendMessageW(inputs[0], 12, 0, c.c_wchar_p(text))

    search("該当しない名前")
    assert enabled(frame, 0, "voices フォルダーを開く")
    assert not enabled(frame, 1, "キャラクターフォルダーを開く")
    assert not enabled(frame, 2, "話し方フォルダーのパスをコピー")
    assert not enabled(frame, 1, "キャラクターIDをコピー")
    assert not enabled(frame, 2, "声のIDをコピー")
    for button in ("声制作器で開く", "韻律制作器で開く", "詳細…", "編集…", "読み上げ", "停止"):
        assert not user.IsWindowEnabled(field(frame, button)), button
    search("音諳詞音")
    field(frame, "音諳 詞音")
    search("ネソラ　ユラ")
    field(frame, "音諳 ゆら")
    field(frame, "ねそら ゆら")
    assert enabled(frame, 1, "キャラクターフォルダーのパスをコピー")
    assert enabled(frame, 2, "話し方フォルダーを開く")
    assert enabled(frame, 1, "キャラクターIDをコピー")
    assert enabled(frame, 2, "声のIDをコピー")
    assert not enabled(frame, 1, "削除したキャラクターの退避先を開く")
    assert not enabled(frame, 2, "削除した話し方の退避先を開く")
    sample = field(frame, "こんにちは。音諳ゆらです。")
    assert user.IsWindowEnabled(field(frame, "読み上げ"))
    user.SendMessageW(sample, 12, 0, c.c_wchar_p("   "))
    assert not user.IsWindowEnabled(field(frame, "読み上げ"))
    user.SendMessageW(field(frame, "試聴文に戻す"), 0xf5, 0, 0)
    field(frame, "こんにちは。音諳ゆらです。")
    assert user.IsWindowEnabled(field(frame, "読み上げ"))
    assert user.IsWindowEnabled(field(frame, "詳細…"))
    assert len(modes) == 1
    user.SendMessageW(sample, 12, 0, c.c_wchar_p("個人用の試聴文"))
    user.SendMessageW(modes[0], 0x100, 40, 1)  # Down to AquesTalk
    user.SendMessageW(sample, 12, 0, c.c_wchar_p("テ'スト"))
    command(frame, 0, "再読み込み\tCtrl+R")
    field(frame, "音諳 ゆら")
    field(frame, "テ'スト")
    user.SendMessageW(modes[0], 0x100, 38, 1)  # Up to normal text
    field(frame, "個人用の試聴文")

    # Simulate external changes in the private bundle copy.
    voice = root / "voices/NesoraYura/voices/default/voice.json"
    original = voice.read_bytes()
    data = json.loads(original)
    data["sampleText"]["text"] = "更新された試聴文"
    voice.write_text(json.dumps(data), encoding="utf8")
    user.SendMessageW(field(frame, "再読み込み"), 0xf5, 0, 0)
    field(frame, "個人用の試聴文")
    user.SendMessageW(field(frame, "試聴文に戻す"), 0xf5, 0, 0)
    field(frame, "更新された試聴文")
    user.SendMessageW(sample, 12, 0, c.c_wchar_p("個人用の試聴文"))
    del data["ID"]
    voice.write_text(json.dumps(data), encoding="utf8")
    command(frame, 0, "再読み込み\tCtrl+R")
    assert not enabled(frame, 2, "声のIDをコピー")
    field(frame, "更新された試聴文")
    voice.write_bytes(original)
    command(frame, 0, "再読み込み\tCtrl+R")
    field(frame, "こんにちは。音諳ゆらです。")
    print("PASS ID availability, both drafts, new samples and replaced voice", flush=True)
    print("PASS empty result, name, reading and filtered reload", flush=True)


def check(root, config, slot, title, doc):
    path = config / (slot + ".json")
    path.write_text("{broken", encoding="utf8")
    with launch(root, slot, title, doc) as frame:
        assert user.MoveWindow(frame, 41, 52, 730, 545, True)
        normal = bounds(frame)
        if doc:
            user.SendMessageW(field(frame, "こんにちは。音諳です。"), 12, 0, c.c_wchar_p("個人用の試聴文"))
        else:
            check_character_search(frame, root)
            assert not enabled(frame, 3, "選択したパッケージのフォルダーを開く")
            command(frame, 3, "アプリケーション一覧を表示")
            assert not enabled(frame, 1, "キャラクターフォルダーを開く")
            assert not enabled(frame, 1, "キャラクターIDをコピー")
            assert not enabled(frame, 2, "声のIDをコピー")
            assert enabled(frame, 3, "選択したパッケージのフォルダーを開く")
            assert not enabled(frame, 3, "バックアップフォルダーを開く")
            command(frame, 3, "本体一覧を表示")
            assert enabled(frame, 3, "選択したパッケージのフォルダーのパスをコピー")
            print("PASS folder commands by current tab and search selection", flush=True)
    data = json.loads(path.read_bytes())
    assert data["version"] == 1 and not data["window"]["maximized"]
    assert "個人用" not in str(data)
    if doc:
        data.update(tab=1, link=False, rememberText=True, aques=True, normalText="テストです。", aquesText="テ'スト")
    else:
        assert data["tab"] == 2
        ch = root / "voices" / "NesoraYura"
        assert data["characterId"] == json.loads((ch / "profile.json").read_bytes())["ID"]
        assert data["voiceId"] == json.loads((ch / "voices/default/voice.json").read_bytes())["ID"]
        assert "ユラ" not in str(data)
    if slot == "prosody-maker":
        data.update(manualAdjust=True, adjust=True, dictionary=str(config), phone="s")
    if slot == "voice-maker":
        data["editorTab"] = 1
    path.write_text(json.dumps(data), encoding="utf8")
    with launch(root, slot, title, doc) as frame:
        assert bounds(frame) == normal, (bounds(frame), normal)
        if doc:
            field(frame, "テ'スト")
            command(frame, 2, "通常文")
            user.SendMessageW(field(frame, "テストです。"), 12, 0, c.c_wchar_p("再起動テスト。"))
    saved = json.loads(path.read_bytes())
    assert saved["tab"] == data["tab"]
    if slot == "prosody-maker":
        assert saved["manualAdjust"] and saved["adjust"] and "dictionary" not in saved
        assert saved["phone"] == "s"
    if slot == "voice-maker":
        assert saved["editorTab"] == 1
    if doc:
        assert not saved["link"] and not saved["aques"] and saved["normalText"] == "再起動テスト。"
        assert saved["aquesText"] == "テ'スト"
    else:
        assert saved["characterId"] == data["characterId"] and saved["voiceId"] == data["voiceId"]
    saved["window"].update(x=-50000, y=-50000, width=30000, height=30000)
    saved.update(tab=999, directory="?:/missing")
    path.write_text(json.dumps(saved), encoding="utf8")
    with launch(root, slot, title, doc) as frame:
        x, y, width, height = bounds(frame)
        area = w.RECT()
        assert user.SystemParametersInfoW(48, 0, c.byref(area), 0)
        assert area.left <= x < x + width <= area.right, (x, width, area.right)
        assert area.top <= y < y + height <= area.bottom, (y, height, area.bottom)
        if doc:
            field(frame, "再起動テスト。")
            command(frame, 2, "試聴文を次回も使う")
    saved = json.loads(path.read_bytes())
    assert saved["tab"] == 0 and "normalText" not in saved and "aquesText" not in saved
    print("PASS", slot, normal, "reopen, settings, invalid JSON and offscreen recovery", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("bundle", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="NesoraUI-") as tmp:
        with zipfile.ZipFile(args.bundle) as z:
            z.extractall(tmp)
        root = Path(tmp) / "NesoraFuru"
        config = Path(tmp) / "Nesora/NesoraFuru"
        config.mkdir(parents=True)
        style = root / "voices/Nesora Furu/voices/default"
        check(root, config, "manager", "ボイスマネージャー", None)
        check(root, config, "voice-maker", "声制作器", style)
        check(root, config, "prosody-maker", "韻律制作器", style / "prosody.json")
