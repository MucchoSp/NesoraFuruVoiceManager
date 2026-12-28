"""Check the manager worker with only the portable runtime and character files."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import wave
import zipfile


def check(bundle):
    with tempfile.TemporaryDirectory(prefix="NesoraManager-") as tmp:
        root = Path(tmp) / "音諳 テスト" / "NesoraFuru"
        with zipfile.ZipFile(bundle) as z:
            for entry in z.namelist():
                if entry == "NesoraFuru/NesoraVoiceManager.exe" or entry.startswith(
                        ("NesoraFuru/nesora/", "NesoraFuru/dictionaries/", "NesoraFuru/voices/")):
                    z.extract(entry, root.parent)
        assert not (root / "applications").exists()
        env = dict(os.environ, LOCALAPPDATA=tmp, TEMP=tmp, TMP=tmp)
        startup = subprocess.STARTUPINFO()
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = subprocess.SW_HIDE

        def render(folder, text, aques=False, error=None):
            with tempfile.TemporaryDirectory(dir=tmp) as work:
                job = Path(work) / "nesora-manager-test.json"
                job.write_text(json.dumps(dict(folder=str(folder), text=text, aques=aques)), encoding="utf8")
                result = subprocess.run([root / "NesoraVoiceManager.exe", "--preview", job], cwd=work,
                                        env=dict(env, TEMP=work, TMP=work), startupinfo=startup, timeout=30)
                report = job.read_text(encoding="utf8")
                if error:
                    assert result.returncode == 2 and error in report, (result.returncode, report)
                    return
                assert result.returncode == 0 and (root / "nesora" / report).is_dir(), (result.returncode, report)
                with wave.open(str(job) + ".wav") as audio:
                    assert (audio.getnchannels(), audio.getframerate(), audio.getsampwidth()) == (1, 48000, 2)
                    count = audio.getnframes()
                    assert 0 < count <= 48000 * 30 and any(audio.readframes(count))
                    return count

        voices = sorted((root / "voices").rglob("voice.json"))
        assert voices
        for file in voices:
            data = json.loads(file.read_bytes())
            sample = data.get("sampleText", {})
            render(file.parent, sample.get("text") or "こんにちは。")
            render(file.parent, sample.get("aques") or "ア'メ。", True)
        print("PASS standalone manager, normal and AquesTalk:", len(voices), "styles", flush=True)
        folder = voices[0].parent
        rules = folder / "prosody.json"
        if rules.exists():
            rules.unlink()
        normal = render(folder, "カ'カ。", True)
        rules.write_text('{"duration":{"phoneMs":{"k":190},"compensation":0}}', encoding="utf8")
        assert render(folder, "カ'カ。", True) != normal
        rules.write_text("{broken", encoding="utf8")
        render(folder, "こんにちは。", error="nesora_set_rule_analyzer_from_file")
        rules.unlink()
        render(folder, "あ" * 350, error="1023")
        (root / "nesora").rename(root / "disabled-engine")
        render(folder, "こんにちは。", error="音諳本体")
        (root / "dictionaries").rename(root / "disabled-dictionary")
        render(folder, "こんにちは。", error="辞書")
        print("PASS saved and default rules, invalid rules, text limit, missing engine and dictionary")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("bundle", type=Path)
    check(parser.parse_args().bundle)
