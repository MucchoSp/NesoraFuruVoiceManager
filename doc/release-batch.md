# 配布物の一括生成と自動検証（5-6-6）

ボイスマネージャーのリポジトリ直下で PowerShell 7 から実行する。

```powershell
pwsh -NoProfile -File packaging/release.ps1
```

現行の個別5本と全部入りを作り、すべての検査に通った場合だけ `out/releases/all-日時-識別子/` に確定する。最後に表示されたフォルダと `report.json` を[公開前チェックリスト](release-checklist.md)に記録する。**公開・タグ作成・既存環境へのインストールは行わない。**

## 事前準備

- Windows x64、Visual Studio の C++ x64 開発ツール・Windows SDK・CMake・Ninja、64 ビット版 Python 3.9 以降を用意する。スクリプトが子プロセス内で Visual Studio の開発環境を読み込む。初回は wxWidgets もビルドする。並列数は `--jobs 8` が既定。
- マネージャーと同じ階層に `NesoraFuruVoiceMaker`、`NesoraFuruProsodyMaker`、`NesoraFuru` と各リポジトリのビルドに必要な依存物を用意する。[個別のビルド手順](build.md)も参照。
- [版番号と更新履歴](versioning.md)をそろえ、[全部入りの構成](../packaging/bundle-inputs.json)に今回の5つの ZIP 名と収録するキャラクター・話し方・文書を指定する。一括生成は指定パスのファイル名と現行版を照合し、今回生成した ZIP だけを使う。過去の公開済み ZIP を組み合わせる場合は [全部入りと検証](build.md#全部入りと検証) の手順を使う。
- 辞書とキャラクターは入力専用。下表の左から順に指定を優先する。辞書は `sys.dic` のあるフォルダ、キャラクターは各フォルダの親を指定する。

| 入力 | 引数 | 環境変数 | どちらも省略した場合 |
| --- | --- | --- | --- |
| 辞書 | `--dictionary-dir` | `NESORA_DICTIONARY_DIR` | `$env:NESORA_FURU_PATH/dictionaries/open_jtalk_dic_utf_8-1.11` |
| キャラクター | `--voices` | `NESORA_BUNDLE_VOICES` | `$env:NESORA_FURU_PATH/voices` |

```powershell
pwsh -NoProfile -File packaging/release.ps1 --voices "D:/Nesora/NesoraFuru/voices" --dictionary-dir "D:/Nesora/NesoraFuru/dictionaries/open_jtalk_dic_utf_8-1.11"
```

## 個別の更新と再検証

個別更新では `manager`、`voice-maker`、`prosody-maker`、`engine`、`dictionary` のどれかを指定する。対象部品だけを生成する。辞書の生成には本体用の CMake プロジェクトと辞書の入力が必要。キャラクターは個別更新で使わない。

```powershell
pwsh -NoProfile -File packaging/release.ps1 voice-maker
```

再検証は生成時と同じ対象と、確定したフォルダを指定する。下のパスは実際の出力に置き換える。

```powershell
pwsh -NoProfile -File packaging/release.ps1 --check "out/releases/all-日時-識別子"
pwsh -NoProfile -File packaging/release.ps1 voice-maker --check "out/releases/voice-maker-日時-識別子"
```

`--check` は現在のソース・履歴・規約と照合する。全部入りは生成時と同じキャラクターの入力も必要。ビルド、実行ファイルの起動試験、候補の書き換えは行わない。古い版を確認するときは、その版のソースと入力をそろえる。

## 出力と検査の範囲

| 候補内の場所 | 内容と確認項目 |
| --- | --- |
| `dist/` | 個別 ZIP、照合ファイル、`packages/` の管理 JSON。スキーマ、内外の一致、ファイルの配置・重複・サイズ・SHA-256、ライセンス、個人情報の混入を検査 |
| `bundle/` | 全部入り ZIP、照合ファイル、`bundle.json`。5部品の版とハッシュ、収録ファイルの内容、規約・第三者表記、README、指定したキャラクターの配布用コピーを照合 |
| `release-notes/` | 版、更新履歴、配布ファイル名、ハッシュ、問い合わせ先を反映した原稿 |
| `github-releases/` | 個別版のリポジトリ・タグ別の下書き。本文と添付物を照合。[GitHub への添付](github-releases.md)は各 `assets/` の ZIP と `.zip.sha256` の2点だけ |
| `report.json` | ローカル確認用。検証結果、対象、各版の公開区分・ファイル名・SHA-256、手動確認の要否 |

生成時には対象アプリの CTest を実行する。一括生成では本体 DLL の単独合成、配布ツールのテスト、マネージャーによる更新確認とダウンロードの模擬試験も行う。外部にリリースを作らず、下書き・プレリリースの除外と、正式版として扱った場合の全5組の取得を確認する。

全部入りは公式サイト用。**候補フォルダ全体を配布しない。** 余分なファイルも検出するので、作業メモやログは候補の外に置く。仮キャラクターの差し替え、規約の最終文面と非公開の連絡先、実機操作、公開後の取得確認などは[チェックリスト](release-checklist.md)で別途確認する。

## 失敗したとき

終了コードが 0 以外なら公開を保留する。表示された工程とエラーを確認し、入力や設定を修正後に再実行する。候補の ZIP や照合ファイルだけを手で差し替えない。

一括生成は `out/build/ship-*` の専用ビルド先を再利用する。同時生成はロックで防止する。通常の `out/dist`、`out/bundle`、過去の確定フォルダは上書きしない。処理が強制終了した場合の `out/releases/.tmp-*` は未完成なので使わない。
