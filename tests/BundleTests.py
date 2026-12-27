"""Bundle tests use miniature fixtures, never a user's installed characters."""
import hashlib
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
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
        self.recipe.write_bytes(encode(dict(version="2026.12.1", archives=self.archives, characters=[
            dict(folder=self.character.name, styles=["default"], documents=[])])))
        for kind in self.archives:
            self.package(kind)

    def package(self, kind, required="0-4.0.4.0", corrupt=False):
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
                files.update({"README.txt": b"readme", "docs/file-formats.md": b"docs"})
            else:
                info["requires"] = dict(preview=dict(dictionaryId=self.did, engine=dict(
                    minimumVersion=required, abiVersion=1, voiceFormatVersion=2,
                    features=["ruleProsody", "prosodyJson"])))
                if kind == "voice-maker":
                    files["applications/VoiceMaker/abstract-controls/example.json"] = b"[]"
        path = self.root / self.archives[kind]
        with ZipFile(path, "w") as archive:
            for name, data in files.items():
                info["files"].append(dict(path=name, size=len(data), sha256=hashlib.sha256(data).hexdigest()))
                archive.writestr(name, b"bad" if corrupt else data)
            archive.writestr(f"packages/{slot}.json", encode(info))
        path.with_suffix(".zip.sha256").write_text(hashlib.sha256(path.read_bytes()).hexdigest() + "  " + path.name)

    def build(self):
        bundle.build(self.recipe, self.voices, self.out, self.root)
        return {p.name: p.read_bytes() for p in self.out.iterdir()}

    def test_contents_and_repeatability(self):
        first = self.build()
        self.assertEqual(first, self.build())
        self.assertEqual(len(first), 3)
        with ZipFile(next(self.out.glob("*.zip"))) as result:
            self.assertTrue(all(name.startswith("NesoraFuru/") for name in result.namelist()))
            self.assertFalse(any(name.endswith(".bak") for name in result.namelist()))
            self.assertIn("NesoraFuru/voices/テスト A/voices/default/voice.json", result.namelist())
            self.assertEqual(result.read("NesoraFuru/bundle.json"), first["bundle.json"])
            meta = json.loads(first["bundle.json"])
            self.assertNotIn("characters", meta)
            self.assertEqual(len(meta["packages"]), 5)
            for entry in meta["packages"]:
                raw = (self.root / entry["archive"]).read_bytes()
                self.assertEqual(entry["sha256"], hashlib.sha256(raw).hexdigest())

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
