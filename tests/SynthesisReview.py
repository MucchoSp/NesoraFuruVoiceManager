"""Make an offline listening sheet for a SynthesisQuality.py results folder."""
import argparse
from html import escape
import json
from pathlib import Path
import re


GROUPS = {
    "紹介文と共通文": "style",
    "名前のかな表記": "name-",
    "短い発話と末尾": "one short-stop only-stop kana-stop silence-",
    "文末と区切り": "statement question exclamation ascii-question no-pause pause period lines doubled",
    "アクセントと発音": "accent flat kana-plain kana-question kana-length kana-devoice kana-voiced kana-hira kana-consonants length devoice",
    "数字と単位": "date calendar time clock money count decimal signed units percent fraction",
    "英字と記号": "english brand math smile emoji punct face-only",
    "声の設定": "voice-",
    "空入力・長さの上限・記法エラー": "spaces blank kana-blank limit over ascii-limit ascii-over kana-limit kana-over invalid-",
    "その他の文章": "intro walk reading long retry",
}
STATUS = {"reject": "受付不可", "long": "30秒超・解析のみ", "no-wave": "波形なし", "empty": "読みなし"}


def group(key):
    for title, patterns in GROUPS.items():
        if key.startswith(tuple(patterns.split())):
            return title
    return "その他の文章"


def item(row):
    key = row["id"]
    if not re.fullmatch("[a-z0-9-]+", key):
        raise ValueError("Unexpected sample name")
    text = row["text"]
    if not text.strip():
        text = repr(text)
    mode = "通常文" if row["mode"] == "text" else "AquesTalk"
    if "style" in row:
        mode += "　" + row["style"].replace("/voices/", " / ")
    if "changes" in row:
        mode += "　" + ", ".join(f"{k} = {v}" for k, v in row["changes"].items())
    if key.startswith("silence-"):
        mode += f'　前後の無音設定 {row["final_sil_ms"]} ms'
    parts = [f'<article id="{key}"><div><small>{escape(mode)}　·　{key}</small>',
             f'<h3>{escape(text[:65])}{"…" if len(text)>65 else ""}</h3>']
    if row.get("reading"):
        reading = row["reading"]
        parts.append(f'<div class="kana">{escape(reading[:90])}{"…" if len(reading)>90 else ""}</div>')
    if row.get("ending_st") is not None:
        nuclei = " / ".join(str(n) for n in row["nuclei"][:12])
        if len(row["nuclei"]) > 12:
            nuclei += "…"
        parts.append(f'<small>アクセント核　{nuclei}　　語尾 {row["ending_st"]:+g} 半音</small>')
    if row.get("fallback"):
        parts.append('<small>本体で補完した子音　' + escape(" / ".join(row["fallback"])) + '</small>')
    if row.get("missing"):
        parts.append('<strong>声に未定義の子音　' + escape(" / ".join(row["missing"])) + '</strong>')
    if row.get("clipped"):
        parts.append(f'<strong>音量注意　範囲を超えたサンプル {row["clipped"]} 点</strong>')
    parts.append("</div><div>")
    if "samples" in row:
        parts.append(f'<audio controls preload="none" src="{key}.wav"></audio>')
        parts.append(f'<small>{row["samples"]/48000:.3f} 秒　ピーク {row["peak"]:.3f}　'
                     f'韻律との差 {-row["short_by"]/48:+.2f} ms</small>')
    else:
        parts.append(f'<b>{STATUS[row["status"]]}</b>')
    return "".join(parts) + "</div></article>"


def review(folder):
    rows = [json.loads(line) for line in (folder / "results.jsonl").read_bytes().splitlines()]
    digest = (folder / "bundle.sha256").read_text(encoding="ascii").strip()
    html = ["""<!doctype html><html lang="ja"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>音諳零号機四型　合成音声の比較試聴</title>
<style>
body{font:16px/1.7 "Yu Gothic UI",sans-serif;background:#f3f6f9;color:#172e57;margin:0}
header{color:white;background:#172e57;border-top:7px solid #c5de8e}
header div,main{max-width:1060px;padding:24px 5%;margin:auto}
h1{font-size:1.65rem;margin:0}h2{margin:2em 0 .5em;font-size:1.25rem}
h3{margin:.3rem 0;font-size:1.08rem;white-space:pre-line}
small{display:block;overflow-wrap:anywhere}main small{color:#51617a}
nav{display:flex;gap:.6em;flex-wrap:wrap}a{color:#173969;background:white;padding:5px 12px;border-radius:5px}
article{display:grid;grid-template-columns:1fr 304px;gap:16px;padding:18px;margin:6px 0;background:white;border-radius:8px;align-items:center;overflow-wrap:anywhere}
article:target{outline:3px solid #98b468}.kana{color:#335f5f}strong{color:#a23623;display:block;font-size:.9rem}
audio{width:100%}@media(max-width:730px){article{grid-template-columns:1fr}}
</style><header><div><h1>音諳零号機四型　合成音声の比較試聴</h1>
<p>声の設定によって音量が変わります。小さめの音量で、1件ずつ再生してください。</p>""",
            f'<small>{len(rows)} 条件　／　{sum("samples" in r for r in rows)} 音声　／　48 kHz モノラル</small>',
            f'<small>配布 ZIP の SHA-256　{escape(digest)}</small></div></header><main><nav>']
    for i, title in enumerate(GROUPS):
        html.append(f'<a href="#g{i}">{title}</a>')
    html.append("</nav><p>カタカナは解析結果です。斜線はアクセント句の境界、核の 0 は平板を表します。"
                "語尾は声の補正前の最後の有声母音または撥音の中央から末尾までの音程変化です。"
                "「韻律との差」が負の値のときは、予定より波形が短くなっています。</p>")
    for i, title in enumerate(GROUPS):
        html.append(f'<h2 id="g{i}">{title}</h2>')
        html.extend(item(row) for row in rows if group(row["id"]) == title)
    html.append('<p><a href="#">先頭に戻る</a></p></main></html>')
    with (folder / "index.html").open("x", encoding="utf8") as f:
        f.write("\n".join(html))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    review(parser.parse_args().folder)
