# 第三者ライセンスの同梱と確認

対象は Windows x64 版の個別 ZIP 5本と全部入り版。前回の[点検報告](third-party-license-audit.md)と[旧版の照合明細](third-party-license-inventory.csv)は `2026.12.29` 時点の記録として残す。

## 配布物での探し方

下表のフォルダーにある `THIRD-PARTY-NOTICES.txt` に、使用箇所、ライブラリ名、版、主な著作権者、原文へのパスと謝辞を記載する。パスの起点は展開後の `NesoraFuru`。個別版は ZIP 内のルートから同じパスを参照できる。

| 配布物 | 一覧を置くフォルダー | 今回の文書数 |
|---|---|---:|
| ボイスマネージャー | `licenses/manager/` | 21 |
| 声制作器 | `licenses/voice-maker/` | 20 |
| 韻律制作器 | `licenses/prosody-maker/` | 20 |
| 本体 | `licenses/engine/<本体の版>/` | 8 |
| 辞書 | `licenses/dictionary/<辞書ID>/` | 2 |
| 全部入り版の総覧 | `licenses/` | 1 |

辞書の原文は `dictionaries/<辞書ID>/COPYING` にある。部品ごとの文書を各管理 JSON のファイル一覧に含め、更新・修復・削除の対象にする。総覧は初回配布時の記録として全部入り版だけに置く。更新後は各部品の一覧を参照する。

## 同梱元

- 4プログラム共通の nlohmann/json は、既存の MIT 原文に加え、[上流の案内](https://json.nlohmann.me/home/license/)と使用したヘッダーに基づく `shared/licenses/json-notices.txt`、本体の `lib/json/LICENSES/CC0-1.0.txt` からコピーした CC0 原文を収録する。
- 3アプリの XPM、マネージャーの libTIFF と MiniZip、制作器の PCRE2、本体の Darts は、使用したソースから著作権表示を含むコメントを抽出する。MiniZip64 の説明文も収録する。マネージャーの `README.txt` と一覧に IJG、UC Berkeley の謝辞を記載する。
- 制作器は Unicode 17.0.0 のデータに付属する年次を一覧に記載し、[Unicode License v3 原文](https://www.unicode.org/license.txt)を `shared/licenses/Unicode-3.0.txt` に保存して同梱する。配布生成時のダウンロードは不要。
- Darts 0.31 は同梱 MeCab 内の著作権表示と MeCab の COPYING を保持する。wxWidgets の Tango 標準アイコンは出所を一覧に記載する。両者の照合結果は[5-1-4 の最終確認](third-party-license-final.md)を参照。キャラクター、外部プラグイン、MSVC ランタイムの別途再配布はこの検証の対象外。

## ライブラリ更新時

1. [共通処理](../shared/tools/nesora_notices.py)と[確認済みの SHA-256](../shared/licenses/reviewed.json)を参照する。個別 ZIP の生成時は `inputs` の版識別用ヘッダー等も照合する。出力文書の期待値は `documents` と `own` にあり、個別 ZIP の生成後、全部入り版の入力時と生成後に照合する。照合時のみ CRLF を LF に揃える。管理 JSON と ZIP のハッシュには実際のバイト列を使う。
2. `License review needed` が出たら表示されたファイルの差分と上流の条件、実際にリンクした部品を確認する。必要に応じて原文、抽出対象、一覧、テストを変更し、確認した項目のハッシュを更新する。ビルド自体は確認済みの値を書き換えない。リンク対象やコンパイル条件だけの変化は自動検出できないため、構成変更時も再点検する。
3. 各リポジトリの既存の配布ターゲットで個別版を生成し、`packaging/bundle-inputs.json` の版と ZIP 名を合わせてから `packaging/build_bundle.py` を実行する。既存の CMake キャッシュで辞書の配布版を指定している場合は `NESORA_DICTIONARY_VERSION` も合わせる。配布済みの版を同名で置き換えない。
4. マネージャーのリポジトリで次の検査を実行する。生成テストは一時フォルダーを使う。辞書のテスト用 COPYING は配布対象と同じ原文で、辞書本体の代わりに小さなダミーデータを使う。

```powershell
python -B -I -X utf8 tests/PackageGenerationTests.py
python -B -I -X utf8 tests/BundleTests.py
$recipe = Get-Content -Raw -Encoding utf8 packaging/bundle-inputs.json | ConvertFrom-Json
./tests/PackageArchives.ps1 -Archive $recipe.archives.PSObject.Properties.Value
Test-Json -LiteralPath out/bundle/bundle.json -SchemaFile docs/packages/bundle.schema.json
```

## 2026.12.30 の照合結果

前版の文書47件をバイト単位で維持し、原文・補足表示19件と一覧6件を追加した。個別 ZIP の全103ファイルが全部入り ZIP 内の対応ファイルと一致した。実行ファイル、合成 DLL、辞書データ、仮キャラクターは前版と同一。辞書の配布版は 1.0.1。未公開の3アプリと本体の版は維持した。

全部入り ZIP の SHA-256 は `147a0b62bdd5e75eb53f4a6f8895b938a36555e7e830f39d590c0f410aa1aed2`。
