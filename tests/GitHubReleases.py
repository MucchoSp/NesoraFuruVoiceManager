"""Exercise the actual five staged releases through the manager's offline test harness."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "packaging"))
import github_releases as releases


def run(harness, tmp, candidate=None):
    root = tmp / "空の導入先"
    responses = tmp / "responses"
    export = tmp / "保存先"
    root.mkdir()
    export.mkdir()
    pages = {}
    expected = {}
    for index, kind in enumerate(releases.KINDS):
        output = candidate / "github-releases" if candidate else releases.OUTPUT
        folder, info = releases.prepare(kind, True, output, candidate=candidate)
        record = json.loads((folder / "release.json").read_bytes())
        assert record == info and record["draft"]
        repo = record["repository"]
        assets = responses / repo
        assets.mkdir(parents=True, exist_ok=True)
        release = dict(tag_name=record["tag_name"], name=record["name"],
                       published_at="2026-01-01T00:00:00Z", assets=[])
        for number, name in enumerate(record["assets"], 100 + 2 * index):
            path = folder / "assets" / name
            shutil.copyfile(path, assets / str(number))
            release["assets"].append(dict(name=name, id=number, size=path.stat().st_size, state="uploaded"))
        pages.setdefault(repo, []).append(release)
        slot = "dictionary/" + releases.notes.DICTIONARY_ID if kind == "dictionary" else kind
        expected[slot] = folder, record
    assert len(pages) == 4 and len(expected) == 5

    def simulate(draft, prerelease):
        for repo, entries in pages.items():
            values = [dict(item, draft=draft, prerelease=prerelease) for item in entries]
            (responses / (repo.split("/")[1] + "-1.json")).write_bytes(json.dumps(values).encode())
        return json.loads(subprocess.check_output([harness, root, "updates", responses], timeout=30))

    for rows in (simulate(True, False), simulate(False, True)):
        assert set(rows) == set(expected)
        assert all(not row["download"] and row["status"] == "公開版なし" for row in rows.values())
    print("PASS draft and prerelease exclusion")
    rows = simulate(False, False)
    for slot, (folder, record) in expected.items():
        row = rows[slot]
        assert row["download"] and row["archive"] == record["assets"][0], slot
        assert row["page"] == f'https://github.com/{record["repository"]}/releases/tag/{record["tag_name"]}'
        subprocess.run([harness, root, "updates", responses, slot, "save", export], check=True, timeout=60)
        for name in record["assets"]:
            assert (export / name).read_bytes() == (folder / "assets" / name).read_bytes()
        print("PASS", slot, row["version"], "offline discovery, download and checksum")
    assert not list(root.iterdir()) and len(list(export.iterdir())) == 10
    return root, responses, export


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="NesoraRelease-") as base:
        run(Path(sys.argv[1]).resolve(), Path(base), Path(sys.argv[2]) if len(sys.argv) > 2 else None)
