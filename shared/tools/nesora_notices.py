# SPDX-License-Identifier: MIT
"""License inputs and ZIP checks shared by the individual and full packagers."""
import hashlib
import json
from pathlib import Path
import re

ASSETS = Path(__file__).resolve().parents[1] / "licenses"
DOCS = Path(__file__).resolve().parents[2] / "doc"
POLICY_FILES = ("TERMS-OF-USE.txt", "USAGE-GUIDE.txt")
INDEX = "THIRD-PARTY-NOTICES.txt"
IJG = "This software is based in part on the work of the Independent JPEG Group."
BERKELEY = "This product includes software developed by the University of California, Berkeley."
TITLE = {"manager": "ボイスマネージャー", "voice-maker": "声制作器",
         "prosody-maker": "韻律制作器", "engine": "音諳本体", "dictionary": "Open JTalk 辞書"}
GROUPS = {"manager": ("json", "wx", "manager"),
          "voice-maker": ("json", "wx", "maker"),
          "prosody-maker": ("json", "wx", "maker"),
          "engine": ("json", "engine"), "dictionary": ("dictionary",)}
REVIEWED = json.loads((ASSETS / "reviewed.json").read_bytes())


def digest(data):
    # Checkouts may use either LF or CRLF. Preserve the original bytes in the ZIP.
    return hashlib.sha256(data.replace(b"\r\n", b"\n")).hexdigest()


def read(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError(f"Missing or linked license input: {path}")
    return path.read_bytes()


def check(data, expected, name):
    if not data.strip() or digest(data) != expected:
        raise ValueError(f"License review needed: {name} (SHA-256 {digest(data)})")


def comments(root, paths):
    """Retain the complete copyright blocks, including disclaimers, as authored."""
    result = []
    for name in paths:
        text = read(root / name).decode("utf-8").replace("\r\n", "\n")
        blocks = [s for s in re.findall(r"/\*.*?\*/", text, re.S) if "Copyright" in s]
        if not blocks:
            raise ValueError(f"No copyright block: {name}")
        result.extend([name, *blocks])
    return ("\n\n".join(result) + "\n").encode("utf-8")


def index_text(kind, slot, version):
    heading = f"音諳ふる　{TITLE[kind]} {version}\n使用ライブラリ・著作権表示\n"
    lines = [heading, "以下のパスは展開先の NesoraFuru フォルダーを基準にしています。"]
    base = f"licenses/{slot}/"
    if kind == "dictionary":
        did = slot.split("/")[1]
        lines += [f"■ {did}",
                  "NAIST（2009）、The UniDic Consortium（2011–2017）、名古屋工業大学（2008–2016）",
                  f"各著作権表示、再配布条件、免責事項　dictionaries/{did}/COPYING"]
    else:
        lines += [f"音諳のプログラムの利用条件　{base}LICENSE.txt",
                  "各ライブラリには、それぞれの著作権表示と利用条件が適用されます。",
                  "■ JSON for Modern C++ 3.12.0（Niels Lohmann、MIT）",
                  f"{base}nlohmann-json/LICENSE.MIT",
                  "UTF-8 Decoder（Björn Hoehrmann）、Grisu2（Florian Loitsch）、Żmij（Victor Zverovich）",
                  f"fast_float、simdjson などの著作権表示と MIT 許諾文　{base}nlohmann-json/NOTICES.txt",
                  f"Hedley（Evan Nemerson）　{base}nlohmann-json/CC0-1.0.txt"]
    if kind == "engine":
        lines += ["■ 日本語の読み・アクセント句の解析",
                  f"Open JTalk 1.11（名古屋工業大学）　{base}OpenJTalk/COPYING",
                  f"付属の MeCab（Taku Kudo、NTT）　{base}MeCab/COPYING",
                  f"MeCab 内の Darts 0.31（Taku Kudo）　{base}MeCab/Darts.txt"]
    if "wx" in GROUPS[kind]:
        wx = base + "wxWidgets/"
        wxversion = "3.3.5" if kind == "manager" else "3.9.0"
        lines += [f"■ 画面表示　wxWidgets {wxversion}（wxWindows Library Licence 3.1）",
                  f"{wx}docs/licence.txt、同フォルダーの lgpl.txt と gpl.txt",
                  "標準アイコンには wxWidgets の Tango アイコンセット（art/tango）を使用しています。",
                  "XPM 画像処理（John Cristy、Vaclav Slavik）",
                  f"ImageMagick Studio、GROUPE BULL の許諾文　{wx}XPM.txt",
                  f"NanoSVG（Mikko Mononen）　{wx}3rdparty/nanosvg/LICENSE.txt",
                  f"libpng 1.6.59（The PNG Reference Library Authors ほか）　{wx}src/png/LICENSE",
                  f"zlib 1.3.2（Jean-loup Gailly、Mark Adler）　{wx}src/zlib/LICENSE"]
        if kind == "manager":
            lines += ["■ 画像処理と ZIP の展開",
                      IJG,
                      f"IJG JPEG 10　{wx}src/jpeg/README",
                      BERKELEY,
                      f"libTIFF 4.7.2（Sam Leffler、Silicon Graphics ほか）　{wx}src/tiff/LICENSE.md、同フォルダーの NOTICES.txt",
                      f"libwebp 1.6.0（Google、demux、SharpYUV を含む）　{wx}3rdparty/libwebp/COPYING、同フォルダーの PATENTS",
                      f"MiniZip（Gilles Vollant ほか）　{wx}src/zlib/minizip/NOTICES.txt、同フォルダーの MiniZip64_info.txt"]
        else:
            lines += ["■ 正規表現と文字データ",
                      "PCRE2 10.49（University of Cambridge、Philip Hazel ほか）",
                      f"BSD-3-Clause WITH PCRE2-exception　{wx}3rdparty/pcre/LICENCE.md、同フォルダーの NOTICES.txt",
                      "Unicode Character Database 17.0.0　© 2025 Unicode®, Inc.",
                      f"Unicode License v3　{wx}3rdparty/pcre/Unicode-3.0.txt"]
        lines += ["■ wxWidgets 関連の参考資料",
                  "ビルド構成によって使用しない部品の許諾文も含みます。",
                  f"Expat 2.10.0　{wx}src/expat/expat/COPYING"]
    return "\n".join(lines).replace("\n■ ", "\n\n■ ") + "\n"


def full_index(parts):
    text = "音諳ふる　全部入り版の使用ライブラリ・著作権表示\n\n"
    text += "初回配布時の一覧です。更新後は各部品の licenses フォルダー内の一覧を参照してください。\n"
    text += "キャラクターや画像の利用条件は voices 内の各作者の文書をご確認ください。\n"
    for kind, slot, version in parts:
        text += "\n" + "─" * 36 + f"\n\n{index_text(kind, slot, version)}"
    return text.encode("utf-8")


def add(files, args, slot, version):
    """Augment the explicit package inputs without touching the synthesis library."""
    kind = args.id
    base = f"licenses/{slot}/"
    for name in POLICY_FILES:
        files[base + name] = DOCS / name
    if kind != "dictionary":
        json_root = files[base + "nlohmann-json/LICENSE.MIT"].parent
        if kind in ("manager", "voice-maker"):
            check_inputs("single", json_root)
        else:
            check_inputs("split", json_root)
        files[base + "nlohmann-json/CC0-1.0.txt"] = ASSETS / "CC0-1.0.txt"
        files[base + "nlohmann-json/NOTICES.txt"] = ASSETS / "json-notices.txt"
    if "wx" in GROUPS[kind]:
        check_inputs("wx", args.wx)
        check_inputs("manager" if kind == "manager" else "maker", args.wx)
        wx = base + "wxWidgets/"
        files[wx + "XPM.txt"] = comments(args.wx, ["src/common/xpmdecod.cpp"])
        if kind == "manager":
            files[wx + "src/tiff/NOTICES.txt"] = comments(args.wx, [
                f"src/tiff/libtiff/tif_{name}.c"
                for name in ("hash_set", "lzw", "luv", "pixarlog", "fax3")])
            files[wx + "src/zlib/minizip/NOTICES.txt"] = comments(
                args.wx, ["src/zlib/contrib/minizip/unzip.h"])
            files[wx + "src/zlib/minizip/MiniZip64_info.txt"] = args.wx / "src/zlib/contrib/minizip/MiniZip64_info.txt"
        else:
            # One example of each distinct copyright block compiled by wxWidgets.
            files[wx + "3rdparty/pcre/NOTICES.txt"] = comments(args.wx, [
                f"3rdparty/pcre/src/pcre2_{name}.c" for name in (
                    "compile", "match", "ucd", "chkdint", "config", "jit_compile",
                    "newline", "script_run", "string_utils")])
            files[wx + "3rdparty/pcre/Unicode-3.0.txt"] = ASSETS / "Unicode-3.0.txt"
    if kind == "engine":
        source = args.source / "lib/open_jtalk/src"
        check_inputs("engine", source)
        files[base + "MeCab/Darts.txt"] = comments(source, ["mecab/src/darts.h"])
    files[base + INDEX] = index_text(kind, slot, version).encode("utf-8")


def check_inputs(group, root):
    for name, expected in REVIEWED["inputs"][group].items():
        check(read(root / name), expected, name)


def expected_files(kind, slot, version):
    """Return the reviewed set even when the original build trees aren't available."""
    base = f"licenses/{slot}/"
    expected = {base + INDEX: digest(index_text(kind, slot, version).encode("utf-8"))}
    for name in POLICY_FILES:
        expected[base + name] = REVIEWED["policy"][name]
    if kind != "dictionary":
        expected[base + "LICENSE.txt"] = REVIEWED["own"][kind]
    for group in GROUPS[kind]:
        for name, sha in REVIEWED["documents"][group].items():
            path = f"dictionaries/{slot.split('/')[1]}/{name}" if kind == "dictionary" else base + name
            expected[path] = sha
    return expected


def verify(archive, kind, slot, version, prefix=""):
    """Check actual ZIP bytes independently of the package's own file records."""
    names = set(archive.namelist())
    if kind == "manager":
        readme = prefix + "README.txt"
        if readme not in names or archive.getinfo(readme).file_size > 1024 * 1024:
            raise ValueError(f"Missing or oversized license: {readme}")
        lines = archive.read(readme).decode("utf-8").splitlines()
        if IJG not in lines or BERKELEY not in lines:
            raise ValueError(f"Missing acknowledgement: {readme}")
    for relative, sha in expected_files(kind, slot, version).items():
        path = prefix + relative
        if path not in names or archive.getinfo(path).file_size > 1024 * 1024:
            raise ValueError(f"Missing or oversized license: {path}")
        check(archive.read(path), sha, path)
