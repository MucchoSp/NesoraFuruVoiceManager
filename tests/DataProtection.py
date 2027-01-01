# SPDX-License-Identifier: MIT
"""Run Windows save and recovery regressions against a local, freshly built release."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile

TESTS = Path(__file__).resolve().parent
BUILDS = TESTS.parent / "out/build"
BINARIES = {
    "manager": "NesoraVoiceManager.exe",
    "voice-maker": "NesoraFuruVoiceMaker.exe",
    "prosody-maker": "NesoraFuruProsodyMaker.exe",
    "engine": "engine/NesoraFuruLib.dll",
}
# Separate processes and installations. Never run UI tests against one another.
CHECKS = ("DocumentSaveConflict", "CharacterConflicts", "DocumentSaveFailure",
          "DocumentRecovery", "MakerBackups", "SettingsSaveFailure", "MakerPrivacy", "MakerWave")


def verify(candidate):
    report = json.loads((candidate / "report.json").read_bytes())
    if report["target"] != "all" or report["verification"] != "passed":
        raise ValueError("A verified full release candidate is required")
    packages = report["packages"]
    if set(packages) != {*BINARIES, "dictionary", "bundle"}:
        raise ValueError("Unexpected release inventory")
    archives = {}
    for kind, record in packages.items():
        folder = candidate / ("bundle" if kind == "bundle" else "dist")
        path = folder / record["archive"]
        if path.parent != folder or path.suffix != ".zip" or path.is_symlink():
            raise ValueError(f"Invalid archive path for {kind}")
        digest = hashlib.sha256()
        with path.open("rb") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(block)
        if digest.hexdigest() != record["sha256"]:
            raise ValueError(f"Digest mismatch for {kind}")
        archives[kind] = path
    with ZipFile(archives["bundle"]) as bundle:
        for kind, binary in BINARIES.items():
            build = BUILDS / ("ship-" + kind) / binary
            with ZipFile(archives[kind]) as package:
                name, = [n for n in package.namelist() if Path(n).name == build.name]
                if not build.read_bytes() == package.read(name) == bundle.read("NesoraFuru/" + name):
                    raise ValueError(f"Binary mismatch for {kind}")
    return archives["bundle"], packages["bundle"]["sha256"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("candidate", type=Path, help="Local out/releases/all-... directory")
    args = parser.parse_args()
    candidate = args.candidate.resolve(strict=True)
    bundle, digest = verify(candidate)
    print("PASS release hashes and build/package/bundle binaries", digest, flush=True)
    for name in CHECKS:
        print("Running", name, flush=True)
        subprocess.run([sys.executable, "-B", "-E", "-s", "-X", "utf8", TESTS / (name + ".py"), bundle],
                       cwd=TESTS.parent, check=True, timeout=240)
    if verify(candidate) != (bundle, digest):
        raise ValueError("Release changed during testing")
    print(f"PASS {len(CHECKS)} suites, unchanged candidate", digest, flush=True)


if __name__ == "__main__":
    main()
