"""Windows preview regression. Only --interrupt terminates our own disposable GUI copies."""
import argparse
import ctypes as c
from ctypes import wintypes as w
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
from zipfile import ZipFile

from Preferences import field, find_frame, user

kernel = c.WinDLL("kernel32", use_last_error=True)
kernel.CreateToolhelp32Snapshot.restype = kernel.OpenProcess.restype = w.HANDLE
kernel.FindFirstChangeNotificationW.restype = w.HANDLE
INVALID = w.HANDLE(-1).value


class ProcessEntry(c.Structure):
    _fields_ = [("size", w.DWORD), ("usage", w.DWORD), ("pid", w.DWORD), ("heap", c.c_size_t),
                ("module", w.DWORD), ("threads", w.DWORD), ("parent", w.DWORD),
                ("priority", w.LONG), ("flags", w.DWORD), ("exe", w.WCHAR * 260)]


def worker(parent, exe):
    # Match only the test GUI's own child. No command lines or process memory needed.
    snapshot = w.HANDLE(kernel.CreateToolhelp32Snapshot(2, 0))
    assert snapshot.value != INVALID
    try:
        entry = ProcessEntry()
        entry.size = c.sizeof(entry)
        ok = kernel.Process32FirstW(snapshot, c.byref(entry))
        while ok:
            if entry.parent == parent.pid and entry.exe == exe.name:
                handle = kernel.OpenProcess(0x100000, False, entry.pid)  # SYNCHRONIZE
                if handle:
                    return w.HANDLE(handle)
            ok = kernel.Process32NextW(snapshot, c.byref(entry))
    finally:
        kernel.CloseHandle(snapshot)


def observe(root, slot, title, mode, base):
    sample = "朝の公園に小さな鳥がいます。"
    style = root / "voices/Nesora Furu/voices/default"
    original = {p: p.read_bytes() for p in style.glob("*.json")}
    manifest = json.loads((root / "packages" / (slot + ".json")).read_bytes())
    exe = root / next(f["path"] for f in manifest["files"] if f["path"].endswith(".exe"))
    args = [exe]
    if slot != "manager":
        args.append(style if slot == "voice-maker" else style / "prosody.json")
    temp = base / "temp"
    temp.mkdir(parents=True)
    # Simulate old, unrelated files. No name-pattern cleanup is acceptable.
    for name in ("nes1234.tmp", "nes1234.tmp.rules", "nesora-manager-other.json"):
        (temp / name).write_bytes(b"keep")
    before = {p: p.read_bytes() for p in temp.iterdir()}
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = subprocess.SW_HIDE
    env = dict(os.environ, TEMP=str(temp), TMP=str(temp), LOCALAPPDATA=str(base))
    proc = subprocess.Popen(args, cwd=root, env=env, startupinfo=startup)
    notify = child = None
    try:
        frame = find_frame(proc, title)
        if slot == "manager":
            voice = json.loads((style / "voice.json").read_bytes())
            text = field(frame, voice["sampleText"]["text"])
        else:
            text = field(frame, "こんにちは。音諳です。")
        time.sleep(1)
        startup_worker = worker(proc, exe)
        if startup_worker:
            assert kernel.WaitForSingleObject(startup_worker, 20000) == 0
            kernel.CloseHandle(startup_worker)
        # A signalled change also catches files created and removed before a polling pass.
        notify = w.HANDLE(kernel.FindFirstChangeNotificationW(str(temp), True, 1 | 2 | 16))
        assert notify.value != INVALID
        user.SendMessageW(text, 12, 0, c.c_wchar_p(sample))
        if slot != "prosody-maker":  # prosody editor starts graph analysis automatically
            user.SendMessageW(field(frame, "読み上げ"), 0xf5, 0, 0)
        until = time.monotonic() + 8
        while not child and time.monotonic() < until:
            child = worker(proc, exe)
            if not child:
                time.sleep(.003)
        assert child, "no preview worker observed"
        # Test interruption after launch returns. PreviewLifecycle.py also
        # covers termination as soon as the child appears, without WM_NULL.
        assert user.SendMessageTimeoutW(frame, 0, 0, 0, 0x0002, 8000, None), "preview launch did not return"
        if mode == "complete":
            assert kernel.WaitForSingleObject(child, 20000) == 0
            time.sleep(.35)
            assert user.IsWindowEnabled(frame)
            if slot != "prosody-maker":
                stop = field(frame, "停止")
                assert user.IsWindowEnabled(stop), "no playback after synthesis"
                user.SendMessageW(stop, 0xf5, 0, 0)
        else:
            assert kernel.WaitForSingleObject(child, 0) == 258, "worker already finished"
        if mode == "interrupt":
            proc.terminate()
            proc.wait(timeout=8)
        else:
            user.PostMessageW(frame, 16, 0, 0)
            assert proc.wait(timeout=8) == 0
        assert kernel.WaitForSingleObject(child, 1000) == 0, "orphan worker"
        assert kernel.WaitForSingleObject(notify, 0) == 258, "temporary folder changed"
        assert {p: p.read_bytes() for p in temp.iterdir()} == before
    finally:
        if child:
            kernel.CloseHandle(child)
        if notify and notify.value != INVALID:
            kernel.FindCloseChangeNotification(notify)
        if proc.poll() is None:
            proc.terminate()
            proc.wait(timeout=5)
    assert original == {p: p.read_bytes() for p in style.glob("*.json")}
    for path in (base / "Nesora/NesoraFuru").glob("*.json"):
        saved = json.loads(path.read_bytes())
        assert not {"normalText", "aquesText"} & saved.keys() and sample not in str(saved)
    print("PASS", slot, mode, "no temp activity, other files and originals intact", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("bundle", type=Path)
    parser.add_argument("--interrupt", action="store_true", help="also terminate our isolated GUI during work")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="NesoraPrivacy-") as tmp:
        base = Path(tmp)
        with ZipFile(args.bundle) as archive:
            archive.extractall(base)
        for slot, title in (("prosody-maker", "韻律制作器"), ("voice-maker", "声制作器"),
                            ("manager", "ボイスマネージャー")):
            for mode in ["complete", "close"] + (["interrupt"] if args.interrupt else []):
                observe(base / "NesoraFuru", slot, title, mode, base / slot / mode)
