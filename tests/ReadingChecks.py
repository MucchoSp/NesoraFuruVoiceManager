"""Reading regression tests on a trusted bundle. Use --apps to include the Windows workers."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from SynthesisQuality import BASE, Engine, describe


def check_dll():
    engine = Engine(next(Path("nesora").glob("*/NesoraFuruLib.dll")))
    try:
        directory = next(Path("dictionaries").glob("*/sys.dic")).parent
        engine.check(engine.configure(engine.h, str(directory).encode(),
                                      str(Path("voices") / BASE / "prosody.json").encode()))

        def read(text, error=False):
            code = engine.analyze["text"](engine.h, text.encode(), engine.p)
            if error:
                assert code and engine.error(), text
                return
            engine.check(code)
            return describe(engine.prosody())["reading"].replace("/", "")

        cases = {
            "気温は-3.5℃です。": "キオンワマイナスサンテンゴドデス",
            "−3.5°C": "マイナスサンテンゴド",
            "＋５℃": "プラスゴド",
            "−3～−1℃": "マイナスサンカラマイナスイチド",
            "1kg〜3kg": "イチキログラムカラサンキログラム",
            "集合は14:05です。": "シューゴーワジューヨジゴフンデス",
            "１４：０５": "ジューヨジゴフン",
            "09:05:01": "クジゴフンイチビョー",
            "午前09時05分01秒": "ゴゼンクジゴフンイチビョー",
            "0:00": "ゼロジ",
            "2026/04/01": "ニセンニジューロクネンシガツツイタチ",
            "2026-04-01": "ニセンニジューロクネンシガツツイタチ",
            "2026年04月01日": "ニセンニジューロクネンシガツツイタチ",
            "4/1に会う": "シガツツイタチニアウ",
            "締切は12/31です。": "シメキリワジューニガツサンジューイチニチデス",
            "全体の1/2です。": "ゼンタイノニブンノイチデス",
            "全体の二分の一です。": "ゼンタイノニブンノイチデス",
            "1/2にする": "ニブンノイチニスル",
            "２／３": "サンブンノニ",
            "5分の休憩": "ゴフンノキューケー",
            "1+2=3。": "イチタスニイコールサン",
            "１－２＝－１": "イチヒクニイコールマイナスイチ",
            "3−2": "サンヒクニ",
            "1.5+1.5=3": "イッテンゴタスイッテンゴイコールサン",
            "2*3=6": "ニカケルサンイコールロク",
            "3〜5人": "サンカラゴニン",
        }
        for text, expected in cases.items():
            actual = read(text)
            assert actual == expected, (text, expected, actual)
        for text, forbidden in [("080-1234-5678", ("ヒク", "マイナス")), ("ABC-123", ("マイナス",)),
                                ("99:99", ("フン", "プン")), ("1/0", ("ブンノ",)),
                                ("2026/02/30", ("ガツ",)), ("1/2/3", ("ブンノ",)), ("比は2:3", ("フン", "プン"))]:
            result = read(text)
            assert not any(k in result for k in forbidden), (text, result)
        assert not hasattr(engine.dll, "nesora_analyze_with_reading")
        # Former ruby delimiters must not suppress the surface text or validate the annotation.
        for bar in ("｜", "|"):
            assert read("東京") in read(bar + "東京《あす》")
            assert read("東京") in read(bar + "東京《ABC》")
        read("−1℃、"*57, error=True)
        assert read("14:05") == "ジューヨジゴフン"
        print("PASS numeric expressions, ordinary punctuation, bounds and error recovery")
    finally:
        engine.close()


def check_apps(root, scratch):
    from PreviewChannel import call
    style = root / "voices" / BASE
    voice = style / "voice.json"
    draft = voice.read_text(encoding="utf-8-sig")
    manager = root / "NesoraVoiceManager.exe"
    vm = root / "applications/VoiceMaker/NesoraFuruVoiceMaker.exe"
    pm = root / "applications/ProsodyMaker/NesoraFuruProsodyMaker.exe"
    rules = json.loads((style / "prosody.json").read_bytes())

    def compare(text, expected=None, aques=False):
        job = dict(text=text, aques=aques, folder=str(style))
        graph = dict(job, dictionary=str(next(root.glob("dictionaries/*/sys.dic")).parent),
                     rules=rules, voice=str(voice), adjust=False, sound=True)
        report, count = call(pm, graph, scratch)
        data = json.loads(report)
        reading = describe(data)["reading"]
        if expected is not None:
            assert reading.replace("/", "") == expected, (text, reading)
        assert call(manager, job, scratch)[1] == call(vm, dict(job, voice=draft), scratch)[1] == count
        graph.update(sound=False, voiceDraft=draft)
        report, silent_count = call(pm, graph, scratch)
        assert not silent_count and describe(json.loads(report))["reading"] == reading
        return reading, count

    baseline = compare("音諳ふるです。")
    path = style.parent.parent / "profile.json"
    # Change only a private copy. Exercise the same text with a different length.
    data = json.loads(path.read_bytes())
    data["reading"] = "てすとてすとてすと"
    path.write_text(json.dumps(data), encoding="utf8")
    assert compare("音諳ふるです。") == baseline
    compare("14:05。", "ジューヨジゴフン")
    compare("ネソラ/フ'ルデ_ス。", "ネソラフルデス", True)
    print("PASS three workers, unchanged reading after profile edit, graph, clock and AquesTalk", baseline)


if __name__ == "__main__":
    if sys.argv[1:] == ["--worker"]:
        check_dll()
    else:
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument("bundle", type=Path)
        parser.add_argument("--apps", action="store_true")
        args = parser.parse_args()
        with TemporaryDirectory() as t:
            root = Path(t) / "NesoraFuru"
            with ZipFile(args.bundle) as z:
                z.extractall(t)
            subprocess.run([sys.executable, "-B", "-E", "-s", "-X", "utf8", Path(__file__).resolve(),
                            "--worker"], cwd=root, check=True, timeout=60)
            if args.apps:
                check_apps(root, Path(t))
