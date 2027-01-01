"""Exercise the four Help menu items in a private copy of the Windows release."""
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from Preferences import callback, field, launch, menu_entry, user
from MakerBackups import click, dialog, wait_for

DOCUMENTS = (
    ("利用規約", "TERMS-OF-USE.txt"),
    ("利用ガイドライン", "USAGE-GUIDE.txt"),
    ("ソフトウェアライセンス（MIT）", "LICENSE.txt"),
    ("使用ライブラリ・著作権表示", "THIRD-PARTY-NOTICES.txt"),
)


def children(window, class_name):
    matches = []

    @callback
    def visit(handle, _):
        name = c.create_unicode_buffer(80)
        user.GetClassNameW(w.HWND(handle), name, len(name))
        if name.value == class_name:
            matches.append(w.HWND(handle))
        return True

    user.EnumChildWindows(window, visit, 0)
    return matches


def child(window, class_name):
    matches = children(window, class_name)
    assert len(matches) == 1, (class_name, matches)
    return matches[0]


def read_text(control):
    size = user.SendMessageW(control, 0x000e, 0, 0)
    text = c.create_unicode_buffer(size + 1)
    user.SendMessageW(control, 0x000d, len(text), c.byref(text))
    return text.value.replace("\r\n", "\n")


def open_viewer(frame, index):
    help_index = user.GetMenuItemCount(w.HANDLE(user.GetMenu(frame))) - 1
    menu, pos = menu_entry(frame, help_index, DOCUMENTS[index][0] + "…")
    user.PostMessageW(frame, 0x111, user.GetMenuItemID(menu, pos) & 65535, 0)
    window = dialog(frame, "利用規約・ライセンス")
    body = child(window, "Edit")
    assert user.GetWindowLongW(body, -16) & 0x800  # ES_READONLY
    return window, body


def close_viewer(window):
    click(window, "閉じる")
    wait_for(lambda: not user.IsWindow(window))


def check(root, slot, title, full):
    folder = root / "licenses" / slot
    style = None if slot == "manager" else root / "voices/NesoraYura/voices/default"
    with launch(root, slot, title, style) as frame:
        for i, (_, filename) in enumerate(DOCUMENTS):
            window, body = open_viewer(frame, i)
            assert read_text(body) == (folder / filename).read_text(encoding="utf-8"), (slot, filename)
            assert user.IsWindowEnabled(field(window, "全文をコピー"))
            assert user.IsWindowEnabled(field(window, "文書のフォルダーを開く"))
            combo = child(window, "ComboBox")
            other = (i + 1) % len(DOCUMENTS)
            user.SendMessageW(combo, 0x014e, other, 0)  # CB_SETCURSEL
            # wxChoice commits the selection at CBN_SELENDOK, including keyboard navigation.
            user.SendMessageW(window, 0x111, (user.GetDlgCtrlID(combo) & 65535) | (9 << 16), combo)
            assert read_text(body) == (folder / DOCUMENTS[other][1]).read_text(encoding="utf-8")
            close_viewer(window)

        # Only the bundle has a second copy. Never substitute it for an unreadable local file.
        terms = folder / "TERMS-OF-USE.txt"
        terms.unlink()
        window, body = open_viewer(frame, 0)
        if full:
            assert read_text(body) == (folder.parent / terms.name).read_text(encoding="utf-8")
            assert any("初回配布時" in read_text(label) for label in children(window, "Static"))
        else:
            assert "文書を読み込めません" in read_text(body)
            assert not user.IsWindowEnabled(field(window, "全文をコピー"))
        close_viewer(window)
        terms.write_bytes(b"bad\x00data")
        window, body = open_viewer(frame, 0)
        assert "文書を読み込めません" in read_text(body)
        assert not user.IsWindowEnabled(field(window, "全文をコピー"))
        close_viewer(window)
        (folder / "LICENSE.txt").unlink()
        window, body = open_viewer(frame, 2)
        assert "LICENSE.txt" in read_text(body) and "修復" in read_text(body)
        close_viewer(window)
    print("PASS", slot, "full" if full else "individual", flush=True)


if __name__ == "__main__":
    apps = (("manager", "ボイスマネージャー"), ("voice-maker", "声制作器"),
            ("prosody-maker", "韻律制作器"))
    with tempfile.TemporaryDirectory(prefix="NesoraHelp-") as tmp:
        with zipfile.ZipFile(sys.argv[1]) as bundle:
            bundle.extractall(tmp)
        root = Path(tmp) / "NesoraFuru"
        for slot, title in apps:
            check(root, slot, title, True)

    if len(sys.argv) > 2:
        assert len(sys.argv) == 5
        for (slot, title), archive in zip(apps, sys.argv[2:]):
            with tempfile.TemporaryDirectory(prefix="NesoraHelp-") as tmp:
                root = Path(tmp) / "個別版 テスト"
                with zipfile.ZipFile(archive) as package:
                    package.extractall(root)
                # Only the sample document for opening the editors, no other app or engine.
                style = root / "voices/NesoraYura/voices/default"
                style.mkdir(parents=True)
                with zipfile.ZipFile(sys.argv[1]) as bundle:
                    for file in ("voice.json", "prosody.json"):
                        (style / file).write_bytes(bundle.read("NesoraFuru/voices/NesoraYura/voices/default/" + file))
                assert not (root / "licenses/TERMS-OF-USE.txt").exists()
                check(root, slot, title, False)
