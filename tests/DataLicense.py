"""Exercise license editing in isolated copies of the two Windows builds."""
import ctypes as c
import json
from pathlib import Path
import shutil
import sys
import tempfile
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from MakerBackups import click, dialog, wait_for
from Preferences import command, field, launch, user, menu_entry


def edit(window, before, after):
    for key, value in before.items():
        control = field(window, value)
        user.SendMessageW(control, 12, 0, c.c_wchar_p(after.get(key, "")))


def check(root):
    owner = root / "voices/Sample"
    style = owner / "voices/default"
    style.mkdir(parents=True)
    templates = Path(__file__).resolve().parents[1] / "resources/templates"
    voice = json.loads((templates / "NesoraFuru.json").read_bytes())
    profile = dict(name="テスト", ID="sample", defaultVoiceId=voice["ID"], formatVersion=1)
    first = dict(name="共通規約", version="第1版", file="共通.txt", url="https://example.org/common")
    second = dict(name="個別規約", version="試作版", file="個別.txt", url="https://example.org/style")
    profile["license"] = first
    voice["license"] = second
    config, path = owner / "profile.json", style / "voice.json"
    config.write_bytes(json.dumps(profile).encode())
    path.write_bytes(json.dumps(voice).encode())
    shutil.copyfile(templates / "prosody.json", style / "prosody.json")

    with launch(root, "manager", "ボイスマネージャー", None) as frame:
        for before, after in [(first, second), (second, {})]:
            menu, pos = menu_entry(frame, 1, "編集…")
            user.PostMessageW(frame, 0x111, user.GetMenuItemID(menu, pos) & 65535, 0)
            window = dialog(frame, "キャラクターの編集 — テスト")
            edit(window, before, after)
            click(window, "保存")
            wait_for(lambda: not user.IsWindow(window))
            assert json.loads(config.read_bytes()).get("license") == (after or None)
            assert json.loads(path.read_bytes())["license"] == second
    print("PASS profile license edit and removal", flush=True)

    with launch(root, "voice-maker", "声制作器", path) as frame:
        for before, after in [(second, first), (first, {})]:
            edit(frame, before, after)
            command(frame, 0, "保存\tCtrl+S")
            saved = json.loads(path.read_bytes())
            assert saved.get("license") == (after or None)
            assert saved["ID"] == voice["ID"] and saved["version"] == voice["version"]
    print("PASS voice license edit and removal", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraTerms-") as tmp:
        root = Path(tmp) / "NesoraFuru"
        with ZipFile(sys.argv[1]) as archive:
            for name in archive.namelist():
                if not name.startswith("NesoraFuru/voices/"):
                    archive.extract(name, tmp)
        shutil.copyfile(sys.argv[2], root / "NesoraVoiceManager.exe")
        shutil.copyfile(sys.argv[3], root / "applications/VoiceMaker/NesoraFuruVoiceMaker.exe")
        check(root)
