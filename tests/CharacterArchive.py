"""Run the native import/export paths in a private directory, without changing file associations."""
from pathlib import Path
import json
import subprocess
import sys
import tempfile
import zipfile
import struct
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "shared/tools"))
import nesora_privacy as privacy

HARNESS = Path(sys.argv[1]).resolve()
TEMPLATES = Path(__file__).resolve().parents[1] / "resources/templates"


def run(action, source, target, ok=True):
    result = subprocess.run([HARNESS, action, source, target], capture_output=True)
    assert result.returncode == (0 if ok else 1), (action, result.returncode, result.stderr.decode("utf8", "replace"))


def create(root):
    base = root / "voices/試作 A"
    base.mkdir(parents=True)
    profile = dict(name="試作 A", ID="character", version="春版", author="作者", formatVersion=1,
                   defaultVoiceId="other", license=dict(file="規約.txt"))
    (base / "profile.json").write_text(json.dumps(profile), encoding="utf8")
    (base / "規約.txt").write_text("共通規約", encoding="utf8")
    (base / "README.md").write_bytes(b"info")
    (base / "secret.txt").write_bytes(b"not for distribution")
    for name in ("default", "other"):
        style = base / "voices" / name
        style.mkdir(parents=True)
        voice = json.loads((TEMPLATES / "NesoraFuru.json").read_bytes())
        voice.update(ID=name, styleName=name)
        if name == "other":
            voice.update(license=dict(file="TERMS-OF-USE.txt"))
            (style / "TERMS-OF-USE.txt").write_text("個別規約", encoding="utf8")
        (style / "voice.json").write_text(json.dumps(voice), encoding="utf8")
        (style / "prosody.json").write_bytes((TEMPLATES / "prosody.json").read_bytes())
        (style / "voice.json.bak").write_bytes(b"backup")
    return base


def exercise(root):
    src = create(root / "source")
    out = root / "試作 A.nsvoice"
    run("export", src, out)
    first = out.read_bytes()
    with zipfile.ZipFile(out) as z:
        assert z.testzip() is None
        files = {path: z.read(path) for path in z.namelist()}
        assert len(files) == 8 and all(path.startswith("試作 A/") for path in files)
        assert "試作 A/規約.txt" in files and "試作 A/voices/other/TERMS-OF-USE.txt" in files
        for name, data in files.items():
            assert data == (src.parent / name).read_bytes()
    run("export", src, out, False)
    assert out.read_bytes() == first
    home = root / "install"
    home.mkdir()
    run("import", out, home)
    installed = home / "voices" / src.name
    for name, data in files.items():
        assert data == (home / "voices" / name).read_bytes()
    run("import", out, home, False)
    assert len(list((home / "voices").iterdir())) == 1
    plain = root / "copy.zip"
    run("export", installed, plain)
    assert plain.read_bytes() == first
    other = root / "second"
    other.mkdir()
    run("import", plain, other)
    assert (other / "voices" / src.name / "profile.json").read_bytes() == (src / "profile.json").read_bytes()

    bad = root / "bad.nsvoice"
    empty = root / "empty"
    empty.mkdir()
    def reject(entries, destination=empty):
        with zipfile.ZipFile(bad, "w") as z:
            for path, data in entries.items():
                z.writestr(path, data)
        run("import", bad, destination, False)
        assert not list(empty.iterdir())

    for path in ["../x", "試作 A/../x", "試作 A/program.exe", "other/profile.json",
                 "試作 A/PROFILE.JSON", "試作 A/CON.txt", "試作 A/resources/unused.jpg"]:
        reject({**files, path: b"no"})
    link = zipfile.ZipInfo("試作 A/LICENSE")
    link.external_attr = 0o120777 << 16
    reject({**files, link: b"target"})
    reject({k: v for k, v in files.items() if not k.endswith("/prosody.json")})
    reject({**files, "試作 A/profile.json": b"broken"})
    reject({**files, "試作 A/規約.txt": b"x" * (1024 * 1024 + 1)})
    reject({k.replace("試作 A/", "renamed/"): v for k, v in files.items()}, home)
    for field, value in [("defaultVoiceId", "missing"), ("ID", "other"),
                         ("resources", {"icon": "resources/missing.png"}),
                         ("license", {"file": "no.txt"}), ("license", {"file": "../規約.txt"})]:
        profile = json.loads(files["試作 A/profile.json"])
        profile[field] = value
        reject({**files, "試作 A/profile.json": json.dumps(profile).encode()})
    (src / "規約.txt").unlink()
    run("export", src, root / "missing.zip", False)
    assert not (root / "missing.zip").exists()
    assert not list(root.glob(".nsvoice-*"))
    print("PASS nsvoice and ZIP round trip, identity, documents, filtering, collisions and invalid archives")


def privacy_checks(root):
    src = create(root)
    profile = src / "profile.json"
    character = json.loads(profile.read_bytes())
    out = root / "release.nsvoice"
    for target, data in (
            (profile, dict(character, description=r"C:\Users\private\Desktop")),
            (profile, dict(character, extra={"field": [r"\\server\personal"]})),
            (profile, dict(character, description="file:///home/private")),
            (profile, dict(character, privateMemo="private")),
            (src / "voices/default/voice.json", {"sampleText": {"text": "%USERPROFILE%/secret"}}),
            (src / "voices/other/prosody.json", {"extra": {"access_token": "private"}})):
        before = target.read_bytes()
        target.write_text(json.dumps(dict(json.loads(before), **data)), encoding="utf8")
        run("export", src, out, False)
        assert not out.exists()
        target.write_bytes(before)
    notes = src / "README.md"
    notes.write_bytes(b"notes /Users/private/work")
    run("export", src, out, False)
    notes.write_bytes(b"https://example.org/home/contact")

    def chunk(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))
    head = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 2, 0, 0, 0))
    pixels = chunk(b"IDAT", zlib.compress(b"\0\xff\x80\0")) + chunk(b"IEND", b"")
    png = head + b"".join(chunk(t, b"private") for t in
                          (b"iTXt", b"zTXt", b"tEXt", b"eXIf", b"tIME")) + pixels + b"private"
    def marker(tag, payload):
        return bytes((255, tag)) + struct.pack(">H", len(payload)+2) + payload
    # Synthetic marker stream with byte stuffing, restart, two scans and a late comment.
    start = b"\xff\xd8" + marker(0xe2, b"ICC_PROFILE\0public")
    scan = marker(0xda, b"scan") + b"aaa\xff\x00bb\xff\xd1c"
    jpg = start + marker(0xe1, b"Exif\0\0private") + marker(0xed, b"private") + scan
    jpg += marker(0xfe, b"private") + scan + b"\xff\xd9private"
    files = {"resources/icon.png": (png, head + pixels),
             "resources/picture.jpg": (jpg, start + scan * 2 + b"\xff\xd9")}
    (src / "resources").mkdir()
    character["resources"] = dict(zip(("icon", "character"), files))
    profile.write_text(json.dumps(character), encoding="utf8")
    for path, (data, expected) in files.items():
        (src / path).write_bytes(data)
        assert privacy.clean_image(data, path) == expected
    # Both paths must reject truncated records instead of shipping the input.
    for path, (data, expected) in files.items():
        (src / path).write_bytes(data[:14])
        run("export", src, out, False)
        assert not out.exists()
        try:
            privacy.clean_image(data[:14], path)
        except ValueError:
            pass
        else:
            raise AssertionError(path)
        (src / path).write_bytes(data)
    run("export", src, out)
    with zipfile.ZipFile(out) as archive:
        for path, (data, expected) in files.items():
            assert (src / path).read_bytes() == data
            assert archive.read(src.name + "/" + path) == expected
    print("PASS private paths, nested fields, PNG and JPEG metadata, originals unchanged")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraArchive-") as tmp:
        exercise(Path(tmp))
        privacy_checks(Path(tmp) / "privacy")
