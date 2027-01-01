# SPDX-License-Identifier: MIT
"""Create one Windows distribution ZIP and its format-1 package record."""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import re
import io
import struct
import sys
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

# The distribution commands run with Python -I (no implicit script directory).
sys.path.insert(0, str(Path(__file__).resolve().parent))
import nesora_notices as notices
import nesora_privacy as privacy

DICTIONARY_ID = "open_jtalk_dic_utf_8-1.11"
DICTIONARY_FILES = ("char.bin", "COPYING", "left-id.def", "matrix.bin", "pos-id.def",
                    "rewrite.def", "right-id.def", "sys.dic", "unk.dic")
APPS = {
    "manager": ("NesoraFuruVoiceManager", "NesoraVoiceManager.exe"),
    "voice-maker": ("NesoraFuruVoiceMaker", "applications/VoiceMaker/NesoraFuruVoiceMaker.exe"),
    "prosody-maker": ("NesoraFuruProsodyMaker", "applications/ProsodyMaker/NesoraFuruProsodyMaker.exe"),
}
# Keep in sync with the preview loader in include/NesoraMakerEngine.h.
PREVIEW = {
    "engine": {"minimumVersion": "0-4.0.4.0", "abiVersion": 1,
               "voiceFormatVersion": 2, "features": ["ruleProsody", "prosodyJson"]},
    "dictionaryId": DICTIONARY_ID,
}
WX_NOTICES = (
    "docs/licence.txt", "docs/lgpl.txt", "docs/gpl.txt",
    "src/expat/expat/COPYING", "src/jpeg/README", "src/png/LICENSE",
    "src/tiff/LICENSE.md", "src/zlib/LICENSE", "3rdparty/libwebp/COPYING",
    "3rdparty/libwebp/PATENTS", "3rdparty/nanosvg/LICENSE.txt",
    "3rdparty/pcre/LICENCE.md",
)
VERSION = r"(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}"


def encode(obj):
    return (json.dumps(obj, ensure_ascii=False, indent=2) + "\n").encode("utf-8")


def digest(stream):
    result = hashlib.sha256()
    for chunk in iter(lambda: stream.read(1024 * 1024), b""):
        result.update(chunk)
    return result.hexdigest()


def check_binary(path, library):
    # Refuse to label an x86, ARM64 or non-Windows build as win-x64.
    with path.open("rb") as stream:
        if stream.read(2) != b"MZ":
            raise ValueError(f"Invalid executable: {path}")
        stream.seek(60)
        stream.seek(int.from_bytes(stream.read(4), "little"))
        header = stream.read(24)
    if (len(header) != 24 or header[:6] != b"PE\0\0\x64\x86" or
            bool(struct.unpack_from("<H", header, 22)[0] & 0x2000) != library):
        raise ValueError(f"Expected a Windows x64 {'DLL' if library else 'EXE'}: {path}")


def engine_manifest(binary, expected):
    # Only load the DLL just built by CMake, never a library found in an installation.
    lib = ctypes.CDLL(str(binary.resolve()))
    lib.nesora_get_version.restype = ctypes.c_char_p
    lib.nesora_get_abi_version.restype = ctypes.c_uint
    version = lib.nesora_get_version().decode("ascii")
    abi = lib.nesora_get_abi_version()
    if not re.fullmatch(r"0-4\." + VERSION, version) or version != expected:
        raise ValueError("DLL version mismatch with engine release")
    if abi != 1:
        raise ValueError("Unsupported engine ABI")
    for symbol in ("nesora_set_rule_analyzer", "nesora_set_rule_analyzer_from_file",
                   "nesora_prosody_export_json", "nesora_synthesize_not_adjust_pitch"):
        getattr(lib, symbol)
    return {"id": "NesoraFuru", "version": version, "abiVersion": abi,
            "voiceFormatVersions": [1, 2],
            "features": ["synthesize", "aques", "ruleProsody", "prosodyJson"],
            "library": "NesoraFuruLib.dll"}


def archive_name(kind, version, dictionary_id=DICTIONARY_ID):
    if kind == "dictionary":
        return f"NesoraFuru-Dictionary-{dictionary_id}-{version}.zip"
    name = "NesoraFuru-Engine" if kind == "engine" else APPS[kind][0]
    return f"{name}-{version}-win-x64.zip"


def collect(args):
    """Use explicit inputs only. Never walk the user's installation or build tree."""
    kind, root, version = args.id, args.source, args.version
    if kind != "engine" and not re.fullmatch(VERSION, version):
        raise ValueError("Expected a numeric X.Y.Z package version")
    info = {"formatVersion": 1, "id": kind, "version": version,
            "platform": "any" if kind == "dictionary" else "win-x64", "requires": {}}
    files = {}
    if kind == "dictionary":
        directory = args.dictionary_dir
        if not directory or not directory.is_dir() or directory.name != DICTIONARY_ID:
            raise ValueError(f"Set NESORA_DICTIONARY_DIR to the {DICTIONARY_ID} directory")
        slot = f"dictionary/{DICTIONARY_ID}"
        info["dictionaryId"] = DICTIONARY_ID
        for name in DICTIONARY_FILES:
            files[f"dictionaries/{DICTIONARY_ID}/{name}"] = directory / name
    else:
        if not args.binary:
            raise ValueError("Missing CMake target file")
        check_binary(args.binary, kind == "engine")
        if kind == "engine":
            meta = engine_manifest(args.binary, version)
            version = info["version"] = meta["version"]
            slot = f"engine/{version}"
            files[f"nesora/{version}/NesoraFuruLib.dll"] = args.binary
            files[f"nesora/{version}/manifest.json"] = encode(meta)
            files[f"licenses/{slot}/OpenJTalk/COPYING"] = root / "lib/open_jtalk/src/COPYING"
            files[f"licenses/{slot}/MeCab/COPYING"] = root / "lib/open_jtalk/src/mecab/COPYING"
        else:
            slot = kind
            target = APPS[kind][1]
            files[target] = args.binary
            if not args.wx:
                raise ValueError("Set WX_SOURCE to the wxWidgets source tree for license notices")
            for notice in WX_NOTICES:
                files[f"licenses/{slot}/wxWidgets/{notice}"] = args.wx / notice
            if kind == "manager":
                files["README.txt"] = root / "packaging/README.txt"
            else:
                info["requires"] = {"preview": PREVIEW}
            if kind == "voice-maker":
                names = (root / "packaging/controls.txt").read_text(encoding="utf-8").splitlines()
                if not names or len(set(names)) != len(names):
                    raise ValueError("Expected a non-empty list of unique standard controls")
                for item in names:
                    if not re.fullmatch(r"[a-zA-Z0-9_-]+\.json", item):
                        raise ValueError(f"Invalid control name: {item}")
                    path = root / "abstract-controls" / item
                    if not isinstance(json.loads(path.read_bytes()), (dict, list)):
                        raise ValueError(f"Invalid control file: {path}")
                    files[f"applications/VoiceMaker/abstract-controls/{item}"] = path
        files[f"licenses/{slot}/LICENSE.txt"] = root / ("LICENSE" if kind == "manager" else "LICENSE.txt")
        if kind in ("manager", "voice-maker"):
            notice = root / "lib/nlohmann/LICENSE.MIT"
        elif kind == "engine":
            notice = root / "lib/json/LICENSE.MIT"
        else:
            if not args.json_license:
                raise ValueError("Set --json-license for the prosody maker")
            notice = args.json_license
        files[f"licenses/{slot}/nlohmann-json/LICENSE.MIT"] = notice
    notices.add(files, args, slot, version)
    if len({name.casefold() for name in files}) != len(files):
        raise ValueError("Conflicting archive paths")
    return info, files, f"packages/{slot}.json", archive_name(kind, version)


def write_entry(archive, name, stream):
    entry = ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
    entry.compress_type = ZIP_DEFLATED
    entry.create_system = 0
    entry.external_attr = 0x20
    result = hashlib.sha256()
    size = 0
    with archive.open(entry, "w") as dest:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            dest.write(block)
            size += len(block)
            result.update(block)
    if not size:
        raise ValueError(f"Empty package input: {name}")
    return {"path": name, "size": size, "sha256": result.hexdigest()}


def build(args):
    if args.config != "Release":
        raise ValueError("Use a Release build for distribution")
    info, inputs, record, filename = collect(args)
    args.output.mkdir(parents=True, exist_ok=True)
    # Validate before replacing any successful output. No work files are archived.
    with tempfile.TemporaryDirectory(prefix=".pack-", dir=args.output) as work:
        work = Path(work)
        archive_path = work / filename
        metadata = work / record
        metadata.parent.mkdir(parents=True)
        info["files"] = []
        with ZipFile(archive_path, "w") as archive:
            for name, source in sorted(inputs.items()):
                if isinstance(source, bytes):
                    stream = io.BytesIO(source)
                else:
                    if not source.is_file() or source.is_symlink():
                        raise ValueError(f"Missing or linked package input: {source}")
                    stream = source.open("rb")
                with stream:
                    info["files"].append(write_entry(archive, name, stream))
            metadata.write_bytes(encode(info))
            write_entry(archive, record, io.BytesIO(metadata.read_bytes()))

        with ZipFile(archive_path) as archive:
            notices.verify(archive, info["id"], record[len("packages/"):-len(".json")], info["version"])
            privacy.check_package(archive)
            if sorted(archive.namelist()) != sorted([*inputs, record]) or archive.read(record) != metadata.read_bytes():
                raise ValueError("Package entry list or metadata mismatch")
            for item in info["files"]:
                with archive.open(item["path"]) as stream:
                    if digest(stream) != item["sha256"] or stream.tell() != item["size"]:
                        raise ValueError(f"File integrity check failed: {item['path']}")
        with archive_path.open("rb") as stream:
            checksum = digest(stream)
        checksum_file = work / (filename + ".sha256")
        checksum_file.write_bytes(f"{checksum}  {filename}\n".encode("ascii"))
        outputs = [metadata, checksum_file, archive_path]
        previous = []
        try:
            for source in outputs:
                dest = args.output / source.relative_to(work)
                dest.parent.mkdir(parents=True, exist_ok=True)
                if dest.is_symlink() or (dest.exists() and not dest.is_file()):
                    raise ValueError(f"Not a regular output file: {dest}")
                old = work / ("old-" + source.name)
                if dest.exists():
                    os.replace(dest, old)
                previous.append((dest, old))
                os.replace(source, dest)
        except (OSError, ValueError):
            for dest, old in reversed(previous):
                if old.exists():
                    os.replace(old, dest)
                else:
                    dest.unlink(missing_ok=True)
            raise
    print(f"Verified {len(inputs)} files: {args.output / filename}\n{checksum}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--id", required=True, choices=[*APPS, "engine", "dictionary"])
    parser.add_argument("--version", default="")
    parser.add_argument("--config", required=True)
    parser.add_argument("--json-license", type=Path)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--binary", type=Path)
    parser.add_argument("--wx", type=Path)
    parser.add_argument("--dictionary-dir", type=Path)
    try:
        build(parser.parse_args())
    except (ValueError, OSError, AttributeError) as exc:
        sys.exit(f"Packaging failed: {exc}")
