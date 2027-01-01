"""Measure a trusted local Windows release bundle. No installed app or voice is used."""
import argparse
import array
import ctypes as c
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import wave
from zipfile import ZipFile

CASES = Path(__file__).with_name("fixtures") / "synthesis-quality.json"
RATE = 48000
COMMON = "今日は、いい天気ですね。"
BASE = "Nesora Furu/voices/default"


class Engine:
    def __init__(self, library):
        self.dll = c.CDLL(str(library.resolve()))
        h, text, size = c.c_void_p, c.c_char_p, c.c_size_t

        def bind(name, result, *params):
            fn = getattr(self.dll, "nesora_" + name)
            fn.restype, fn.argtypes = result, params
            return fn

        self.error = bind("get_last_error", text)
        self.configure = bind("set_rule_analyzer_from_file", c.c_int, h, text, text)
        self.load = bind("load_voice_json", c.c_int, h, text)
        self.analyze = {mode: bind(fn, c.c_int, h, text, h)
                        for mode, fn in [("text", "analyze"), ("aques", "analyze_aques")]}
        self.export = bind("prosody_export_json", c.c_int, h, h, size, c.POINTER(size))
        self.synthesize = bind("synthesize", c.c_int, h, h, h)
        self.rate = bind("wave_get_sample_rate", c.c_uint, h)
        self.count = bind("wave_get_sample_count", size, h)
        self.samples = bind("wave_get_samples", c.POINTER(c.c_double), h)
        self.handles = []
        for suffix in ["", "_prosody", "_wave"]:
            p = bind("create" + suffix, h)()
            if not p:
                self.close()
                raise RuntimeError("Cannot create engine handles")
            self.handles.append((bind("destroy" + suffix, None, h), p))
        self.h, self.p, self.w = [p for _, p in self.handles]

    def close(self):
        for destroy, handle in reversed(self.handles):
            destroy(handle)

    def check(self, code):
        if code:
            raise RuntimeError((self.error() or b"").decode("utf8", "replace"))

    def prosody(self):
        size = c.c_size_t()
        self.check(self.export(self.p, None, 0, c.byref(size)))
        buf = c.create_string_buffer(size.value)
        self.check(self.export(self.p, buf, len(buf), c.byref(size)))
        return json.loads(buf.value)

    def render(self):
        self.check(self.synthesize(self.h, self.p, self.w))
        n = self.count(self.w)
        if n == 0:
            return []
        if self.rate(self.w) != RATE or not 0 < n <= 30 * RATE or not self.samples(self.w):
            raise ValueError("Invalid wave size or rate")
        return self.samples(self.w)[:n]


def measure(samples, output):
    if not all(map(math.isfinite, samples)):
        raise ValueError("Nonfinite samples")
    pcm = array.array("h", (int(max(-1., min(1., x)) * 32767) for x in samples))
    with wave.open(str(output), "wb") as f:
        f.setparams((1, 2, RATE, 0, "NONE", ""))
        f.writeframes(pcm.tobytes())
    # 10 ms windows below -60 dBFS. Exclude the leading and trailing quiet runs.
    active = [i // 480 for i in range(0, len(pcm), 480)
              if max(map(abs, pcm[i:i+480])) >= 33]
    if not active:
        raise ValueError("Silent wave")
    return dict(samples=len(samples), pcm_sha256=hashlib.sha256(pcm).hexdigest(),
                peak=round(max(map(abs, samples)), 6), clipped=sum(abs(x) > 1 for x in samples),
                rms_db=round(10 * math.log10(sum(x*x for x in samples) / len(samples)), 2),
                step=round(max(abs(a-b) for a, b in zip(samples, samples[1:])), 5),
                gap_ms=10 * max((b-a-1 for a, b in zip(active, active[1:])), default=0),
                last_pcm=pcm[-1], head_ms=10 * active[0],
                tail_ms=max(0, len(samples)//48 - 10 * (active[-1]+1)))


def describe(data):
    phones, f0 = data["phones"], data["f0"]
    end = 0
    for ph in phones:
        if ph["begin_frame"] != end or ph["end_frame"] <= end:
            raise ValueError("Discontinuous phone boundaries")
        end = ph["end_frame"]
    if (end != len(f0) or data["frame_size"] != 240 or data["frame_seconds"] != 0.005
            or not all(math.isfinite(x) and x >= 0 for x in f0)):
        raise ValueError("Invalid prosody frames")
    phrases = data["phrases"]
    voiced = [x for x in f0 if x]
    tail = next((p for p in reversed(phones) if p["text"] in ("a", "i", "u", "e", "o", "N")), None)
    ending = None
    if tail:
        start, end = tail["begin_frame"], tail["end_frame"]
        a, b = f0[(start + end)//2], f0[end-1]
        if a and b:
            ending = round(12 * math.log2(b/a), 3)
    return dict(frames=len(f0), reading="/".join("".join(m["text"] for m in p["moras"]) for p in phrases),
                final_sil_ms=5*(len(f0)-phones[-1]["begin_frame"]) if phones and phones[-1]["text"] == "sil" else 0,
                nuclei=[p["nucleus"] for p in phrases], ending_st=ending,
                phones=" ".join(p["text"] for p in phones),
                pauses_ms=[5*(p["end_frame"]-p["begin_frame"]) for p in phones if p["text"] == "pau"],
                hz=[round(min(voiced), 2), round(max(voiced), 2)] if voiced else [])


def probe(engine, out, key, mode, sentence, expect="speech", repeat=1):
    text = sentence * repeat
    row = dict(id=key, mode=mode, text=text, bytes=len(text.encode()), expected=expect)
    code = engine.analyze[mode](engine.h, text.encode(), engine.p)
    if code:
        row.update(status="reject", code=code, error=(engine.error() or b"").decode("utf8", "replace"))
    else:
        data = engine.prosody()
        row.update(describe(data))
        if not row["frames"]:
            row.update(status="empty")
        elif row["frames"] > 6000:
            row.update(status="long")
        else:
            samples = engine.render()
            if samples:
                # Trailing closure and silence are timed, even though they have no formant keys.
                end = next((p["end_frame"] for p in reversed(data["phones"])
                            if p["text"] not in {"sil", "pau", "cl"}), 0)
                boundary = end * data["frame_size"]
                row.update(status="speech", short_by=row["frames"] * data["frame_size"] - len(samples),
                           trailing_samples=len(samples) - boundary,
                           trailing_nonzero=sum(x != 0 for x in samples[boundary:]))
                row.update(measure(samples, out / (key + ".wav")))
            else:
                row.update(status="no-wave")
        if row["frames"] <= 6000:
            (out / (key + ".json")).write_text(json.dumps(data, ensure_ascii=False), encoding="utf8")
    if row["status"] != expect and expect != "observe":
        row["failure"] = "unexpected result"
    if row.get("phones"):
        builtin = set("aiueoAIUEON") | {"sil", "pau", "cl"}
        absent = set(row["phones"].split()) - builtin - engine.consonants
        row["missing"] = sorted(absent - engine.defaults)
        row["fallback"] = sorted(absent & engine.defaults)
    return row


def check_consonants(engine, voice):
    """Exercise every standard consonant, including a one-frame edit and author overrides."""
    text = "カガサシャジャタチャツダナマハパバラヤワ、キャギャクヮグヮザテュデュ、ニャミャヒャファヴァピャビャリャ。"
    expected = set("k g s sh j t ch ts d n m h p b r y w ky gy kw gw z ty dy ny my hy f v py by ry".split())
    engine.check(engine.analyze["aques"](engine.h, text.encode(), engine.p))
    phones = engine.prosody()["phones"]
    indices = {p["text"]: i for i, p in enumerate(phones) if p["text"] in expected}
    if indices.keys() != expected:
        raise ValueError(f"Untested consonants: {expected - indices.keys()}")

    def render(settings):
        engine.check(engine.load(engine.h, json.dumps(dict(voice, consonants=settings)).encode()))
        samples = engine.render()
        data = engine.prosody()
        size = data["frame_size"]
        if len(samples) != len(data["f0"]) * size or not all(-1 <= s <= 1 for s in samples):
            raise ValueError("Invalid consonant waveform")
        for key, index in indices.items():
            p = data["phones"][index]
            yield key, samples[p["begin_frame"]*size:p["end_frame"]*size]

    # With an empty bank the engine must supply the controls. An explicitly muted bank wins.
    quiet = dict(vowelVectors=[], frequencies=[], fricatives=[],
                 volumes=[dict(time=0, value=0), dict(time=-0.001, value=0)])
    for key, segment in render({key: quiet for key in expected}):
        if any(segment[:-48]):
            raise ValueError("Explicit volume ignored: " + key)
    for key, segment in render({}):
        if max(map(abs, segment)) < 1e-5:
            raise ValueError("Silent default consonant: " + key)
    resize = engine.dll.nesora_prosody_set_phone_length
    resize.argtypes = [c.c_void_p, c.c_size_t, c.c_size_t]
    for index in indices.values():
        engine.check(resize(engine.p, index, 1))
    for key, segment in render({}):
        if len(segment) != 240 or max(map(abs, segment)) < 1e-5:
            raise ValueError("Invalid one-frame consonant: " + key)

    # Imported prosody may contain a custom symbol. Require a voice entry for it.
    engine.check(engine.analyze["aques"](engine.h, "カ".encode(), engine.p))
    custom = engine.prosody()
    next(p for p in custom["phones"] if p["text"] == "k")["text"] = "custom-k"
    restore = engine.dll.nesora_prosody_import_json
    restore.argtypes = [c.c_void_p, c.c_char_p]
    engine.check(restore(engine.p, json.dumps(custom).encode()))
    if not engine.synthesize(engine.h, engine.p, engine.w) or b"custom-k" not in (engine.error() or b""):
        raise ValueError("Unregistered custom consonant silently skipped")
    entry = dict(quiet, volumes=[])
    engine.check(engine.load(engine.h, json.dumps(dict(voice, consonants={"custom-k": entry})).encode()))
    if not engine.render():
        raise ValueError("Registered custom consonant rejected")
    return expected


def run(engine, out):
    dictionary, = Path("dictionaries").glob("*/sys.dic")
    base = Path("voices") / BASE
    engine.check(engine.configure(engine.h, str(dictionary.parent).encode(), str(base / "prosody.json").encode()))
    engine.defaults = check_consonants(engine, json.loads((base / "voice.json").read_bytes()))
    for style, path in enumerate(sorted(Path("voices").rglob("voice.json"))):
        voice = json.loads(path.read_bytes())
        engine.consonants = set(voice["consonants"])
        engine.check(engine.configure(engine.h, str(dictionary.parent).encode(),
                                      str(path.with_name("prosody.json")).encode()))
        engine.check(engine.load(engine.h, path.read_bytes()))
        items = [("common", "text", COMMON), ("text", "text", voice["sampleText"]["text"]),
                 ("kana", "aques", voice["sampleText"]["aques"])]
        for suffix, mode, sentence in items:
            yield dict(probe(engine, out, f"style{style}-{suffix}", mode, sentence),
                       style=str(path.parent.relative_to("voices").as_posix()))
    engine.check(engine.configure(engine.h, str(dictionary.parent).encode(), str(base / "prosody.json").encode()))
    voice = json.loads((base / "voice.json").read_bytes())
    engine.consonants = set(voice["consonants"])
    engine.check(engine.load(engine.h, json.dumps(voice).encode()))
    for case in json.loads(CASES.read_bytes()):
        yield probe(engine, out, *case)
    for key, changes in [
            *[(str(hz), dict(f0=hz)) for hz in (60, 80, 100, 120, 150, 180, 220, 800)],
            ("monotone", dict(intonationScale=0)),
            ("wide", dict(intonationScale=3)), ("dry", dict(fricative=0)), ("fricative", dict(fricative=1)),
            ("combined", dict(f0=600, fricative=1, intonationScale=3))]:
        engine.check(engine.load(engine.h, json.dumps(dict(voice, **changes)).encode()))
        yield dict(probe(engine, out, "voice-"+key, "aques", "サシスセソ、カ'キクケコ。"), changes=changes)
    for field, value in [("f0", 0), ("f0", -1), ("intonationScale", -1)]:
        code = engine.load(engine.h, json.dumps(dict(voice, **{field: value})).encode())
        if not code or not engine.error():
            raise ValueError(f"Invalid setting accepted: {field}={value}")
    engine.check(engine.load(engine.h, json.dumps(voice).encode()))
    yield probe(engine, out, "voice-retry", "aques", "サシスセソ、カ'キクケコ。")
    # Change only the silence duration. The last vowel and its pitch stay the same.
    for ms in (5, 100, 300):
        rules = json.loads((base / "prosody.json").read_bytes())
        rules["duration"]["silenceMs"] = ms
        test = Path("test-prosody.json")
        test.write_text(json.dumps(rules), encoding="utf8")
        engine.check(engine.configure(engine.h, str(dictionary.parent).encode(), str(test).encode()))
        yield probe(engine, out, f"silence-{ms}", "aques", "ア。")


def worker(out):
    dll, = Path("nesora").glob("*/NesoraFuruLib.dll")
    engine = Engine(dll)
    try:
        with (out / "results.jsonl").open("x", encoding="utf8") as log:
            for row in run(engine, out):
                print(json.dumps(row, ensure_ascii=False), file=log, flush=True)
    finally:
        engine.close()


def verify(rows):
    """Verify relationships independent of random noise in the synthesized samples."""
    by_id = {r["id"]: r for r in rows}
    if len(by_id) != len(rows):
        raise ValueError("Duplicate case ID")
    checks = {
        "accent": [by_id[k]["nuclei"] for k in ("accent1", "accent2", "flat")] == [[1], [2], [0]],
        "accent durations": len({by_id[k]["frames"] for k in ("accent1", "accent2", "flat")}) == 1,
        "devoicing": by_id["kana-devoice"]["phones"] == "sil s U k i d e s U sil"
                     and by_id["kana-voiced"]["phones"] == "sil s u k i d e s u sil",
        "vowel length and closure": by_id["kana-length"]["phones"] == "sil k o o h i i pau k i cl t e sil",
        "pause": not by_id["no-pause"]["pauses_ms"] and len(by_id["pause"]["pauses_ms"]) == 1,
        "statement": all(by_id[k]["ending_st"] < 0 for k in ("statement", "kana-plain")),
        "question": all(by_id[k]["ending_st"] > 0 for k in ("question", "ascii-question", "kana-question")),
        "silence settings": all(by_id[f"silence-{ms}"]["final_sil_ms"] == ms for ms in (5, 100, 300)),
    }
    for name, passed in checks.items():
        if not passed:
            raise ValueError("Prosody check failed: " + name)
    for r in rows:
        if r.get("failure") or r.get("clipped") or r.get("short_by") or r.get("trailing_nonzero") or r.get("missing"):
            raise ValueError("Unexpected synthesis result: " + r["id"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("out", type=Path, help="New folder for measurements, prosody JSON and listening samples")
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    digest = hashlib.sha256(args.bundle.read_bytes()).hexdigest()
    (out / "bundle.sha256").write_text(digest + "\n", encoding="ascii")
    with TemporaryDirectory() as tmp:
        with ZipFile(args.bundle) as z:
            for name in z.namelist():
                if name.startswith(("NesoraFuru/nesora/", "NesoraFuru/dictionaries/", "NesoraFuru/voices/")):
                    z.extract(name, tmp)
        with (out / "engine.log").open("xb") as log:
            subprocess.run([sys.executable, "-B", "-I", "-X", "utf8", Path(__file__).resolve(),
                            "--worker", out], cwd=Path(tmp) / "NesoraFuru", check=True,
                           timeout=360, stdout=log, stderr=subprocess.STDOUT)
    rows = [json.loads(line) for line in (out / "results.jsonl").read_bytes().splitlines()]
    for r in rows:
        if r.get("failure") or r.get("gap_ms", 0) > 300:
            print("REVIEW", r["id"], r["status"], r.get("error", ""), r.get("gap_ms"))
    print(f"{len(rows)} cases, {sum('samples' in r for r in rows)} waves", digest)
    if "何て読めばいいか分からない".encode() in (out / "engine.log").read_bytes():
        raise ValueError("Engine reported an unresolved consonant")
    print("PASS 32 default consonants, one-frame edits and explicit overrides")
    print("Cases using default consonants", sum(bool(r.get("fallback")) for r in rows))
    for flag in ("short_by", "trailing_nonzero", "clipped", "missing"):
        cases = [r["id"] for r in rows if r.get(flag)]
        print("REVIEW" if cases else "PASS", flag, len(cases), *cases)
    verify(rows)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--worker":
        worker(Path(sys.argv[2]))
    else:
        main()
