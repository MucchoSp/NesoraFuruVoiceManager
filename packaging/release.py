# SPDX-License-Identifier: MIT
"""Build and validate a local Windows release without publishing anything."""
import argparse
from contextlib import contextmanager
from datetime import datetime
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from zipfile import BadZipFile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "packaging"))
import build_bundle as bundle
import github_releases as github
import release_notes as notes
from build_bundle import KINDS, digest, parse, require

RELEASES = ROOT / "out/releases"
BUILDS = ROOT / "out/build"
INPUTS = ROOT / "packaging/bundle-inputs.json"
PYTHON = [sys.executable, "-B", "-I", "-X", "utf8"]


def run(*args):
    # Keep verbose compiler output and local paths out of the distributable files.
    result = subprocess.run(args, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if result.returncode:
        sys.stderr.buffer.write(result.stdout[-4000:])
        raise RuntimeError(f"{Path(args[0]).name} が終了コード {result.returncode} で停止しました。")


def compile_packages(kinds, dist, dictionary, jobs):
    projects = {
        "manager": (ROOT, ["PackageHarness", "CharacterArchiveHarness", "VoiceCatalogTests",
                           "DocumentFileTests", "WaveExportTests"]),
        "engine": (ROOT / "packaging/engine", []),
        "voice-maker": (notes.source_dir("voice-maker"), ["VoiceDocumentTests"]),
        "prosody-maker": (notes.source_dir("prosody-maker"), ["RulesTests"]),
    }
    for project, (source, tests) in projects.items():
        selected = [k for k in kinds if ("engine" if k == "dictionary" else k) == project]
        if not selected:
            continue
        print("Release ビルド　" + " / ".join(selected), flush=True)
        build = BUILDS / ("ship-" + project)
        config = ["-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DNESORA_PACKAGE_ON_BUILD=OFF",
                  f"-DNESORA_PYTHON:FILEPATH={sys.executable}", f"-DNESORA_DIST_DIR:PATH={dist}"]
        if project == "engine":
            config.append(f"-DNESORA_DICTIONARY_VERSION:STRING={notes.current_version('dictionary')}")
            if "dictionary" in selected:
                config.append(f"-DNESORA_DICTIONARY_DIR:PATH={dictionary}")
        else:
            config.append("-DBUILD_TESTING=ON")
        run("cmake", "-S", source, "-B", build, *config)
        targets = ["nesora-package-" + kind for kind in selected]
        run("cmake", "--build", build, "--config", "Release", "--parallel", str(jobs),
            "--target", *targets, *tests)


def entries_for(target, work):
    kinds = (*KINDS, "bundle") if target == "all" else (target,)
    entries = {kind: notes.current_entry(kind, work) for kind in kinds}
    if target == "all":
        recipe = parse(INPUTS.read_bytes())
        require(set(recipe["archives"]) == set(KINDS), "全部入りの部品は5種類を指定してください。")
        for kind, path in recipe["archives"].items():
            name = entries[kind][-1].name
            require(Path(path).name == name, f"bundle-inputs.json の {kind} と現行版が異なります。期待値 {name}")
    return entries


def input_dir(value, env, relative):
    value = value or os.environ.get(env)
    base = os.environ.get("NESORA_FURU_PATH")
    require(value or base, f"{env} または NESORA_FURU_PATH を指定してください。")
    path = Path(value) if value else Path(base) / relative
    require(path.is_dir(), f"入力フォルダがありません。{path}")
    return path.resolve()


def test_build(kinds, dictionary):
    print("ビルドのテストを実行中", flush=True)
    binaries = [BUILDS / ("ship-" + kind) / Path(bundle.APPS[kind]).name
                for kind in kinds if kind in bundle.APPS]
    if "engine" in kinds:
        binaries.append(BUILDS / "ship-engine/engine/NesoraFuruLib.dll")
    if binaries:
        run(*PYTHON, "tests/WindowsBinaries.py", *binaries)
    for kind in kinds:
        if kind in bundle.APPS:
            run("ctest", "--test-dir", BUILDS / ("ship-" + kind), "-C", "Release",
                "--output-on-failure", "--no-tests=error")
    if "engine" in kinds and "dictionary" in kinds:
        for test in ("StandaloneEngine", "EngineOutputSafety"):
            run(*PYTHON, f"tests/{test}.py", BUILDS / "ship-engine/engine/NesoraFuruLib.dll",
                dictionary, "resources/templates/NesoraFuru.json")
    if kinds == KINDS:
        for test in ("PackageGenerationTests", "BundleTests", "ReleaseNotesTests", "ReleaseTests"):
            run(*PYTHON, f"tests/{test}.py")


def verify(work, entries, voices, check):
    print("配布ファイルと管理 JSON を照合中", flush=True)
    run(os.environ.get("NESORA_RELEASE_PWSH", "pwsh"), "-NoProfile", "-NonInteractive",
        "-File", "tests/PackageArchives.ps1", "-Candidate", work)
    if "bundle" in entries:
        run(*PYTHON, "tests/PolicyArchives.py", "--candidate", work, "--voices", voices)
        run(*PYTHON, "tests/ManualCheck.py", entries["manager"][-1], entries["bundle"][-1])

    expected = {work / "report.json"} if check else set()
    records = {}
    if not check:
        (work / "release-notes").mkdir()
    for kind, entry in entries.items():
        version, status, _, archive = entry
        note = work / "release-notes" / archive.with_suffix(".md").name
        content = notes.render(kind, *entry).encode("utf-8")
        if not check:
            note.write_bytes(content)
        require(note.read_bytes() == content, f"リリースノートが一致しません。{kind}")
        expected.update([archive, archive.with_suffix(".zip.sha256"), note])
        if kind == "bundle":
            expected.add(work / "bundle/bundle.json")
        else:
            slot = {"engine": f"engine/{version}", "dictionary": f"dictionary/{notes.DICTIONARY_ID}"}.get(kind, kind)
            expected.add(work / f"dist/packages/{slot}.json")
            folder, info = github.prepare(kind, check, work / "github-releases", candidate=work)
            expected.update([folder / "body.md", folder / "release.json"])
            expected.update(folder / "assets" / name for name in info["assets"])
        with archive.open("rb") as stream:
            records[kind] = dict(version=version, status=status, archive=archive.name, sha256=digest(stream))
        print(f"OK  {archive.name}", flush=True)
    if "bundle" in entries and not check:
        print("マネージャーの更新検出と取得をオフラインで検証中", flush=True)
        run(*PYTHON, "tests/GitHubReleases.py", BUILDS / "ship-manager/PackageHarness.exe", work)

    check_inventory(work, expected)
    return records


def check_inventory(work, expected):
    names = {p.relative_to(work).as_posix() for p in expected}
    actual = set()
    for path in work.rglob("*"):
        require(not path.is_symlink(), f"候補にリンクが含まれます。{path.name}")
        if path.is_file():
            actual.add(path.relative_to(work).as_posix())
    require(actual == names, f"配布候補に過不足があります。{sorted(actual ^ names)}")


def process(target, work, voices, dictionary=None, jobs=8, *, check=False):
    entries = entries_for(target, work)
    kinds = KINDS if target == "all" else (target,)
    if not check:
        compile_packages(kinds, work / "dist", dictionary, jobs)
        test_build(kinds, dictionary)
        if target == "all":
            bundle.build(INPUTS, voices, work / "bundle", work / "dist")
    records = verify(work, entries, voices, check)
    require(entries_for(target, work) == entries, "生成中に版または更新履歴が変わりました。")
    report = dict(formatVersion=1, target=target, verification="passed", manualReviewRequired=True,
                  packages=records)
    path = work / "report.json"
    if check:
        require(parse(path.read_bytes()) == report, "検証記録と配布候補が一致しません。")
    else:
        path.write_bytes((json.dumps(report, ensure_ascii=False, indent=2) + "\n").encode("utf-8"))


@contextmanager
def build_lock():
    import msvcrt
    BUILDS.mkdir(parents=True, exist_ok=True)
    with (BUILDS / "ship.lock").open("a+b") as handle:
        try:
            msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError as exc:
            raise RuntimeError("一括生成用のビルド先をロックできません。別の生成処理を確認してください。") from exc
        yield  # Closing the file also releases the lock on exceptions.


def generate(target, voices, dictionary, jobs):
    RELEASES.mkdir(parents=True, exist_ok=True)
    with build_lock(), tempfile.TemporaryDirectory(dir=RELEASES, prefix=".tmp-") as tmp:
        work = Path(tmp) / "candidate"
        work.mkdir()
        process(target, work, voices, dictionary, jobs)
        stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
        dest = RELEASES / f"{target}-{stamp}-{Path(tmp).name[-8:]}"
        work.rename(dest)
        return dest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", nargs="?", choices=("all", *KINDS), default="all")
    parser.add_argument("--check", type=Path, metavar="DIR", help="Verify a candidate without building or writing")
    parser.add_argument("--voices", type=Path, help="Source voices directory for a full release")
    parser.add_argument("--dictionary-dir", type=Path, help="Open JTalk dictionary source directory")
    parser.add_argument("--jobs", type=int, default=8, help="Concurrent build jobs (default 8)")
    args = parser.parse_args()
    try:
        require(args.jobs > 0, "--jobs には正の整数を指定してください。")
        voices = dictionary = None
        if args.target == "all":
            voices = input_dir(args.voices, "NESORA_BUNDLE_VOICES", "voices")
        if args.check:
            path = args.check.resolve(strict=True)
            process(args.target, path, voices, check=True)
            print("再検証に合格しました。", path)
        else:
            if args.target in ("all", "dictionary"):
                dictionary = input_dir(args.dictionary_dir, "NESORA_DICTIONARY_DIR",
                                       "dictionaries/" + notes.DICTIONARY_ID)
            path = generate(args.target, voices, dictionary, args.jobs)
            print("自動検証に合格しました。公開前の手動確認が必要です。", path)
    except (ValueError, KeyError, TypeError, OSError, RuntimeError, BadZipFile) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
