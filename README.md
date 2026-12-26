# 音諳零号機四型用マネージャーアプリ

音諳の声を管理したり、各種プラグインに本体の場所を教えたりするためのもの

合成器本体ではない。合成機本体はこちら https://github.com/MucchoSp/NesoraFuru

本体の複数バージョンの管理と、声やプラグインからの選択方法は[本体のバージョン管理仕様案](docs/engine-versioning.md)にまとめています。

## キャラクターと話し方を選ぶ

左でキャラクター、右で話し方を選び、「声制作器で開く」または「韻律制作器で開く」を押します。選んだ話し方のフォルダーを起動引数として渡します。韻律ファイルがない場合は初期値で開き、保存すると同じフォルダーに作成します。

~~~text
NesoraFuru/
├── NesoraVoiceManager.exe
├── applications/
│   ├── VoiceMaker/
│   │   ├── NesoraFuruVoiceMaker.exe
│   │   ├── NesoraFuruLib.dll
│   │   └── abstract-controls/
│   └── ProsodyMaker/
│       ├── NesoraFuruProsodyMaker.exe
│       └── NesoraFuruLib.dll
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

キャラクター名と説明には profile.json、声の情報には各話し方の voice.json を使います。話し方はフォルダー名で区別し、default を先頭に表示します。従来の voices/キャラクター/voice.json も「標準（直下）」として開けます。一覧の再読み込みは上部のボタンで本体フォルダーを選び直してください。

制作器はマネージャーと同じ場所の applications から探します。見つからない場合は実行ファイルを選択でき、起動中はその場所を使います。各制作器の DLL はそれぞれのビルドに付属するものを配置してください。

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

