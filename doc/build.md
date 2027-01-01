# ボイスマネージャーと配布物のビルド

公開候補の作成には[配布物の一括生成と自動検証](release-batch.md)を使える。リポジトリ直下から `pwsh -NoProfile -File packaging/release.ps1` で個別5本と全部入りをまとめて作成する。以下は各工程を個別に実行する手順。

公開ごとに[公開前チェックリスト](release-checklist.md)を複製し、最終的に配布する ZIP の SHA-256 と確認結果を記録してください。[仮キャラクターを使用した確認例](release-review-2026.12.32.md)も参照できます。

版を決めるときは[版番号と更新履歴](versioning.md)を参照してください。ビルド前に `python -B -I -X utf8 packaging/release_notes.py --check` で設定元と履歴を照合し、ZIP の完成後に同じコマンドから `--check` を外すとリリースノートを生成できます。

GitHub 向けには [GitHub Releases の公開形式](github-releases.md) に従い、`python -B -I -X utf8 packaging/github_releases.py manager` でマネージャーの原稿と添付ファイルを準備します。本体は `engine`、辞書は `dictionary` を指定します。対象を省略すると両制作器を含む5部品を準備します。

公開用にビルドするときは[不具合報告と配布前の個人情報確認](distribution-privacy.md)も参照してください。

試聴や自動解析の動作確認には[試聴中の一時データと終了時の検証](preview-privacy.md)を参照してください。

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
cmake -S packaging/engine -B out/build/engine-release -G Ninja -DCMAKE_BUILD_TYPE=Release "-DNESORA_DICTIONARY_DIR:PATH=D:/Nesora/NesoraFuru/dictionaries/open_jtalk_dic_utf_8-1.11" "-DNESORA_DICTIONARY_VERSION:STRING=1.0.2"
cmake --build out/build/engine-release --target nesora-package
```

- `NESORA_SOURCE` は本体のソース。既定はマネージャーから見て `../NesoraFuru`。本体の `lib/json` と `lib/open_jtalk` を準備する。
- `nesora-package-engine` は DLL、マニフェスト、利用条件を含む個別パッケージを作る。辞書の指定は不要。`nesora_get_version` の返す版をビルド時の版情報と照合し、ABI と必要な関数を検査する。
- `nesora-package-dictionary` は辞書と利用条件の ZIP を作る。配布版は `NESORA_DICTIONARY_VERSION` で指定する。
- 両 ZIP と照合ファイルの既定の出力先はマネージャーの `out/dist/`。以前の本体側の `out/dist/` を参照しない。

## 利用規約とガイドラインの同梱

個別 ZIP の生成には、マネージャーの `shared/` と同じリポジトリの [利用規約](TERMS-OF-USE.txt) と [利用ガイドライン](USAGE-GUIDE.txt) を使う。両制作器、本体、辞書もこの原文を参照する。配布対象はこの2ファイルに限定し、方針書や点検資料は含めない。

- 5部品の管理 JSON それぞれに、専用の `licenses/` 以下に置く2文書のパス・サイズ・SHA-256 を記録する。例えば `packages/engine/0-4.0.6.0.json` の管理対象は `licenses/engine/0-4.0.6.0/TERMS-OF-USE.txt` と同じ階層の `USAGE-GUIDE.txt`。部品の更新や削除は他の部品の文書に影響しない。
- 全部入り版では5部品の文書を検証し、マネージャーの ZIP から初回配布時の2文書を `NesoraFuru/licenses/` 直下にも収録する。ここは個別更新の対象外。更新後は各部品の文書を参照する。
- 文書を改訂するときは版と相互参照を確認し、`shared/licenses/reviewed.json` の `policy` に確認済みの SHA-256 を登録する。ここでの照合だけは CRLF を LF に揃える。ZIP には元のバイト列を保存する。旧版と改訂版が混在する組み合わせは全部入り版の生成時に拒否する。
- 公開済みの個別 ZIP は同じ版で差し替えない。導入済みの同一版と内容が異なる場合、マネージャーは更新を停止する。配布版を変更したときは `packaging/bundle-inputs.json` の ZIP 名も合わせる。辞書では既存の CMake キャッシュの `NESORA_DICTIONARY_VERSION` も確認する。

## 全部入りと検証

マネージャーの個別 ZIP には初回案内の README と規約・ライセンス類を同梱する。[ホームページ掲載用の取扱説明書](documentation.md) は独立して改訂できる。直下に `docs/` を含む旧構成のマネージャー個別 ZIP は、全部入り版を生成する前に作り直す。

各制作器も個別にビルドし、`packaging/bundle-inputs.json` に5個の ZIP の相対パスと同梱するキャラクターを指定する。`--voices` には同梱するデータのある場所を指定する。次の例は PowerShell 7 で実行する。

```powershell
python -I -X utf8 tests/PackageGenerationTests.py
python -I -X utf8 tests/BundleTests.py
$inputs = Get-Content -Raw -Encoding utf8 packaging/bundle-inputs.json | ConvertFrom-Json
$archives = $inputs.archives.PSObject.Properties.Value | ForEach-Object { (Resolve-Path -LiteralPath $_).Path }
./tests/PackageArchives.ps1 -Archive $archives
python -I -X utf8 packaging/build_bundle.py --voices "D:/Nesora/NesoraFuru/voices"
Test-Json -LiteralPath out/bundle/bundle.json -SchemaFile docs/packages/bundle.schema.json
python -B -I -X utf8 tests/PolicyArchives.py --voices "D:/Nesora/NesoraFuru/voices"
python -B -I -X utf8 tests/ManualCheck.py $inputs.archives.manager "out/bundle/NesoraFuru-Full-$($inputs.version)-win-x64.zip"
```

配布直前は、作成時と同じキャラクターフォルダーを `--voices` に指定する。[配布物の照合](../tests/PolicyArchives.py) は配布構成が選んだ実際の ZIP を読み、個別版の実行ファイル内のパス、文書、管理情報と全部入り版の全収録ファイルを再確認する。省略するとキャラクターの照合と全部入り版の余分なファイルの検査をスキップする。同じファイル名で過去の試験用 ZIP が残ることがあるため、公開時には照合した SHA-256 のものだけを使用する。

## ヘルプの利用規約・ライセンス表示を検証する

3アプリの共通メニューは、実行ファイルの配置を基準に `licenses/manager/`、`licenses/voice-maker/`、`licenses/prosody-maker/` の各文書を開く。開いているキャラクターの場所や試聴用の本体設定には依存しない。単体の EXE には文書を埋め込んでいないため、配布 ZIP をフォルダーごと展開して確認する。

全部入り版では、専用の利用規約・利用ガイドライン・第三者表示が欠けているときだけ `licenses/` 直下の初回配布時の文書を表示する。MIT 原文は各アプリのものに限る。ファイルの破損などで表示できない場合は再展開や修復を案内する。

次のテストは、ローカルで生成した ZIP のアプリを一時フォルダーで起動する。全文と配布文書の一致、文書切り替え、欠落時の表示を確認する。個別版のテストを省く場合は、全部入り ZIP だけを渡す。

```powershell
$recipe = Get-Content -Raw -Encoding utf8 packaging/bundle-inputs.json | ConvertFrom-Json
$full = "out/bundle/NesoraFuru-Full-$($recipe.version)-win-x64.zip"
$apps = $recipe.archives
python -B -I -X utf8 tests/LicenseViewer.py $full $apps.manager $apps.'voice-maker' $apps.'prosody-maker'
```

## キャラクターと話し方の利用規約の表示を検証する

テスト用の全部入り ZIP を一時展開し、指定したマネージャーのビルドとテストデータで表示を確認する。クリップボード、外部ブラウザー、エクスプローラーは操作しない。

```powershell
$recipe = Get-Content -Raw -Encoding utf8 packaging/bundle-inputs.json | ConvertFrom-Json
python -B -I -X utf8 tests/CharacterTerms.py "out/bundle/NesoraFuru-Full-$($recipe.version)-win-x64.zip" out/build/x64-release/NesoraVoiceManager.exe
```

## .nsvoice とキャラクター配布用 ZIP を検証する

Windows の開発者用 PowerShell で実行する。アーカイブの往復と不正データの拒否は一時環境で確認する。画面テストは全部入り版に同梱した仮キャラクターのコピーを使用し、ファイルを起動引数に渡して確認・キャンセル・追加を試す。Windows の関連付け登録はキャンセルする。

```powershell
cmake --build out/build/x64-release --target NesoraVoiceManager CharacterArchiveHarness
ctest --test-dir out/build/x64-release -R '^CharacterArchive$' --output-on-failure
$recipe = Get-Content -Raw -Encoding utf8 packaging/bundle-inputs.json | ConvertFrom-Json
$full = "out/bundle/NesoraFuru-Full-$($recipe.version)-win-x64.zip"
python -B -I -X utf8 tests/CharacterDistribution.py $full out/build/x64-release/NesoraVoiceManager.exe --makers
python -B -I -X utf8 tests/ManagerPreview.py $full --compare-text "こんにちは。今日はいい天気ですね。"
```

前者は指定したマネージャーと同じフォルダーの CharacterArchiveHarness.exe で全員分を書き出し、追加したデータと再出力を照合する。`--makers` を付けると ZIP 内の両制作器で全話し方を開き、名前と話し方を確認する。後者は ZIP 内のマネージャーで試聴用 WAV を生成する。`--compare-text` を付けると指定した文で PCM が一致した話し方も報告する。意図的に同じ声を使う場合もあるため、一致を自動的にエラーとはしない。[仮キャラクターの確認記録](character-review.md)

## DLL の独立性を検証する

```powershell
python -I -X utf8 tests/StandaloneEngine.py out/build/engine-release/engine/NesoraFuruLib.dll "D:/Nesora/NesoraFuru/dictionaries/open_jtalk_dic_utf_8-1.11" resources/templates/NesoraFuru.json
python -B -I -X utf8 tests/EngineOutputSafety.py out/build/engine-release/engine/NesoraFuruLib.dll "D:/Nesora/NesoraFuru/dictionaries/open_jtalk_dic_utf_8-1.11" resources/templates/NesoraFuru.json
```

[WAV 出力と声の読み込みの試験](../tests/EngineOutputSafety.py)は、音声が空の場合や置換に失敗した場合に出力先を保護し、声の再読み込みに失敗しても元の基本周波数と合成結果を維持できるかを確認する。試験対象の WAV と声は一時フォルダー内に作成する。全部入りの一括生成時にもこの2本を実行する。

本体 0-4.0.6.0 以降は、辞書と韻律を明示する場合に `nesora_set_rule_analyzer_from_file`、初期韻律を使う場合に `nesora_set_rule_analyzer` を使用する。声と同じ場所にあるファイルの探索は制作器と試聴用 CLI が行う。従来の一括 WAV 関数は初期韻律を使う。旧 `nesora_synthesize_wav_from_default_dictionary` は作業ディレクトリ自体を辞書として扱い、上位フォルダーを探索しない。
