# SPDX-License-Identifier: MIT
"""Assemble previously built ZIPs into a format-1 Windows x64 distribution."""
import argparse
from contextlib import nullcontext
import hashlib
import io
import json
import os
from pathlib import Path
import re
import stat
import sys
import tempfile
from zipfile import BadZipFile, ZipFile, ZipInfo, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "shared/tools"))
import nesora_notices as notices
import nesora_privacy as privacy

KINDS = ("manager", "voice-maker", "prosody-maker", "engine", "dictionary")
APPS = {
    "manager": "NesoraVoiceManager.exe",
    "voice-maker": "applications/VoiceMaker/NesoraFuruVoiceMaker.exe",
    "prosody-maker": "applications/ProsodyMaker/NesoraFuruProsodyMaker.exe",
}
DICTIONARY = ("char.bin", "COPYING", "left-id.def", "matrix.bin", "pos-id.def",
              "rewrite.def", "right-id.def", "sys.dic", "unk.dic")
NUMBER = r"(?:0|[1-9][0-9]*)"
VERSION = NUMBER + r"(?:\." + NUMBER + r"){2}"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def parse(data):
    return json.loads(data.decode("utf-8"), object_pairs_hook=privacy.unique_object)


def digest(stream):
    sha = hashlib.sha256()
    for chunk in iter(lambda: stream.read(1024 * 1024), b""):
        sha.update(chunk)
    return sha.hexdigest()


def check_path(name):
    for part in name.split("/"):
        require(part and not part.endswith((" ", ".")) and
                not re.search(r'[\\:*?"<>|\x00-\x1f]', part) and
                not re.match(r"(?i)^(?:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|$)", part),
                f"Unsafe Windows path: {name}")


def engine_version(value):
    require(re.fullmatch("0-4\\." + VERSION, value), f"Invalid engine version: {value}")
    return tuple(map(int, value[4:].split(".")))


class Payload:
    """Check member names and hashes, optionally streaming to a staging ZIP."""
    def __init__(self, archive):
        self.archive = archive
        self.paths = set()
        self.directories = set()

    def add(self, name, stream, expected=None):
        check_path(name)
        key = name.casefold()
        parents = {key[:i] for i, char in enumerate(key) if char == "/"}
        require(key not in self.paths and key not in self.directories and not parents & self.paths,
                f"Duplicate or conflicting destination: {name}")
        self.paths.add(key)
        self.directories.update(parents)
        member = ZipInfo("NesoraFuru/" + name, date_time=(1980, 1, 1, 0, 0, 0))
        member.compress_type = ZIP_DEFLATED
        member.create_system = 0
        member.external_attr = 0x20
        sha = hashlib.sha256()
        size = 0
        output = self.archive.open(member, "w") if self.archive is not None else nullcontext()
        with output as dest:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                if dest is not None:
                    dest.write(block)
                sha.update(block)
                size += len(block)
        if expected is not None:
            require(expected == {"path": name, "size": size, "sha256": sha.hexdigest()} and
                    type(expected["size"]) is int, f"Size or hash mismatch: {name}")


def check_files(kind, slot, paths):
    required = set()
    prefix = "licenses/" + slot + "/"
    allowed = {p for p in paths if p.startswith(prefix)}
    if kind in APPS:
        required.add(APPS[kind])
    if kind == "manager":
        required.add("README.txt")
        require(not any(p.startswith("docs/") for p in paths),
                "Rebuild the manager ZIP without docs/ before creating the bundle")
    if kind == "voice-maker":
        controls = {p for p in paths if re.fullmatch(r"applications/VoiceMaker/abstract-controls/[^/]+\.json", p)}
        require(controls, "VoiceMaker has no standard controls")
        allowed.update(controls)
    if kind == "engine":
        directory = "nesora/" + slot.split("/")[1] + "/"
        required.update((directory + "NesoraFuruLib.dll", directory + "manifest.json"))
    if kind == "dictionary":
        directory = "dictionaries/" + slot.split("/")[1] + "/"
        required.update(directory + filename for filename in DICTIONARY)
    require(required <= paths, f"{kind}: missing {required - paths}")
    require(paths <= required | allowed, f"{kind}: unexpected {paths - required - allowed}")


def add_package(payload, kind, path):
    require(re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9._-]*\.zip", path.name), f"Invalid ZIP name: {path}")
    checksum = Path(str(path) + ".sha256").read_text(encoding="ascii").rstrip()
    with path.open("rb") as source:
        sha = digest(source)
        require(checksum == f"{sha}  {path.name}", f"ZIP checksum mismatch: {path}")
        source.seek(0)
        with ZipFile(source) as archive:
            names = archive.namelist()
            records = [n for n in names if n.startswith("packages/")]
            require(len(records) == 1 and len(names) == len(set(names)), f"Invalid ZIP entries: {path}")
            record = records[0]
            meta = parse(archive.read(record))
            fields = {"formatVersion", "id", "version", "platform", "requires", "files"}
            if kind == "dictionary":
                fields.add("dictionaryId")
            require(set(meta) == fields and meta["id"] == kind and type(meta["formatVersion"]) is int
                    and meta["formatVersion"] == 1, f"Invalid package identity: {path}")
            version = meta["version"]
            item = dict(id=kind, version=version, archive=path.name, sha256=sha)
            slot = kind
            if kind == "engine":
                engine_version(version)
                slot += "/" + version
            else:
                require(re.fullmatch(VERSION, version), f"Invalid package version: {path}")
            if kind == "dictionary":
                did = meta["dictionaryId"]
                require(re.fullmatch("open_jtalk_dic_utf_8-" + NUMBER + r"\." + NUMBER, did),
                        f"Invalid dictionary ID: {did}")
                item["dictionaryId"] = did
                slot += "/" + did
            require(record == f"packages/{slot}.json", f"Unexpected record location: {record}")
            require(meta["platform"] == ("any" if kind == "dictionary" else "win-x64"),
                    f"Incompatible platform: {kind}")
            files = {f["path"]: f for f in meta["files"]}
            require(len(files) == len(meta["files"]) == len(names) - 1 and
                    set(files) == set(names) - {record}, f"Incorrect file list: {path}")
            check_files(kind, slot, set(files))
            notices.verify(archive, kind, slot, version)
            reviewed = notices.expected_files(kind, slot, version)
            require(all(not n.startswith("licenses/") or n in reviewed for n in names),
                    f"Unreviewed license document in {kind}")
            privacy.check_package(archive)
            # The initial set is a bundle snapshot. Updates own only their slot.
            if kind == "manager":
                for name in notices.POLICY_FILES:
                    with archive.open(f"licenses/{slot}/{name}") as stream:
                        payload.add("licenses/" + name, stream)
            for entry in sorted(archive.infolist(), key=lambda e: e.filename):
                require(not stat.S_ISLNK(entry.external_attr >> 16) and entry.filename == entry.orig_filename,
                        f"Invalid entry: {entry.filename}")
                with archive.open(entry) as stream:
                    payload.add(entry.filename, stream, files.get(entry.filename))
            if kind == "engine":
                meta["manifest"] = parse(archive.read(f"nesora/{version}/manifest.json"))
    return item, meta, slot


def check_requirements(parts):
    engine = parts["engine"]
    manifest = engine["manifest"]
    require(manifest["version"] == engine["version"] and manifest["id"] == "NesoraFuru" and
            manifest["library"] == "NesoraFuruLib.dll" and manifest["abiVersion"] == 1 and
            2 in manifest["voiceFormatVersions"], "Incompatible engine manifest")
    for kind in ("manager", "dictionary", "engine"):
        require(parts[kind]["requires"] == {}, f"Unexpected {kind} requirements")
    for kind in ("voice-maker", "prosody-maker"):
        needs = parts[kind]["requires"]
        preview = needs["preview"]
        rule = preview["engine"]
        require(set(needs) == {"preview"} and set(preview) == {"engine", "dictionaryId"} and
                set(rule) == {"minimumVersion", "abiVersion", "voiceFormatVersion", "features"} and
                preview["dictionaryId"] == parts["dictionary"]["dictionaryId"] and
                engine_version(engine["version"]) >= engine_version(rule["minimumVersion"]) and
                rule["abiVersion"] == manifest["abiVersion"] and
                rule["voiceFormatVersion"] in manifest["voiceFormatVersions"] and
                set(rule["features"]) <= set(manifest["features"]) and
                {"ruleProsody", "prosodyJson"} <= set(manifest["features"]),
                f"Unsatisfied preview requirements: {kind}")


def character_terms(data, prefix, documents):
    """Resolve a declaration only against documents explicitly selected for this release."""
    info = data.get("license", {})
    require(isinstance(info, dict), f"Invalid license object: {prefix}")
    for key in ("name", "version", "file", "url"):
        value = info.get(key, "")
        require(isinstance(value, str) and not re.search(r"[\0\r\n]", value),
                f"Invalid license.{key}: {prefix}")
    url = info.get("url")
    if url:
        require(re.fullmatch(r'https?://[^/\\?#@\s:"<>]+(:[0-9]{1,5})?([/?#][^\s\\"<>]*)?', url, re.I),
                f"Invalid license.url: {prefix}")
    name = info.get("file")
    if not name:
        return None
    check_path(name)
    require(re.fullmatch(r"(?:README|LICENSE|COPYING|[^/]+\.(?:txt|md))", name, re.I),
            f"Invalid license.file: {prefix}{name}")
    require(prefix + name in documents, f"Add license.file to documents: {prefix}{name}")
    return prefix + name


def character_files(voices, selection, engine):
    """Copy only selected styles, referenced artwork and explicitly listed documents."""
    require(selection, "Select initial characters in the bundle inputs")
    ids = set()
    files = {}

    def register(obj, version, path):
        ident = obj["ID"]
        require(isinstance(ident, str) and ident.strip() and ident not in ids and
                obj["formatVersion"] == version, f"Invalid format or duplicate ID: {path}")
        ids.add(ident)

    for character in selection:
        folder = character["folder"]
        check_path(folder)
        require(not privacy.check(folder, "character folder"), "Review character folder name")
        reviews = character.get("reviewedContacts", {})
        require(isinstance(reviews, dict), "Invalid reviewedContacts")
        require("/" not in folder, f"Invalid character folder: {folder}")
        base = voices / folder
        require(base.resolve().parent == voices.resolve(), f"External character: {folder}")

        def read_file(relative):
            check_path(relative)
            path = base / relative
            require(path.resolve().is_relative_to(base.resolve()) and path.is_file(),
                    f"Missing or external character file: {path}")
            data = path.read_bytes()
            require(data, f"Empty file: {path}")
            if relative.lower().endswith((".png", ".jpg", ".jpeg")):
                cleaned = privacy.clean_image(data, relative)
                if cleaned != data:
                    print(f"Removed artwork metadata from {relative}. Check orientation and credits.")
                data = cleaned
                value = ""
            elif relative.endswith(".json"):
                value = parse(data)
            else:
                value = data.decode("utf-8-sig")
            privacy.check_character(relative, data, value, reviews)
            files[f"voices/{folder}/{relative}"] = data
            return value

        profile = read_file("profile.json")
        register(profile, 1, folder)
        documents = character["documents"]
        terms = {"TERMS-OF-USE.txt"}
        declared = character_terms(profile, "", documents)
        if declared:
            terms.add(declared)
        for asset in profile.get("resources", {}).values():
            require(re.fullmatch(r"resources/.+\.(png|jpe?g)", asset, re.I), f"Invalid artwork: {asset}")
            read_file(asset)
        style_ids = set()
        for style in character["styles"]:
            check_path(style)
            require("/" not in style, f"Invalid style folder: {style}")
            prefix = f"voices/{style}/"
            voice = read_file(prefix + "voice.json")
            register(voice, 2, folder + "/" + style)
            terms.add(prefix + "TERMS-OF-USE.txt")
            declared = character_terms(voice, prefix, documents)
            if declared:
                terms.add(declared)
            style_ids.add(voice["ID"])
            minimum = voice.get("engine", {}).get("minimumVersion")
            if minimum:
                require(engine_version(engine) >= engine_version(minimum), f"Engine too old: {style}")
            rules = read_file(prefix + "prosody.json")
            require(rules["formatVersion"] == 1 and rules["type"] == "rule", f"Invalid prosody: {style}")
        require(profile["defaultVoiceId"] in style_ids, f"Missing default style: {folder}")
        for doc in documents:
            require(doc in terms or
                    re.fullmatch(r"(?:resources/)?(?:README|LICENSE|COPYING)(?:\.md|\.txt)?", doc, re.I),
                    f"Invalid character document: {doc}")
            text = read_file(doc)
            if doc in terms:
                require(text.strip() and "\0" not in text, f"Invalid character terms: {doc}")
    return files


def publish(work, output, names):
    previous = []
    try:
        for name in names:
            dest = output / name
            old = work / ("old-" + name)
            require(not dest.is_symlink() and (not dest.exists() or dest.is_file()), f"Invalid output: {dest}")
            if dest.exists():
                old.parent.mkdir(parents=True, exist_ok=True)
                os.replace(dest, old)
            previous.append((dest, old))
            os.replace(work / name, dest)
    except (OSError, ValueError):
        for dest, old in reversed(previous):
            if old.exists():
                os.replace(old, dest)
            else:
                dest.unlink(missing_ok=True)
        raise


def build(inputs, voices, output, archives=None):
    recipe = parse(inputs.read_bytes())
    version = recipe["version"]
    require(re.fullmatch(r"[0-9]{4}\.(0[1-9]|1[0-2])\.[1-9][0-9]*", version), "Use YYYY.MM.N")
    require(set(recipe["archives"]) == set(KINDS), "Exactly five package IDs are required")
    require(voices.is_dir(), f"Invalid voices directory: {voices}")
    bundle = dict(formatVersion=1, id="nesora-furu", version=version, platform="win-x64", packages=[])
    filename = f"NesoraFuru-Full-{version}-win-x64.zip"
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output, prefix=".bundle-") as tmp:
        work = Path(tmp)
        with ZipFile(work / filename, "w") as archive:
            payload = Payload(archive)
            parts = {}
            sections = []
            for kind in KINDS:
                path = Path(recipe["archives"][kind])
                path = archives / path.name if archives else ROOT / path
                item, parts[kind], slot = add_package(payload, kind, path)
                sections.append((kind, slot, item["version"]))
                bundle["packages"].append(item)
                print(f"Verified {path.name}")
            require(len({i["archive"].lower() for i in bundle["packages"]}) == len(KINDS),
                    "Duplicate ZIP names")
            check_requirements(parts)
            notices_text = notices.full_index(sections)
            payload.add("licenses/" + notices.INDEX, io.BytesIO(notices_text))
            voices_data = character_files(voices, recipe["characters"], parts["engine"]["version"])
            for name, data in sorted(voices_data.items()):
                payload.add(name, io.BytesIO(data))
            record = (json.dumps(bundle, ensure_ascii=False, indent=2) + "\n").encode("utf-8")
            (work / "bundle.json").write_bytes(record)
            payload.add("bundle.json", io.BytesIO(record))
        with ZipFile(work / filename) as result:
            require(result.testzip() is None and result.read("NesoraFuru/bundle.json") == record and
                    result.read("NesoraFuru/licenses/" + notices.INDEX) == notices_text,
                    "Bundle verification failed")
            for kind, slot, package_version in sections:
                notices.verify(result, kind, slot, package_version, "NesoraFuru/")
            for name in notices.POLICY_FILES:
                require(result.read(f"NesoraFuru/licenses/{name}") ==
                        result.read(f"NesoraFuru/licenses/manager/{name}"),
                        f"Bundle policy mismatch: {name}")
        with (work / filename).open("rb") as stream:
            checksum = digest(stream)
        (work / (filename + ".sha256")).write_bytes(f"{checksum}  {filename}\n".encode("ascii"))
        publish(work, output, ["bundle.json", filename + ".sha256", filename])
    print(f"Created {output / filename} ({len(payload.paths)} files, {len(recipe['characters'])} characters)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--inputs", type=Path, default=ROOT / "packaging/bundle-inputs.json")
    parser.add_argument("--output", type=Path, default=ROOT / "out/bundle")
    parser.add_argument("--voices", default=os.environ.get("NESORA_BUNDLE_VOICES"))
    parser.add_argument("--archives", help="Use the five selected ZIPs from a single directory")
    args = parser.parse_args()
    if not args.voices:
        parser.error("Specify --voices or NESORA_BUNDLE_VOICES (source voices directory)")
    try:
        build(args.inputs, Path(args.voices), args.output, Path(args.archives) if args.archives else None)
    except (OSError, ValueError, KeyError, TypeError, BadZipFile, RuntimeError) as exc:
        sys.exit(f"Bundle failed: {exc}")
