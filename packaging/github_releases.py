# SPDX-License-Identifier: MIT
"""Prepare GitHub Releases locally. No network, credentials, tags or Git writes."""
import argparse
import json
from pathlib import Path
import shutil
import sys
import tempfile
from zipfile import BadZipFile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import release_notes as notes
from build_bundle import KINDS, Payload, add_package, digest, publish, require
import nesora_privacy

OUTPUT = notes.ROOT / "out/github-releases"


def metadata(kind, version, status):
    require(kind in KINDS, "GitHub 向けの個別パッケージを指定してください。")
    notes.version_key(kind, version)
    if kind == "engine":
        tag = f"engine-v{version}"
    elif kind == "dictionary":
        tag = f"dictionary-{notes.DICTIONARY_ID}-v{version}"
    else:
        tag = f"v{version}"
    stage = status.partition("・")[2]
    name = f"{notes.TITLES[kind]} {version}"
    if stage:
        name += f"（{stage}）"
    archive = notes.archive_name(kind, version)
    return dict(repository=notes.repository(kind), tag_name=tag, name=name, draft=True,
                prerelease=bool(stage), body_file="body.md", assets=[archive, archive + ".sha256"])


def documents(kind, entry, release):
    version, status, body, path = entry
    # Use the same inventory, privacy, license and per-file checks as the full ZIP.
    checksum = path.with_suffix(".zip.sha256")
    require(0 < path.stat().st_size <= 1024**3 and 0 < checksum.stat().st_size <= 4096,
            "マネージャーの取得サイズ制限を確認してください。")
    item, _, _ = add_package(Payload(None), kind, path)
    # The downloader strips only a single line ending, not arbitrary whitespace.
    line = f'{item["sha256"]}  {path.name}'.encode("ascii")
    require(checksum.read_bytes() in (line, line + b"\n", line + b"\r\n"), "照合ファイルの書式が不正です。")
    # GitHub displays the title separately. Keep internal dates and draft marks out of the body.
    nesora_privacy.check(body, "body.md")
    text = notes.render(kind, version, status, body, path, include_title=False)
    if release["prerelease"]:
        text = ("> 動作確認用のプレリリースです。ボイスマネージャーの「更新を確認…」には表示されません。\n\n"
                + text)
    return {"release.json": (json.dumps(release, ensure_ascii=False, indent=2) + "\n").encode(),
            "body.md": text.encode()}


def check_files(folder, files):
    for name, content in files.items():
        path = folder / name
        require(path.is_file() and not path.is_symlink(), f"ファイルが見つかりません。{name}")
        if isinstance(content, Path):
            with content.open("rb") as original, path.open("rb") as copy:
                require(digest(original) == digest(copy), f"元の配布物と異なります。{name}")
        else:
            require(path.read_bytes() == content, f"公開用の原稿と一致しません。{name}")


def prepare(kind, check, output=OUTPUT, *, candidate=None):
    entry = notes.current_entry(kind, candidate)
    version, status, _, archive = entry
    release = metadata(kind, version, status)
    repo = release["repository"].split("/")[1]
    folder = output / repo / release["tag_name"]
    assets = folder / "assets"
    for directory in (output, output / repo, folder, assets):
        require(not directory.is_symlink(), f"リンクされた出力先です。{directory}")
    if assets.exists():
        names = {f.name for f in assets.iterdir()}
        require(names <= set(release["assets"]), f"添付対象外のファイルがあります。{assets}")
    files = documents(kind, entry, release)
    files.update({f"assets/{name}": archive.parent / name for name in release["assets"]})
    if check:
        check_files(folder, files)
    else:
        assets.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix=".prepare-", dir=folder) as tmp:
            work = Path(tmp)
            (work / "assets").mkdir()
            for name, content in files.items():
                if isinstance(content, Path):
                    shutil.copyfile(content, work / name)
                else:
                    (work / name).write_bytes(content)
            check_files(work, files)
            publish(work, folder, list(files))
    return folder, release


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", nargs="?", choices=(*KINDS, "all"), default="all")
    parser.add_argument("--check", action="store_true", help="Compare existing local files without writing")
    args = parser.parse_args()
    for kind in KINDS if args.target == "all" else [args.target]:
        try:
            folder, release = prepare(kind, args.check)
        except (ValueError, KeyError, TypeError, OSError, BadZipFile) as exc:
            parser.error(f"{kind} — {exc}")
        stage = "プレリリース" if release["prerelease"] else "正式版候補"
        print(f'{folder.relative_to(notes.ROOT)}  {release["name"]}（{stage}）')
    print("照合しました。" if args.check else "ローカルに準備しました。GitHub への送信は行っていません。")


if __name__ == "__main__":
    main()
