# ボイスマネージャーと配布物のビルド

## 役割と依存関係

- `shared/include/` に UI、設定保存、試聴時の本体選択、話し方の表示、編集用の形式変換を置く。`shared/cmake/` と `shared/tools/` は版情報と配布用の処理を持つ。
- マネージャーは `resources/templates/` の声・韻律を埋め込み、キャラクター、話し方とインストール先を管理する。マネージャー単体のビルドに本体リポジトリは不要。
- 制作器は `NESORA_APP_COMMON` でこの `shared/` を参照する。声制作器は `voice.json`、韻律制作器は `prosody.json` を編集する。試聴用の DLL は実行時に選択する。
- 本体は合成用のライブラリ。辞書、声、韻律の場所を決めるのは呼び出し側。単体ビルドに wxWidgets やマネージャー、配布ツールは不要。

## マネージャー

Windows x64 の Visual Studio 開発者用 PowerShell で、マネージャーのリポジトリ直下から実行する。個別 ZIP と全部入りの生成には 64 ビット版 Python 3.9 以降を使う。

```powershell
cmake -S . -B out/build/x64-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/build/x64-release --target nesora-package
```

## 本体と辞書の配布

Windows のファイル版情報、マニフェスト、同梱する利用条件、ZIP の構成をマネージャーの `packaging/engine` で管理する。本体側の CMake プロジェクトはライブラリと試聴用 CLI のビルドを担当する。マネージャー用とは別のビルド先を使う。

```powershell
cmake -S packaging/engine -B out/build/engine-release -G Ninja -DCMAKE_BUILD_TYPE=Release "-DNESORA_DICTIONARY_DIR:PATH=D:/Nesora/NesoraFuru/dictionaries/open_jtalk_dic_utf_8-1.11"
cmake --build out/build/engine-release --target nesora-package
```

- `NESORA_SOURCE` は本体のソース。既定はマネージャーから見て `../NesoraFuru`。本体の `lib/json` と `lib/open_jtalk` を準備する。
- `nesora-package-engine` は DLL とマニフェストだけを対象にした個別パッケージを作る。辞書の指定は不要。`nesora_get_version` の返す版をビルド時の版情報と照合し、ABI と必要な関数を検査する。
- `nesora-package-dictionary` は辞書と利用条件の ZIP を作る。配布版は `NESORA_DICTIONARY_VERSION` で指定する。
- 両 ZIP と照合ファイルの既定の出力先はマネージャーの `out/dist/`。以前の本体側の `out/dist/` を参照しない。

## 全部入りと検証

各制作器も個別にビルドし、`packaging/bundle-inputs.json` に5個の ZIP の相対パスと同梱するキャラクターを指定する。`--voices` には同梱するデータのある場所を指定する。次の例は PowerShell 7 で実行する。

```powershell
python -I -X utf8 tests/PackageGenerationTests.py
python -I -X utf8 tests/BundleTests.py
$inputs = Get-Content -Raw -Encoding utf8 packaging/bundle-inputs.json | ConvertFrom-Json
$archives = $inputs.archives.PSObject.Properties.Value | ForEach-Object { (Resolve-Path -LiteralPath $_).Path }
./tests/PackageArchives.ps1 -Archive $archives
python -I -X utf8 packaging/build_bundle.py --voices "D:/Nesora/NesoraFuru/voices"
Test-Json -LiteralPath out/bundle/bundle.json -SchemaFile docs/packages/bundle.schema.json
```

## DLL の独立性を検証する

```powershell
python -I -X utf8 tests/StandaloneEngine.py out/build/engine-release/engine/NesoraFuruLib.dll "D:/Nesora/NesoraFuru/dictionaries/open_jtalk_dic_utf_8-1.11" resources/templates/NesoraFuru.json
```

本体 0-4.0.6.0 以降は、辞書と韻律を明示する場合に `nesora_set_rule_analyzer_from_file`、初期韻律を使う場合に `nesora_set_rule_analyzer` を使用する。声と同じ場所にあるファイルの探索は制作器と試聴用 CLI が行う。従来の一括 WAV 関数は初期韻律を使う。旧 `nesora_synthesize_wav_from_default_dictionary` は作業ディレクトリ自体を辞書として扱い、上位フォルダーを探索しない。
