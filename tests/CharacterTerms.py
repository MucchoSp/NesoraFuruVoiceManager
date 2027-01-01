"""Exercise character and style terms in a private installation of the manager."""
import json
from pathlib import Path
import shutil
import sys
import tempfile
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from LicenseViewer import child, children, close_viewer, open_viewer, read_text
from MakerBackups import click, dialog
from Preferences import command, field, launch, menu_entry, user


def view(frame, index):
    if index:
        menu, pos = menu_entry(frame, index, "利用規約…")
        user.PostMessageW(frame, 0x111, user.GetMenuItemID(menu, pos) & 65535, 0)
    else:
        click(frame, "利用規約…")
    return dialog(frame, "キャラクターと話し方の利用規約")


def select(window, style):
    choice = child(window, "ComboBox")
    user.SendMessageW(choice, 0x014e, int(style), 0)
    user.SendMessageW(window, 0x111, (user.GetDlgCtrlID(choice) & 65535) | (9 << 16), choice)


def check(window, text, readable, online, note=""):
    body = child(window, "Edit")
    assert user.GetWindowLongW(body, -16) & 0x800
    actual = read_text(body)
    assert (actual == text if readable else text in actual), actual[:250]
    assert bool(user.IsWindowEnabled(field(window, "全文をコピー"))) == readable
    assert bool(user.IsWindowEnabled(field(window, "規約のページを開く"))) == online
    assert user.IsWindowEnabled(field(window, "文書のフォルダーを開く"))
    labels = [read_text(label) for label in children(window, "Static")]
    assert any(note in s for s in labels), (note, labels)


def test(root):
    base = root / "voices/テスト"
    style = base / "voices/default"
    style.mkdir(parents=True)
    profile, voice = base / "profile.json", style / "voice.json"
    def write(common, individual):
        profile.write_text(json.dumps(dict(name="テスト", ID="sample", license=common)), encoding="utf-8")
        voice.write_text(json.dumps(dict(name="声", ID="voice", styleName="通常", license=individual)), encoding="utf-8")

    name = "TERMS-OF-USE.txt"
    url = "https://example.org/terms"
    write(dict(name="共通規約", version="春版", file=name, url=url), dict(name="個別規約", file=name))
    (base / name).write_bytes("共通の本文\r\n2行目".encode("utf-8-sig"))
    (style / name).write_bytes("個別の本文".encode())
    (base / "README.md").write_bytes("従来の説明書".encode())
    other = base / "voices/other"
    other.mkdir()
    (other / "voice.json").write_text(json.dumps(dict(ID="other", styleName="朗読",
                                                     license=dict(file="reading.md"))), encoding="utf-8")
    (other / "reading.md").write_bytes("朗読の本文".encode())
    with launch(root, "manager", "ボイスマネージャー", None) as frame:
        window = view(frame, 0)
        check(window, "共通の本文\n2行目", True, True, "春版")
        select(window, True)
        check(window, "個別の本文", True, False, "個別規約")
        select(window, False)
        check(window, "共通の本文\n2行目", True, True, url)
        close_viewer(window)
        window = view(frame, 2)
        check(window, "個別の本文", True, False)
        close_viewer(window)
        styles = next(box for box in children(frame, "ListBox") if user.SendMessageW(box, 0x018b, 0, 0) == 2)
        for row, expected in [(1, "朗読の本文"), (0, "個別の本文")]:
            user.SendMessageW(styles, 0x0186, row, 0)  # LB_SETCURSEL
            window = view(frame, 2)
            check(window, expected, True, False, "両方")
            close_viewer(window)
        (base / name).unlink()
        window = view(frame, 1)
        check(window, "見つからない", False, True)
        for bad in (b"a\0b", b"\xff", b" " * 3, b"a" * (1024 * 1024 + 1)):
            (style / name).write_bytes(bad)
            select(window, True)
            check(window, "読み込めません", False, False)
            select(window, False)
        close_viewer(window)
        (style / name).unlink()
        write({}, {})
        command(frame, 0, "再読み込み\tCtrl+R")
        window = view(frame, 1)
        check(window, "従来の説明書", True, False, "参考文書")
        select(window, True)
        check(window, "共通規約", False, False, "未設定")
        close_viewer(window)
        write(dict(url=url), dict(file="../../README.md", url="file:///bad"))
        command(frame, 0, "再読み込み\tCtrl+R")
        window = view(frame, 2)
        check(window, "同じフォルダー", False, False, "不正")
        select(window, False)
        check(window, "掲載先", False, True)
        close_viewer(window)
        window, body = open_viewer(frame, 0)
        assert read_text(body) == (root / "licenses/manager/TERMS-OF-USE.txt").read_text(encoding="utf-8")
        close_viewer(window)
    print("PASS profile button, menus, switching, legacy, missing/invalid documents, URL and Help isolation")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraCharacterTerms-") as tmp:
        root = Path(tmp) / "NesoraFuru"
        with ZipFile(sys.argv[1]) as archive:
            for name in archive.namelist():
                if not name.startswith("NesoraFuru/voices/"):
                    archive.extract(name, tmp)
        shutil.copyfile(sys.argv[2], root / "NesoraVoiceManager.exe")
        test(root)
