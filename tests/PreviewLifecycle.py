"""Windows UI tests for preview cancellation. Only private bundle copies are launched."""
import argparse
from contextlib import contextmanager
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
kernel.CreateJobObjectW.restype = w.HANDLE
titles = {"manager": "ボイスマネージャー", "voice-maker": "声制作器", "prosody-maker": "韻律制作器"}
sample = "朝の公園に小さな鳥がいます。" * 3


class Accounting(c.Structure):
    _fields_ = [("times", c.c_longlong * 4), ("faults", w.DWORD), ("total", w.DWORD),
                ("active", w.DWORD), ("terminated", w.DWORD)]


def counts(job):
    info = Accounting()
    if not kernel.QueryInformationJobObject(job, 1, c.byref(info), c.sizeof(info), None):
        raise c.WinError(c.get_last_error())
    return info


def wait_count(job, expected, timeout=1):
    deadline = time.monotonic() + timeout
    while counts(job).active != expected:
        assert time.monotonic() < deadline, (expected, counts(job).active)
        time.sleep(.005)


def send(control, message, data=0):
    assert user.SendMessageTimeoutW(control, message, 0, data, 2, 3000, None)


def click(control):
    assert user.IsWindowEnabled(control)
    send(control, 0xf5)


@contextmanager
def window(root, slot, *, with_input=True):
    # An outer job counts just this GUI and its workers, even during launch.
    style = root / "voices/Nesora Furu/voices/default"
    manifest = json.loads((root / "packages" / (slot + ".json")).read_bytes())
    exe = root / next(x["path"] for x in manifest["files"] if x["path"].endswith(".exe"))
    args = [exe]
    if slot != "manager":
        args.append(style if slot == "voice-maker" else style / "prosody.json")
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = subprocess.SW_HIDE
    with tempfile.TemporaryDirectory(dir=root.parent) as temp:
        env = dict(os.environ, LOCALAPPDATA=temp, TEMP=temp, TMP=temp)
        with subprocess.Popen(args, cwd=root, env=env, startupinfo=startup) as proc:
            job = w.HANDLE(kernel.CreateJobObjectW(None, None))
            try:
                assert job and kernel.AssignProcessToJobObject(job, w.HANDLE(int(proc._handle)))
                frame = find_frame(proc, titles[slot])
                time.sleep(.6)
                wait_count(job, 1, 20)
                initial = "こんにちは。音諳です。"
                if with_input and slot == "manager":
                    initial = json.loads((style / "voice.json").read_bytes())["sampleText"]["text"]
                yield proc, job, frame, field(frame, initial) if with_input else None
                if proc.poll() is None:
                    user.PostMessageW(frame, 16, 0, 0)
                    assert proc.wait(timeout=5) == 0
                wait_count(job, 0)
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    proc.wait(timeout=5)
                if job:
                    if counts(job).active:
                        kernel.TerminateJobObject(job, 1)
                    kernel.CloseHandle(job)


def check_stop(root, slot):
    with window(root, slot) as (_, job, frame, text):
        play, stop = field(frame, "読み上げ"), field(frame, "停止")
        send(text, 12, c.c_wchar_p(sample))
        for _ in range(4):
            click(play)
            assert counts(job).active == 2
            time.sleep(.035)
            start = time.monotonic()
            click(stop)
            wait_count(job, 1, .2)
            assert time.monotonic() - start < .25 and not user.IsWindowEnabled(stop)
        if slot == "prosody-maker":
            # Stop schedules graph analysis only. Check that the next edit wins.
            send(text, 12, c.c_wchar_p("テストです。"))
            label = field(frame, "韻律を解析しています…")
            wait_count(job, 2, 3)
            wait_count(job, 1, 20)
            time.sleep(.15)
            buf = c.create_unicode_buffer(100)
            user.SendMessageW(label, 13, len(buf), c.byref(buf))
            assert buf.value.startswith("現在の設定") and not user.IsWindowEnabled(stop), buf.value

        # Retry after cancellation, then close during a second synthesis.
        click(play)
        wait_count(job, 2)
        wait_count(job, 1, 20)
        time.sleep(.15)
        assert user.IsWindowEnabled(stop)
        click(stop)
        if slot != "manager":
            assert user.IsWindowEnabled(field(frame, "WAV書き出し…"))
        click(play)
        assert counts(job).active == 2
    print("PASS", slot, "four stops, retry, close during synthesis", flush=True)


def interrupt_analysis(proc, job, text, fraction):
    # A graph may take just a few tens of milliseconds. Measure from the
    # child's appearance (excluding the editor's debounce) with a precise clock.
    durations = []
    for attempt in range(5):
        send(text, 12, c.c_wchar_p(sample + ("あ" if attempt % 2 == 0 else "い")))
        deadline = time.perf_counter() + 4
        while (active := counts(job).active) == 1:
            assert time.perf_counter() < deadline, "analysis did not start"
        assert active == 2, ("unexpected process count", active)
        if not fraction:
            # No sleep or GUI round trip before interrupting at launch.
            proc.terminate()
            return 0

        started = time.perf_counter()
        delay = min(durations) * fraction if durations else None
        while counts(job).active == 2:
            elapsed = time.perf_counter() - started
            if delay is not None and elapsed >= delay:
                proc.terminate()
                return elapsed
            assert elapsed < 20, "analysis did not finish"
            # A 1 ms sleep can consume a whole scheduler tick on Windows.
            time.sleep(0)
        assert counts(job).active == 1 and proc.poll() is None
        # Only an already completed trial can be used to recalibrate. Never
        # retry a failed termination or count a finished worker as interrupted.
        durations.append(time.perf_counter() - started)
    raise AssertionError(("missed active analysis window", fraction, durations))


def interrupt(root):
    # Keep a second editor open. Terminate only the disposable parent in each
    # inner job, at creation, mid-analysis and late in a timed analysis.
    with window(root, "prosody-maker") as (other, independent, peer, edit):
        for fraction in (0, .4, .8):
            with window(root, "prosody-maker") as (proc, job, _, text):
                delay = interrupt_analysis(proc, job, text, fraction)
                proc.wait(timeout=5)
                wait_count(job, 0)
            assert other.poll() is None and user.IsWindowEnabled(peer)
            print("PASS interrupted analysis, target", fraction, "delay", round(delay, 3),
                  "s, no worker left", flush=True)
        send(edit, 12, c.c_wchar_p(sample))
        wait_count(independent, 2, 3)
        wait_count(independent, 1, 20)
        print("PASS independent editor still analyses", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("bundle", type=Path)
    parser.add_argument("--interrupt", action="store_true", help="terminate our test GUIs during analysis")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="NesoraLifecycle-") as tmp:
        with ZipFile(args.bundle) as archive:
            archive.extractall(tmp)
        root = Path(tmp) / "NesoraFuru"
        for name in titles:
            check_stop(root, name)
        if args.interrupt:
            interrupt(root)
