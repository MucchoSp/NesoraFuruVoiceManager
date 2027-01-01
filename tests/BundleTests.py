"""Bundle tests use miniature fixtures, never a user's installed characters."""
import hashlib
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

spec = importlib.util.spec_from_file_location("build_bundle", Path(__file__).resolve().parents[1] / "packaging/build_bundle.py")
bundle = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bundle)


def encode(obj):
    return json.dumps(obj, ensure_ascii=False).encode()


class BundleTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.out = self.root / "out"
        self.recipe = self.root / "inputs.json"
        self.voices = self.root / "voices"
        self.character = self.voices / "テスト A"
        self.style = self.character / "voices" / "default"
        self.style.mkdir(parents=True)
        (self.character / "profile.json").write_bytes(encode(
            dict(formatVersion=1, ID="char", defaultVoiceId="voice")))
        (self.style / "voice.json").write_bytes(encode(dict(formatVersion=2, ID="voice")))
        (self.style / "prosody.json").write_bytes(encode(dict(formatVersion=1, type="rule")))
        (self.style / "debug.bak").write_bytes(b"ignored")
        self.engine = "0-4.0.4.0"
        self.did = "open_jtalk_dic_utf_8-1.11"
        self.archives = {kind: kind + ".zip" for kind in bundle.KINDS}
        # Keep the real paths and validation logic, with miniature license documents.
        self.notice = b"license fixture"
        approved = bundle.notices.digest(self.notice)
        review = bundle.notices.REVIEWED
        override = patch.object(bundle.notices, "REVIEWED", {
            "policy": review["policy"],
            "own": {key: approved for key in review["own"]},
            "documents": {group: dict.fromkeys(paths, approved)
                          for group, paths in review["documents"].items()}})
        override.start()
        self.addCleanup(override.stop)
        self.recipe.write_bytes(encode(dict(version="2026.12.1", archives=self.archives, characters=[
            dict(folder=self.character.name, styles=["default"], documents=[])])))
        for kind in self.archives:
            self.package(kind)

    def package(self, kind, required="0-4.0.4.0", corrupt=False, omit=None, replace=None, extra=None):
        slot = kind
        info = dict(formatVersion=1, id=kind, platform="win-x64", version="0.1.0", requires={}, files=[])
        if kind == "engine":
            info["version"] = self.engine
            slot += "/" + self.engine
            prefix = f"nesora/{self.engine}/"
            files = {prefix + "NesoraFuruLib.dll": b"dll",
                     prefix + "manifest.json": encode(dict(id="NesoraFuru", version=self.engine,
                         library="NesoraFuruLib.dll", abiVersion=1, voiceFormatVersions=[1, 2],
                         features=["ruleProsody", "prosodyJson"]))}
        elif kind == "dictionary":
            info.update(platform="any", dictionaryId=self.did)
            slot += "/" + self.did
            files = {f"dictionaries/{self.did}/{name}": b"data" for name in bundle.DICTIONARY}
        else:
            files = {bundle.APPS[kind]: b"exe"}
            if kind == "manager":
                readme = f"{bundle.notices.IJG}\n{bundle.notices.BERKELEY}\n"
                files["README.txt"] = readme.encode()
            else:
                info["requires"] = dict(preview=dict(dictionaryId=self.did, engine=dict(
                    minimumVersion=required, abiVersion=1, voiceFormatVersion=2,
                    features=["ruleProsody", "prosodyJson"])))
                if kind == "voice-maker":
                    files["applications/VoiceMaker/abstract-controls/example.json"] = b"[]"
        for name in bundle.notices.expected_files(kind, slot, info["version"]):
            files[name] = self.notice
        for name in ("TERMS-OF-USE.txt", "USAGE-GUIDE.txt"):
            files[f"licenses/{slot}/{name}"] = (bundle.ROOT / "doc" / name).read_bytes()
        files[f"licenses/{slot}/{bundle.notices.INDEX}"] = bundle.notices.index_text(
            kind, slot, info["version"]).encode()
        if omit:
            del files[omit]
        if extra:
            files[extra] = b"private memo"
        if replace:
            self.assertIn(replace, files)
            files[replace] = b"replacement"
        path = self.root / self.archives[kind]
        with ZipFile(path, "w") as archive:
            for name, data in files.items():
                info["files"].append(dict(path=name, size=len(data), sha256=hashlib.sha256(data).hexdigest()))
                archive.writestr(name, b"bad" if corrupt and name.endswith(".exe") else data)
            archive.writestr(f"packages/{slot}.json", encode(info))
        path.with_suffix(".zip.sha256").write_text(hashlib.sha256(path.read_bytes()).hexdigest() + "  " + path.name)

    def build(self):
        bundle.build(self.recipe, self.voices, self.out, self.root)
        return {p.name: p.read_bytes() for p in self.out.iterdir()}

    def test_unreviewed_license_document(self):
        self.package("manager", extra="licenses/manager/notes.txt")
        with self.assertRaisesRegex(ValueError, "Unreviewed license document"):
            self.build()

    def test_manager_documents(self):
        paths = {bundle.APPS["manager"], "README.txt", "licenses/manager/wxWidgets/docs/licence.txt"}
        bundle.check_files("manager", "manager", paths)
        with self.assertRaisesRegex(ValueError, "README.txt"):
            bundle.check_files("manager", "manager", paths - {"README.txt"})
        for name in ("docs/getting-started.html", "docs/manual.css", "docs/file-formats.md"):
            with self.subTest(path=name), self.assertRaisesRegex(ValueError, "docs/"):
                bundle.check_files("manager", "manager", paths | {name})

    def test_contents_and_repeatability(self):
        first = self.build()
        self.assertEqual(first, self.build())
        self.assertEqual(len(first), 3)
        with ZipFile(next(self.out.glob("*.zip"))) as result:
            self.assertTrue(all(name.startswith("NesoraFuru/") for name in result.namelist()))
            self.assertFalse(any(name.endswith(".bak") for name in result.namelist()))
            self.assertIn("NesoraFuru/README.txt", result.namelist())
            self.assertFalse(any(name.startswith("NesoraFuru/docs/") for name in result.namelist()))
            self.assertIn("NesoraFuru/voices/テスト A/voices/default/voice.json", result.namelist())
            self.assertEqual(result.read("NesoraFuru/bundle.json"), first["bundle.json"])
            for name in ("TERMS-OF-USE.txt", "USAGE-GUIDE.txt"):
                expected = (bundle.ROOT / "doc" / name).read_bytes()
                for slot in ("", "manager/", "voice-maker/", "prosody-maker/",
                             f"engine/{self.engine}/", f"dictionary/{self.did}/"):
                    self.assertEqual(result.read(f"NesoraFuru/licenses/{slot}{name}"), expected)
            summary = result.read("NesoraFuru/licenses/THIRD-PARTY-NOTICES.txt").decode()
            for text in ("Independent JPEG Group", "University of California, Berkeley",
                         "ImageMagick Studio", "PCRE2", "Unicode", "Darts", "UniDic"):
                self.assertIn(text, summary)
            self.assertEqual(summary.count("JSON for Modern C++"), 4)
            self.assertEqual(summary.count("Unicode Character Database"), 2)
            meta = json.loads(first["bundle.json"])
            self.assertNotIn("characters", meta)
            self.assertEqual(len(meta["packages"]), 5)
            for entry in meta["packages"]:
                raw = (self.root / entry["archive"]).read_bytes()
                self.assertEqual(entry["sha256"], hashlib.sha256(raw).hexdigest())

    def test_license_checks_even_with_matching_package_hashes(self):
        first = self.build()
        self.package("manager", replace="README.txt")
        with self.assertRaisesRegex(ValueError, "Missing acknowledgement"):
            self.build()
        for kind, path in (
                ("manager", "manager/TERMS-OF-USE.txt"),
                ("voice-maker", "voice-maker/USAGE-GUIDE.txt"),
                ("prosody-maker", "prosody-maker/TERMS-OF-USE.txt"),
                ("engine", f"engine/{self.engine}/USAGE-GUIDE.txt"),
                ("dictionary", f"dictionary/{self.did}/TERMS-OF-USE.txt"),
                ("manager", "manager/wxWidgets/XPM.txt"),
                ("manager", "manager/wxWidgets/src/tiff/NOTICES.txt"),
                ("voice-maker", "voice-maker/wxWidgets/3rdparty/pcre/Unicode-3.0.txt"),
                ("prosody-maker", "prosody-maker/nlohmann-json/NOTICES.txt"),
                ("engine", f"engine/{self.engine}/MeCab/Darts.txt"),
                ("dictionary", f"dictionary/{self.did}/THIRD-PARTY-NOTICES.txt")):
            with self.subTest(path=path):
                self.package(kind, omit="licenses/" + path)
                with self.assertRaisesRegex(ValueError, "Missing or oversized license"):
                    self.build()
                self.package(kind, replace="licenses/" + path)
                with self.assertRaisesRegex(ValueError, "License review needed"):
                    self.build()
                self.package(kind)
        self.assertEqual(first, {p.name: p.read_bytes() for p in self.out.iterdir()})

    def test_character_documents_are_explicit_and_separate_from_application_terms(self):
        templates = bundle.ROOT / "doc/character-templates"
        paths = ["README.txt", "TERMS-OF-USE.txt", "resources/LICENSE.txt",
                 "voices/default/TERMS-OF-USE.txt"]
        for name in paths:
            target = self.character / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes((templates / name).read_bytes())
        (self.character / "README.md").write_bytes(b"private notes")
        recipe = json.loads(self.recipe.read_bytes())
        recipe["characters"][0]["documents"] = paths
        self.recipe.write_bytes(encode(recipe))
        self.build()
        prefix = f"NesoraFuru/voices/{self.character.name}/"
        with ZipFile(next(self.out.glob("*.zip"))) as result:
            for name in paths:
                self.assertEqual(result.read(prefix + name), (templates / name).read_bytes())
            self.assertNotIn(prefix + "README.md", result.namelist())
            self.assertEqual(result.read("NesoraFuru/licenses/TERMS-OF-USE.txt"),
                             (bundle.ROOT / "doc/TERMS-OF-USE.txt").read_bytes())

    def test_contacts_require_review_of_the_exact_file(self):
        recipe = json.loads(self.recipe.read_bytes())
        character = recipe["characters"][0]
        character["documents"] = ["README.txt"]
        contact = self.character / "README.txt"
        contact.write_bytes(b"author@example.org")
        self.recipe.write_bytes(encode(recipe))
        with self.assertRaisesRegex(ValueError, "reviewedContacts"):
            self.build()
        character["reviewedContacts"] = {"README.txt": hashlib.sha256(contact.read_bytes()).hexdigest()}
        self.recipe.write_bytes(encode(recipe))
        first = self.build()
        with ZipFile(next(self.out.glob("*.zip"))) as result:
            self.assertEqual(result.read(f"NesoraFuru/voices/{self.character.name}/README.txt"), contact.read_bytes())
            self.assertNotIn(b"reviewedContacts", result.read("NesoraFuru/bundle.json"))
        contact.write_bytes(b"revised: 090-1234-5678")
        with self.assertRaisesRegex(ValueError, "reviewedContacts"):
            self.build()
        self.assertEqual(first, {p.name: p.read_bytes() for p in self.out.iterdir()})

    def test_private_character_data_blocked_even_with_contact_approval(self):
        character = json.loads(self.recipe.read_bytes())["characters"][0]
        for path, extra in ((self.character / "profile.json", {"profile": {"note": r"C:\Users\PRIVATE"}}),
                            (self.style / "voice.json", {"sampleText": {"text": "作業用 /home/PRIVATE"}}),
                            (self.style / "voice.json", {"example": [{"privateMemo": "PRIVATE"}]}),
                            (self.style / "prosody.json", {"x": ["https://example.org/?token=PRIVATE"]})):
            before = path.read_bytes()
            path.write_bytes(json.dumps(dict(json.loads(before), **extra)).encode())
            relative = path.relative_to(self.character).as_posix()
            character["reviewedContacts"] = {relative: hashlib.sha256(path.read_bytes()).hexdigest()}
            with self.subTest(relative=relative), self.assertRaisesRegex(ValueError, "Check ") as error:
                bundle.character_files(self.voices, [character], self.engine)
            self.assertNotIn("PRIVATE", str(error.exception))
            path.write_bytes(before)

    def test_character_artwork_cleaned_only_in_output(self):
        profile = self.character / "profile.json"
        profile.write_bytes(encode(dict(json.loads(profile.read_bytes()), resources={"icon": "resources/icon.jpg"})))
        icon = self.character / "resources/icon.jpg"
        icon.parent.mkdir()
        scan = b"\xff\xda\x00\x03\x01pixels\xff\xd9"
        raw = b"\xff\xd8\xff\xe1\x00\x09private" + scan + b"private"
        icon.write_bytes(raw)
        self.build()
        with ZipFile(next(self.out.glob("*.zip"))) as result:
            self.assertEqual(result.read(f"NesoraFuru/voices/{self.character.name}/resources/icon.jpg"),
                             b"\xff\xd8" + scan)
        self.assertEqual(icon.read_bytes(), raw)

    def test_character_terms_are_optional_but_selected_documents_must_be_valid(self):
        name = "voices/default/TERMS-OF-USE.txt"
        selection = json.loads(self.recipe.read_bytes())["characters"]
        def collect(documents):
            selection[0]["documents"] = documents
            return bundle.character_files(self.voices, selection, self.engine)

        with self.assertRaisesRegex(ValueError, "Missing"):
            collect([name])
        for path in ("voices/other/TERMS-OF-USE.txt", "voices/default/private.txt",
                     "voices/default/../TERMS-OF-USE.txt", "TERMS-OF-USE.txt.exe"):
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "Invalid character document"):
                collect([path])
        for bad in (b"", b"  \n", b"\xef\xbb\xbf", b"\xff", b"abc\0def"):
            (self.character / name).write_bytes(bad)
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                collect([name])
        self.assertFalse(any(p.endswith("TERMS-OF-USE.txt") for p in collect([])))

    def test_declared_terms_must_be_local_and_selected(self):
        recipe = json.loads(self.recipe.read_bytes())
        selection = recipe["characters"]
        profile = self.character / "profile.json"
        voice = self.style / "voice.json"
        for path in (profile, voice):
            data = json.loads(path.read_bytes())
            data["license"] = {"name": "規約", "version": "初版", "file": "規約.txt",
                               "url": "https://example.org/terms"}
            path.write_bytes(encode(data))
            (path.parent / "規約.txt").write_text(path.stem, encoding="utf-8")
        def collect():
            return bundle.character_files(self.voices, selection, self.engine)

        for documents in ([], ["規約.txt"], ["voices/default/規約.txt"]):
            selection[0]["documents"] = documents
            with self.assertRaisesRegex(ValueError, "Add license.file"):
                collect()
        selection[0]["documents"] = ["規約.txt", "voices/default/規約.txt"]
        files = collect()
        self.assertEqual(files["voices/テスト A/規約.txt"], b"profile")
        self.assertEqual(files["voices/テスト A/voices/default/規約.txt"], b"voice")
        for bad in ("legacy", {"url": "file:///x"}, {"file": "../規約.txt"}, {"name": 2},
                    {"file": "data.exe"}, {"file": "a/b.txt"}, {"version": "v\n2"}):
            data["license"] = bad
            voice.write_bytes(encode(data))
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                collect()

    def test_bad_input_keeps_existing_outputs(self):
        first = self.build()
        self.package("manager", corrupt=True)
        with self.assertRaisesRegex(ValueError, "hash mismatch"):
            self.build()
        self.package("manager")
        self.package("voice-maker", required="0-4.0.10.0")
        with self.assertRaisesRegex(ValueError, "preview requirements"):
            self.build()
        self.package("voice-maker")
        (self.style / "voice.json").unlink()
        with self.assertRaisesRegex(ValueError, "Missing"):
            self.build()
        (self.root / "manager.zip.sha256").write_text("0" * 64)
        with self.assertRaisesRegex(ValueError, "checksum mismatch"):
            self.build()
        self.assertEqual(first, {p.name: p.read_bytes() for p in self.out.iterdir()})

    def test_paths(self):
        for name in ("../voice.json", "/abs", "d:/file", "docs/aux.txt", "a\\b", "docs/x."):
            with self.assertRaises(ValueError):
                bundle.check_path(name)


if __name__ == "__main__":
    unittest.main()
