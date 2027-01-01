# SPDX-License-Identifier: MIT
"""Regression tests for local release staging. No compiler or network required."""
from contextlib import nullcontext
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packaging"))
import release


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name)

    def test_recipe_and_version_drift(self):
        entries = release.entries_for("all", self.work)
        self.assertEqual(set(entries), {*release.KINDS, "bundle"})
        for kind, (_, _, _, path) in entries.items():
            self.assertEqual(path.parent, self.work / ("bundle" if kind == "bundle" else "dist"))
        recipe = release.parse(release.INPUTS.read_bytes())
        recipe["archives"]["dictionary"] = "old.zip"
        inputs = self.work / "bad.json"
        inputs.write_bytes(json.dumps(recipe).encode())
        with patch.object(release, "INPUTS", inputs):
            with self.assertRaisesRegex(ValueError, "dictionary"):
                release.entries_for("all", self.work)
            self.assertEqual(list(release.entries_for("manager", self.work)), ["manager"])

    def test_dictionary_uses_current_version_and_new_location(self):
        with patch.object(release, "run") as run:
            release.compile_packages(("dictionary",), self.work, self.work / "dic", 2)
        configure, build = run.call_args_list
        self.assertIn(f"-DNESORA_DIST_DIR:PATH={self.work}", configure.args)
        self.assertIn(f"-DNESORA_DICTIONARY_VERSION:STRING={release.notes.current_version('dictionary')}",
                      configure.args)
        self.assertIn("nesora-package-dictionary", build.args)
        self.assertNotIn("nesora-package-engine", build.args)

    def test_failed_candidate_keeps_previous_release(self):
        previous = self.work / "previous.zip"
        previous.write_bytes(b"unchanged")

        def fail(target, stage, *args):
            (stage / "partial.zip").write_bytes(b"incomplete")
            raise ValueError("validation failed")

        with patch.object(release, "RELEASES", self.work), patch.object(release, "build_lock", nullcontext), \
                patch.object(release, "process", side_effect=fail):
            with self.assertRaisesRegex(ValueError, "validation failed"):
                release.generate("all", None, None, 1)
        self.assertEqual(list(self.work.iterdir()), [previous])
        self.assertEqual(previous.read_bytes(), b"unchanged")

    def test_inventory_rejects_extra_and_missing_files(self):
        item = self.work / "approved.zip"
        with self.assertRaises(ValueError):
            release.check_inventory(self.work, {item})
        item.touch()
        release.check_inventory(self.work, {item})
        (self.work / "private.log").touch()
        with self.assertRaisesRegex(ValueError, "private.log"):
            release.check_inventory(self.work, {item})

    def test_check_never_rebuilds_or_rewrites_report(self):
        report = self.work / "report.json"
        report.write_bytes(b"{}")
        with patch.object(release, "compile_packages") as compile_packages, \
                patch.object(release, "test_build") as test_build, \
                patch.object(release, "verify", return_value={}) as verify:
            with self.assertRaisesRegex(ValueError, "検証記録"):
                release.process("manager", self.work, None, check=True)
            self.assertTrue(verify.call_args.args[-1])
            compile_packages.assert_not_called()
            test_build.assert_not_called()
        self.assertEqual(report.read_bytes(), b"{}")


if __name__ == "__main__":
    unittest.main()
