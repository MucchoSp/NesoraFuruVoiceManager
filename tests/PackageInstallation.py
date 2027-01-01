"""Exercise the Windows manager's installer without executing package contents."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

exe = Path(sys.argv[1]).resolve()
program = "applications/ProsodyMaker/NesoraFuruProsodyMaker.exe"
metadata = "packages/prosody-maker.json"
license_path = "licenses/prosody-maker/old.txt"
preview = {"preview": {"engine": {"minimumVersion": "0-4.0.4.0", "abiVersion": 1,
                                   "voiceFormatVersion": 2, "features": ["ruleProsody", "prosodyJson"]},
                       "dictionaryId": "open_jtalk_dic_utf_8-1.11"}}


def package(version, files, slot="prosody-maker", **options):
    record = dict(formatVersion=1, id=slot.split("/")[0], version=version, platform="win-x64",
                  requires=preview if slot == "prosody-maker" else {},
                  files=[dict(path=k, size=len(v), sha256=hashlib.sha256(v).hexdigest()) for k, v in files.items()])
    record.update(options)
    return {**files, f"packages/{slot}.json": json.dumps(record).encode()}


def engine(v):
    manifest = dict(id="NesoraFuru", version=v, abiVersion=1, library="NesoraFuruLib.dll",
                    voiceFormatVersions=[1, 2], features=["ruleProsody", "prosodyJson"])
    return package(v, {f"nesora/{v}/manifest.json": json.dumps(manifest).encode(),
                       f"nesora/{v}/NesoraFuruLib.dll": b"test"}, "engine/" + v)


def snapshot():
    return {p.relative_to(root).as_posix(): p.read_bytes() for p in root.rglob("*") if p.is_file()}


def run(files=None, *, fail=False, cancel=False):
    args = [exe, root]
    before = snapshot()
    if files is not None:
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
            for name, value in files.items():
                z.writestr(name, value)
        args.extend([archive, "cancel" if cancel else "apply"])
    result = subprocess.run(args, capture_output=True, encoding="utf8", errors="replace", timeout=15)
    assert result.returncode == (1 if fail else 0), (result.stdout, result.stderr)
    if fail or cancel or files is None:
        assert snapshot() == before
    assert not list(root.glob(".install-*"))
    return result.stderr if fail else result.stdout


def maintain(op, slot="prosody-maker", source="-", *, fail=False, cancel=False):
    before = snapshot()
    args = [exe, root, op, slot, source, "cancel" if cancel else "apply"]
    result = subprocess.run(args, capture_output=True, encoding="utf8", errors="replace", timeout=15)
    assert result.returncode == (1 if fail else 0), (args, result.stdout, result.stderr)
    if fail or cancel:
        assert snapshot() == before
    assert not list(root.glob(".install-*"))
    return result.stderr if fail else result.stdout


def history():
    r = subprocess.run([exe, root, "history"], capture_output=True, encoding="utf8", check=True, timeout=15)
    return [line.split("\t") for line in r.stdout.splitlines() if line]


def saved(message):
    return message.split("saved=")[1].strip()


with tempfile.TemporaryDirectory() as d:
    root = Path(d) / "音諳 テスト"
    archive = Path(d) / "更新.zip"
    root.mkdir()
    protected = {
        "bundle.json": b"first", "voices/a/style/voice.json": b"user",
        ".deleted-styles/a": b"saved", ".deleted-characters/a": b"saved",
        "applications/ProsodyMaker/custom.txt": b"extra",
        "voices/fixture/profile.json": b'{"defaultVoiceId":"custom"}',
        "voices/fixture/voices/default/voice.json": b'{"ID":"custom"}',
        "voices/fixture/voices/default/prosody.json": b'{"pitch":{"baseHz":311}}',
        "voices/fixture/resources/icon.png": b"portrait",
        "voices/fixture/TERMS.txt": b"creator terms",
        ".deleted-characters/b/files/profile.json": b"archived character",
        ".deleted-styles/b/files/voice.json": b"archived style",
    }
    for name, data in protected.items():
        (root / name).parent.mkdir(exist_ok=True, parents=True)
        (root / name).write_bytes(data)
    first = package("0.9.0", {program: b"v9", license_path: b"license"})
    second = package("0.10.0", {program: b"v10"})
    assert "未導入" in run()
    assert "試聴には" in run(first, cancel=True)
    for bad in [
        {"NesoraFuru/bundle.json": b"{}"},
        {**first, program: b"xx"},
        {**first, "other": b"unknown"},
        {**first, program.upper(): b"duplicate"},
        {**first, "packages/manager.json": b"{}"},
        {**first, metadata: b'{"id":"bad",' + first[metadata][1:]},
        package("1.0.0", {program: b"a"}, formatVersion=2),
        package("1.0.0", {program: b"a"}, platform="any"),
        package("1.0.0", {program: b"a"}, requires={}),
        package("1.0.0", {program: b"a"}, unknown=True),
    ]:
        run(bad, fail=True)
    for path in ["../out", "/test", "C:/test", "voices/b", ".deleted-styles/abc", "bundle.json",
                 "licenses/prosody-maker/../a", "licenses/prosody-maker/CON.txt", "licenses/prosody-maker/b:ads"]:
        run(package("1.0.0", {program: b"a", path: b"other"}), fail=True)
    checksum = archive.with_suffix(".zip.sha256")
    checksum.write_text("0" * 64)
    assert "SHA-256" in run(first, fail=True)
    checksum.unlink()
    lock = root / ".nesora-install.lock"
    lock.write_bytes(b"busy")
    run(first, fail=True)
    lock.unlink()
    protected_root = root / "voices"
    blocked = subprocess.run([exe, protected_root, archive, "apply"], capture_output=True, timeout=15)
    assert blocked.returncode == 1 and snapshot() == protected
    app = root / program
    app.write_bytes(b"personal")
    assert "未管理" in run()
    run(first, fail=True)
    app.write_bytes(b"v9")
    assert "登録" in run(first)
    assert "導入済み" in run()
    assert "変更なし" in run(first)
    run(package("0.9.0", {program: b"other"}), fail=True)
    app.write_bytes(b"edit")
    assert "変更あり" in run()
    run(second, fail=True)
    app.unlink()
    assert "ファイル不足" in run()
    run(second, fail=True)
    app.write_bytes(b"v9")

    # An invalid parent is encountered after replacing the program. Undo all moves.
    (root / "licenses/prosody-maker/blocked").write_bytes(b"keep")
    blocked = package("0.10.0", {program: b"v10", "licenses/prosody-maker/blocked/x": b"no"})
    run(blocked, fail=True)
    run(second, cancel=True)
    with subprocess.Popen([exe, root, archive, "wait"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as proc:
        assert proc.stdout.readline()
        app.write_bytes(b"edited between preview and apply")
        proc.communicate(input=b"\n", timeout=10)
        assert proc.returncode == 1 and app.read_bytes().startswith(b"edited")
    app.write_bytes(b"v9")
    # A blocked backup location must never allow a destructive operation.
    blocked_dir = root / ".package-backups"
    blocked_dir.write_bytes(b"keep")
    maintain("remove", fail=True)
    run(second, fail=True)
    blocked_dir.unlink()
    assert "更新" in run(second)
    assert app.read_bytes() == b"v10" and not (root / license_path).exists()
    run(first, fail=True)
    for v in ["0-4.0.9.0", "0-4.0.10.0"]:
        run(engine(v))
    view = run()
    assert view.index("engine/0-4.0.10.0") < view.index("engine/0-4.0.9.0")
    assert "・辞書" in view and "・対応する本体" not in view
    # Automatic backup on update; explicit rollback can restore an older version.
    assert len(history()) == 1 and "更新前" in history()[0][2]
    v9 = history()[0][0]
    maintain("restore", source=v9, cancel=True)
    v10 = saved(maintain("restore", source=v9))
    assert app.read_bytes() == b"v9" and (root / license_path).exists()
    assert "復元前" in history()[0][2]
    maintain("restore", source=v10)
    assert app.read_bytes() == b"v10" and not (root / license_path).exists()
    healthy = saved(maintain("backup"))
    assert "手動" in history()[0][2]
    maintain("repair-backup", source=v9, fail=True)
    maintain("restore", source="../outside", fail=True)
    maintain("restore", "manager", healthy, fail=True)
    app.write_bytes(b"manual edit")
    maintain("restore", source=healthy, fail=True)
    edited = saved(maintain("repair-backup", source=healthy))
    assert app.read_bytes() == b"v10" and "修復前" in history()[0][2]
    maintain("repair-backup", source=edited, fail=True)
    maintain("restore", source=edited)
    assert app.read_bytes() == b"manual edit"
    run(first, cancel=True, fail=True)  # write a valid ZIP, but for a different version
    maintain("repair", source=archive, fail=True)
    run(second, fail=True)
    maintain("repair", source=archive, cancel=True)
    maintain("repair", source=archive)
    assert app.read_bytes() == b"v10"
    app.unlink()
    saved(maintain("repair", source=archive))
    assert app.read_bytes() == b"v10"
    assert "欠落 1" in history()[0][2]
    assert "変更なし" in maintain("repair", source=archive)
    # Neither a damaged file nor an edited index may be used to restore.
    bad = saved(maintain("backup"))
    folder = root / ".package-backups" / bad
    (folder / "0").write_bytes(b"bad")
    maintain("restore", source=bad, fail=True)
    (folder / "backup.json").write_bytes(b"{}")
    assert "読み取り不可" in history()[0][2]
    maintain("restore", source=bad, fail=True)
    app.write_bytes(b"user copy")
    removed = saved(maintain("remove"))
    assert app.read_bytes() == b"user copy" and not (root / metadata).exists()
    maintain("backup", fail=True)
    maintain("remove", fail=True)
    maintain("restore", source=healthy, fail=True)
    maintain("restore", source=removed)
    maintain("repair-backup", source=healthy)
    maintain("remove", cancel=True)
    # Editing after confirmation must invalidate the entire plan.
    with subprocess.Popen([exe, root, "remove", "prosody-maker", "-", "wait"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
        assert proc.stdout.readline()
        app.write_bytes(b"changed while confirming")
        proc.communicate(input=b"\n", timeout=10)
        assert proc.returncode == 1 and app.read_bytes() == b"changed while confirming"
    app.write_bytes(b"v10")
    removed = saved(maintain("remove"))
    assert not app.exists() and not (root / metadata).exists()
    assert "アンインストール前" in history()[0][2]
    maintain("restore", source=removed)
    assert app.read_bytes() == b"v10"
    slot = "engine/0-4.0.10.0"
    removed = saved(maintain("remove", slot))
    assert slot not in run() and "engine/0-4.0.9.0" in run()
    assert "試聴条件" in maintain("remove", "engine/0-4.0.9.0", cancel=True)
    maintain("restore", slot, removed)
    assert slot in run()
    (root / metadata).write_bytes(b"{}")
    assert "管理情報エラー" in run()
    maintain("remove", fail=True)
    maintain("backup", fail=True)
    maintain("restore", source=healthy, fail=True)
    run(second, fail=True)
    for name, data in protected.items():
        assert (root / name).read_bytes() == data
print("Package installation checks passed.")


def engine_command(*args, fail=False):
    before = snapshot()
    result = subprocess.run([exe, root, *args], capture_output=True, encoding="utf8", errors="replace", timeout=15)
    assert result.returncode == (1 if fail else 0), (args, result.stdout, result.stderr)
    if fail or len(args) == 1 or args[0] == "order":
        assert snapshot() == before
    return result.stdout.rstrip("\n")


def order(recommended="", minimum=""):
    return engine_command("order", recommended, minimum).splitlines()


with tempfile.TemporaryDirectory() as d:
    root = Path(d) / "音諳"
    archive = Path(d) / "engine.zip"
    root.mkdir()
    config = root / "settings/engines.json"
    old, a, b, c = ["0-4.0.%d.0" % i for i in (3, 8, 9, 10)]
    assert engine_command("default") == "\t\t" and not config.exists()
    for version in (old, a, b):
        run(engine(version))
    engine_command("default", old, fail=True)
    engine_command("default", "../other", fail=True)
    engine_command("default", c, fail=True)
    assert engine_command("default", a) == a + "\t" + b + "\t"
    assert json.loads(config.read_bytes()) == {"defaultVersion": a}
    run(engine(c))
    assert order() == [a, c, b]
    assert order(b) == [b, a, c]
    assert order(a) == [a, c, b]
    assert order(old) == [a, c, b]
    assert order("0-4.0.11.0", b) == [c, b]
    assert order(a, "0-4.0.11.0") == []
    assert "既定" in maintain("remove", "engine/" + a, fail=True)
    (root / "nesora" / a / "NesoraFuruLib.dll").unlink()
    assert order() == [c, b] and "自動選択" in engine_command("default")
    engine_command("default", a, fail=True)
    run(engine(a), fail=True)
    maintain("repair", "engine/" + a, archive)
    assert order() == [a, c, b]
    config.write_text(json.dumps({"defaultVersion": a, "extra": 1}))
    engine_command("default", "")
    assert order() == [c, b, a] and json.loads(config.read_bytes()) == {"extra": 1}
    maintain("remove", "engine/" + a)
    config.write_text('{"defaultVersion":"../other"}')
    assert order() == [c, b] and "自動選択" in engine_command("default")
    config.write_text('{"defaultVersion":')
    assert order() == [c, b] and "自動選択" in engine_command("default")
    engine_command("default", b)
    assert order() == [b, c]
    assert next(config.parent.glob("engines-*.bak")).read_text() == '{"defaultVersion":'
    manifest = root / "nesora" / b / "manifest.json"
    data = json.loads(manifest.read_bytes())
    for patch in [{"abiVersion": 2}, {"voiceFormatVersions": [1]}, {"features": []}]:
        manifest.write_text(json.dumps(dict(data, **patch)))
        assert order() == [c]
        engine_command("default", b, fail=True)
    manifest.unlink()
    assert order() == [c]
    manifest.write_text(json.dumps(data))
    (root / "packages/engine" / (b + ".json")).unlink()
    engine_command("default", b)
    assert order() == [b, c]  # unmanaged, compatible development build
    (root / ".nesora-install.lock").write_bytes(b"busy")
    engine_command("default", c, fail=True)
    assert order() == [b, c]
print("Engine preference checks passed.")
