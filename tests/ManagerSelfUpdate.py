"""Run the real Windows handoff with isolated copies of the console harness."""
import faulthandler
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import zipfile

program = "NesoraVoiceManager.exe"
meta = "packages/manager.json"
binary = Path(sys.argv[1]).read_bytes()


def package(version, image):
    files = {program: image, "README.txt": version.encode()}
    record = dict(formatVersion=1, id="manager", version=version, platform="win-x64", requires={},
                  files=[dict(path=k, size=len(v), sha256=hashlib.sha256(v).hexdigest())
                         for k, v in files.items()])
    return {**files, meta: json.dumps(record).encode()}


def wait_for(predicate):
    for _ in range(200):
        if predicate():
            return
        time.sleep(.05)
    raise AssertionError("Timed out waiting for restart or cleanup")


def run(mode):
    print("Testing", mode, flush=True)
    before = package("0.7.0", binary)
    after = package("0.7.1", b"invalid image" if mode == "invalid" else binary + b"\0")
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp) / "音諳 テスト"
        exe = root / program
        archive = Path(tmp) / "更新.zip"
        for name, data in {**before, "voices/user": b"voice", "settings/keep": b"settings"}.items():
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
            for name, data in after.items():
                z.writestr(name, data)
        if mode == "startup":
            (root / "fail-startup").touch()
        cmd = [exe, root, archive]
        if mode == "guards":
            for args, code in [([archive, "cancel"], 0), ([archive, "apply"], 1),
                               (["remove", "manager", "-", "apply"], 1)]:
                result = subprocess.run([exe, root, *args], capture_output=True, timeout=15)
                assert result.returncode == code, result
        else:
            with subprocess.Popen([*cmd, "self"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE) as proc:
                def until(marker):
                    for line in proc.stdout:
                        if line.strip() == marker:
                            return
                    raise AssertionError(proc.stderr.read())

                until(b"confirm")
                archive.unlink()  # The online download is also gone by now.
                if mode == "tamper":
                    next(root.glob(".install-*/manager.zip")).write_bytes(b"replaced")
                proc.stdin.write(b"\n")
                proc.stdin.flush()
                if mode != "tamper":
                    until(b"ready")
                    # No swaps while the original manager is still running.
                    assert all((root / k).read_bytes() == v for k, v in before.items())
                    if mode == "edit":
                        before["README.txt"] = b"local edit"
                        (root / "README.txt").write_bytes(before["README.txt"])
                _, error = proc.communicate(b"\n", timeout=15)
                assert proc.returncode == (1 if mode == "tamper" else 0), error
            if mode != "tamper":
                status = root / "restarted.txt"
                wait_for(lambda: status.exists() and status.stat().st_size)
                assert ("更新しました" in status.read_text(encoding="utf8")) == (mode == "success")
        wait_for(lambda: not list(root.glob(".install-*")) and not list(root.glob(".nesora-*")))
        backups = list(root.glob(".package-backups/*/package.json"))
        if mode == "success":
            assert len(backups) == 1 and backups[0].read_bytes() == before[meta]
        else:
            assert not backups
        expected = after if mode == "success" else before
        assert all((root / k).read_bytes() == v for k, v in expected.items()), mode
        assert (root / "voices/user").read_bytes() == b"voice"
        assert (root / "settings/keep").read_bytes() == b"settings"
        print("PASS", mode, flush=True)


for case in ("guards", "success", "tamper", "edit", "invalid", "startup"):
    faulthandler.dump_traceback_later(20)
    run(case)
    faulthandler.cancel_dump_traceback_later()
