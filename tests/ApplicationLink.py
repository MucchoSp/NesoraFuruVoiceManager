# SPDX-License-Identifier: MIT
"""Windows integration checks against a trusted full bundle in a private folder."""
import ctypes as c
from ctypes import wintypes as w
import json
from pathlib import Path
import sys
import tempfile
import time
import wave
from zipfile import ZipFile

from LicenseViewer import children
from MakerBackups import wait_for
from MakerSettings import status
from MakerWave import export, preview, set_text
from Preferences import callback, command, field, launch, user
from PreviewChannel import call
from PreviewLifecycle import click, kernel, wait_count, window


def compare(root, style, text, aques=False):
    scratch = root.parent / "試聴"
    scratch.mkdir(exist_ok=True)
    request = dict(folder=str(style), text=text, aques=aques)
    version, pcm = call(root / "NesoraVoiceManager.exe", request, scratch, return_pcm=True)
    voice = style / "voice.json"
    rules = json.loads((style / "prosody.json").read_bytes())
    vm = root / "applications/VoiceMaker/NesoraFuruVoiceMaker.exe"
    pm = root / "applications/ProsodyMaker/NesoraFuruProsodyMaker.exe"
    engine, sound = call(vm, dict(request, voice=voice.read_text(encoding="utf-8-sig")),
                         scratch, return_pcm=True)
    assert (engine, sound) == (version, pcm), (style, aques, "voice")
    graph, sound = call(pm, dict(request, voice=str(voice), rules=rules, adjust=True, sound=True,
                                 dictionary=str(root / "dictionaries/open_jtalk_dic_utf_8-1.11")),
                        scratch, return_pcm=True)
    info = json.loads(graph)
    assert info["engineVersion"] == version and sound == pcm, (style, aques, "prosody")
    assert len(info["f0"]) * 240 * 2 == len(pcm) and not list(scratch.iterdir())
    return pcm


def check_all(root):
    files = sorted((root / "voices").glob("*/voices/*/voice.json"))
    assert files
    for path in files:
        compare(root, path.parent, "今日は、よく晴れています。")
        compare(root, path.parent, "カ'カ？", True)
        print("PASS engine, graph length and identical PCM in 3 apps", path.parent.relative_to(root), flush=True)


def caption(frame):
    title = c.create_unicode_buffer(256)
    user.GetWindowTextW(frame, title, len(title))
    return title.value


def open_maker(manager, job, name, document):
    # Only interact with descendants of the manager started for this test.
    expected = document + " — 音諳零号機四型 " + name
    found = []
    kernel.OpenProcess.restype = w.HANDLE

    @callback
    def visit(hwnd, _):
        handle = w.HWND(hwnd)
        if caption(handle) != expected:
            return True
        pid = w.DWORD()
        user.GetWindowThreadProcessId(handle, c.byref(pid))
        process = w.HANDLE(kernel.OpenProcess(0x1000, False, pid))
        if process:
            try:
                member = w.BOOL()
                if kernel.IsProcessInJob(process, job, c.byref(member)) and member.value:
                    found.append(handle)
            finally:
                kernel.CloseHandle(process)
        return True

    def find():
        user.EnumWindows(visit, 0)
        return found and found[0]

    click(field(manager, name + "で開く"))
    frame = wait_for(find)
    user.ShowWindow(frame, 0)
    user.SendMessageW(frame, 0, 0, 0)
    return frame


def linked(vm, pm):
    wait_for(lambda: "韻律 連携中" in (status(vm) or ""))
    wait_for(lambda: "声 連携中" in (status(pm) or ""))


def check_transition(vm, pm, text):
    edit = field(pm, text)
    share = field(vm, "制作器と連携（接続中）")
    # Disconnect between the 200 ms status refresh and the 260 ms graph
    # analysis. Vary the timing relative to the independent 180 ms link poll.
    for i, delay in enumerate((.226, .235, .22, .24, .23)):
        set_text(edit, "今日は晴れです。" + "あ" * i)
        time.sleep(delay)
        # Verify the sender changed before measuring the receiver. Synthetic
        # checkbox clicks can be ignored on a hidden, inactive window.
        command(vm, 2, "制作器と連携")
        assert not user.SendMessageW(share, 0xf0, 0, 0)
        wait_for(lambda: "声 選択済み" in (status(pm) or ""))
        field(pm, "制作器と連携（待機中）")
        command(vm, 2, "制作器と連携")
        assert user.SendMessageW(share, 0xf0, 0, 0) == 1
        linked(vm, pm)
        field(pm, "制作器と連携（接続中）")
    set_text(edit, text)
    print("PASS voice disconnect and reconnect during automatic analysis, 5 cycles", flush=True)


def check_edit(root):
    voices = root / "voices"
    style = voices / "Nesora Furu/voices/New Nesora Furu2"
    voice, rules = style / "voice.json", style / "prosody.json"
    rules.write_text(json.dumps(dict(formatVersion=1, type="rule", pitch=dict(baseHz=311))))
    before = {p: p.read_bytes() for p in voices.rglob("*.json")}
    text = "こんにちは。音諳です。"
    original = compare(root, style, text)
    label = "音諳 ふる / 2026年版2"
    with window(root, "manager") as (_, job, manager, _):
        box = next(h for h in children(manager, "ListBox") if user.SendMessageW(h, 0x18b, 0, 0) == 4)
        row = user.SendMessageW(box, 0x1a2, -1, c.c_wchar_p("2026年版2"))  # LB_FINDSTRINGEXACT
        assert row >= 0 and user.SendMessageW(box, 0x186, row, 0) == row
        user.GetParent.restype = w.HWND
        user.SendMessageW(w.HWND(user.GetParent(box)), 0x111, 0x10000 | (user.GetDlgCtrlID(box) & 65535), box)
        vm = open_maker(manager, job, "声制作器", label)
        pm = open_maker(manager, job, "韻律制作器", label)
        linked(vm, pm)
        print("PASS manager opened both makers on the selected non-default style", flush=True)
        check_transition(vm, pm, text)
        click(field(vm, "有声音の平均音程を基本周波数に合わせる"))
        set_text(field(pm, "311"), "213")
        for frame in (vm, pm):
            wait_for(lambda: caption(frame).startswith("* "))
        with launch(root, "voice-maker", "声制作器", style) as duplicate, \
             launch(root, "prosody-maker", "韻律制作器", style.parent / "default") as other:
            field(duplicate, "制作器と連携（他の窓で使用中）")
            field(other, "制作器と連携（待機中）")
            linked(vm, pm)
        click(field(pm, "制作器と連携（接続中）"))
        wait_for(lambda: "韻律 保存済み" in (status(vm) or ""))
        wait_for(lambda: "声 選択済み" in (status(pm) or ""))
        click(field(pm, "制作器と連携"))
        linked(vm, pm)
        print("PASS duplicate publisher, other style, disconnect and reconnect", flush=True)
        recordings = []
        for frame, kind in ((vm, "声"), (pm, "韻律")):
            preview(frame, "読み上げ", True)
            output = root.parent / (kind + ".wav")
            export(frame, "現在の" + kind + "・制作器連携", output)
            with wave.open(str(output)) as audio:
                assert (audio.getnchannels(), audio.getframerate(), audio.getsampwidth()) == (1, 48000, 2)
                recordings.append(audio.readframes(audio.getnframes()))
        assert recordings[0] == recordings[1] != original
        assert compare(root, style, text) == original
        assert all(p.read_bytes() == data for p, data in before.items())
        print("PASS same linked WAV, unchanged saved preview before commit", flush=True)
        for frame in (vm, pm):
            command(frame, 0, "保存\tCtrl+S")
            assert not caption(frame).startswith("* ")
        assert json.loads(voice.read_bytes())["matchVoiceF0"] is False
        assert json.loads(rules.read_bytes())["pitch"]["baseHz"] == 213
        assert compare(root, style, text) == recordings[0]
        user.PostMessageW(vm, 16, 0, 0)
        wait_for(lambda: "声 選択済み" in (status(pm) or ""))
        user.PostMessageW(pm, 16, 0, 0)
        wait_count(job, 1, 8)
        command(manager, 0, "再読み込み\tCtrl+R")
        click(field(manager, "読み上げ"))
        wait_for(lambda: not user.IsWindowEnabled(field(manager, "停止")))
        engine, = (root / "nesora").glob("*/NesoraFuruLib.dll")
        field(manager, "使用本体　" + engine.parent.name)
        vm = open_maker(manager, job, "声制作器", label)
        pm = open_maker(manager, job, "韻律制作器", label)
        linked(vm, pm)
        field(pm, "213")
        assert not user.SendMessageW(field(vm, "有声音の平均音程を基本周波数に合わせる"), 0xf0, 0, 0)
        for frame in (pm, vm):
            user.PostMessageW(frame, 16, 0, 0)
        wait_count(job, 1, 8)
    assert set(voices.rglob("*.json")) == before.keys()
    assert {p for p, data in before.items() if p.read_bytes() != data} == {voice, rules}
    print("PASS saved PCM, reload, reopen, unchanged siblings and clean shutdown", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraLink-") as tmp:
        base = Path(tmp) / "音諳 連携 🎧"
        with ZipFile(sys.argv[1]) as bundle:
            bundle.extractall(base)
        root = base / "NesoraFuru"
        check_all(root)
        check_edit(root)
