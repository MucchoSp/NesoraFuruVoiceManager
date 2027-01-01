# SPDX-License-Identifier: MIT
"""Check the Windows release outputs with the same VS tools used for the build."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from xml.etree import ElementTree

# Review new dependencies before extending the Windows x64 baseline.
SYSTEM_DLLS = set("""
advapi32 bcrypt comctl32 comdlg32 gdi32 gdiplus kernel32 msimg32 ole32 oleacc
oleaut32 rpcrt4 shell32 shlwapi user32 uxtheme winhttp winmm
""".split())


def check(binary):
    with binary.open("rb") as stream:
        stream.seek(0x3C)
        stream.seek(int.from_bytes(stream.read(4), "little"))
        if stream.read(6) != b"PE\0\0\x64\x86":
            raise ValueError(f"{binary.name}: expected an x64 Windows binary")
    output = subprocess.check_output(["dumpbin", "/nologo", "/dependents", binary])
    imports = {s.decode("ascii").lower() for s in re.findall(rb"(?im)^[ \t]+([^\r\n]+?)\.dll[ \t]*\r?$", output)}
    if "kernel32" not in imports or imports - SYSTEM_DLLS:
        raise ValueError(f"{binary.name}: check DLL dependencies {sorted(imports)}")
    if binary.suffix.lower() != ".exe":
        return
    with tempfile.TemporaryDirectory() as tmp:
        xml = Path(tmp) / "app.manifest"
        subprocess.run(["mt.exe", "-nologo", f"-inputresource:{binary};#1", f"-out:{xml}"], check=True)
        app = ElementTree.parse(xml)
    dpi = app.findtext(".//{http://schemas.microsoft.com/SMI/2016/WindowsSettings}dpiAwareness", "")
    if dpi.split(",")[0].strip() != "PerMonitorV2" or app.findtext(".//{*}dpiAware") != "true":
        raise ValueError(f"{binary.name}: missing per-monitor DPI support")
    if app.find(".//{*}requestedExecutionLevel[@level='asInvoker'][@uiAccess='false']") is None:
        raise ValueError(f"{binary.name}: unexpected privilege requirements")
    if app.find(".//{*}assemblyIdentity[@name='Microsoft.Windows.Common-Controls'][@version='6.0.0.0']") is None:
        raise ValueError(f"{binary.name}: missing common controls v6")


if __name__ == "__main__":
    for name in sys.argv[1:]:
        check(Path(name))
