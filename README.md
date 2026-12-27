# 音諳零号機四型用マネージャーアプリ

音諳の声を管理したり、各種プラグインに本体の場所を教えたりするためのもの

合成器本体ではない。合成機本体はこちら https://github.com/MucchoSp/NesoraFuru

初回用の全部入り ZIP と個別 ZIP については、[配布構成と更新単位](docs/distribution.md)と[パッケージ管理 JSON 仕様1](docs/packages/README.md)を参照してください。キャラクターは初回同梱分も含め、利用者が手動で更新します。本体の複数バージョンの管理と、声やプラグインからの選択方法は[本体のバージョン管理仕様案](docs/engine-versioning.md)を参照してください。

## キャラクターを作成・編集する

「キャラクターを作成」で名前を入力し、「作成」を押すと本体付属の音諳ふるを元に「通常」の声と初期設定の韻律が作られます。「キャラクターを編集」で読み・作者・既定の話し方などを変更できます。配色、画像、派生元は「プロフィールと画像」タブで設定します。詳細は[声・韻律・キャラクターのファイル仕様](docs/file-formats.md)を参照してください。

ビルドには本体ソースが必要です。既定では隣の NesoraFuru を参照します。別の場所にある場合は CMake の NESORA_SOURCE を指定してください。ひな形はビルド時に埋め込みます。

## キャラクターを複製・削除する

左の一覧で対象を選び、一覧の下のボタンを使います。

- 「キャラクターを複製」で新しい名前を入力します。保存済みの全話し方、画像、プリセットなどをまとめて引き継ぎます。複製先は新しい ID を持ち、元のキャラクターとは別に編集できます。読みと試聴文は元のままなので、必要に応じて変更してください。
- 「キャラクターを削除」で対象を確認して「削除」を押すと、フォルダー全体を本体直下の `.deleted-characters` に退避します。[手動での復元方法](docs/file-formats.md#キャラクターの複製と削除)も参照してください。

## 話し方を追加・削除する

キャラクターを選び、右側の「話し方」一覧の下にあるボタンを使います。

- 「新規作成」で名前を入力すると、音諳ふるを元にした初期の声と韻律が追加されます。
- 「複製」は選択中の話し方の保存済みの声と韻律を引き継ぎます。声の版はそのままで、新しい ID を発行します。制作器で編集中の内容を含めるには先に保存してください。
- 「削除」は確認後に対象を一覧から外します。既定を削除する場合は代わりの話し方を選びます。最後の1件は削除できません。

追加した話し方は自動選択されます。キャラクターの既定を変更したい場合は「キャラクターを編集」を開いてください。

## キャラクターと話し方を選ぶ

左でキャラクター、右で話し方を選び、「声制作器で開く」または「韻律制作器で開く」を押します。選んだ話し方のフォルダーを起動引数として渡します。韻律ファイルがない場合は初期値で開き、保存すると同じフォルダーに作成します。

~~~text
NesoraFuru/
├── NesoraVoiceManager.exe
├── applications/
│   ├── VoiceMaker/
│   │   ├── NesoraFuruVoiceMaker.exe
│   │   └── abstract-controls/
│   └── ProsodyMaker/
│       └── NesoraFuruProsodyMaker.exe
├── nesora/
│   └── 0-4.0.4.0/
│       ├── manifest.json
│       └── NesoraFuruLib.dll
├── dictionaries/
│   └── open_jtalk_dic_utf_8-1.11/
└── voices/
    └── NesoraYura/
        ├── profile.json
        ├── resources/
        └── voices/
            ├── default/
            │   ├── voice.json
            │   └── prosody.json
            └── 小声/
                └── voice.json
~~~

キャラクター名と説明には profile.json、声の情報には各話し方の voice.json を使います。話し方は styleName で表示し、defaultVoiceId で選んだ話し方を先頭に表示します。従来の voices/キャラクター/voice.json も「標準（直下）」として開けます。一覧の再読み込みは「再読み込み」を押してください。

制作器はマネージャーと同じ場所の applications から探します。見つからない場合は実行ファイルを選択でき、起動中はその場所を使います。

声制作器と韻律制作器は `nesora/<本体の版>/NesoraFuruLib.dll` を共用します。制作器の隣に DLL を置く必要はありません。試聴時は 0-4.0.4.0 以降かつ声の最低対応版以上のものから推奨版を優先し、残りは新しい順に調べ、DLL の版と ABI（1）を確認します。`manifest.json` がある場合はその内容も確認します。

標準配置（`applications/VoiceMaker` または `applications/ProsodyMaker`）では、同じインストール先の本体を優先します。開発ビルドでは環境変数 `NESORA_FURU_PATH`、`NESORA_FURU_ROOT`、マネージャーの `location.txt`、実行ファイルの上位フォルダーの順に探します。

## 声のファイル形式と ID

`voice.json` の `formatVersion` が整数の 2、1、または未指定の従来形式に対応しています。未対応の話し方には「未対応の形式」と表示し、制作器で開くボタンを無効にします。声自体の版は `version`、話し方の識別子は `ID` です。複数の話し方で同じ ID を使用している場合は、該当するものすべてに「ID 重複」と表示します。新しい話し方は声制作器の「名前を付けて保存」で新しいフォルダーに作成すると、固有の ID が発行されます。

## 他のアプリやプラグインから本体を探す

マネージャーは起動時、隣に voices がある場合に、自身があるディレクトリの絶対パスを `location.txt` に保存します。macOS のアプリバンドルでは `.app` が置かれているディレクトリを保存します。音諳を移動したら、移動先でマネージャーを一度起動してください。

| OS | 保存先 |
| --- | --- |
| Windows | `%LOCALAPPDATA%\Nesora\NesoraFuru\location.txt` |
| macOS | `~/Library/Application Support/Nesora/NesoraFuru/location.txt` |
| Linux | `$XDG_CONFIG_HOME/nesora/NesoraFuru/location.txt`（未設定の場合は `~/.config/nesora/NesoraFuru/location.txt`） |

ファイルは BOM なしの UTF-8 で、各行の末尾は LF です。1 行目はファイル形式のバージョン `1`、2 行目は本体ディレクトリの絶対パスです。

```text
1
D:\Nesora\NesoraFuru
```

アプリやプラグインは 1 行目のバージョンを確認し、2 行目を改行だけ取り除いてそのままパスとして使います。合成器を開くには `nesora`、声の一覧を開くには `voices` を結合してください。

## 全部入りパッケージの生成

個別 ZIP 5個と各 `.zip.sha256` を用意し、[同梱する版とキャラクター](packaging/bundle-inputs.json)を選びます。マネージャーのリポジトリ直下で次のコマンドを実行します。

~~~powershell
python -I -X utf8 packaging/build_bundle.py --voices "D:/Nesora/NesoraFuru/voices"
~~~

既存のビルド先に `NESORA_BUNDLE_VOICES` を設定済みなら、CMake の `nesora-bundle` ターゲットだけでも生成できます。現在のビルド先での実行例です。

~~~powershell
cmake --build out/build/x64-release --config Release --target nesora-bundle
~~~

出力は `out/bundle/` 内の全部入り ZIP、ZIP の SHA-256、ZIP に同梱したものと同じ `bundle.json` の3点です。[入力の差し替えと検証手順](docs/distribution.md#全部入りの生成手順)も参照してください。

## 個別パッケージの生成

Windows x64 の Release ビルドと 64 ビット版 Python 3.9 以降の標準ライブラリを使います。現在の本体リポジトリの `cmake/NesoraPackage.cmake` と `tools/nesora_package.py` を参照します。既定では隣の `../NesoraFuru` が必要です。別の場所を使う場合は `-DNESORA_SOURCE=<本体ソース>` を指定してください。

x64 の Visual Studio 開発者用シェルから、リポジトリ直下で実行します。既存の Release ビルドを使う場合は `out/build/release` をそのビルド先に読み替えてください。

~~~powershell
cmake -S . -B out/build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/build/release --config Release --target nesora-package
~~~

マネージャーの EXE、[配布用 README](packaging/README.txt)、ファイル仕様書、利用条件を収録します。管理 JSON は `packages/manager.json` です。 配布版は CMakeLists.txt の `project(... VERSION ...)` から取得します。

既定の出力先はこのリポジトリの `out/dist/` です。個別 ZIP と `.zip.sha256`、ZIP 内と同じ管理 JSON を `packages/` 以下に作成します。ZIP の中身は音諳ルートからの相対パスです。ファイル一覧、サイズ、SHA-256 を生成時に再検査します。キャラクター、開発用ファイル、全部入り用の bundle.json は含めません。

- `-DNESORA_PACKAGE_ON_BUILD=ON` を Release 専用のビルド先で構成時に指定すると、ターゲットを省略した通常ビルドでも毎回生成します。初期値は OFF です。
- 出力先は `-DNESORA_DIST_DIR=<出力先>`、Python は `-DNESORA_PYTHON=<python.exe のパス>` で設定できます。出力先には開発用の空きフォルダーを用い、使用中のインストール先は指定しないでください。
- 再生成すると同じ版のローカル成果物を更新します。公開済みの ZIP を変更する場合は版を上げてください。GitHub Releases へのアップロードは行いません。
