"""Verify that the text shared with a bug report contains no user-authored strings."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

harness, version = sys.argv[1:]
private = "非公開データ987"


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data if isinstance(data, bytes) else json.dumps(data).encode())


def report():
    result = subprocess.check_output([harness, root, "environment", external], timeout=10, encoding="utf8")
    assert private not in result and str(root) not in result and str(external) not in result, result
    assert "/" not in result and "\\" not in result, result
    assert f"ボイスマネージャー　{version}\n" in result
    return result


with tempfile.TemporaryDirectory(prefix=private) as tmp:
    root = Path(tmp) / "アプリ"
    external = Path(tmp) / "参照先"
    root.mkdir()
    external.mkdir()
    initial = report()
    assert "声制作器　未導入" in initial and "音諳本体　未導入" in initial
    assert "キャラクター数　0" in initial and "話し方数　0" in initial

    for ver in ("0-4.0.6.0", "0-4.0.7.0"):
        engine = root / "nesora" / ver
        write(engine / "NesoraFuruLib.dll", b"test")
        write(engine / "manifest.json", dict(id="NesoraFuru", version=ver, abiVersion=1,
              library="NesoraFuruLib.dll", voiceFormatVersions=[2], features=["ruleProsody", "prosodyJson"]))
    write(root / "settings/engines.json", dict(defaultVersion="0-4.0.6.0"))
    exe = "applications/ProsodyMaker/NesoraFuruProsodyMaker.exe"
    write(root / exe, b"test")
    package = dict(formatVersion=1, id="prosody-maker", platform="win-x64", version="1.2.3",
                   files=[dict(path=exe, size=4, sha256=hashlib.sha256(b"test").hexdigest())],
                   requires={"preview": {"engine": {"minimumVersion": "0-4.0.4.0", "abiVersion": 1,
                       "voiceFormatVersion": 2, "features": ["ruleProsody", "prosodyJson"]},
                       "dictionaryId": "open_jtalk_dic_utf_8-1.11"}})
    meta = root / "packages/prosody-maker.json"
    write(meta, package)
    char = external / "voices" / private
    write(char / "profile.json", dict(name=private, author="private@example.org", ID=private,
          description=r"C:\Users\private", license={"url": "https://private.example.org"}))
    for i in range(2):
        write(char / "voices" / str(i) / "voice.json", dict(name=private, ID=private + str(i),
              version=private, styleName=private, sampleText={"text": private, "aques": private}))
    write(char / "voices" / private / "voice.json", b"{")
    result = report()
    minimal = subprocess.check_output([harness, root, "environment"], timeout=10, encoding="utf8")
    assert minimal.strip() == result.split("\n\n")[0]
    assert "キャラクター数" not in minimal and "話し方数" not in minimal and "読み込み不可" not in minimal
    assert "private" not in result
    assert "韻律制作器　1.2.3" in result and "0-4.0.7.0、0-4.0.6.0" in result
    assert "指定（0-4.0.6.0）" in result
    assert "キャラクター数　1" in result and "話し方数　2" in result and "読み込み不可　1" in result

    write(root / "settings/engines.json", dict(defaultVersion=private))
    write(meta, dict(package, version="1.2.3\n" + private))
    result = report()
    assert "自動（0-4.0.7.0）" in result and "韻律制作器　確認できません" in result
    root = Path(tmp) / private / "missing"
    assert "音諳本体　確認できません" in report() and "話し方数　2" in report()
    print("PASS versions, optional apps, counts, engine selection, invalid inputs and privacy")
