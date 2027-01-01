# SPDX-License-Identifier: MIT
"""Exercise a local full ZIP on the current Windows display without changing its DPI."""
import ctypes as c
from ctypes import wintypes as w
import json
import os
from pathlib import Path
import sys
import tempfile
from zipfile import ZipFile

from Preferences import bounds, launch, user
from PreviewDictionary import exercise
from PreviewLifecycle import titles


def work_areas():
    class Info(c.Structure):
        _fields_ = [("size", w.DWORD), ("monitor", w.RECT), ("work", w.RECT), ("flags", w.DWORD)]

    areas = []

    @c.WINFUNCTYPE(w.BOOL, w.HANDLE, w.HDC, c.POINTER(w.RECT), w.LPARAM)
    def visit(monitor, dc, rect, data):
        info = Info(c.sizeof(Info))
        if not user.GetMonitorInfoW(w.HANDLE(monitor), c.byref(info)):
            return False
        areas.insert(0 if info.flags & 1 else len(areas), info.work)
        return True

    assert user.EnumDisplayMonitors(None, None, visit, 0) and areas
    return areas


def check(root, slot, document, areas):
    area = areas[0]
    config = root.parent / "Nesora/NesoraFuru" / (slot + ".json")
    config.parent.mkdir(parents=True, exist_ok=True)
    for saved_dpi in (96, 120, 144, 192):
        window = dict(x=area.left, y=area.top, originX=area.left, originY=area.top,
                      width=600 * saved_dpi // 96, height=400 * saved_dpi // 96,
                      dpi=saved_dpi, maximized=False)
        config.write_text(json.dumps(dict(version=1, window=window)), encoding="utf8")
        with launch(root, slot, titles[slot], document) as frame:
            context = user.GetWindowDpiAwarenessContext(frame)
            assert user.AreDpiAwarenessContextsEqual(c.c_void_p(context), c.c_void_p(-4)), slot
            dpi = user.GetDpiForWindow(frame)
            x, y, width, height = bounds(frame)
            assert dpi and area.left <= x < x + width <= area.right, (slot, x, width)
            assert area.top <= y < y + height <= area.bottom, (slot, y, height)
            expected = (min((600 * dpi + 48) // 96, area.right - area.left),
                        min((400 * dpi + 48) // 96, area.bottom - area.top))
            assert (width, height) == expected, (slot, saved_dpi, dpi, bounds(frame), expected)
        assert json.loads(config.read_bytes())["window"]["dpi"] == dpi, slot
    print("PASS", slot, "PerMonitorV2", dpi, "dpi, restored from 96/120/144/192 dpi", expected, flush=True)
    for target in areas[1:]:
        with launch(root, slot, titles[slot], document) as frame:
            assert user.MoveWindow(frame, target.left, target.top, 600, 400, True)
            user.SendMessageW(frame, 0, 0, 0)
            previous = bounds(frame)
            dpi = user.GetDpiForWindow(frame)
        with launch(root, slot, titles[slot], document) as frame:
            x, y, width, height = bounds(frame)
            assert target.left <= x < x + width <= target.right, (slot, x, width)
            assert target.top <= y < y + height <= target.bottom, (slot, y, height)
            assert previous == (x, y, width, height) and dpi == user.GetDpiForWindow(frame)
            print("PASS", slot, "secondary display", dpi, "dpi, reopened", previous, flush=True)
    with launch(root, slot, titles[slot], document) as frame:
        assert user.MoveWindow(frame, area.left, area.top, 200, 150, True)
        user.SendMessageW(frame, 0, 0, 0)
        dpi = user.GetDpiForWindow(frame)
        width, height = bounds(frame)[2:]
        assert width >= min(360 * dpi // 96, area.right - area.left)
        assert height >= min(260 * dpi // 96, area.bottom - area.top)
        print("PASS", slot, "minimum size", width, height, flush=True)


def main():
    user.GetWindowDpiAwarenessContext.restype = c.c_void_p
    user.SetThreadDpiAwarenessContext.restype = c.c_void_p
    assert user.SetThreadDpiAwarenessContext(c.c_void_p(-4))
    areas = work_areas()
    area = areas[0]
    print(sys.getwindowsversion(), "admin", bool(c.windll.shell32.IsUserAnAdmin()),
          "monitors", user.GetSystemMetrics(80), "primary", user.GetSystemMetrics(0),
          user.GetSystemMetrics(1), "work area", area.right - area.left, area.bottom - area.top, flush=True)
    # Restrict only this test process and the temporary applications it starts.
    windows = Path(os.environ["SystemRoot"])
    os.environ["PATH"] = os.pathsep.join(map(str, (windows / "System32", windows)))
    for name in list(os.environ):
        if name.startswith(("NESORA_", "VSCMD_")) or name in ("VSINSTALLDIR", "VCTOOLSINSTALLDIR"):
            del os.environ[name]
    with tempfile.TemporaryDirectory(prefix="NesoraEnv-") as tmp:
        base = Path(tmp) / "音諳 & [テスト] ① 🎙"
        with ZipFile(sys.argv[1]) as bundle:
            bundle.extractall(base)
        root = base / "NesoraFuru"
        style = root / "voices/Nesora Furu/voices/default"
        check(root, "manager", None, areas)
        check(root, "voice-maker", style, areas)
        check(root, "prosody-maker", style / "prosody.json", areas)
        exercise(base)


if __name__ == "__main__":
    main()
