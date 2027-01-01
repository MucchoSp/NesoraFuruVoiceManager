# SPDX-License-Identifier: MIT
"""Run a real Windows manager self-update on a private copy of a trusted old bundle."""
import ctypes as c
from ctypes import wintypes as w
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import time
from zipfile import ZipFile

from DataProtection import verify
from LicenseViewer import children
from MakerBackups import click, dialog, post_button, wait_for
from MakerWave import set_text
from Preferences import callback, command, field, user
from PreviewLifecycle import kernel, wait_count, window


def restarted(job):
    found = []
    kernel.OpenProcess.restype = w.HANDLE

    @callback
    def visit(handle, _):
        frame = w.HWND(handle)
        title = c.create_unicode_buffer(128)
        user.GetWindowTextW(frame, title, len(title))
        if title.value != "音諳零号機四型 ボイスマネージャー":
            return True
        pid = w.DWORD()
        user.GetWindowThreadProcessId(frame, c.byref(pid))
        process = w.HANDLE(kernel.OpenProcess(0x1000, False, pid))
        if process:
            try:
                member = w.BOOL()
                if kernel.IsProcessInJob(process, job, c.byref(member)) and member.value:
                    found.append(frame)
            finally:
                kernel.CloseHandle(process)
        return True

    user.EnumWindows(visit, 0)
    return found and found[0]


def choose(frame, archive):
    post_button(frame, "ZIPから導入・更新…")
    picker = dialog(frame, "音諳ふるの個別 ZIP を選択")
    time.sleep(.4)
    edit, = [h for h in children(picker, "Edit") if user.GetDlgCtrlID(h) in (1148, 1152)]
    set_text(edit, archive)
    user.PostMessageW(picker, 0x111, 1, 0)
    return dialog(frame, "パッケージ操作の確認")


def check(root, archive):
    program = root / "NesoraVoiceManager.exe"
    record = root / "packages/manager.json"
    before = program.read_bytes(), record.read_bytes()
    original = {p: p.read_bytes() for p in (root / "voices").rglob("*") if p.is_file()}
    with window(root, "manager", with_input=False) as (proc, job, frame, _):
        command(frame, 3, "アプリケーション一覧を表示")
        prompt = choose(frame, archive)
        field(prompt, "更新して再起動")
        click(prompt, "キャンセル")
        wait_for(lambda: not user.IsWindow(prompt) and user.IsWindowEnabled(frame))
        wait_for(lambda: not list(root.glob(".install-*")))
        assert proc.poll() is None and before == (program.read_bytes(), record.read_bytes())
        assert not list(root.glob(".package-backups/*"))
        print("PASS cancelled manager update", flush=True)
        click(choose(frame, archive), "更新して再起動")
        assert proc.wait(timeout=25) == 0
        new_frame = wait_for(lambda: restarted(job))
        wait_count(job, 1, 35)
        command(new_frame, 3, "アプリケーション一覧を表示")
        field(new_frame, "更新を確認…")
        user.PostMessageW(new_frame, 16, 0, 0)
        wait_count(job, 0, 10)
    assert not list(root.glob(".install-*")) and not list(root.glob(".nesora-*"))
    backup, = (root / ".package-backups").glob("*/package.json")
    assert backup.read_bytes() == before[1]
    with ZipFile(archive) as package:
        for entry in package.namelist():
            assert package.read(entry) == (root / entry).read_bytes(), entry
    assert original == {p: p.read_bytes() for p in (root / "voices").rglob("*") if p.is_file()}
    print("PASS manager restart, automatic backup, payload, voices and cleanup",
          json.loads(before[1])["version"], "->", json.loads(record.read_bytes())["version"])


if __name__ == "__main__":
    candidate, previous = (Path(s).resolve() for s in sys.argv[1:])
    verify(candidate)
    info = json.loads((candidate / "report.json").read_bytes())["packages"]["manager"]
    assert hashlib.sha256(previous.read_bytes()).hexdigest() == Path(str(previous) + ".sha256").read_text().split()[0]
    with tempfile.TemporaryDirectory(prefix="NesoraUpgrade-") as folder:
        base = Path(folder) / "音諳 更新"
        with ZipFile(previous) as old:
            old.extractall(base)
        check(base / "NesoraFuru", candidate / "dist" / info["archive"])
