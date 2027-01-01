"""Windows timing probes on a trusted local full ZIP. Run engine and apps separately."""
import argparse
import ctypes as c
from ctypes import wintypes as w
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import perf_counter as clock, process_time, sleep
import uuid
from zipfile import ZipFile

from SynthesisQuality import BASE, COMMON, Engine


class Memory(c.Structure):
    _fields_ = [("size", w.DWORD), ("faults", w.DWORD)] + [
        (key, c.c_size_t) for key in ("peak", "working", "peak_paged", "paged",
                                     "peak_nonpaged", "nonpaged", "pagefile", "peak_pagefile", "private")]


def memory(handle=-1):
    info = Memory()
    info.size = c.sizeof(info)
    if not c.windll.psapi.GetProcessMemoryInfo(w.HANDLE(handle), c.byref(info), info.size):
        raise c.WinError()
    return {k: round(getattr(info, k) / 1048576, 2) for k in ("working", "private", "peak")}


def elapsed(start):
    return round((clock() - start) * 1000, 3)


def measure_engine(n):
    dll, = Path("nesora").glob("*/NesoraFuruLib.dll")
    dictionary, = Path("dictionaries").glob("*/sys.dic")
    style = Path("voices") / BASE
    voice = (style / "voice.json").read_bytes()
    rows = []
    for i in range(n):
        start = clock()
        e = Engine(dll)
        row = dict(create_ms=elapsed(start))
        try:
            start = clock()
            e.check(e.configure(e.h, str(dictionary.parent).encode(), str(style / "prosody.json").encode()))
            row["dictionary_rules_ms"] = elapsed(start)
            start = clock()
            e.check(e.load(e.h, voice))
            row["voice_ms"] = elapsed(start)
            row["ready"] = memory()
            for case, text in [("short", "あ。"), ("common", COMMON), ("long", COMMON * 4)]:
                start = clock()
                e.check(e.analyze["text"](e.h, text.encode(), e.p))
                parse = elapsed(start)
                cpu = process_time()
                start = clock()
                e.check(e.synthesize(e.h, e.p, e.w))
                ms = elapsed(start)
                cpu_ms = round((process_time() - cpu) * 1000, 2)
                count = e.count(e.w)
                assert count > 0 and e.rate(e.w) == 48000
                row[case] = dict(parse_ms=parse, synth_ms=ms, cpu_ms=cpu_ms, audio_ms=count/48,
                                 rtf=round(ms * 48 / count, 4),
                                 sha256=hashlib.sha256(c.string_at(e.samples(e.w), count * 8)).hexdigest())
            row["after"] = memory()
            rows.append(row)
            print("engine", i+1, [row[k]["synth_ms"] for k in ("short","common","long")], flush=True)
        finally:
            e.close()
    return rows


def grow_catalog(root, start, end):
    # One voice per extra character. The source and target are in the extracted copy.
    source = root / "voices/NesoraYura"
    for i in range(start, end):
        folder = root / "voices" / f"Test-{i:04d}"
        shutil.copytree(source, folder)
        path = folder / "voices/default/voice.json"
        voice = json.loads(path.read_bytes())
        profile = json.loads((folder / "profile.json").read_bytes())
        voice["name"] = profile["name"] = f"試験 {i:04d}"
        voice["ID"] = profile["defaultVoiceId"] = uuid.UUID(int=2*i).hex
        profile["ID"] = uuid.UUID(int=2*i+1).hex
        path.write_text(json.dumps(voice, ensure_ascii=False), encoding="utf8")
        (folder / "profile.json").write_text(json.dumps(profile, ensure_ascii=False), encoding="utf8")


def measure_apps(n):
    from Preferences import user, field, callback, command
    from PreviewLifecycle import send, click, titles
    root = Path.cwd()
    style = root / "voices" / BASE
    assert len(list((root / "voices").glob("*/profile.json"))) == 3
    rows = []

    def label(h):
        buf = c.create_unicode_buffer(250)
        user.SendMessageW(h, 13, len(buf), c.byref(buf))
        return buf.value

    def wait(fn, why):
        until = clock() + 25
        while clock() < until:
            value = fn()
            if value:
                return value
            sleep(.004)
        raise TimeoutError(why)

    def find(parent, test):
        match = []

        @callback
        def visit(hwnd, _):
            h = w.HWND(hwnd)
            if test(h):
                match.append(h)
                return False
            return True

        if parent:
            user.EnumChildWindows(parent, visit, 0)
        else:
            user.EnumWindows(visit, 0)
        return next(iter(match), None)

    def one(slot, total, i):
        manifest = json.loads((root / "packages" / (slot + ".json")).read_bytes())
        exe = root / next(f["path"] for f in manifest["files"] if f["path"].endswith(".exe"))
        args = [exe]
        if slot != "manager":
            args.append(style if slot == "voice-maker" else style / "prosody.json")
        startup = subprocess.STARTUPINFO()
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = subprocess.SW_HIDE
        start = clock()
        proc = subprocess.Popen(args, startupinfo=startup)

        def mine(h):
            pid = w.DWORD()
            user.GetWindowThreadProcessId(h, c.byref(pid))
            if pid.value != proc.pid:
                return False
            buf = c.create_unicode_buffer(250)
            user.GetWindowTextW(h, buf, len(buf))
            return buf.value.endswith(titles[slot])

        def class_name(h):
            name = c.create_unicode_buffer(80)
            user.GetClassNameW(h, name, len(name))
            return name.value.lower()

        try:
            frame = wait(lambda: find(None, mine), slot)
            send(frame, 0)
            play = field(frame, "読み上げ")
            wait(lambda: user.IsWindowEnabled(play), "play")
            row = dict(app=slot, characters=total, iteration=i, start_ms=elapsed(start))
            bar = find(frame, lambda h: class_name(h) == "msctls_statusbar32")
            assert bar
            if slot == "prosody-maker":
                detail = wait(lambda: find(frame, lambda h: label(h).startswith("現在の設定")), "first graph")
                row["first_graph_ms"] = elapsed(start)
            row["idle"] = memory(int(proc._handle))
            if slot == "manager":
                refresh = field(frame, "再読み込み")
                start = clock()
                click(refresh)
                row["refresh_ms"] = elapsed(start)
                assert "一覧を読み込" in label(bar), label(bar)
                if total > 3 and i == 0:
                    command(frame, 0, "キャラクターを検索\tCtrl+F")
                    search = find(frame, lambda h: class_name(h) == "edit"
                                  and not user.GetWindowLongW(h, -16) & 0x800)
                    assert search
                    send(search, 12, c.c_wchar_p("試験"))
                    field(frame, f"キャラクター　{total - 3} / {total} 件")
                    send(search, 12, c.c_wchar_p(""))
            if slot == "voice-maker" and i == 0:
                choice = find(frame, lambda h: class_name(h) == "combobox"
                              and user.SendMessageW(h, 0x146, 0, 0) == 240)  # CB_GETCOUNT
                assert choice
                for index in range(240):
                    buf = c.create_unicode_buffer(64)
                    assert user.SendMessageW(choice, 0x149, index, 0) < len(buf)
                    user.SendMessageW(choice, 0x148, index, c.byref(buf))
                    assert buf.value == ("1  基音" if not index else f"第 {index+1} 倍音")
            if total == 3 and i == 0:
                stop = field(frame, "停止")
                old = "こんにちは。音諳です。"
                if slot == "manager":
                    old = json.loads((style / "voice.json").read_bytes())["sampleText"]["text"]
                box = field(frame, old)
                row["preview_ms"], row["graph_ms"] = [], []
                for j in range(n):
                    for sentence in (["テストです。", COMMON] if slot == "prosody-maker" else [COMMON]):
                        start = clock()
                        send(box, 12, c.c_wchar_p(sentence))
                        if slot == "prosody-maker":
                            wait(lambda: label(detail).startswith("現在の設定"), "graph")
                            if sentence == COMMON:
                                row["graph_ms"].append(elapsed(start))
                    start = clock()
                    click(play)
                    wait(lambda: "再生して" in label(bar), "playback")
                    row["preview_ms"].append(elapsed(start))
                    row["playing"] = memory(int(proc._handle))
                    click(stop)
                    sleep(.1)
            print(slot, total, i, row["start_ms"], row.get("refresh_ms"), row.get("preview_ms"), flush=True)
            rows.append(row)
            user.PostMessageW(frame, 16, 0, 0)
            assert proc.wait(10) == 0
        finally:
            if proc.poll() is None:
                proc.terminate()
                proc.wait(10)

    for slot in titles:
        for i in range(n):
            one(slot, 3, i)
    previous = 3
    for total in [30, 100]:
        grow_catalog(root, previous, total)
        for i in range(n):
            one("manager", total, i)
        previous = total
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("mode", choices=("engine", "apps"))
    parser.add_argument("-n", type=int, default=5)
    args = parser.parse_args()
    args.out = args.out.resolve()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    if args.out.exists() or args.n < 1:
        parser.error("Use a new results file and a positive iteration count")
    digest = hashlib.sha256(args.bundle.read_bytes()).hexdigest()
    with TemporaryDirectory(prefix="NesoraPerf-") as temp:
        with ZipFile(args.bundle) as z:
            z.extractall(temp)
        root = Path(temp) / "NesoraFuru"
        result = Path(temp) / "timing.json"
        subprocess.run([sys.executable, "-B", "-E", "-s", "-X", "utf8", Path(__file__).resolve(),
                        "--worker", args.mode, str(args.n), result], cwd=root, check=True, timeout=600,
                       env=dict(os.environ, LOCALAPPDATA=temp, TEMP=temp, TMP=temp))
        data = json.loads(result.read_bytes())
    with args.out.open("x", encoding="utf8") as f:
        json.dump(dict(bundle=digest, mode=args.mode, iterations=args.n, data=data), f, indent=2)


if __name__ == "__main__":
    if len(sys.argv) == 5 and sys.argv[1] == "--worker":
        run = measure_engine if sys.argv[2] == "engine" else measure_apps
        Path(sys.argv[4]).write_text(json.dumps(run(int(sys.argv[3]))), encoding="utf8")
    else:
        main()
