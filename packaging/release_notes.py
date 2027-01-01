"""Check the current changelogs or generate local Markdown notes for selected builds."""
import argparse
from datetime import date
from pathlib import Path
import re
import sys
from zipfile import BadZipFile, ZipFile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "packaging"))
sys.path.insert(0, str(ROOT / "shared/tools"))
from build_bundle import KINDS, digest, parse, require
from nesora_package import APPS, DICTIONARY_ID, VERSION, archive_name

TITLES = {
    "manager": "音諳零号機四型 ボイスマネージャー",
    "voice-maker": "音諳零号機四型 声制作器",
    "prosody-maker": "音諳零号機四型 韻律制作器",
    "engine": "音諳零号機四型 本体",
    "dictionary": "音諳用 Open JTalk 辞書",
    "bundle": "音諳ふる 全部入り版",
}
SECTIONS = ("主な変更", "互換性と使い方", "注意点")
DRAFT = "未公開"


def repository(kind):
    require(kind in KINDS, "個別パッケージを指定してください。")
    return "MucchoSp/" + (APPS[kind][0] if kind in APPS else "NesoraFuru")


def reporting(kind):
    def issues(target, label):
        return f"[{label}](https://github.com/{repository(target)}/issues)"

    if kind == "bundle":
        links = "、".join(issues(key, label) for key, label in (
            ("manager", "ボイスマネージャー"), ("voice-maker", "声制作器"),
            ("prosody-maker", "韻律制作器"), ("engine", "本体・辞書")))
        route = f"問題が起きたアプリの GitHub Issues をお選びください。\n\n{links}"
    else:
        route = f"{issues(kind, 'GitHub Issues')} に、使用した版、操作手順、起きた現象をお知らせください。"
        if kind not in APPS:
            route += f" 導入・更新の操作に関する問題は{issues('manager', 'ボイスマネージャーの Issues')}で受け付けます。"
    return ("### 不具合の報告\n\n" + route + "\n\n"
            "**投稿内容は公開されます。** 個人情報、保存先のパス、非公開の試聴文や制作データ、"
            "セキュリティ上の問題は掲載しないでください。")


def source_dir(kind):
    if kind in ("voice-maker", "prosody-maker"):
        return ROOT.parent / APPS[kind][0]
    return ROOT


def current_version(kind):
    if kind == "bundle":
        return parse((ROOT / "packaging/bundle-inputs.json").read_bytes())["version"]
    if kind == "engine":
        path = ROOT.parent / "NesoraFuru/src/NesoraCAPI.cpp"
        pattern = r'nesora_get_version\(void\)\s*\{\s*return\s+"([^"]+)"'
    elif kind == "dictionary":
        path = ROOT / "shared/cmake/NesoraPackage.cmake"
        pattern = r'^\s*set\(NESORA_DICTIONARY_VERSION\s+"([^"]+)"'
    else:
        path = source_dir(kind) / "CMakeLists.txt"
        pattern = r"^\s*project\(\S+\s+VERSION\s+([^\s)]+)"
    found = re.findall(pattern, path.read_text(encoding="utf-8-sig"), re.M)
    require(len(found) == 1, f"{kind} の版を一意に読み取れません。{path.name} を確認してください。")
    return found[0]


def version_key(kind, value):
    if kind == "bundle":
        pattern = r"[0-9]{4}\.(?:0[1-9]|1[0-2])\.[1-9][0-9]*"
    else:
        pattern = (r"0-4\." if kind == "engine" else "") + VERSION
    require(re.fullmatch(pattern, value), f"{kind} の版の書式が不正です。{value}")
    key = tuple(map(int, value.removeprefix("0-4.").split(".")))
    if kind != "bundle":
        limit = 4294967295 if kind == "dictionary" else 65535
        require(max(key) <= limit, f"{kind} の版番号が大きすぎます。")
    return key


def history(kind, current, text):
    """Validate newest-first entries and return only the current release."""
    header, *entries = re.split(r"^## ", text, flags=re.M)
    require(header.strip() == f"# {TITLES[kind]} 更新履歴" and entries, "履歴の表題または版がありません。")
    previous = None
    for index, entry in enumerate(entries):
        heading, _, body = entry.partition("\n")
        match = re.fullmatch(r"(.+)（(未公開|[0-9]{4}-[0-9]{2}-[0-9]{2})(?:・(試験版|ベータ版|RC版))?）", heading)
        require(match, f"版と公開日の見出しが不正です。{heading}")
        version, status, stage = match.groups()
        key = version_key(kind, version)
        require(previous is None or previous > key, f"版の重複または並び順を確認してください。{version}")
        previous = key
        if status != DRAFT:
            date.fromisoformat(status)
        blocks = re.split(r"^### (.+)$", body, flags=re.M)
        require(not blocks[0].strip() and tuple(blocks[1::2]) == SECTIONS and
                all(section.strip() for section in blocks[2::2]), f"{version} の記載項目が不足しています。")
        if index == 0:
            require(version == current, f"先頭の版 {version} が配布元の版 {current} と一致しません。")
            result = status + (f"・{stage}" if stage else ""), body.strip()
    return result


def bundle_table(record):
    # A full release can intentionally lag the individual repositories.
    packages = {p["id"]: p for p in record["packages"]}
    require(len(record["packages"]) == len(KINDS) and set(packages) == set(KINDS), "同梱部品の過不足があります。")
    rows = ["### 同梱版", "", "| 部品 | 版 |", "| --- | --- |"]
    for kind in KINDS:
        item = packages[kind]
        version = item["version"]
        version_key(kind, version)
        label = TITLES[kind]
        did = item.get("dictionaryId", "")
        if kind == "dictionary":
            require(re.fullmatch(r"open_jtalk_dic_utf_8-[0-9]+\.[0-9]+", did), "辞書 ID が不正です。")
            label += f"（{did}）"
        require(item["archive"] == archive_name(kind, version, did), f"{kind} の同梱版と ZIP 名が一致しません。")
        rows.append(f"| {label} | {version} |")
    return "\n".join(rows)


def render(kind, version, status, body, path, *, include_title=True):
    expected_name = (f"NesoraFuru-Full-{version}-win-x64.zip" if kind == "bundle" else
                     archive_name(kind, version))
    require(path.name == expected_name, "ZIP 名と配布版が一致しません。")
    with path.open("rb") as source:
        sha = digest(source)
        checksum = Path(str(path) + ".sha256").read_text(encoding="ascii").rstrip()
        require(checksum == f"{sha}  {path.name}", f"{path.name} の SHA-256 が一致しません。")
        source.seek(0)
        with ZipFile(source) as archive:
            if kind == "bundle":
                names = [n for n in archive.namelist() if n == "NesoraFuru/bundle.json"]
            else:
                names = [n for n in archive.namelist() if n.startswith("packages/")]
            require(len(names) == 1, "ZIP 内の管理 JSON が一意に決まりません。")
            record = parse(archive.read(names[0]))
    expected = "nesora-furu" if kind == "bundle" else kind
    require(record["id"] == expected and record["version"] == version and
            type(record["formatVersion"]) is int and record["formatVersion"] == 1,
            "管理 JSON の ID、版、形式を確認してください。")
    require(record["platform"] == ("any" if kind == "dictionary" else "win-x64"), "対象環境が一致しません。")
    if kind == "dictionary":
        require(record["dictionaryId"] == DICTIONARY_ID, "辞書 ID が一致しません。")
    parts = [body]
    if include_title:
        parts.insert(0, f"# {TITLES[kind]} {version}（{status}）")
    if kind == "bundle":
        parts.append(bundle_table(record))
    if kind in ("voice-maker", "prosody-maker"):
        preview = record["requires"]["preview"]
        engine = preview["engine"]
        version_key("engine", engine["minimumVersion"])
        require(preview["dictionaryId"] == DICTIONARY_ID and type(engine["abiVersion"]) is int,
                "試聴の必要条件を確認してください。")
        parts.append(f'### 試聴に必要な部品\n\n音諳本体 {engine["minimumVersion"]} 以上'
                     f'（ABI {engine["abiVersion"]}）と辞書 {DICTIONARY_ID}')
    parts.append(f"### 配布ファイル\n\n- ZIP　`{path.name}`\n- SHA-256　`{sha}`\n\n"
                 f"照合ファイルは `{path.name}.sha256` です。ZIP と同じフォルダーに保存してください。")
    parts.append(reporting(kind))
    return "\n\n".join(parts) + "\n"


def current_entry(kind, candidate=None):
    version = current_version(kind)
    root = source_dir(kind)
    doc = "CHANGELOG.md" if kind in APPS else f"CHANGELOG-{kind}.md"
    status, body = history(kind, version, (root / "doc" / doc).read_text(encoding="utf-8-sig"))
    output = candidate if candidate is not None else root / "out"
    path = (output / "bundle" / f"NesoraFuru-Full-{version}-win-x64.zip" if kind == "bundle"
            else output / "dist" / archive_name(kind, version))
    return version, status, body, path


def prepare(kind, check):
    version, status, body, path = current_entry(kind)
    if check:
        print(f"OK {kind} {version}（{status}）")
        return
    return path.with_suffix(".md").name, render(kind, version, status, body, path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=(*TITLES, "all"), nargs="?", default="all")
    parser.add_argument("--check", action="store_true", help="Only check source versions and changelogs")
    args = parser.parse_args()
    notes = []
    for kind in TITLES if args.target == "all" else [args.target]:
        try:
            notes.append(prepare(kind, args.check))
        except (ValueError, KeyError, OSError, TypeError, BadZipFile) as exc:
            parser.error(f"{kind} — {exc}")
    if not args.check:
        output = ROOT / "out/release-notes"
        output.mkdir(parents=True, exist_ok=True)
        for name, text in notes:
            (output / name).write_bytes(text.encode("utf-8"))
            print(f"out/release-notes/{name}")


if __name__ == "__main__":
    main()
