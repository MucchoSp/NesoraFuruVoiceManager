# GitHub Releases の公開形式（5-6-3）

音諳の個別配布は **1部品・1版につき1件の Release** とする。公開用のファイルを手元で準備し、確認後に GitHub で手動公開する。初回用の全部入りは公式サイト、キャラクターは各制作者の配布先で扱う。

下書きの公開前に[公開前チェックリスト](release-checklist.md)の該当項目を確認する。公開後は同じ記録に取得結果を追記する。

## 手元で準備する

[一括生成](release-batch.md)を使った場合は、確定した候補内の `github-releases/` を使う。再検証は同じ対象の `release.ps1` に `--check 候補フォルダ` を付けて実行する。以下の個別コマンドは通常の `out/dist` と `out/github-releases` を使うので、確認する候補を混ぜない。

[版番号と更新履歴](versioning.md)を更新し、[個別 ZIP のビルド](build.md)を済ませる。Python 3.9 以上でマネージャーのルートから実行する。

```powershell
# 声制作器だけを準備して照合
python -B -I -X utf8 packaging/github_releases.py voice-maker
python -B -I -X utf8 packaging/github_releases.py voice-maker --check

# 5部品すべてを準備して照合
python -B -I -X utf8 packaging/github_releases.py
python -B -I -X utf8 packaging/github_releases.py --check
```

[準備ツール](../packaging/github_releases.py)は、各部品の設定元、更新履歴と既定の出力先の ZIP を参照する。部品を指定すれば、ほかの部品や全部入りのビルドは不要。GitHub への通信、タグの作成、アップロード、公開は行わない。

### 公開先とタグ

各リポジトリの所有者は `MucchoSp`。下表の番号は現在の開発版での例。

| 対象 | GitHub Releases | タグ例 |
| --- | --- | --- |
| `manager` | [NesoraFuruVoiceManager](https://github.com/MucchoSp/NesoraFuruVoiceManager/releases) | `v0.22.0` |
| `voice-maker` | [NesoraFuruVoiceMaker](https://github.com/MucchoSp/NesoraFuruVoiceMaker/releases) | `v0.15.0` |
| `prosody-maker` | [NesoraFuruProsodyMaker](https://github.com/MucchoSp/NesoraFuruProsodyMaker/releases) | `v0.15.0` |
| `engine` | [NesoraFuru](https://github.com/MucchoSp/NesoraFuru/releases) | `engine-v0-4.0.6.0` |
| `dictionary` | [NesoraFuru](https://github.com/MucchoSp/NesoraFuru/releases) | `dictionary-open_jtalk_dic_utf_8-1.11-v1.0.2` |

アプリは `v<版>`、本体は `engine-v<本体版>`、辞書は `dictionary-<辞書ID>-v<配布版>`。本体と辞書は公開先が共通なので、同じ日に出す場合もタグと Release を分ける。過去に両方をまとめて掲載した Release もマネージャーは引き続き読み取れる。

### 生成されるファイル

`out/github-releases/<リポジトリ名>/<タグ>/` に次の一式を生成する。

| ファイル | 公開時の使い方 |
| --- | --- |
| `release.json` | 手元で見る設定表。公開先は `repository`、タグは `tag_name`、タイトルは `name`、プレリリース指定は `prerelease` に従う |
| `body.md` | 内容を説明欄に貼り付ける。変更点・互換性・注意点・必要な部品・ZIP 名・SHA-256・[不具合の報告先](support.md)を記載 |
| `assets/*.zip` | 個別 ZIP をこの名前のまま添付 |
| `assets/*.zip.sha256` | ZIP と同じ Release に添付。ファイル名の末尾は `.zip.sha256` |

**添付するのは `assets` の2ファイルだけ。** 更新用の管理 JSON は ZIP 内にある。設定表と本文は手元の原稿で、公開 API への送信は想定していない。本文の変更は履歴に戻して再生成する。同じタグで再生成すると作業用のファイルは上書きされる。

`--check` は、原稿・添付ファイルの一致、余分な添付物の有無、ZIP 内の管理情報・各ファイルのハッシュ・ライセンス・開発パスなどを検査する。マネージャーの取得上限は ZIP が 1 GiB、照合ファイルが 4 KiB。失敗した場合、前回の出力が残ることがある。対象の照合が通ってから使用する。

## GitHub での操作

1. 対象リポジトリで、ビルドに使用したソースがコミットされていることを確認する。未コミットの変更はタグから再現できない。制作器が参照したマネージャーの `shared/`、本体と辞書の配布処理、辞書データなど別管理の入力も記録しておく。
2. 該当する Releases で下書きを作り、対象コミットとタグ、タイトルを確認する。標準のタイトルは「製品名 版番号」。例は「音諳零号機四型 声制作器 0.15.0」。本文は `body.md` を使い、プレビューで段落とファイル名を確認する。
3. `assets` の ZIP と照合ファイルを添付し、両方のアップロード完了を確認する。設定表の `draft` は常に `true` で、まず下書きでの確認を想定している。
4. 更新履歴の「試験版」「ベータ版」「RC版」はタイトルにも表示され、設定表の `prerelease` は `true` になる。**GitHub のプレリリース指定を必ずオンにする。** 「未公開」だけの場合は正式版候補で、試験版の指定にはならない。操作は[GitHub のリリース管理手順](https://docs.github.com/ja/repositories/releasing-projects-on-github/managing-releases-in-a-repository)を参照する。
5. 公開時に履歴へ実際の公開日を記録する。公開済みの ZIP・照合ファイル・タグは固定し、内容に修正が必要なら新しい版を使う。
6. 正式公開後、マネージャーの「更新を確認…」で対象・版・配布ページを確認し、「ZIPを保存…」の結果を元の2ファイルと照合する。導入の確認にはテスト専用の環境を使う。

### 更新候補の決まり方

[マネージャーの更新処理](../src/Updates.cpp)は下書きとプレリリースを除外し、公開済みの ZIP 名から部品ごとの版を数値比較する。タグやタイトルだけに「ベータ版」と書いても通常更新からは外れない。ZIP 名に `v` や `-rc` を付けると候補にならない。照合ファイルが欠けると版は表示されてもマネージャーから取得できない。

### 公開前のローカル試験

5部品の生成後、マネージャーの `PackageHarness` をビルドして次を実行する。出力先を変更した場合は実行ファイルのパスを合わせる。

```powershell
python -B -I -X utf8 tests/ReleaseNotesTests.py
python -B -I -X utf8 tests/GitHubReleases.py out/build/x64-release/PackageHarness.exe
```

[模擬配信試験](../tests/GitHubReleases.py)では5部品を下書き、プレリリース、正式版の各条件で扱う。正式版と仮定した場合に、マネージャーの更新処理が対象の ZIP と照合ファイルを正しく選び、同じ内容を保存できるかを確認する。実際のアップロードやネットワーク経由での取得は対象外。
