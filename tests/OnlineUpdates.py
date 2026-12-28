"""Run the production scanner and release parser with local GitHub responses."""
import hashlib
import io
import zipfile
import json
from pathlib import Path
import subprocess
import sys
import tempfile

harness = Path(sys.argv[1]).resolve()
examples = Path(__file__).resolve().parents[1] / "docs/packages/examples/packages"
manager = "NesoraFuruVoiceManager"
voice = "NesoraFuruVoiceMaker"
prosody = "NesoraFuruProsodyMaker"
engine = "NesoraFuru"
dictionary = "open_jtalk_dic_utf_8-1.11"
dictionary_slot = "dictionary/" + dictionary


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(json.dumps(data).encode())


def install(slot, version):
    info = json.loads((examples / (slot + ".json")).read_bytes())
    info["version"] = version
    for entry in info["files"]:
        path = root / entry["path"]
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(b"test")
        entry.update(size=4, sha256=hashlib.sha256(b"test").hexdigest())
    write(root / "packages" / (slot + ".json"), info)


def release(*assets, **attrs):
    value = dict(draft=False, prerelease=False, tag_name="v1", published_at="2026-12-01T09:00:00Z",
                 html_url="https://invalid.example/ignored",
                 assets=[dict(name=n, state="uploaded", size=100) for n in assets])
    value.update(attrs)
    return value


def page(repo, data, number=1):
    write(responses / f"{repo}-{number}.json", data)


def snapshot():
    return {p.relative_to(root): p.read_bytes() for p in root.rglob("*") if p.is_file()}


def check():
    original = snapshot()
    output = subprocess.check_output([harness, root, "updates", responses], timeout=15)
    assert original == snapshot()
    rows = json.loads(output)
    assert set(rows) == {"manager", "voice-maker", "prosody-maker", "engine", dictionary_slot}
    assert all(row["page"].startswith("https://github.com/MucchoSp/") for row in rows.values())
    return rows


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp) / "音諳ふる テスト"
    responses = Path(tmp) / "responses"
    write(root / "voices/example/voice.json", {"version": "9.0.0"})
    write(root / "settings/engines.json", {"defaultVersion": "0-4.0.4.0"})
    for repo in [manager, voice, prosody, engine]:
        page(repo, [])
    assert all(r["status"] == "公開版なし" for r in check().values())

    new = manager + "-0.10.0-win-x64.zip"
    page(manager, [
        release(manager + "-99.0.0-win-x64.zip", draft=True),
        release(manager + "-98.0.0-win-x64.zip", prerelease=True),
        release(manager + "-03.0.0-win-x64.zip", manager + "-5.0.0-win-arm64.zip",
                manager + "-6.0.0-win-x64.zip.sha256", "NesoraFuru-Full-2026.12.1-win-x64.zip"),
        release(manager + "-0.9.0-win-x64.zip"),
        release(new, new + ".sha256", tag_name="release/0.10.0"),
    ])
    page(voice, [release(voice + "-0.1.0-win-x64.zip")])
    page(prosody, [release(prosody + "-0.1.0-win-x64.zip")])
    page(engine, [
        release("NesoraFuru-Engine-0-4.0.10.0-win-x64.zip"),
        release("NesoraFuru-Engine-0-4.0.9.0-win-x64.zip",
                f"NesoraFuru-Dictionary-{dictionary}-1.2.0.zip",
                "NesoraFuru-Dictionary-open_jtalk_dic_utf_8-1.12-9.0.0.zip"),
    ])
    assert all(r["status"] == "新規導入可能" for r in check().values())
    install("manager", "0.9.0")
    install("voice-maker", "0.1.0")
    install("prosody-maker", "0.2.0")
    install(dictionary_slot, "1.1.0")
    for v in ["0-4.0.4.0", "0-4.0.9.0"]:
        folder = root / "nesora" / v
        write(folder / "manifest.json", dict(id="NesoraFuru", version=v, library="NesoraFuruLib.dll",
                                            abiVersion=1, features=["ruleProsody"], voiceFormatVersions=[2]))
        (folder / "NesoraFuruLib.dll").write_bytes(b"test")
    rows = check()
    assert rows["manager"]["status"] == "更新あり"
    assert rows["manager"]["version"] == "0.10.0" and rows["manager"]["archive"] == new
    assert rows["manager"]["page"].endswith("/releases/tag/release%2F0.10.0")
    assert ".sha256 あり" in rows["manager"]["details"]
    assert rows["voice-maker"]["status"] == "公開版と同じ"
    assert rows["prosody-maker"]["status"] == "公開版より新しい"
    assert rows["engine"]["local"] == "0-4.0.9.0" and rows["engine"]["status"] == "新版を追加可能"
    assert rows[dictionary_slot]["version"] == "1.2.0" and rows[dictionary_slot]["status"] == "更新あり"

    # One offline repository and a malformed response do not suppress the other rows.
    (responses / f"{prosody}-1.json").unlink()
    page(voice, {"message": "error"})
    (root / "packages/manager.json").unlink()
    rows = check()
    assert rows["manager"]["status"] == "比較できません"
    assert rows["voice-maker"]["status"] == rows["prosody-maker"]["status"] == "確認失敗"
    assert rows["engine"]["status"] == "新版を追加可能"
    page(engine, [release("NesoraFuru-Engine-0-4.0.10.0-win-x64.zip")] * 100)
    assert check()["engine"]["status"] == "確認失敗"  # incomplete pagination
    page(engine, [release(f"NesoraFuru-Dictionary-{dictionary}-1.3.0.zip")], 2)
    assert check()[dictionary_slot]["version"] == "1.3.0"

print("PASS online update check (offline fixtures)")


def publish(zip_bytes, version="0.2.0", *, checksum=True, digest=True):
    name = f"{manager}-{version}-win-x64.zip"
    sidecar = (hashlib.sha256(zip_bytes).hexdigest() + "  " + name + "\n").encode()
    files = [(name, zip_bytes)]
    if checksum:
        files.append((name + ".sha256", sidecar))
    record = release(*(f for f, _ in files))
    for i, (_, data) in enumerate(files, start=101):
        asset = record["assets"][i - 101]
        asset.update(id=i, size=len(data), browser_download_url="https://invalid.example/ignored")
        if digest:
            asset.update(digest="sha256:" + hashlib.sha256(data).hexdigest())
        (assets / str(i)).write_bytes(data)
    page(manager, [record])
    return record


def download(mode, fail=False, folder=None):
    before = snapshot()
    args = [harness, root, "updates", responses, "manager", mode]
    if folder:
        args.append(folder)
    proc = subprocess.run(args, capture_output=True, encoding="utf8", errors="replace", timeout=20)
    assert proc.returncode == (1 if fail else 0), (mode, proc.stdout, proc.stderr)
    if fail or folder or mode != "apply":
        assert before == snapshot()
    assert not list(root.glob(".install-*"))
    return proc.stderr if fail else proc.stdout


def package(version="0.2.0", slot="manager", extra=False):
    result = io.BytesIO()
    info = json.loads((examples / (slot + ".json")).read_bytes())
    info["version"] = version
    with zipfile.ZipFile(result, "w") as z:
        for entry in info["files"]:
            data = (entry["path"] + version).encode() * 300
            entry.update(size=len(data), sha256=hashlib.sha256(data).hexdigest())
            z.writestr(entry["path"], data)
        z.writestr("packages/" + slot + ".json", json.dumps(info))
        if extra:
            z.writestr("voices/overwrite.txt", "not allowed")
    return result.getvalue()


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp) / "導入先"
    responses = Path(tmp) / "responses"
    assets = responses / "MucchoSp" / manager
    assets.mkdir(parents=True)
    export = Path(tmp) / "保存先"
    export.mkdir()
    write(root / "voices/example/voice.json", {"id": "untouched"})
    write(root / "settings/engines.json", {"defaultVersion": "0-4.0.4.0"})
    write(root / "bundle.json", {"first": True})
    originals = snapshot()
    data = package()
    publish(data, checksum=False)
    assert not check()["manager"]["download"]
    download("apply", fail=True)
    publish(data)
    assert check()["manager"]["install"]
    download("cancel", fail=True)
    download("preview")
    (assets / "101").write_bytes(data[:-1])
    download("apply", fail=True)  # truncation
    (assets / "101").write_bytes(data + b"x")
    download("apply", fail=True)  # size limit
    (assets / "101").write_bytes(data[:-1] + bytes([data[-1] ^ 1]))
    download("apply", fail=True)
    publish(data, digest=False)
    side = assets / "102"
    side.write_bytes(b"0" * 64 + side.read_bytes()[64:])
    download("apply", fail=True)
    publish(data, digest=False)
    side.write_bytes(side.read_bytes().replace(b"0.2.0", b"1.2.0"))
    download("apply", fail=True)
    for bad in [package("0.3.0"), package(slot="voice-maker"), package(extra=True)]:
        publish(bad)
        download("apply", fail=True)
        download("save", fail=True, folder=export)
        assert not list(export.iterdir())
    publish(data, digest=False)
    download("save", folder=export)
    assert next(export.glob("*.zip")).read_bytes() == data
    assert next(export.glob("*.zip.sha256")).read_bytes() == side.read_bytes()
    download("save", fail=True, folder=export)
    assert next(export.glob("*.zip")).read_bytes() == data
    assert "新規導入" in download("apply")
    assert not check()["manager"]["install"]
    publish(package("0.10.0"), "0.10.0")
    assert "更新" in download("apply")
    assert check()["manager"]["status"] == "公開版と同じ"
    assert len(list((root / ".package-backups").iterdir())) == 1
    for name, data in originals.items():
        assert (root / name).read_bytes() == data
    publish(package("0.11.0"), "0.11.0")
    (root / "README.txt").write_bytes(b"edited")
    assert not check()["manager"]["install"]
    download("apply", fail=True)

print("PASS download, validation, export, install and update")
