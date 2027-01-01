# 6-5　Windows での利用環境

2026年12月31日　[公開前チェックリスト](release-checklist.md) 4a・4c・4g 用。外部プラグインは対象外。

## 公開時の案内案

- 推奨候補は Windows 11 x64。Windows 10 x64 は実機試験後に扱いを決める。32 ビット版・ARM64 版は今回の試験対象外。
- 全部入り ZIP を書き込み可能なローカルフォルダーにすべて展開する。今回の候補は ZIP 約 32.4 MiB、展開後のファイルの合計約 128.1 MiB。追加の声・WAV・更新用の一時領域・バックアップには別途空き容量が必要。
- 管理者への昇格は不要。設定の保存先と一時フォルダー、編集・更新するファイルの保存先に書き込めること。再生には利用できる音声出力先が必要。
- 通常の試聴・編集・WAV 保存には同梱の本体と辞書を使う。オンラインの更新確認・ダウンロードには通信が必要。同期フォルダーを使う場合は、ファイルを端末に保持し、他の端末との同時編集を避ける。

## 対応した内容

配布用の本体 DLL と同じビルド内の Open JTalk を MSVC の静的ランタイムで統一した。以前の本体 DLL が直接参照していた MSVCP140・VCRUNTIME140 系は今回の配布版では不要。独立したランタイムのインストーラーや DLL は同梱していない。本体リポジトリを単独でビルドする場合の設定は変更していない。DLL 境界では引き続き本体の公開 API と対応する解放関数を使う。

3アプリの Windows マニフェストに PerMonitorV2 と旧環境用の system DPI 設定を追加した。既存の一般権限での起動と Common Controls 6 を維持した。画面の位置と寸法は既存の設定形式で保存する。

ビルド設定の参考は [CMake の MSVC ランタイム設定](https://cmake.org/cmake/help/latest/variable/CMAKE_MSVC_RUNTIME_LIBRARY.html)、[Microsoft の DLL 間のメモリ管理](https://learn.microsoft.com/en-us/cpp/c-runtime-library/potential-errors-passing-crt-objects-across-dll-boundaries?view=msvc-170)、[Windows の DPI 設定](https://learn.microsoft.com/en-us/windows/win32/hidpi/setting-the-default-dpi-awareness-for-a-process)。

## ローカルで確認した範囲

配布候補 `out/releases/all-20261231-144908-sg8jlsd2`、全部入り `2026.12.32`。公開・インストールなし。前の候補と同じ版番号なので SHA-256 で区別する。

`a998a2fac6f78d68245e5b25c1f5783da2acf5a5c3293c90e2f28a60ffa5c99e`

| 項目 | 結果 |
| --- | --- |
| 実行環境 | Windows 11 x64 26H2、ビルド 26300.10251。一般権限で子プロセスの PATH を System32 と Windows に限り、音諳用の環境変数を外して3アプリが起動・試聴できた。開発環境自体はインストール済み。 |
| 配布物 | ビルド出力と個別・全部入り ZIP の EXE 3本と本体 DLL の内容が一致。本体 DLL の直接の依存先は KERNEL32.dll のみ。アプリも審査済みの Windows DLL の範囲内。 |
| 表示 | 2画面とも 100%。主画面 1920×1080、作業領域 1920×1032。3アプリとも実行中の PerMonitorV2、左画面の負座標での再起動、画面外からの復帰、最小寸法 360×260 を確認。96・120・144・192 DPI 相当で保存した設定は主画面で 600×400 に復元。 |
| パス | 空白・日本語・&・角括弧・丸数字・絵文字を含む配置で通常文と AquesTalk 記法を合成。別の辞書フォルダー、辞書の欠落、組み込み韻律、声と韻律の連携も確認。 |
| 保存 | 両制作器で読み取り専用・書き込み禁止・置換禁止からの再試行、WAV 保存、キャンセル、上書き、停止・合成失敗後の再出力を確認。3アプリの設定保存失敗時の後片付けと再起動も確認。 |
| 更新 | ローカルの模擬応答で更新確認・取得・照合を検証。通信失敗の扱いも確認。外部サービスへの公開なし。 |
| 合成 | [6-3-5](synthesis-quality-final.md) の112件すべての結果が一致。音声87件は PCM の SHA-256 も一致。 |

## 再試験

`packaging/release.ps1` で生成すると、対象の EXE・DLL に対し `tests/WindowsBinaries.py` が x64 と直接依存する DLL を検査する。EXE はさらに埋め込みマニフェストの権限・DPI・Common Controls を検査する。新しい依存先を追加するときは動作条件と配布条件を確認する。既存候補の `--check` はビルド試験を実行しない。

次の操作は開発用 PC で、信頼できる自作の全部入り候補を対象に行う。GUI 試験は一時展開したコピーで順番に実行する。表示倍率やネットワーク、セキュリティ製品の設定は変更しない。

```powershell
$candidate = 'out/releases/all-20261231-144908-sg8jlsd2'
$zip = (Get-ChildItem -LiteralPath "$candidate/bundle" -Filter '*.zip' -File).FullName
foreach ($test in 'WindowsEnvironment','Preferences','PreviewDictionary','SettingsSaveFailure','DocumentSaveFailure','MakerWave') {
    python -B -E -s -X utf8 "tests/$test.py" $zip
    if ($LASTEXITCODE) { throw "$test failed" }
}
```

## 公開前に別途確認すること

- [ ] 開発ツールや追加の Visual C++ 再頒布可能パッケージを入れていない Windows 11 x64 で、初回起動から3アプリの試聴・保存まで行う。Windows 10 を対象に含める場合も同様に確認する。
- [ ] 実際に 125%・150%・200% の画面、小型画面、倍率の異なる2画面で、文字切れ、スクロール、グラフの操作位置、ダイアログの確定・取消、画面間の移動と再起動を確認する。保存設定の換算試験のみでは判断できない。
- [ ] 通信を切った試験機で起動・試聴・保存後、更新確認に失敗しても作業を続けられることを確認する。
- [ ] OneDrive などの実際の同期先で、端末に保持したコピーを使って同期中の保存失敗・再試行・復元を確認する。ロック試験だけでは同期処理全体を再現できない。
- [ ] 保護設定を維持したまま配布候補の初回実行と WAV 保存を行い、[以前の警告](wav-export-investigation.md)の再発の有無を製品の履歴でも確認する。
