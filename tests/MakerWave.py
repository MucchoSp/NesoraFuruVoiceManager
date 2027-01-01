"""Windows integration test. Uses the full ZIP in a private folder and a playback device."""
import ctypes as c
from ctypes import wintypes as w
import json
from pathlib import Path
import sys
import tempfile
import time
import wave
import zipfile

from MakerBackups import click, dialog, wait_for
from MakerSettings import status
from Preferences import callback, command, enabled, field, launch, menu_entry, user

button = "WAV書き出し…"
menu_label = button + "\tCtrl+Shift+E"


def set_text(control, text):
    user.SendMessageW(control, 12, 0, c.c_wchar_p(str(text)))


def filename_edit(window):
    matches = []

    @callback
    def visit(h, _):
        name = c.create_unicode_buffer(260)
        user.GetClassNameW(w.HWND(h), name, len(name))
        if name.value == "Edit":
            user.SendMessageW(w.HWND(h), 13, len(name), c.byref(name))
            if name.value.startswith("試聴_"):
                matches.append(w.HWND(h))
        return True

    user.EnumChildWindows(window, visit, 0)
    return matches and matches[0]


def export(frame, source, target, overwrite=None):
    assert enabled(frame, 2, menu_label)
    if overwrite is None:
        click(frame, button)
    else:
        menu, index = menu_entry(frame, 2, menu_label)
        user.PostMessageW(frame, 0x111, user.GetMenuItemID(menu, index) & 65535, 0)
    picker = dialog(frame, "試聴音声のWAV書き出し — " + source)
    edit = wait_for(lambda: filename_edit(picker))
    time.sleep(.25)
    set_text(edit, target)
    user.PostMessageW(picker, 0x111, 1, 0)
    if overwrite is not None:
        confirm = dialog(frame, "上書きの確認")
        field(confirm, "「" + target.name + "」を上書きしますか？")
        click(confirm, "上書き" if overwrite else "キャンセル")
    wait_for(lambda: not user.IsWindow(frame) or user.IsWindowEnabled(frame))
    assert user.IsWindow(frame), "Maker closed before export completed"
    # The owner can be enabled before the modal callback finishes saving.
    time.sleep(.25)
    user.SendMessageW(frame, 0, 0, 0)
    assert user.IsWindow(frame), "Maker stopped during export. Check the security log before retesting."
    assert not list(target.parent.glob("*.tmp")), "Unexpected unfinished export"


def preview(frame, action, stop):
    # The worker returns PCM in memory. Only an explicit export creates a WAV.
    save = field(frame, button)
    play = field(frame, action)
    halt = field(frame, "停止")
    user.SendMessageW(play, 0xf5, 0, 0)
    wait_for(lambda: user.IsWindowEnabled(save) and user.IsWindowEnabled(halt))
    if stop:
        user.SendMessageW(halt, 0xf5, 0, 0)
    wait_for(lambda: not user.IsWindowEnabled(halt))


def check(frame, kind, tmp):
    voice = kind == "voice"
    what = "声" if voice else "韻律"
    assert not enabled(frame, 2, menu_label) and not user.IsWindowEnabled(field(frame, button))
    text = field(frame, "こんにちは。音諳です。")
    set_text(text, "こんにちは。")
    if voice:
        edit = field(frame, "有声音の平均音程を基本周波数に合わせる")
        user.SendMessageW(edit, 0xf5, 0, 0)
    else:
        edit = field(frame, "311")
        set_text(edit, "213")
    time.sleep(.65)
    assert not enabled(frame, 2, menu_label)
    assert user.IsWindowEnabled(field(frame, "保存時の設定で読み上げ"))
    preview(frame, "読み上げ", True)
    set_text(text, "違う試聴文です。")
    time.sleep(.6)
    tag = "現在の" + what + "・制作器連携"
    out = tmp / "出力" / (what + "の音声.wav")
    export(frame, tag, out.with_suffix(""))
    wait_for(out.exists)
    raw = out.read_bytes()
    with wave.open(str(out)) as audio:
        assert (audio.getframerate(), audio.getsampwidth(), audio.getnchannels()) == (48000, 2, 1)
        assert any(audio.readframes(audio.getnframes()))
    print("PASS", kind, "linked, unsaved, stopped, original bytes, PCM and extension", flush=True)
    # Cancelling a new synthesis and then failing another must both preserve
    # the previously played wave, including the source shown in the dialog.
    set_text(text, "朝の公園に小さな鳥がいます。" * 3)
    user.SendMessageW(field(frame, "読み上げ"), 0xf5, 0, 0)
    halt = field(frame, "停止")
    assert user.IsWindowEnabled(halt) and not user.IsWindowEnabled(field(frame, button))
    user.SendMessageW(halt, 0xf5, 0, 0)
    assert not user.IsWindowEnabled(halt) and user.IsWindowEnabled(field(frame, button))
    set_text(text, "あ" * 350)
    click(frame, "読み上げ")
    click(dialog(frame, "音声を合成できません"), "閉じる")
    wait_for(lambda: user.IsWindowEnabled(frame))
    after_failure = tmp / "出力" / (what + "・再出力.wav")
    export(frame, tag, after_failure)
    wait_for(after_failure.exists)
    assert after_failure.read_bytes() == raw
    print("PASS", kind, "identical WAV retained across cancellation and render error", flush=True)
    set_text(text, "違う試聴文です。")
    preview(frame, "保存時の設定で読み上げ", False)
    tag = "保存時の" + what + "・制作器連携"
    export(frame, tag, out, False)
    assert out.read_bytes() == raw
    export(frame, tag, out, True)
    assert out.read_bytes() != raw
    with wave.open(str(out)) as audio:
        assert audio.getnframes() and audio.getframerate() == 48000
    assert enabled(frame, 2, menu_label)
    if voice:
        user.SendMessageW(edit, 0xf5, 0, 0)
    else:
        set_text(edit, "311")
    print("PASS", kind, "saved comparison, playback completion, overwrite cancel/confirm", flush=True)


def run(root):
    (root.parent / "出力").mkdir()
    style = root / "voices/NesoraYura/voices/default"
    path = style / "prosody.json"
    path.write_text(json.dumps(dict(formatVersion=1, type="rule", pitch=dict(baseHz=311))), encoding="utf8")
    originals = {f: f.read_bytes() for f in style.glob("*.json")}
    with launch(root, "voice-maker", "声制作器", style) as vm, \
         launch(root, "prosody-maker", "韻律制作器", style) as pm:
        wait_for(lambda: "韻律 連携中" in (status(vm) or ""))
        wait_for(lambda: "声 連携中" in (status(pm) or ""))
        check(vm, "voice", root.parent)
        check(pm, "prosody", root.parent)
        command(pm, 0, "新規作成\tCtrl+N")
        assert not enabled(pm, 2, menu_label)
        assert enabled(vm, 2, menu_label)
        wait_for(lambda: "韻律 連携中" not in (status(vm) or ""))
        command(vm, 3, "抽象編集を開く")
        preview(vm, "調整前の声を試聴", True)
        out = root.parent / "出力" / "調整前.WAV"
        export(vm, "調整前の声", out)
        wait_for(out.exists)
        with wave.open(str(out)) as audio:
            assert any(audio.readframes(audio.getnframes()))
        print("PASS standalone original voice and uppercase extension", flush=True)
    assert originals == {f: f.read_bytes() for f in style.glob("*.json")}
    print("PASS new document clears export, original documents unchanged", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraWave-") as folder:
        with zipfile.ZipFile(sys.argv[1]) as bundle:
            bundle.extractall(folder)
        run(Path(folder) / "NesoraFuru")
