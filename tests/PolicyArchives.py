"""Read-only release check of the policy documents and the actual bytes selected for release."""
import argparse
import hashlib
from pathlib import Path
import re
import sys
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "shared/tools"))
sys.path.insert(0, str(ROOT / "packaging"))
import build_bundle
import nesora_notices as notices
import nesora_privacy as privacy


def require(ok, message):
    if not ok:
        raise ValueError(message)


def sources():
    docs = {}
    for name in notices.POLICY_FILES:
        data = notices.read(ROOT / "doc" / name)
        text = data.decode("utf-8-sig")
        require(text.strip() and "\0" not in text, f"Invalid document: {name}")
        print(name, notices.digest(data))
        docs[name] = data
    for name, data in docs.items():
        notices.check(data, notices.REVIEWED["policy"][name], name)
    terms = docs["TERMS-OF-USE.txt"].decode("utf-8-sig")
    guide = docs["USAGE-GUIDE.txt"].decode("utf-8-sig")
    articles = re.findall(r"^第(\d+)条(?=\s)", terms, re.M)
    require(articles and len(articles) == len(set(articles)), "Missing or duplicate article headings")
    refs = set(re.findall(r"第(\d+)条", terms + "\n" + guide))
    require(refs <= set(articles), f"Unresolved article references: {refs - set(articles)}")
    edition = re.search(r"^第(\d+)版", terms, re.M)
    for cited in re.findall(r"「音諳 利用規約」第(\d+)版", guide):
        require(edition and edition[1] == cited, "Guide references another edition of the terms")
    return docs


def check_zip(path):
    sha = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            sha.update(block)
    checksum = path.with_suffix(".zip.sha256").read_text(encoding="ascii").strip()
    require(checksum == f"{sha.hexdigest()}  {path.name}", f"Checksum mismatch: {path.name}")
    return sha.hexdigest()


def compare(archive, docs, folders):
    expected = {folder + name for folder in folders for name in docs}
    found = [p for p in archive.namelist() if Path(p).name in docs and "/voices/" not in p]
    require(sorted(found) == sorted(expected), f"Unexpected policy locations: {archive.filename}")
    for path in found:
        data = archive.read(path)
        require(data == docs[Path(path).name], f"Source and ZIP differ: {path}")


def check_entries(archive, expected):
    names = archive.namelist()
    require(len(names) == len(expected) and set(names) == expected,
            f"Missing, duplicate or unexpected entries: {Path(archive.filename).name}")
    require(not archive.comment and not any(item.comment or item.extra for item in archive.infolist()),
            f"Unexpected ZIP comments or extra fields: {Path(archive.filename).name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--voices", type=Path, help="Recheck the selected source characters and compare sanitized copies")
    parser.add_argument("--candidate", type=Path, help="Read dist/ and bundle/ from a single release candidate")
    args = parser.parse_args()
    docs = sources()
    recipe = build_bundle.parse((ROOT / "packaging/bundle-inputs.json").read_bytes())
    out = args.candidate / "bundle" if args.candidate else ROOT / "out/bundle"
    path = out / f"NesoraFuru-Full-{recipe['version']}-win-x64.zip"
    print(path.name, check_zip(path))
    prefix = "NesoraFuru/"
    folders = [prefix + "licenses/"]
    count = 0
    expected = {prefix + "bundle.json", prefix + "licenses/" + notices.INDEX}
    expected.update(prefix + "licenses/" + name for name in docs)
    sections = []
    with ZipFile(path) as full:
        overview = full.read(prefix + "licenses/THIRD-PARTY-NOTICES.txt")
        record = full.read(prefix + "bundle.json")
        require(record == (out / "bundle.json").read_bytes(), "bundle.json mismatch")
        bundle = build_bundle.parse(record)
        require(bundle["version"] == recipe["version"], "Unexpected bundle version")
        ids = [p["id"] for p in bundle["packages"]]
        require(sorted(ids) == sorted(recipe["archives"]) == sorted(notices.GROUPS), "Package set differs")
        for entry in bundle["packages"]:
            kind = entry["id"]
            archive = ROOT / recipe["archives"][kind]
            if args.candidate:
                archive = args.candidate / "dist" / archive.name
            require(entry["archive"] == archive.name and check_zip(archive) == entry["sha256"], kind)
            slot = kind
            if kind == "engine":
                slot += "/" + entry["version"]
            if kind == "dictionary":
                slot += "/" + entry["dictionaryId"]
            folder = f"licenses/{slot}/"
            folders.append(prefix + folder)
            sections.append((kind, slot, entry["version"]))
            with ZipFile(archive) as part:
                privacy.check_package(part)
                notices.verify(part, kind, slot, entry["version"])
                require(part.read(folder + "THIRD-PARTY-NOTICES.txt").strip() in overview,
                        f"Missing third-party notices in bundle overview: {slot}")
                compare(part, docs, [folder])
                manifest = f"packages/{slot}.json"
                meta = build_bundle.parse(part.read(manifest))
                require(meta["id"] == kind and meta["version"] == entry["version"], slot)
                files = {f["path"]: f for f in meta["files"]}
                require(len(files) == len(meta["files"]), f"Duplicate file record in {kind}")
                check_entries(part, set(files) | {manifest})
                build_bundle.check_files(kind, slot, set(files))
                reviewed = notices.expected_files(kind, slot, entry["version"])
                require(all(not name.startswith("licenses/") or name in reviewed for name in files),
                        f"Unreviewed license document in {kind}")
                for name, data in docs.items():
                    item = files[folder + name]
                    require(item["sha256"] == hashlib.sha256(data).hexdigest() and
                            item["size"] == len(data), item["path"])
                for name in part.namelist():
                    require(part.read(name) == full.read(prefix + name), name)
                    expected.add(prefix + name)
                    count += 1
            print("PASS", slot)
        compare(full, docs, folders)
        require(overview == notices.full_index(sections), "Unexpected bundle notices")
        if args.voices:
            engine = next(p["version"] for p in bundle["packages"] if p["id"] == "engine")
            characters = build_bundle.character_files(args.voices, recipe["characters"], engine)
            check_entries(full, expected | {prefix + name for name in characters})
            for name, data in characters.items():
                require(full.read(prefix + name) == data, f"Character differs from reviewed copy: {name}")
            print(f"PASS {len(characters)} character files and complete bundle inventory")
        else:
            print("SKIP character comparison and full inventory (use --voices)")
        print(f"PASS {count} individual entries, {len(full.namelist())} bundle entries")


if __name__ == "__main__":
    main()
