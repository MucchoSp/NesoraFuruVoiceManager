"""Windows manager UI test. Private installation. Never accept file association changes."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from LicenseViewer import child, children, read_text
from MakerBackups import click, dialog, wait_for
from Preferences import launch, menu_entry, user, field


def post(frame, index, label):
    menu, pos = menu_entry(frame, index, label)
    user.PostMessageW(frame, 0x111, user.GetMenuItemID(menu, pos) & 65535, 0)


def finish(window, label):
    click(window, label)
    wait_for(lambda: not user.IsWindow(window))


def snapshot(folder):
    return {f.relative_to(folder).as_posix(): f.read_bytes() for f in folder.rglob("*") if f.is_file()}


def check_editors(root, character):
    profile = json.loads((character / "profile.json").read_bytes())
    for path in sorted((character / "voices").glob("*/voice.json")):
        voice = json.loads(path.read_bytes())
        expected = profile["name"] + " / " + voice["styleName"] + " — "
        for slot, title, document in (("voice-maker", "声制作器", path.parent),
                                      ("prosody-maker", "韻律制作器", path.with_name("prosody.json"))):
            with launch(root, slot, title, document) as frame:
                caption = read_text(frame)
                assert caption.startswith(expected), (slot, expected, caption)
        print("PASS both editors", expected[:-3], flush=True)


def review_documents(window):
    choice = child(window, "ComboBox")
    for i in range(1, user.SendMessageW(choice, 0x0146, 0, 0)):  # CB_GETCOUNT
        user.SendMessageW(choice, 0x014e, i, 0)
        user.SendMessageW(window, 0x111, (user.GetDlgCtrlID(choice) & 65535) | (9 << 16), choice)
        yield read_text(child(window, "Edit")).replace("\r\n", "\n")


def check_character(root, source, harness, first):
    expected = snapshot(source)
    profile = json.loads(expected["profile.json"])
    package = root.parent / ("配布 " + source.name + ".nsvoice")
    subprocess.run([harness, "export", source, package], check=True)
    with ZipFile(package) as archive:
        assert archive.testzip() is None
        assert {p: archive.read(p) for p in archive.namelist()} == {
            source.name + "/" + path: data for path, data in expected.items()}

    dest = root / "voices" / source.name
    if first:
        with launch(root, "manager", "ボイスマネージャー", package) as frame:
            window = dialog(frame, "キャラクターの追加")
            assert "profile.json" in read_text(child(window, "Edit"))
            assert not dest.exists()
            finish(window, "キャンセル")
            assert not dest.exists()
            menu_entry(frame, 0, "キャラクターを追加…")
            post(frame, 0, ".nsvoice の関連付け…")
            finish(dialog(frame, ".nsvoice の関連付け"), "キャンセル")
    with launch(root, "manager", "ボイスマネージャー", package) as frame:
        window = dialog(frame, "キャラクターの追加")
        docs = [data.decode("utf-8-sig").replace("\r\n", "\n") for path, data in expected.items()
                if not path.lower().endswith((".json", ".jpg", ".jpeg", ".png"))]
        for doc in review_documents(window):
            docs.remove(doc)
        assert not docs, source.name
        finish(window, "追加")
        wait_for(lambda: (dest / "profile.json").is_file())
        assert snapshot(dest) == expected
        click(frame, "詳細…")
        details = dialog(frame, "キャラクターと話し方の詳細")
        text = read_text(child(details, "Edit"))
        for key in ("name", "reading", "ID", "defaultVoiceId"):
            assert profile.get(key, "") in text, (source.name, key)
        finish(details, "閉じる")
        post(frame, 1, "利用規約…")
        terms = dialog(frame, "キャラクターと話し方の利用規約")
        info = profile.get("license", {})
        filename = info.get("file")
        if not info:
            filename = next((path for path in ("TERMS-OF-USE.txt", "README.txt", "README.md")
                             if path in expected), None)
            if filename:
                assert any("参考文書" in read_text(s) for s in children(terms, "Static"))
        if filename:
            assert read_text(child(terms, "Edit")) == expected[filename].decode("utf-8-sig").replace("\r\n", "\n")
        finish(terms, "閉じる")
        if first:
            # Only the test installation receives the synthetic contact.
            note = dest / "README.md"
            note.write_bytes(b"contact@example.org")
        post(frame, 1, "配布用 ZIP を作成…")
        window = dialog(frame, "配布用 ZIP の作成")
        summary = read_text(child(window, "Edit"))
        assert "profile.json" in summary and "公開される情報" in summary
        if first:
            assert "連絡先の可能性" in summary and "README.md" in summary
            if "README.md" in expected:
                note.write_bytes(expected["README.md"])
            else:
                note.unlink()
            # The dialog must show the original snapshot even after a disk change.
            available = set(review_documents(window))
            assert "contact@example.org" in available
            for name, data in expected.items():
                if name.endswith(".json"):
                    assert data.decode("utf-8-sig").replace("\r\n", "\n") in available, name
        for path, data in expected.items():
            if path.endswith("/voice.json"):
                for sentence in json.loads(data).get("sampleText", {}).values():
                    assert sentence.replace("\r\n", "\n") in summary.replace("\r\n", "\n")
        proceed = field(window, "保存先を選択…")
        assert not user.IsWindowEnabled(proceed)
        label = "作者名・試聴文・画像・付属文書を公開してよいことを確認しました"
        click(window, label)
        wait_for(lambda: user.IsWindowEnabled(proceed))
        click(window, label)
        wait_for(lambda: not user.IsWindowEnabled(proceed))
        finish(window, "キャンセル")
        if first:
            post(frame, 4, "環境情報…")
            window = dialog(frame, "環境情報")
            copy = field(window, "全文をコピー")
            output = child(window, "Edit")
            wait_for(lambda: user.IsWindowEnabled(copy))
            minimal = read_text(output)
            assert "キャラクター数" not in minimal and "音諳本体" in minimal
            label = "キャラクター・話し方などの件数を含める"
            click(window, label)
            wait_for(lambda: "キャラクター数" in read_text(output))
            assert profile["ID"] not in read_text(output) and str(root) not in read_text(output)
            click(window, label)
            wait_for(lambda: minimal == read_text(output))
            finish(window, "閉じる")
    plain = package.with_suffix(".zip")
    subprocess.run([harness, "export", dest, plain], check=True)
    assert plain.read_bytes() == package.read_bytes()
    print("PASS round trip, default style and documents", source.name, len(expected), flush=True)


with tempfile.TemporaryDirectory(prefix="NesoraDistribution-") as tmp:
    work = Path(tmp)
    root = work / "NesoraFuru"
    with ZipFile(sys.argv[1]) as archive:
        for name in archive.namelist():
            archive.extract(name, work / "source" if name.startswith("NesoraFuru/voices/") else work)
    shutil.copyfile(sys.argv[2], root / "NesoraVoiceManager.exe")
    harness = Path(sys.argv[2]).with_name("CharacterArchiveHarness.exe")
    sources = sorted((work / "source/NesoraFuru/voices").iterdir())
    assert sources
    for i, source in enumerate(sources):
        check_character(root, source, harness, i == 0)
    if "--makers" in sys.argv[3:]:
        for source in sources:
            check_editors(root, root / "voices" / source.name)
    assert snapshot(root / "voices") == snapshot(work / "source/NesoraFuru/voices")
    print("PASS .nsvoice launch, review, cancel, install, export dialog and association cancellation")
