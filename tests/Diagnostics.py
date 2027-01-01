"""Windows manager diagnostics on private, non-executable fixtures."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

harness = Path(sys.argv[1])
templates = Path(__file__).resolve().parents[1] / "resources/templates"


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data if isinstance(data, bytes) else json.dumps(data).encode())


with tempfile.TemporaryDirectory() as tmp:
    base = Path(tmp)
    root = base / "音諳 本体"
    external = base / "別の参照先"
    settings = base / "LocalAppData/Nesora/NesoraFuru"
    root.mkdir()
    external.mkdir()

    def snapshot():
        return {p: p.read_bytes() if p.is_file() else None for p in base.rglob("*")}

    def inspect():
        before = snapshot()
        out = subprocess.check_output([harness, root, "diagnose", external, settings], timeout=10)
        assert before == snapshot()
        return json.loads(out)

    def warnings(rows):
        return {name for name, row in rows.items() if row["warning"]}

    empty = inspect()
    dictionary = next(k for k in empty if k.startswith("Open JTalk"))
    assert warnings(empty) == {"音諳本体", dictionary, "ボイスマネージャー"}, empty
    assert "任意" in empty["声制作器"]["summary"] and "任意" in empty["韻律制作器"]["summary"]

    version = "0-4.0.6.0"
    engine = root / "nesora" / version
    write(root / "NesoraVoiceManager.exe", b"manager")
    write(engine / "NesoraFuruLib.dll", b"not executable")
    write(engine / "manifest.json", dict(id="NesoraFuru", version=version, abiVersion=1,
          library="NesoraFuruLib.dll", voiceFormatVersions=[2], features=["ruleProsody", "prosodyJson"]))
    dic = root / "dictionaries/open_jtalk_dic_utf_8-1.11"
    for name in "COPYING char.bin left-id.def matrix.bin pos-id.def rewrite.def right-id.def sys.dic unk.dic".split():
        write(dic / name, b"test")
    char = external / "voices/テスト"
    style = char / "voices/default"
    voice = json.loads((templates / "NesoraFuru.json").read_bytes())
    voice["ID"] = "voice1"
    write(style / "voice.json", voice)
    write(char / "profile.json", dict(formatVersion=1, ID="c1", name="test", defaultVoiceId="voice1"))
    rows = inspect()
    assert not warnings(rows), rows
    assert "1 件" in rows["声・韻律ファイル"]["details"]
    write(style / "prosody.json", dict(version=1, pitch={"baseHz": 270}))
    assert not warnings(inspect())

    write(char / "voices/壊れた声/voice.json", b"{")
    write(style / "prosody.json", dict(type="other"))
    write(char / "profile.json", dict(defaultVoiceId="missing"))
    write(root / "settings/engines.json", b"{")
    write(root / "packages/voice-maker.json", b"{")
    (dic / "sys.dic").unlink()
    write(settings, b"not a directory")
    rows = inspect()
    assert warnings(rows) == {"声・韻律ファイル", "キャラクター", "音諳本体", dictionary,
                              "声制作器", "書き込み権限"}, rows
    detail = rows["声・韻律ファイル"]["details"]
    assert "壊れた声" in detail and "prosody.json" in detail and "type" in detail
    write(style / "voice.json", dict(voice, engine={"minimumVersion": "0-4.99.0.0"}))
    write(style / "prosody.json", dict(pitch={"unknown": 1}))
    detail = inspect()["声・韻律ファイル"]["details"]
    assert "0-4.99.0.0" in detail and "pitch.unknown" in detail
    write(style / "voice.json", dict(voice, formatVersion=99))
    write(style / "prosody.json", dict(formatVersion=99))
    detail = inspect()["声・韻律ファイル"]["details"]
    assert "未対応の声" in detail and "未対応の韻律" in detail
    write(style / "voice.json", dict(voice, ID=""))
    write(style / "prosody.json", dict(pitch={"baseHz": -10}))
    detail = inspect()["声・韻律ファイル"]["details"]
    assert "声の ID" in detail and "pitch.baseHz" in detail
    print("PASS installation, optional makers, external voices, settings, malformed data and no writes")
