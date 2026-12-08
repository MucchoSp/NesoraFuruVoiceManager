# 音諳零号機四型用マネージャーアプリ

音諳の声を管理したり、各種プラグインに本体の場所を教えたりするためのもの

合成器本体ではない。合成機本体はこちら https://github.com/MucchoSp/NesoraFuru

## 他のアプリやプラグインから本体を探す

マネージャーは起動時に、自身があるディレクトリの絶対パスを `location.txt` に保存します。macOS のアプリバンドルでは `.app` が置かれているディレクトリを保存します。音諳を移動したら、移動先でマネージャーを一度起動してください。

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

