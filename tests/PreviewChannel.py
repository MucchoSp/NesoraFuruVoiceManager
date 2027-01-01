"""Exercise the Windows preview IPC with private copies of the real workers."""
from concurrent.futures import ThreadPoolExecutor
from io import BytesIO
import json
import mmap
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import uuid
import wave
from zipfile import ZipFile

CAPACITY = 16 * 1024 * 1024
HEADER = struct.Struct("<III")
REQUEST = 0x4E530501


def call(app, job, scratch, expected=0, *, return_pcm=False):
    token = uuid.uuid4().hex
    env = dict(os.environ, LOCALAPPDATA=str(scratch), TMP=str(scratch), TEMP=str(scratch))
    with mmap.mmap(-1, CAPACITY, tagname="Local\\NesoraFuru.Preview.1." + token) as block:
        data = json.dumps(job, ensure_ascii=False).encode()
        block.write(HEADER.pack(REQUEST, len(data) if job else CAPACITY, 0))
        block.write(data)
        result = subprocess.run([app, "--preview-memory", token], env=env, cwd=scratch, timeout=30)
        state, n, size = HEADER.unpack_from(block)
        assert result.returncode == expected, (app.name, result.returncode, state, n, size)
        if expected == 1:
            return
        assert state == REQUEST + (2 if expected else 1) and 0 < n <= CAPACITY - HEADER.size - size
        pos = HEADER.size + n
        report = block[HEADER.size:pos].decode()
        assert not any(block[pos + size:HEADER.size + len(data)]), "unconsumed request bytes"
        if size:
            assert not expected
            with wave.open(BytesIO(block[pos:pos+size])) as audio:
                assert (audio.getframerate(), audio.getnchannels(), audio.getsampwidth()) == (48000, 1, 2)
                pcm = audio.readframes(audio.getnframes())
                assert len(pcm) == audio.getnframes() * 2 and any(pcm)
                return report, pcm if return_pcm else audio.getnframes()
        return report, 0


def test(base):
    root = base / "NesoraFuru"
    temp = base / "worker"
    temp.mkdir()
    style = root / "voices/NesoraYura/voices/default"
    voice = (style / "voice.json").read_text(encoding="utf-8-sig")
    manager = root / "NesoraVoiceManager.exe"
    vm = root / "applications/VoiceMaker/NesoraFuruVoiceMaker.exe"
    pm = root / "applications/ProsodyMaker/NesoraFuruProsodyMaker.exe"
    common = dict(text="カ'カ？", aques=True, folder=str(style))
    graph = dict(common, adjust=False, sound=False, voice=str(style / "voice.json"),
                 dictionary=str(root / "dictionaries/open_jtalk_dic_utf_8-1.11"))

    def linked(ms):
        rules = dict(duration=dict(phoneMs=dict(k=ms), compensation=0))
        # Span multiple pipe writes, without adding new JSON fields.
        job = dict(common, voice=voice, rules=" " * 180000 + json.dumps(rules), adjust=False)
        engine, count = call(vm, job, temp)
        assert engine and count
        report, empty = call(pm, dict(graph, rules=rules), temp)
        assert not empty and json.loads(report)["engineVersion"] == engine
        _, length = call(pm, dict(graph, rules=rules, sound=True, voiceDraft=voice), temp)
        assert count == length
        return count

    with ThreadPoolExecutor(max_workers=2) as pool:
        short, long = pool.map(linked, [90, 190])
        assert long - short == 9600
    assert call(manager, common, temp)[1]
    for app in (manager, vm, pm):
        call(app, None, temp, expected=1)
    # No pipe reader on the early error path. The worker must exit anyway.
    assert call(vm, dict(common, voice=voice, rules="{}", adjust=False, text="あ" * 350),
                temp, expected=2)[1] == 0
    assert call(pm, dict(graph, rules={"pitch": {"baseHz": 0}}), temp, expected=2)[1] == 0
    assert not list(temp.iterdir())
    print("PASS isolated concurrent workers, graph, linked rules, PCM, request clearing, bounds and errors")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraChannel-") as tmp:
        with ZipFile(sys.argv[1]) as archive:
            archive.extractall(tmp)
        test(Path(tmp))
