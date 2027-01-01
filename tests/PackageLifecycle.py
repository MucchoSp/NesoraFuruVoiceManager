# SPDX-License-Identifier: MIT
"""Exercise actual Windows packages using the production installer and local release responses."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
from zipfile import ZipFile

from DataProtection import BUILDS, verify
from GitHubReleases import run as prepare
from PreviewChannel import call

HARNESS = BUILDS / "ship-manager/PackageHarness.exe"


def digest(stream):
    h = hashlib.sha256()
    for block in iter(lambda: stream.read(1024 * 1024), b""):
        h.update(block)
    return h.hexdigest()


def snapshot(root):
    files = {}
    for p in root.rglob("*"):
        name = p.relative_to(root)
        if name.parts[0] != ".package-backups" and p.is_file():
            with p.open("rb") as stream:
                files[name.as_posix()] = digest(stream)
    return files


def match(root, expected):
    actual = snapshot(root)
    assert actual == expected, sorted(k for k in actual.keys() | expected.keys()
                                      if actual.get(k) != expected.get(k))


def invoke(root, *args, reject=None):
    result = subprocess.run([HARNESS, root, *args], capture_output=True, encoding="utf8",
                            errors="replace", timeout=90)
    assert result.returncode == (1 if reject else 0), (args, result.stderr, result.stdout)
    if reject:
        assert reject in result.stderr, (args, result.stderr)
    assert not list(root.glob(".install-*")) and not list(root.glob(".nesora-*"))
    return result.stdout


def operate(root, action, slot, source="-", mode="apply", **options):
    message = invoke(root, action, slot, source, mode, **options)
    return message.partition("saved=")[2].strip()


def history(root):
    records = [line.split("\t", 2) for line in invoke(root, "history").splitlines()]
    return {key: slot for key, slot, label in records}


def samples(root, current):
    # Only execute the verified current manager; neither old nor damaged binaries.
    style = root / "voices/Nesora Furu/voices/default"
    version, pcm = call(root / "NesoraVoiceManager.exe",
                        dict(folder=str(style), text="音声の確認です。", aques=False),
                        root.parent, return_pcm=True)
    assert version == current and pcm
    return pcm


def extract_checked(archive, directory):
    with archive.open("rb") as stream:
        assert digest(stream) == Path(str(archive) + ".sha256").read_text().split()[0]
    with ZipFile(archive) as old:
        old.extractall(directory)
    return directory / "NesoraFuru"


def exercise(candidate, previous, base, same_version=None):
    full, _ = verify(candidate)
    records = json.loads((candidate / "report.json").read_bytes())["packages"]
    engine = records["engine"]["version"]
    engine_slot = "engine/" + engine
    empty, responses, export = prepare(HARNESS, base, candidate)
    archives, payload = {}, {}
    for kind, record in records.items():
        if kind == "bundle":
            continue
        path = export / record["archive"]
        with ZipFile(path) as archive:
            meta, = [n for n in archive.namelist() if n.startswith("packages/")]
            slot = meta[len("packages/"):-len(".json")]
            archives[slot] = path
            for name in archive.namelist():
                with archive.open(name) as stream:
                    payload[name] = digest(stream)
    with ZipFile(full) as bundle:
        for name, checksum in payload.items():
            with bundle.open("NesoraFuru/" + name) as stream:
                assert digest(stream) == checksum, name
        for name in bundle.namelist():
            if name.startswith("NesoraFuru/voices/"):
                bundle.extract(name, base / "個別")

    def download(root, slot, mode="apply"):
        key = "engine" if slot.startswith("engine/") else slot
        return invoke(root, "updates", responses, key, mode)

    for slot in archives:
        download(empty, slot)
    match(empty, payload)
    assert not history(empty)
    for slot, path in archives.items():
        assert "変更なし" in invoke(empty, path, "apply"), slot
    match(empty, payload)
    assert not history(empty)
    shutil.copytree(base / "個別/NesoraFuru/voices", empty / "voices")
    samples(empty, engine)
    print("PASS five individual installs, bundle parity, repeated install", len(payload), flush=True)

    if same_version:
        other = extract_checked(same_version, base / "同じ版")
        before = snapshot(other)
        different = []
        for slot, archive in archives.items():
            name = f"packages/{slot}.json"
            if before.get(name) != payload[name]:
                invoke(other, archive, "apply", reject="同じ版で内容の異なる")
                different.append(slot)
        assert different and not history(other)
        match(other, before)
        print("PASS different builds of the same version rejected", different, flush=True)

    # Exercise all operations on a real installation with profiles and private additions.
    root = extract_checked(previous, base / "旧版")
    old_engine, = (root / "packages/engine").glob("*.json")
    assert old_engine.stem != engine
    old_slot = "engine/" + old_engine.stem
    for name in ["voices/個人用/メモ.txt", ".deleted-characters/保管/profile.json",
                 ".deleted-styles/保管/voice.json", "applications/VoiceMaker/custom.txt",
                 "settings/user.json", "作業用/試聴.wav"]:
        f = root / name
        f.parent.mkdir(exist_ok=True, parents=True)
        f.write_bytes(b"keep")
    voice = root / "voices/Nesora Furu/voices/default/voice.json"
    draft = json.loads(voice.read_bytes())
    draft["description"] = "手元で編集した声"
    voice.write_text(json.dumps(draft, ensure_ascii=False), encoding="utf8")
    invoke(root, "default", old_engine.stem)
    original = snapshot(root)
    expected = original.copy()
    for slot in archives.keys() - {engine_slot}:
        name = f"packages/{slot}.json"
        for item in json.loads((root / name).read_bytes())["files"]:
            del expected[item["path"]]
        del expected[name]
    expected.update(payload)
    assert not history(root)
    invoke(root, archives["voice-maker"], "cancel")
    with (root / "applications/VoiceMaker/NesoraFuruVoiceMaker.exe").open("rb"):
        invoke(root, archives["voice-maker"], "apply", reject="使用中")
    assert not history(root)
    match(root, original)
    for slot in archives:
        download(root, slot)
    match(root, expected)
    backups = history(root)
    assert len(backups) == 4 and set(backups.values()) == archives.keys() - {engine_slot}
    rows = json.loads(invoke(root, "updates", responses))
    assert len(rows) == 5 and all(row["status"] == "公開版と同じ" for row in rows.values()), rows
    assert invoke(root, "default").split("\t")[:2] == [old_engine.stem, engine]
    operate(root, "remove", old_slot, reject="既定")
    match(root, expected)
    print("PASS real update, four automatic backups, side-by-side engines, protected default", flush=True)
    invoke(root, "default", engine)
    current = expected.copy()
    settings = "settings/engines.json"
    current[settings] = hashlib.sha256((root / settings).read_bytes()).hexdigest()
    pcm = samples(root, engine)

    vm = "voice-maker"
    exe = root / "applications/VoiceMaker/NesoraFuruVoiceMaker.exe"
    good = operate(root, "backup", vm)
    exe.write_bytes(b"damaged test copy")
    assert "変更あり" in invoke(root)
    invoke(root, archives[vm], "apply", reject="修復")
    saved = operate(root, "repair-backup", vm, good)
    assert saved and good != saved
    match(root, current)
    dictionary, = [key for key in archives if key.startswith("dictionary/")]
    (root / "dictionaries" / dictionary.split("/")[1] / "sys.dic").unlink()
    assert "ファイル不足" in invoke(root)
    assert operate(root, "repair", dictionary, archives[dictionary])
    match(root, current)
    assert samples(root, engine) == pcm
    print("PASS edited app, missing dictionary, backup/ZIP repairs and identical PCM", flush=True)

    for slot in archives:
        if slot == engine_slot:
            invoke(root, "default", old_engine.stem)
        removed = operate(root, "remove", slot)
        assert removed and not (root / f"packages/{slot}.json").exists()
        operate(root, "restore", slot, removed)
        if slot == engine_slot:
            invoke(root, "default", engine)
        match(root, current)
    assert samples(root, engine) == pcm
    print("PASS uninstall and restore of every package, protected private files and PCM", flush=True)
    invoke(root, "default", old_engine.stem)
    operate(root, "remove", engine_slot)
    for key, slot in backups.items():
        operate(root, "restore", slot, key)
    match(root, original)
    for slot, path in archives.items():
        invoke(root, path, "apply")
    match(root, expected)
    invoke(root, "default", engine)
    assert samples(root, engine) == pcm
    print("PASS exact rollback and second upgrade using local ZIPs", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("previous", type=Path, help="Old bundle with older versions of all five packages")
    parser.add_argument("--same-version", type=Path, help="Prior build of the same unpublished versions")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="NesoraPackages-") as tmp:
        exercise(args.candidate.resolve(), args.previous.resolve(), Path(tmp), args.same_version)
