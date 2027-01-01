"""Exercise the shared packager without a compiled application or a real dictionary."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile

SHARED = Path(__file__).resolve().parents[1] / "shared"
sys.path.insert(0, str(SHARED / "tools"))
import nesora_notices as notices
import nesora_privacy as privacy


class PackagingTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.output = self.root / "配布 テスト"
        self.packager = SHARED / "tools/nesora_package.py"
        self.data = self.root / "open_jtalk_dic_utf_8-1.11"
        self.data.mkdir()
        for filename in ("char.bin", "left-id.def", "matrix.bin", "pos-id.def",
                         "rewrite.def", "right-id.def", "sys.dic", "unk.dic"):
            (self.data / filename).write_bytes(b"fixture")
        copying = Path(__file__).parent / "fixtures" / self.data.name / "COPYING"
        (self.data / "COPYING").write_bytes(copying.read_bytes())
        (self.data / "user.dic").write_bytes(b"private")
        (self.data / "debug.bak").write_bytes(b"backup")

    def package(self, config="Release", expected=True):
        result = subprocess.run(
            [sys.executable, "-I", "-X", "utf8", self.packager,
             "--output", self.output, "--source", SHARED, "--id", "dictionary",
             "--version", "1.0.0", "--dictionary-dir", self.data, "--config", config],
            capture_output=True, timeout=30)
        self.assertEqual(result.returncode == 0, expected, result.stderr)

    def snapshot(self):
        return {p.relative_to(self.output): p.read_bytes()
                for p in self.output.rglob("*") if p.is_file()}

    def test_reproducible_and_allowlisted(self):
        self.package()
        first = self.snapshot()
        self.package()
        self.assertEqual(first, self.snapshot())
        with zipfile.ZipFile(next(self.output.glob("*.zip"))) as archive:
            self.assertEqual(len(archive.namelist()), 13)
            slot = f"dictionary/{self.data.name}"
            meta = json.loads(archive.read(f"packages/{slot}.json"))
            records = {item["path"]: item for item in meta["files"]}
            for name in ("TERMS-OF-USE.txt", "USAGE-GUIDE.txt"):
                path = f"licenses/{slot}/{name}"
                self.assertIn(path, records)
                self.assertEqual(archive.read(path), (SHARED.parent / "doc" / name).read_bytes())
                self.assertNotIn("licenses/" + name, archive.namelist())
            index = archive.read(f"licenses/dictionary/{self.data.name}/THIRD-PARTY-NOTICES.txt")
            self.assertIn(f"dictionaries/{self.data.name}/COPYING", index.decode())
            self.assertIn(b"The UniDic Consortium", index)
            self.assertFalse(any(name.endswith(("user.dic", ".bak")) for name in archive.namelist()))

    def test_missing_or_changed_policy_keeps_previous_output(self):
        # Isolate the packager so this test never edits the original documents.
        for name in ("shared/tools/nesora_package.py", "shared/tools/nesora_notices.py",
                     "shared/tools/nesora_privacy.py",
                     "shared/licenses/reviewed.json", "doc/TERMS-OF-USE.txt", "doc/USAGE-GUIDE.txt"):
            target = self.root / name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(SHARED.parent / name, target)
        self.packager = self.root / "shared/tools/nesora_package.py"
        self.package()
        first = self.snapshot()
        for name in ("TERMS-OF-USE.txt", "USAGE-GUIDE.txt"):
            with self.subTest(name=name):
                target = self.root / "doc" / name
                target.write_bytes(b"changed")
                self.package(expected=False)
                target.unlink()
                self.package(expected=False)
                self.assertEqual(first, self.snapshot())
                shutil.copyfile(SHARED.parent / "doc" / name, target)

    def test_license_review(self):
        self.package()
        copying = self.data / "COPYING"
        copying.write_bytes(copying.read_bytes().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n"))
        self.package()
        first = self.snapshot()
        copying.write_bytes(b"replacement")
        self.package(expected=False)
        copying.unlink()
        self.package(expected=False)
        self.assertEqual(first, self.snapshot())

    def test_reviewed_assets_and_source_guard(self):
        for group, name, source in (
                ("json", "nlohmann-json/NOTICES.txt", "json-notices.txt"),
                ("json", "nlohmann-json/CC0-1.0.txt", "CC0-1.0.txt"),
                ("maker", "wxWidgets/3rdparty/pcre/Unicode-3.0.txt", "Unicode-3.0.txt")):
            approved = notices.REVIEWED["documents"][group][name]
            notices.check(notices.read(notices.ASSETS / source), approved, name)
        (self.root / "json.hpp").write_bytes(b"new library version")
        with self.assertRaisesRegex(ValueError, "License review needed: json.hpp"):
            notices.check_inputs("single", self.root)

    def test_private_package_content(self):
        path = self.root / "private.zip"
        with zipfile.ZipFile(path, "w") as archive:
            archive.writestr("app.exe", b"https://www.nesora.net/\0wx/tracker.h")
            archive.writestr("table.dll", b"c:/c /c\x12/c\xfe.c\x18.c")
        with zipfile.ZipFile(path) as archive:
            privacy.check_package(archive)
        for name, data in (("README.txt", b"file:///C:/Users/PRIVATE"),
                           ("data.json", b'{"key":"C:/Users/PRIVATE","key":""}'),
                           ("applications/VoiceMaker/abstract-controls/data.json",
                            json.dumps({"unknown": [r"\\server\PRIVATE"]}).encode()),
                           ("binary.dll", b"x" * (1024 * 1024 - 4) + b"C:\\Users\\PRIVATE\\work"),
                           ("binary.exe", "D:\\PRIVATE\\ソース\\wx\\string.h".encode()),
                           ("binary.exe", "D:/PRIVATE/src/engine.cpp".encode("utf-16le")),
                           ("binary.exe", b"x" * (1024 * 1024 - 3) +
                            "D:/PRIVATE/一時/制作器/engine.cpp".encode("utf-16le")),
                           ("binary.exe", "D:\\PRIVATE\\program.pdb".encode("utf-16le"))):
            with zipfile.ZipFile(path, "w") as archive:
                archive.writestr(name, data)
            with zipfile.ZipFile(path) as archive, self.assertRaises(ValueError) as failure:
                privacy.check_package(archive)
            self.assertNotIn("PRIVATE", str(failure.exception))

    def test_previous_output_survives_failure(self):
        self.package()
        first = self.snapshot()
        self.package(config="Debug", expected=False)
        (self.data / "sys.dic").unlink()
        self.package(expected=False)
        self.assertEqual(first, self.snapshot())
        self.assertFalse(list(self.output.glob(".pack-*")))

    def test_rollback_on_output_conflict(self):
        self.package()
        archive = next(self.output.glob("*.zip"))
        archive.rename(self.output / "previous")
        archive.mkdir()
        (self.data / "sys.dic").write_bytes(b"changed")
        first = self.snapshot()
        self.package(expected=False)
        self.assertEqual(first, self.snapshot())
        self.assertTrue(archive.is_dir())


if __name__ == "__main__":
    unittest.main()
