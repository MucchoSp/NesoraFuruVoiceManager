# 5-1　音諳ふる Windows x64 版の第三者ライセンス点検

2026年12月29日　対象は公開候補の全部入り版 `2026.12.29` と、その入力に使った個別ZIP 5本。

**判定は公開前に表記の補完が必要。** 現行の同梱対象47件はすべて元ファイルと一致した。一方、個々のソースに付属する別の許諾文や、製品側での明記が求められる謝辞が同梱対象から漏れている。公開前に下の「優先して補う表示」を反映し、再生成したZIPを再点検する。今回、製品のコード、配布物、利用条件は変更していない。

## 配布単位と照合結果

| 配布単位 | 版 | 確認した文書数 | 主な対応 |
|---|---|---:|---|
| ボイスマネージャー | 0.21.0 | 14 | JSON、XPM、TIFF、JPEGの表示を補う |
| 声制作器 | 0.14.1 | 14 | JSON、XPM、PCRE2由来のデータを確認 |
| 韻律制作器 | 0.14.1 | 14 | 同上 |
| 音諳本体 | 0-4.0.6.0 | 4 | JSONを補い、MeCab内のDartsの出所を記録 |
| Open JTalk辞書 | open_jtalk_dic_utf_8-1.11 / 1.0.0 | 1 | 現行のCOPYINGを維持 |

[照合明細 CSV](third-party-license-inventory.csv) に、各ファイルの同梱先、照合元、サイズ、SHA-256を記録した。対象は `licenses/` 内の46件と辞書の `COPYING`。音諳自身のMIT文書4件とライブラリの付属文書を含む。重複を除くと18種類。キャラクター文書は別枠で確認した。

## 優先して補う表示

### 1　4プログラム共通　nlohmann/json 内の著作権表示

同梱済みの `nlohmann-json/LICENSE.MIT` は Niels Lohmann の表示とMIT本文を収録している。実際に使うヘッダーには別の著作権者も明記されている。リンクマップで4本すべてに UTF-8 デコーダーの `utf8d` と数値変換の `zmij` を確認した。個別ZIPごとに、下表の表示と適用される許諾・免責文をまとめて追加する。とくに前2件を優先する。[上流のライセンス一覧](https://json.nlohmann.me/home/license/)

| 同梱コード | 表示元 | ローカルの根拠 |
|---|---|---|
| UTF-8 Decoder | Björn Hoehrmann、2008・2009、MIT | `lib/nlohmann/json.hpp` 7185行、分割版 `detail/string_utils.hpp` |
| Żmij | Victor Zverovich、2025、MIT | 同35840・35883行、`detail/conversions/zmij.hpp` |
| Grisu2 | Florian Loitsch、2009、MIT | 同35839行、`detail/conversions/to_chars.hpp` |
| fast_float | The fast_float authors、2021、上流が選んだMIT | 同11030・11056行。DLLで `eisel_lemire` を確認 |
| simdjson | The simdjson authors、2018–2025、上流が選んだMIT | 同12561行。CPUとコンパイル条件で変わる |
| Hedley | Evan Nemerson、2016–2021、CC0-1.0 | 同346–351行。出所を併記することを推奨 |

版表示は3.12.0。マネージャーと声制作器の単一ヘッダーは、本体側の `lib/json/single_include/nlohmann/json.hpp` と同一。韻律制作器と本体は本体側の分割版を使用。規定の表示は実際のチェックアウト `322063822f66` の `docs/mkdocs/docs/home/license.md` と各ソースを優先する。

Abseil の Apache-2.0 部分は `detail/meta/cpp_future.hpp` の C++14 未満用分岐。今回のMSVC C++17構成では標準機能を選ぶ。別途ヘッダー自体を配布するときはApache-2.0を含むソース配布条件を再確認する。別ヘッダー `json_view.hpp` 専用のyyjsonは、今回の製品ソースで直接利用を確認していない。

### 2　3アプリ共通　wxWidgets のXPM画像処理

各EXEのリンクマップに `xpmdecod.cpp.obj` がある。マネージャーには `imagxpm.cpp.obj` もある。前者の冒頭には **ImageMagick Studio（2001）** と **GROUPE BULL（1989–95、libxpm）** の2つの許諾文がある。いずれも著作権・許諾表示の保持を求める。現行の3つのZIP内の文書には両方とも見つからなかった。

各アプリのビルドに用いた `wxWidgets/src/common/xpmdecod.cpp` の冒頭にある2つの原文を、免責と名称の使用制限まで含めて収録する。現在のImageMagick製品のライセンスとの取り違えに注意する。[wxWidgetsの該当ソース](https://github.com/wxWidgets/wxWidgets/blob/master/src/common/xpmdecod.cpp)

### 3　マネージャー　libTIFF のファイル別許諾

`wxWidgets/src/tiff/LICENSE.md` は同梱済み。Sam Leffler、Silicon Graphics、UC Regentsの表示を含む。実際に組み込まれた下記ファイルには、追加の表示と許諾文がある。各ファイルは `lib/wxWidgets/src/tiff/libtiff/` にある。

| ファイル | 収録する表示 |
|---|---|
| `tif_hash_set.c` と `tif_hash_set.h` | Even Rouault（2008–2009）のMIT許諾文。重複は一度にまとめる |
| `tif_lzw.c` | 冒頭の2022年 Even Rouault を含む許諾文。末尾のBerkeley条項は既存のLICENSE.mdにもある |
| `tif_luv.c` | Greg Ward Larson と Silicon Graphics（1997）の許諾文 |
| `tif_pixarlog.c` | Sam Leffler と Pixar（1996）の許諾文 |
| `tif_fax3.c` | Frank D. Cringle の viewfax 由来である旨も併記を推奨 |

Berkeley由来のLZWについては、同梱文書の記載に合わせてマネージャーの配布説明にも開発元を明記するのが安全。旧BSDの広告条項には撤回の経緯があるため、広告一般への義務はここでは断定しない。[libTIFFのライセンス本文](https://github.com/libsdl-org/libtiff/blob/master/LICENSE.md)・[SPDXの注記](https://spdx.org/licenses/BSD-4-Clause.html)

### 4　マネージャー　JPEGの製品側謝辞

IJG JPEG の `src/jpeg/README` は同梱されている。必要な文言はその中の規約説明に登場する。マネージャーの配布説明には使用を明記した箇所が見つからないため、製品自身の謝辞として次の一文を掲載する。[IJG README の LEGAL ISSUES](https://github.com/libjpeg-turbo/ijg/blob/main/README)・ローカル `lib/wxWidgets/docs/readme.txt` 115–117行。

> This software is based in part on the work of the Independent JPEG Group.

制作器2本ではJPEGのライブラリがリンク候補にあるが、今回の最終リンクマップには現れなかった。これらのZIPに現存するJPEG文書はそのまま保持してよい。

## 再配布前に確認する事項

1. **両制作器のUnicodeデータ**。PCRE2の `LICENCE.md` は同梱されている。両EXEに `pcre2_ucd.c.obj` と `ucd_records` があり、同ファイルはUnicode 17.0.0のデータから表を生成している。入力例は `3rdparty/pcre/maint/Unicode.tables/Scripts.txt`。Unicodeの許諾文は配布文書に見当たらない。生成表への適用範囲を確認し、対象年に対応したUnicode著作権・許諾文を併記することを推奨。PCRE2のソース個別表記も確認する。例として `pcre2_ucd.c` 冒頭のUniversity of Cambridgeの年次が総括文書と異なる。JITは今回無効。[Unicode利用条件](https://www.unicode.org/terms_of_use.html)・[Unicode License v3](https://www.unicode.org/license.txt)
2. **本体のDarts**。`lib/open_jtalk/src/mecab/src/darts.h` は0.31、Taku Kudo（2001–2007）。本体のリンクマップでもDartsを確認。Open JTalk付属のMeCabのCOPYINGに同著者の2001–2008年表示があり、同ツリーにDarts単独の許諾文は見当たらない。Open JTalkの `src/README` は3つのCOPYINGを案内しており、いずれも本体・辞書の配布物に収録済み。Darts単体について別紙が必要かは未確定。現行の出所と修正履歴を残し、別バージョンの条件で置き換えない。[Open JTalk](https://open-jtalk.sourceforge.net/)・[使用している派生版](https://github.com/r9y9/open_jtalk)
3. **3アプリの内蔵アイコン**。`arttango.cpp.obj` がリンクされている。wxWidgetsの `art/tango/` 由来の標準アイコンは、ユーザー提供のアプリアイコン3点と区別し、出所を記録する。ローカルの同フォルダーでは個別の許諾文を確認できなかった。
4. **MSVCランタイム**。3アプリは静的CRT。音諳本体DLLは `MSVCP140.dll`、`MSVCP140_CODECVT_IDS.dll`、`VCRUNTIME140.dll`、`VCRUNTIME140_1.dll`、UCRTをインポートする。ランタイムの独立したDLLやインストーラーは現行ZIPに含まれていない。第六段階でクリーン環境を確認し、必要なら公式のx64再頒布可能パッケージを案内する。同梱する方針なら、ビルド環境のVisual Studio利用資格と該当版の再頒布条件を先に確認する。[Microsoftの再配布ガイド](https://learn.microsoft.com/ja-jp/cpp/windows/redistributing-visual-cpp-files)

## 使用部品の一覧

以下の「使用」は今回のバイナリで確認できた範囲。静的リンクの候補一覧と実際に選ばれたオブジェクトを区別した。

| 部品 | 使用先 | 現状 |
|---|---|---|
| wxWidgets 3.3.5 / 3.9.0 | マネージャー / 両制作器 | wxWindows Library Licence 3.1 とGPL・LGPL文書を同梱。バイナリ配布の特例がある。別許諾の部品は個別に扱う。[公式説明](https://wxwidgets.org/about/licence/) |
| nlohmann/json 3.12.0 | 4プログラム | MIT本文あり。追加表示は上記1 |
| libpng 1.6.59、zlib 1.3.2 | 3アプリ | PNG Reference Library License、zlibのLICENSEを同梱 |
| NanoSVG `dc698a92aa4a` | 3アプリ | zlib形式のLICENSE.txtを同梱。リンクマップで `nsvgParse` を確認 |
| wxWidgets内蔵XPM処理 | 3アプリ | 上記2 |
| PCRE2 10.49 | 両制作器 | BSD系のLICENCE.mdを同梱。Unicodeは上記確認事項 |
| IJG JPEG 10、libTIFF 4.7.2 | マネージャー | それぞれREADME、LICENSE.mdあり。上記3・4 |
| libwebp 1.6.0、demux、SharpYUV | マネージャー | COPYING・PATENTSを同梱。SharpYUVも同じ配布元の文書を参照 |
| MiniZip（zlib同梱版） | マネージャー | `unzip.c`、`ioapi.c`、`iowin32.c`。zlibと同条件。専用の出所を含む `contrib/minizip/MiniZip64_info.txt` の追補を推奨。`NOUNCRYPT` 定義あり。構成変更時にはInfo-ZIPの条件を再点検 |
| Open JTalk 1.11、同梱MeCab | 本体 | 修正BSD系のCOPYINGをそれぞれ収録。Dartsは上記確認事項 |
| Open JTalk辞書 1.11 | 辞書 | NAIST、UniDic Consortium、名古屋工業大学の3表示を含む。ソース側 `mecab-naist-jdic/COPYING` と改行を除いて一致 |
| Expat 2.10.0 | 3アプリに文書のみ | COPYINGあり。最終リンクマップにExpatのオブジェクトなし |

マネージャーのwxWidgetsは `3a78644c8969`、両制作器は声制作器側の `083d5055dde8`。2系統の既定サブモジュール参照先は、画像ライブラリ・PCRE2・Expatについて一致。Open JTalkは `462fc38e7520`。Windows SDKの `uuid.lib` は別物で、音諳本体リポジトリ内の `uuid_v4` を使った証拠にはならない。今回のリンク・インポート・配布内容から、独立したHTS Engine API、MMDAgent、AquesTalk実行ライブラリ、WebView2、LunaSVG、Scintillaの組み込みは確認されなかった。AquesTalk記法の対応は別に扱う。

## 配布構成と次の作業

- `shared/tools/nesora_package.py` の `WX_NOTICES` は全アプリに固定リストを配布する。チェック対象を拡張し、各ZIPが単独で表示を満たすよう `licenses/<slot>/` に追加文書を置く。本体は `licenses/engine/<version>/`。各原文の保持と、部品名・用途・該当文書への案内を分ける。マネージャーのREADMEだけに集約すると個別配布で欠落する。
- 生成時に、上記の個別許諾や謝辞が不足すれば検出するテストを追加する。既存のSHA-256検査が保証するのは、指定されたファイルの整合性まで。ライブラリ更新時にはバージョン、実際のリンク対象、ファイル別の表記も再点検する。
- 5-2では現在の4プログラムのMIT表示、配布規約、第三者部分の適用範囲を整理する。5-3では仮キャラクターを別に扱う。ふるは画像用の `resources/LICENSE` があるが今回のZIPに画像なし。ゆらには画像2件とREADMEのCC BY-NC 4.0記載があり、詞音は仮の説明のみ。正式版素材の権利・クレジットは未確定。外部プラグイン、開発ツール自体、将来のソース配布は今回の対象外。

## 検証方法と限界

1. `packaging/bundle-inputs.json` に指定された5本を `tests/PackageArchives.ps1` で検査。ZIPのSHA-256、管理JSON、全ファイルのサイズ・SHA-256・重複、全部入りの `bundle.json` のスキーマを確認。全部入りのSHA-256は `7e76213073e90b0ffef4a93747147007b545ecc8ee3ca5566da5c920d881a853`。個別ZIPの全79エントリーは全部入り内の対応ファイルとバイト一致した。
2. 既存のReleaseビルド成果物とZIP内の3つのEXE・本体DLLが一致。各 `build.ninja` の既存オブジェクトとライブラリを使い、別の一時出力先でMSVCのリンクマップを生成。4本とも配布版とPEの `.text` セクションが一致した。マップのシンボル・オブジェクト、`dumpbin /dependents`、ライブラリのヘッダー、ライセンス原文を照合した。製品は実行していない。
3. インライン展開、最適化、ビルド時の条件分岐により、すべてのコード断片をシンボルだけから特定することはできない。条件付きの小さな部品については保守的に出所表示を推奨した。監査はローカルの特定版に対する技術的確認であり、権利帰属や契約の最終的な法的判断は含まない。
