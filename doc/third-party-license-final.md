# 5-1-4　第三者ライセンスの最終確認

**判定　今回の Windows x64 配布候補で、点検対象の第三者文書に追加の同梱漏れは見つからなかった。5-2 に進める。**

対象は全部入り版 `2026.12.30` とその入力に指定した個別 ZIP 5本。対象の全部入り ZIP の SHA-256 は `147a0b62bdd5e75eb53f4a6f8895b938a36555e7e830f39d590c0f410aa1aed2`。公開や配布ファイルの置換は行っていない。

[前回の点検](third-party-license-audit.md)でリンク対象を確認した4プログラムについて、既存の Release 成果物を使って配布物を再生成した。再コンパイルやソース配布の監査は今回の範囲に含めていない。

## 配布物の照合

| 配布単位 | 版 | 文書数 | 確認した追加表示 |
|---|---|---:|---|
| ボイスマネージャー | 0.21.0 | 21 | JSON、XPM、libTIFF、MiniZip、IJG と UC Berkeley の謝辞 |
| 声制作器 | 0.14.1 | 20 | JSON、XPM、PCRE2、Unicode |
| 韻律制作器 | 0.14.1 | 20 | JSON、XPM、PCRE2、Unicode |
| 音諳本体 | 0-4.0.6.0 | 8 | JSON、Darts |
| Open JTalk 辞書 | 1.0.1（データ 1.11） | 2 | 辞書の一覧と既存の COPYING |
| 全部入り版だけの総覧 | 2026.12.30 | 1 | 個別一覧5件を収録 |

[72文書の照合明細](third-party-license-final-inventory.csv)には、配布物内のパス、サイズ、SHA-256、照合元を記録した。件数には音諳自身の許諾文、一覧、別パッケージ間の重複を含む。マネージャーの README.txt は別途検査した。

- 前版から引き継いだ47文書は、前回のハッシュと元ファイルの両方に一致。追加の11文書は同梱元に一致。ソースから抽出した8文書は対象ファイルの著作権コメントと照合した。残る6件は個別一覧と総覧で、再生成結果に一致した。
- 個別 ZIP の全103エントリーを全部入り ZIP とバイト単位で照合した。全5部品で管理 JSON のサイズ・ハッシュと一覧内に明記された参照パスを確認。全部入りの総覧には個別一覧がそれぞれそのまま含まれる。
- 既存の Release 成果物から別の出力先に再生成した6本は、すべて配布候補と ZIP 全体の SHA-256 が一致。個別の管理 JSON と bundle.json のスキーマ検査、生成テスト5件と全部入りテスト4件が成功した。文書の欠落・差し替え、謝辞の削除、版識別用ヘッダーの変更、失敗時の前回出力の維持もテストに含む。
- JSON 内の追加提供者、Hedley、wxWidgets のライセンスと同梱部品の表示、JPEG の製品側謝辞、Unicode 許諾文を再確認した。[JSON for Modern C++](https://json.nlohmann.me/home/license/)・[wxWidgets](https://wxwidgets.org/about/licence/)・[IJG](https://github.com/libjpeg-turbo/ijg/blob/main/README)・[Unicode](https://www.unicode.org/license.txt)

## 前回保留した2項目

### MeCab 内の Darts 0.31

音諳で使う [Open JTalk 派生版の darts.h](https://github.com/r9y9/open_jtalk/blob/462fc38e7520aa89e4d32b2611749208528c901e/src/mecab/src/darts.h) と [MeCab 上流の darts.h](https://github.com/taku910/mecab/blob/master/mecab/src/darts.h) を比較した。両者の版は 0.31。改行を統一し、上流側から `register ` を10か所取り除くと全文が一致した。これは派生版の [Xcode 15 向け変更](https://github.com/r9y9/open_jtalk/commit/dbb7b3da3660f2fdfe2751a997d317196d0ba054) と整合する。照合した上流ヘッダーの SHA-256 は `08608963420d00c8eb65592a9379ce71e40b9151e38a3d4681394f507966f511`。

[MeCab の COPYING](https://github.com/taku910/mecab/blob/master/mecab/COPYING) では BSD を選択できる。個別 ZIP の `licenses/engine/0-4.0.6.0/MeCab/COPYING` は、改行を揃えると [上流 BSD 文書](https://github.com/taku910/mecab/blob/master/mecab/BSD) の本文全体を含む。同じフォルダーの `Darts.txt` には上流ヘッダーの著作権コメントが保持されている。今回の MeCab 組み込み版についてはこの2文書を維持する。独立配布版の Darts を採用する場合は改めて確認する。

### wxWidgets の Tango 標準アイコン

マネージャーと制作器で使う wxWidgets の [マネージャー側の素材](https://github.com/wxWidgets/wxWidgets/tree/3a78644c8969d63160dfa95302eb0cac903471fe/art/tango) と [制作器側の素材](https://github.com/wxWidgets/wxWidgets/tree/083d5055dde8f8c098bfe93e07b961534952bf4b/art/tango) を確認した。各ヘッダーのバイト列を取り出し、制作器側を zlib 展開すると38点すべての SVG がマネージャー側と一致した。各 EXE 内にもそれぞれの格納形式で38点すべてのバイト列が存在した。ユーザーが用意したアプリ固有のアイコン3点は別扱い。

[Debian が保存する Tango Icon Theme 0.8.90 原配布アーカイブ](https://deb.debian.org/debian/pool/main/t/tango-icon-theme/tango-icon-theme_0.8.90.orig.tar.gz) の COPYING にパブリックドメインへの提供が明記され、対応する原版 SVG 38点すべてのメタデータにも同じ表示があった。アーカイブの SHA-256 は `6e98d8032d57d818acc907ec47e6a718851ff251ae7c29aafb868743eb65c88e`。

[38点の対応表](third-party-license-tango.csv) に両版のハッシュと対応根拠を記録した。wxWidgets は SVG を最適化しており、原版との対応はプロジェクトの出所表示、ファイル名、図形の座標から判断した。名称は下線とハイフンの違いに加え、`application_exit` は `system-log-out`、`fullscreen` は `view-fullscreen` に対応する。座標はパスの最初の2数値が両軸とも差 0.001 未満の組が原版にあるかを確認した。これは対応を裏付ける補助情報で、画像の完全一致を示す値ではない。今回の標準素材について追加の許諾文を要求する記載は見つからなかった。現在の出所表示を維持する。

## 今後の確認範囲

- 5-2 で音諳自身の利用条件と第三者部分の適用範囲を整理する。5-3 で正式キャラクターの素材・画像の権利表示を扱う。
- この ZIP 内の EXE・DLL は3アプリと本体 DLL の計4本。MSVC ランタイムの独立した DLL や MSI は含まない。本体の実行環境はクリーン環境試験で確認し、再頒布物を追加する場合はその条件を再点検する。
- 外部プラグイン、他のビルド構成、今後追加されるライブラリにはこの判定を適用しない。更新時は[確認手順](third-party-notices.md)に沿って再点検する。本書は当該配布候補の技術的な照合記録で、法的な保証を行うものではない。
