"""Release note checks using tiny local archives, without release or network access."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packaging"))
import release_notes as notes
import github_releases as github


def entry(version, status="未公開", detail="変更内容"):
    return (f"## {version}（{status}）\n\n### 主な変更\n\n- {detail}\n\n"
            "### 互換性と使い方\n\n- 変更なし\n\n### 注意点\n\n- 特になし\n")


class ReleaseNotes(unittest.TestCase):
    header = f"# {notes.TITLES['manager']} 更新履歴\n\n"

    def test_versions(self):
        for kind, old, new in (("manager", "0.9.9", "0.10.0"),
                               ("engine", "0-4.0.6.0", "0-4.0.10.0"),
                               ("bundle", "2026.12.32", "2027.01.1")):
            self.assertLess(notes.version_key(kind, old), notes.version_key(kind, new))
        for kind, value in (("engine", "0.6.0"), ("manager", "v1.0.0"), ("manager", "1.0.0-rc"),
                            ("voice-maker", "0.01.0"), ("prosody-maker", "0.65536.0"),
                            ("dictionary", "1.11"), ("bundle", "2026.13.1"), ("bundle", "2026.12.0")):
            with self.subTest(value=value), self.assertRaises(ValueError):
                notes.version_key(kind, value)

    def test_only_current_section(self):
        for status in ("未公開", "2027-01-05", "未公開・RC版", "2027-01-05・ベータ版"):
            doc = self.header + entry("0.10.0", status) + entry("0.9.0", "2026-12-23", "旧版")
            label, body = notes.history("manager", "0.10.0", doc)
            self.assertEqual(label, status)
            self.assertNotIn("旧版", body)
            self.assertIn("変更内容", body)

    def test_bad_history(self):
        for body in (entry("1.0.1"), entry("1.0.0") * 2, entry("1.0.0") + entry("1.0.1"),
                     entry("1.0.0", "2027-02-29"), entry("1.0.0").replace("### 注意点", "### 追記"),
                     entry("1.0.0").replace("- 特になし", "")):
            with self.subTest(body=body), self.assertRaises(ValueError):
                notes.history("manager", "1.0.0", self.header + body)

    def make_archive(self, kind="manager", actual="1.0.0", extra=None):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        path = Path(temp.name) / notes.archive_name(kind, "1.0.0")
        record = dict(id=kind, version=actual, formatVersion=1, platform="win-x64")
        record.update(extra or {})
        with ZipFile(path, "w") as archive:
            archive.writestr(f"packages/{kind}.json", json.dumps(record))
        sha = hashlib.sha256(path.read_bytes()).hexdigest()
        path.with_suffix(".zip.sha256").write_text(f"{sha}  {path.name}\n", encoding="ascii")
        return path, sha

    def test_bad_checksum_or_metadata(self):
        path, _ = self.make_archive(actual="1.0.1")
        with self.assertRaisesRegex(ValueError, "管理 JSON"):
            notes.render("manager", "1.0.0", "未公開", "変更", path)
        path.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            notes.render("manager", "1.0.0", "未公開", "変更", path)

    def test_github_targets(self):
        for kind in ("manager", "voice-maker", "prosody-maker"):
            info = github.metadata(kind, "1.2.3", "未公開")
            self.assertEqual(info["repository"], "MucchoSp/" + notes.APPS[kind][0])
            self.assertEqual(info["tag_name"], "v1.2.3")
            self.assertTrue(info["draft"])
            self.assertFalse(info["prerelease"])
        engine = github.metadata("engine", "0-4.1.2.3", "未公開")
        dictionary = github.metadata("dictionary", "1.2.3", "未公開")
        self.assertEqual(engine["repository"], dictionary["repository"])
        self.assertEqual(engine["tag_name"], "engine-v0-4.1.2.3")
        self.assertEqual(dictionary["tag_name"], f"dictionary-{notes.DICTIONARY_ID}-v1.2.3")
        with self.assertRaises(ValueError):
            github.metadata("bundle", "2026.12.1", "未公開")

    def test_reporting_routes(self):
        manager = "https://github.com/MucchoSp/NesoraFuruVoiceManager/issues"
        engine = "https://github.com/MucchoSp/NesoraFuru/issues"
        for kind in (*notes.KINDS, "bundle"):
            with self.subTest(kind=kind):
                section = notes.reporting(kind)
                self.assertIn("投稿内容は公開されます", section)
                self.assertNotIn("【公開前に記入】", section)
                if kind in notes.APPS:
                    self.assertIn(f"https://github.com/MucchoSp/{notes.APPS[kind][0]}/issues", section)
                    self.assertEqual(section.count("/issues)"), 1)
                else:
                    self.assertIn(engine, section)
                    self.assertIn(manager, section)
                    self.assertEqual(section.count("/issues)"), 4 if kind == "bundle" else 2)

    def test_github_preparation(self):
        path, sha = self.make_archive()
        output = path.parent / "output"
        # The full package inventory is exercised by GitHubReleases.py with real ZIPs.
        with patch.object(github, "add_package", return_value=({"sha256": sha}, {}, "manager")), \
                patch.object(notes, "current_entry") as current:
            for stage in ("未公開・試験版", "未公開・ベータ版", "2027-01-15・RC版"):
                current.return_value = ("1.0.0", stage, "### 主な変更\n\n- 内容", path)
                folder, info = github.prepare("manager", False, output)
                self.assertTrue(info["draft"] and info["prerelease"])
                self.assertIn(stage.split("・")[1], info["name"])
                self.assertNotIn("未公開", info["name"])
                self.assertEqual(info["assets"], [path.name, path.name + ".sha256"])
                text = (folder / "body.md").read_text(encoding="utf8")
                self.assertIn("プレリリース", text)
                self.assertIn(f'https://github.com/{info["repository"]}/issues', text)
                self.assertNotIn("未公開", text)
                self.assertIn(sha, text)
                github.prepare("manager", True, output)
            original = (folder / "release.json").read_bytes()
            path.with_suffix(".zip.sha256").write_bytes(f"{sha}  {path.name}  \n".encode())
            with self.assertRaisesRegex(ValueError, "照合ファイル"):
                github.prepare("manager", False, output)
            self.assertEqual(original, (folder / "release.json").read_bytes())

    def test_github_check_is_read_only(self):
        path, sha = self.make_archive()
        output = path.parent / "output"
        entry = ("1.0.0", "未公開", "変更", path)
        with patch.object(github, "add_package", return_value=({"sha256": sha}, {}, "manager")), \
                patch.object(notes, "current_entry", return_value=entry):
            folder, info = github.prepare("manager", False, output)
            staged = folder / "assets" / path.name
            staged.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "元の配布物"):
                github.prepare("manager", True, output)
            self.assertEqual(staged.read_bytes(), b"changed")
            extra = folder / "assets/unrelated.txt"
            extra.write_bytes(b"leave alone")
            with self.assertRaisesRegex(ValueError, "添付対象外"):
                github.prepare("manager", False, output)
            self.assertEqual(extra.read_bytes(), b"leave alone")

    def test_preview_from_archive(self):
        preview = dict(engine=dict(minimumVersion="0-4.0.9.5", abiVersion=2),
                       dictionaryId=notes.DICTIONARY_ID)
        path, sha = self.make_archive("voice-maker", extra={"requires": {"preview": preview}})
        text = notes.render("voice-maker", "1.0.0", "未公開・ベータ版", "変更", path)
        for expected in ("0-4.0.9.5", "ABI 2", notes.DICTIONARY_ID, "ベータ版", path.name, sha):
            self.assertIn(expected, text)
        self.assertNotIn(str(path.parent), text)

    def test_bundle_uses_its_own_versions(self):
        packages = []
        for kind in notes.KINDS:
            version = "0-4.0.2.1" if kind == "engine" else "0.1.0"
            item = dict(id=kind, version=version, archive=notes.archive_name(kind, version))
            if kind == "dictionary":
                item["dictionaryId"] = notes.DICTIONARY_ID
            packages.append(item)
        self.assertIn("0-4.0.2.1", notes.bundle_table(dict(packages=packages)))
        with self.assertRaises(ValueError):
            notes.bundle_table(dict(packages=packages * 2))
        packages[0]["version"] = "0.1.1"
        with self.assertRaises(ValueError):
            notes.bundle_table(dict(packages=packages))


if __name__ == "__main__":
    unittest.main()
