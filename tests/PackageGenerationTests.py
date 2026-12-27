"""Exercise the shared packager without a compiled application or a real dictionary."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile


class PackagingTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.output = self.root / "配布 テスト"
        self.data = self.root / "open_jtalk_dic_utf_8-1.11"
        self.data.mkdir()
        for filename in ("char.bin", "COPYING", "left-id.def", "matrix.bin", "pos-id.def",
                         "rewrite.def", "right-id.def", "sys.dic", "unk.dic"):
            (self.data / filename).write_bytes(b"fixture")
        (self.data / "user.dic").write_bytes(b"private")
        (self.data / "debug.bak").write_bytes(b"backup")

    def package(self, config="Release", expected=True):
        result = subprocess.run(
            [sys.executable, "-I", "-X", "utf8", ENGINE / "tools/nesora_package.py",
             "--output", self.output, "--source", ENGINE, "--id", "dictionary",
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
            self.assertEqual(len(archive.namelist()), 10)
            self.assertFalse(any(name.endswith(("user.dic", ".bak")) for name in archive.namelist()))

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


ENGINE = Path(__file__).resolve().parents[2] / "NesoraFuru"
if __name__ == "__main__":
    if len(sys.argv) == 2:
        ENGINE = Path(sys.argv.pop()).resolve()
    unittest.main()
