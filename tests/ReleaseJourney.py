# SPDX-License-Identifier: MIT
"""Windows release rehearsal using two temporary copies of trusted local bundles."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import wave
from zipfile import ZipFile

from ApplicationLink import caption, compare, linked, open_maker
from DataProtection import BUILDS, verify
from LicenseViewer import children
from MakerBackups import click, dialog, post_button, wait_for
from MakerWave import export, preview, set_text
from ManagerUpgrade import check as upgrade_manager
from PackageLifecycle import extract_checked, history, invoke, match, operate, samples, snapshot
from Preferences import command, field, launch, menu_entry, user
from PreviewLifecycle import wait_count, window

NAME = "連携試験"
STYLE = "連携試験/voices/default"
TEXT = "こんにちは。音諳です。"


def fixture(root):
    # Give the private copy its own IDs. Leave all bundled characters in place.
    source = root / "voices/Nesora Furu"
    dest = root.parent / NAME
    style = dest / "voices/default"
    style.mkdir(parents=True)
    profile = json.loads((source / "profile.json").read_bytes())
    voice = json.loads((source / "voices/default/voice.json").read_bytes())
    voice.update(ID="a" * 32, version="試作A", name=NAME, matchVoiceF0=True)
    profile.update(ID="b" * 32, name=NAME, reading="れんけいしけん", defaultVoiceId=voice["ID"])
    rules = dict(type="rule", formatVersion=1, pitch=dict(baseHz=311))
    for path, data in ((dest / "profile.json", profile), (style / "voice.json", voice),
                       (style / "prosody.json", rules)):
        path.write_text(json.dumps(data, ensure_ascii=False), encoding="utf8")
    archive = root.parent / "開始.nsvoice"
    subprocess.run([BUILDS / "ship-manager/CharacterArchiveHarness.exe", "export", dest, archive],
                   check=True, timeout=30)
    return archive


def post(frame, menu, text):
    handle, index = menu_entry(frame, menu, text)
    assert user.PostMessageW(frame, 0x111, user.GetMenuItemID(handle, index) & 65535, 0)


def select_file(frame, title, path):
    picker = dialog(frame, title)
    time.sleep(.4)
    edit, = [h for h in children(picker, "Edit") if user.GetDlgCtrlID(h) in (1001, 1148, 1152)]
    set_text(edit, path)
    assert user.PostMessageW(picker, 0x111, 1, 0)


def accept(frame, folder):
    prompt = dialog(frame, "キャラクターの追加")
    assert not folder.exists()
    post_button(prompt, "追加")
    wait_for(lambda: (folder / "profile.json").is_file() and user.IsWindowEnabled(frame))
    field(frame, NAME)


def create(root):
    source = fixture(root)
    result = root.parent / "編集後.nsvoice"
    voices = root / "voices"
    style = voices / STYLE
    original = snapshot(voices)
    with window(root, "manager", with_input=False) as (_, job, frame, _):
        post(frame, 0, "キャラクターを追加…")
        select_file(frame, "追加するキャラクターを選択", source)
        accept(frame, voices / NAME)
        match(voices / NAME, snapshot(root.parent / NAME))
        initial = compare(root, style, TEXT)
        print("PASS first launch, import and initial synthesis", flush=True)
        label = NAME + " / 通常"
        vm = open_maker(frame, job, "声制作器", label)
        pm = open_maker(frame, job, "韻律制作器", label)
        linked(vm, pm)
        set_text(field(vm, "試作A"), "試作B")
        adjust = field(vm, "有声音の平均音程を基本周波数に合わせる")
        assert user.SendMessageW(adjust, 0xf0, 0, 0) == 1
        click(vm, "有声音の平均音程を基本周波数に合わせる")
        wait_for(lambda: not user.SendMessageW(adjust, 0xf0, 0, 0))
        set_text(field(pm, "311"), "213")
        for editor in (vm, pm):
            wait_for(lambda: caption(editor).startswith("* "))
        preview(vm, "読み上げ", True)
        wav = root.parent / "連携試聴.wav"
        export(vm, "現在の声・制作器連携", wav)
        with wave.open(str(wav)) as sound:
            assert (sound.getframerate(), sound.getsampwidth(), sound.getnchannels()) == (48000, 2, 1)
            pcm = sound.readframes(sound.getnframes())
        assert any(pcm) and pcm != initial
        match(voices / NAME, snapshot(root.parent / NAME))
        for editor in (vm, pm):
            command(editor, 0, "保存\tCtrl+S")
            assert not caption(editor).startswith("* ")
            user.PostMessageW(editor, 16, 0, 0)
        wait_count(job, 1, 10)
        saved = json.loads((style / "voice.json").read_bytes())
        assert saved["version"] == "試作B" and saved["matchVoiceF0"] is False
        assert json.loads((style / "prosody.json").read_bytes())["pitch"]["baseHz"] == 213
        assert compare(root, style, TEXT) == pcm
        command(frame, 0, "再読み込み\tCtrl+R")
        field(frame, NAME)
        post(frame, 1, "配布用 ZIP を作成…")
        review = dialog(frame, "配布用 ZIP の作成")
        proceed = field(review, "保存先を選択…")
        assert not user.IsWindowEnabled(proceed)
        click(review, "作者名・試聴文・画像・付属文書を公開してよいことを確認しました")
        wait_for(lambda: user.IsWindowEnabled(proceed))
        post_button(review, "保存先を選択…")
        select_file(frame, "配布用 ZIP の保存先", result)
        wait_for(lambda: result.is_file() and user.IsWindowEnabled(frame))
    with ZipFile(result) as archive:
        assert archive.testzip() is None
        expected = [NAME + "/profile.json", STYLE + "/prosody.json", STYLE + "/voice.json"]
        assert sorted(archive.namelist()) == sorted(expected)
        for name in archive.namelist():
            assert archive.read(name) == (voices / name).read_bytes()
    assert {k: v for k, v in snapshot(voices).items() if not k.startswith(NAME + "/")} == original
    print("PASS linked edit, WAV, saved PCM, manager export and original characters", flush=True)
    return result, pcm


def journey(candidate, previous, base):
    full, checksum = verify(candidate)
    packages = json.loads((candidate / "report.json").read_bytes())["packages"]
    archives = {k: candidate / "dist" / v["archive"] for k, v in packages.items() if k != "bundle"}
    first = extract_checked(full, base / "制作 環境")
    archive, pcm = create(first)
    root = extract_checked(previous, base / "利用 環境")
    upgrade_manager(root, archives["manager"])
    original = snapshot(root / "voices")
    with launch(root, "manager", "ボイスマネージャー", archive) as frame:
        prompt = dialog(frame, "キャラクターの追加")
        post_button(prompt, "キャンセル")
        wait_for(lambda: not user.IsWindow(prompt) and user.IsWindowEnabled(frame))
    match(root / "voices", original)
    with launch(root, "manager", "ボイスマネージャー", archive) as frame:
        accept(frame, root / "voices" / NAME)
    match(root / "voices" / NAME, snapshot(first / "voices" / NAME))
    voices = snapshot(root / "voices")
    assert {k: v for k, v in voices.items() if not k.startswith(NAME + "/")} == original
    old_record = (root / "packages/prosody-maker.json").read_bytes()
    for kind in ("engine", "dictionary", "voice-maker", "prosody-maker"):
        invoke(root, archives[kind], "apply")
        with ZipFile(archives[kind]) as package:
            for name in package.namelist():
                assert package.read(name) == (root / name).read_bytes(), name
    match(root / "voices", voices)
    samples(root, packages["engine"]["version"])
    assert compare(root, root / "voices" / STYLE, TEXT) == pcm
    print("PASS imported the edited character, upgraded all components and matched WAV", flush=True)
    current = snapshot(root)
    old, = [k for k, v in history(root).items() if v == "prosody-maker"]
    undo = operate(root, "restore", "prosody-maker", old)
    assert undo and (root / "packages/prosody-maker.json").read_bytes() == old_record
    match(root / "voices", voices)
    operate(root, "restore", "prosody-maker", undo)
    match(root, current)
    assert compare(root, root / "voices" / STYLE, TEXT) == pcm
    assert verify(candidate) == (full, checksum)
    print("PASS rollback, restored files, identical PCM and unchanged release", checksum, flush=True)


if __name__ == "__main__":
    candidate, previous = (Path(s).resolve() for s in sys.argv[1:])
    with tempfile.TemporaryDirectory(prefix="NesoraJourney-") as tmp:
        journey(candidate, previous, Path(tmp))
