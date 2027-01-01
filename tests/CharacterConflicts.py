"""Windows integration tests for two managers editing one disposable character."""
import ctypes as c
import json
from pathlib import Path
import sys
import tempfile
import zipfile

from LicenseViewer import children
from MakerBackups import click, dialog, wait_for
from Preferences import field, launch, menu_entry, user
from SettingsSaveFailure import lock


def invoke(frame, index, name, title):
    menu, pos = menu_entry(frame, index, name)
    user.PostMessageW(frame, 0x111, user.GetMenuItemID(menu, pos) & 65535, 0)
    return dialog(frame, title)


def confirm_both(windows, label):
    buttons = [field(window, label) for window in windows]
    for button in buttons:
        assert user.PostMessageW(button, 0xf5, 0, 0)


def check(root):
    folder = root / "voices/Sample"
    config = folder / "profile.json"
    for style, uid in (("default", "A"), ("second", "B")):
        path = folder / "voices" / style
        path.mkdir(parents=True)
        (path / "voice.json").write_text(json.dumps(dict(ID=uid, styleName=uid, formatVersion=2)))
    config.write_text(json.dumps(dict(name="テスト", ID="test", defaultVoiceId="A", formatVersion=1)))

    def manager():
        return launch(root, "manager", "ボイスマネージャー", None)

    with manager() as a, manager() as b:
        frames = (a, b)
        forms = [invoke(frame, 1, "編集…", "キャラクターの編集 — テスト") for frame in frames]
        names = ("変更その1", "変更その2")
        for form, value in zip(forms, names):
            user.SendMessageW(field(form, "テスト"), 12, 0, c.c_wchar_p(value))
        confirm_both(forms, "保存")
        wait_for(lambda: any(not user.IsWindow(form) for form in forms))
        i = 0 if user.IsWindow(forms[0]) else 1
        conflict = dialog(frames[i], "外部での変更")
        committed = config.read_bytes()
        assert json.loads(committed)["name"] == names[1 - i]
        click(conflict, "キャンセル")
        wait_for(lambda: user.IsWindowEnabled(forms[i]))
        field(forms[i], names[i])
        click(forms[i], "保存")
        click(dialog(frames[i], "外部での変更"), "再読み込み")
        refreshed = dialog(frames[i], "キャラクターの編集 — " + names[1 - i])
        field(refreshed, names[1 - i])
        click(refreshed, "キャンセル")
        wait_for(lambda: user.IsWindowEnabled(frames[i]))
        assert committed == config.read_bytes() and not list(folder.glob("*.tmp"))
    print("PASS two managers: conflict, draft, cancel and reload", flush=True)

    trash = root / ".deleted-styles"

    def remove(frame, row):
        choices = [h for h in children(frame, "ListBox") if user.SendMessageW(h, 0x18b, 0, 0) == 2]
        assert len(choices) == 1
        user.SendMessageW(choices[0], 0x186, row, 0)
        assert user.SendMessageW(choices[0], 0x188, 0, 0) == row
        return invoke(frame, 2, "削除…", "話し方の削除")

    def files():
        return {p.relative_to(folder): p.read_bytes() for p in folder.rglob("*") if p.is_file()}

    with manager() as a, manager() as b:
        before = files()
        # This manager's catalog still lists A first when the saved default switches to B.
        changed = json.loads(committed)
        changed["defaultVoiceId"] = "B"
        config.write_text(json.dumps(changed))
        form = invoke(a, 1, "編集…", "キャラクターの編集 — " + changed["name"])
        choice, = children(form, "ComboBox")
        assert user.SendMessageW(choice, 0x147, 0, 0) == 1  # CB_GETCURSEL
        click(form, "キャンセル")
        wait_for(lambda: user.IsWindowEnabled(a))
        config.write_bytes(committed)
        print("PASS editor honors a newly changed default", flush=True)
        # Permit reads, block replacement of profile.json after the move.
        with lock(config, 3):
            click(remove(a, 0), "削除")
            click(dialog(a, "話し方を削除できません"), "閉じる")
            wait_for(lambda: user.IsWindowEnabled(a))
            assert files() == before and trash.is_dir() and not list(trash.iterdir())
        print("PASS failed default replacement restores original files", flush=True)
        confirm_both([remove(a, 0), remove(b, 1)], "削除")
        removed = wait_for(lambda: next(trash.glob("*/files/voice.json"), None))
        loser = b if json.loads(removed.read_bytes())["ID"] == "A" else a
        click(dialog(loser, "話し方を削除できません"), "閉じる")
        wait_for(lambda: user.IsWindowEnabled(loser))
        remaining, = (folder / "voices").glob("*/voice.json")
        archived, = trash.glob("*/files/voice.json")
        current = json.loads(remaining.read_bytes())["ID"]
        assert json.loads(config.read_bytes())["defaultVoiceId"] == current
        assert {current, json.loads(archived.read_bytes())["ID"]} == {"A", "B"}
        assert len(list(trash.iterdir())) == 1
    print("PASS two managers: one archive, one surviving default", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraManagerConflict-") as tmp:
        with zipfile.ZipFile(sys.argv[1]) as archive:
            for name in archive.namelist():
                if not name.startswith("NesoraFuru/voices/"):
                    archive.extract(name, tmp)
        check(Path(tmp) / "NesoraFuru")
