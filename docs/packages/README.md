# 音諳ふる パッケージ管理 JSON 仕様 1

対象は Windows x64 向けの[初回用 ZIP と個別 ZIP](../distribution.md)。この文書と JSON Schema が形式1の仕様。ここで定める検査と更新の手順は、配布ツール・マネージャーが守る規則である。

## 1. 管理範囲

| 設置場所 | 作成者と役割 |
| --- | --- |
| [bundle.json](examples/bundle.json) | 全部入りの作成者が、検証した5個の ZIP を記録する。個別更新後も初回の記録を保つ |
| [packages/](examples/packages/) | 各配布元が、担当ファイルと依存条件を記録する。現在の導入版はこの記録と実ファイルを照合して調べる |
| [nesora/0-4.0.4.0/manifest.json](examples/nesora/0-4.0.4.0/manifest.json) | 本体が DLL の互換性を宣言する。既存形式を維持し、本体の配布ファイルの一つとして扱う |

**キャラクターは作者を問わずユーザーデータとする。** 全部入りの作成時だけ、公開用に選んだ初期キャラクターを `voices/` に入れる。初期同梱分にも個別の管理 JSON は作らず、bundle.json に一覧や更新先を持たせない。現在のテスト用キャラクター名や ID に依存しない。

追加や更新は利用者が各作者の配布ページから手動で行う。音諳のホームページで配るキャラクターも同じ扱いとする。キャラクターの構成は[既存ファイル仕様](../file-formats.md)に従う。個別パッケージの更新・修復・削除では、声、韻律、プロフィール、画像、複製、退避済みデータに一切触れない。削除済みの初期キャラクターを復活させない。

## 2. 共通規則

- UTF-8、BOM なし、最上位はオブジェクト。コメント、末尾カンマ、重複キーは禁止。キー名と ID は大文字小文字を区別する。オブジェクトの順序、配列内の掲載順に意味はない。
- `formatVersion` は整数の `1`。個別と全部入りで独立して管理する。未対応の形式、定義外のキーや ID、型違い、欠落した必須値は拒否し、既存の導入状態を変更しない。本体用の既存 manifest.json にはこの番号を追加しない。
- バージョンは文字列。アプリと辞書パッケージは `X.Y.Z`、本体は `0-4.X.Y.Z`。各数値は非負の十進整数で、0 以外は先頭ゼロなし。接頭辞 v、開発版の接尾辞は使わない。同一単位・対象環境の中で左から数値比較する。例として 0.10.0 は 0.9.0 より新しい。同じ公開版の内容は固定し、異なる内容の再配布には新しい版を付ける。
- ハッシュ値は SHA-256 の小文字16進64桁。個別の files は展開後の各ファイル、全部入りの packages は採用した個別 ZIP 全体の生バイトを対象とする。テキストの改行なども変換しない。

## 3. 個別パッケージ

[JSON Schema](package.schema.json) ｜ 記入例は下表の ID を参照。

| id | 管理 JSON の配置先 | 管理できる主なファイル |
| --- | --- | --- |
| [manager](examples/packages/manager.json) | `packages/manager.json` | `NesoraVoiceManager.exe`、`README.txt`、`docs/` |
| [voice-maker](examples/packages/voice-maker.json) | `packages/voice-maker.json` | `applications/VoiceMaker/NesoraFuruVoiceMaker.exe` と同階層の `abstract-controls/*.json` |
| [prosody-maker](examples/packages/prosody-maker.json) | `packages/prosody-maker.json` | `applications/ProsodyMaker/NesoraFuruProsodyMaker.exe` |
| [engine](examples/packages/engine/0-4.0.4.0.json) | `packages/engine/<version>.json` | `nesora/<version>/NesoraFuruLib.dll` と同階層の `manifest.json` |
| [dictionary](examples/packages/dictionary/open_jtalk_dic_utf_8-1.11.json) | `packages/dictionary/<dictionaryId>.json` | `dictionaries/<dictionaryId>/` 以下の辞書一式と COPYING |

各部品は管理 JSON の `packages/` を `licenses/` に変え、末尾の `.json` を除いた専用フォルダーにも利用条件を置ける。例は `licenses/engine/0-4.0.4.0/`。各 EXE、本体の2ファイル、辞書一式は該当する配布物に必須。声制作器はその版で出荷する標準定義もすべて含める。

### フィールド

| キー | 型 | 規則 |
| --- | --- | --- |
| formatVersion | 整数 | 必須。1 |
| id | 文字列 | 必須。上の5種類 |
| version | 文字列 | 必須。その単位の配布版。本体では DLL の版と同じ |
| dictionaryId | 文字列 | 辞書だけ必須。他は禁止。データ名と版を含むフォルダー名。例は `open_jtalk_dic_utf_8-1.11` |
| platform | 文字列 | 必須。Windows x64 バイナリは `win-x64`、辞書は `any` |
| requires | オブジェクト | 必須。両制作器は下記の preview を持ち、それ以外は空の `{}` |
| files | 配列 | 必須。1件以上。下記のオブジェクトをファイルごとに1件 |

`files[]` は `path`（ルートからの相対パス）、`size`（0以上の整数、バイト数）、`sha256`（文字列）をすべて持つ。個別 ZIP 内の通常ファイルは管理 JSON 自身と files の全件だけに限定する。管理 JSON 自身を files に含めない。事前に定めた領域の外を指定しても、管理権限は得られない。

### 制作器の試聴条件

両制作器の `requires` は現在、次の形とする。

~~~json
{
  "preview": {
    "engine": {
      "minimumVersion": "0-4.0.4.0",
      "abiVersion": 1,
      "voiceFormatVersion": 2,
      "features": ["ruleProsody", "prosodyJson"]
    },
    "dictionaryId": "open_jtalk_dic_utf_8-1.11"
  }
}
~~~

条件はすべて必須。試聴には同じ1個の本体が最低版以上であり、ABI が一致し、manifest.json の voiceFormatVersions と features に要求した形式と全機能を含む必要がある。辞書は ID が完全に一致するものを使う。声が指定する最低・推奨版の扱いは[声の仕様](../file-formats.md)に従う。個別導入で試聴条件を満たさない場合は不足分を案内し、編集機能は利用できる。全部入りの作成時は両制作器の条件を満たすことを必須とする。

本体では管理 JSON の version、フォルダー名、既存 manifest.json の version、DLL が返す版が一致すること。manifest.json の id は既存の `NesoraFuru`、library は `NesoraFuruLib.dll`。個別管理の id は `engine`。辞書ではデータ版 1.11 と配布版 1.0.0 を区別する。同じ dictionaryId の修正は配布版を上げ、異なる辞書 ID は別に置く。

## 4. 全部入り

[JSON Schema](bundle.schema.json) ｜ [記入例](examples/bundle.json)

| キー | 型 | 規則 |
| --- | --- | --- |
| formatVersion | 整数 | 1 |
| id | 文字列 | `nesora-furu` 固定 |
| version | 文字列 | `YYYY.MM.N`。4桁の年、2桁の月、月ごとに1から始まる連番。例は `2026.12.1` |
| platform | 文字列 | `win-x64` 固定 |
| packages | 配列 | 5種類を各1件ずつ。導入後の本体の共存数には制限を設けない |

全項目必須。各要素は `id`、`version`、`archive`（個別 ZIP のファイル名だけ）、`sha256` を持つ。辞書だけ `dictionaryId` も持つ。同じファイル名を重複させない。各 ZIP のハッシュ、内部の管理 JSON の ID・版・辞書 ID と対象環境、ファイルの内容を照合してから組み合わせる。全部入り固有の bundle.json と初回用の voices/ は最後に加える。

個別更新後は bundle.json の版やハッシュを現状の正解として使わない。全部入りの更新通知だけを理由に、既存の環境へ全部入りを再展開しない。新規導入用の ZIP は空の場所に展開する。

## 5. 配布・更新時の追加検査

JSON Schema は単体の形を検査する。次の検査は配布・更新ツール側で行う。

1. パスは音諳ルートからの相対パスで区切りは `/`。絶対パス、ドライブ指定、空要素、`.`、`..`、末尾の空白やピリオド、Windows 予約名、リンクによる外部参照は禁止。展開前に配置先を確認し、大文字小文字の違いを含む Windows 上の同一パスや、ファイルとディレクトリの衝突を拒否する。管理 JSON の配置と内部値、担当する版・辞書 ID の一致も検査する。
2. アプリは id ごとに1版、辞書は dictionaryId ごとに1版を管理する。本体は版ごとに追加し旧版を維持する。同一版・同一内容は変更しない。同一版で内容が違う場合は更新を止める。
3. 変更・削除できるのは旧管理情報の担当範囲内で、前回配布時のサイズとハッシュに一致するファイルだけ。未管理の既存ファイル、手動で編集・削除した項目との競合は、その単位の自動更新を保留する。利用者が追加したファイルをフォルダーごと消さない。管理 JSON のない旧環境を自動的に管理対象とみなさない。
4. 別の場所で検証し、本体や辞書を使用中のアプリを考慮して交換する。[マネージャーの自己更新](../distribution.md#マネージャーの自己更新)では、更新前の EXE の一時コピーが終了を待って交換する。配布用の管理情報に一時コピーは含めない。成功後にだけ管理情報を確定し、失敗時は元に戻す。更新候補の判定は[オンライン更新確認用の公開手順](../distribution.md#オンライン更新確認用の公開手順)を参照。個別 ZIP の管理情報には更新先 URL を追加しない。

## 6. 記入例と検証

[examples/](examples/) は管理 JSON と本体情報だけを抜き出した例。版は説明用。各 files の値は作業時の手元のファイルから算出した参考値で、bundle.json の ZIP ハッシュは同じ数字を繰り返したダミー値。公開時は正式な配布物からすべて再生成する。

リポジトリ直下で PowerShell 7.7 の `pwsh -File tests/PackageMetadataTests.ps1` を実行すると、記入例と形式違反のテストを確認できる。

## 7. 生成した ZIP の検証

各リポジトリの [生成手順](../../README.md#個別パッケージの生成)で作った個別 ZIP を、マネージャーのリポジトリ直下から次のように検証できる。PowerShell 7.7 で実行する。異なる版の ZIP が残っている場合は、検証対象の版だけを指定する。

~~~powershell
$archives = foreach ($repo in '.', '../NesoraFuru', '../NesoraFuruVoiceMaker', '../NesoraFuruProsodyMaker') {
    Get-ChildItem -File "$repo/out/dist/*.zip"
}
if ($archives.Count -ne 5) { throw '検証対象の個別 ZIP を5個選んでください。' }
./tests/PackageArchives.ps1 -Archive $archives.FullName
~~~

ZIP と同じ場所の `.zip.sha256` および `packages/` を使い、ZIP のハッシュ、管理 JSON の一致とスキーマ、収録ファイルのパス重複・サイズ・ハッシュを検査する。単独の ZIP も `-Archive` にパスを渡して検査できる。

生成処理の回帰テストは `python -X utf8 tests/PackageGenerationTests.py` で実行する。小さなテスト用辞書を一時フォルダーに作り、再生成時の一致、余分なファイルの除外、入力不足や出力先の衝突で前回の成果物が残ることを確認する。本体ソースの場所を変更した場合は末尾にそのパスを指定する。

## 8. Windows 版マネージャーの動作確認

個別 ZIP は形式1の通常ファイルのみを受け付ける。管理 JSON は最大 2 MiB、管理対象は最大 2,048 ファイル、ZIP と展開後の合計はそれぞれ最大 1 GiB。マネージャーは DLL を実行せず、管理情報とファイルの照合、manifest.json の検査を行う。DLL が返す版の確認は配布前の動作試験で行う。

確認後に再検査し、交換する旧ファイルを導入先の一時フォルダーに移動する。管理 JSON は最後に配置する。差し替え中のエラー時は逆順に戻す。復元に失敗した場合は退避先を残して表示する。電源断や強制終了後の自動復旧には対応していない。

テストは一時環境で実施する。通常ビルドにテスト用 EXE は含まれない。BUILD_TESTING=ON の構成で、ビルド先は環境に合わせて指定する。

~~~powershell
cmake --build out/build/x64-release --config Release --target VoiceCatalogTests PackageHarness
ctest --test-dir out/build/x64-release -C Release --output-on-failure
~~~

## 9. ローカルバックアップ（Windows 版）

導入先の `.package-backups/<保存日時と乱数>/` にパッケージ単位で保存する。配布 ZIP や bundle.json には含めない。パッケージ形式の変更はない。

- `package.json` は保存時の管理 JSON の原本。`backup.json` は形式1で、対象スロット、保存理由、原本の SHA-256、各ファイルの実測値を保持する。`backup.sha256` は backup.json の SHA-256。
- 各ファイルは管理対象パスを UTF-8 のバイト順で昇順に並べた 0 始まりの番号で格納する。欠落は同じ位置に null を記録し、番号を詰めない。復元先は原本を配布時と同じ規則で検査して決める。
- 履歴では保存時点の状態を表示する。操作前に対象ファイルを作業場所へ複製して保存時のサイズと SHA-256 を検査する。ハッシュは出所を証明しないため、信頼できるバックアップのみ使う。
- 修復を明示した場合は、導入時と同じ管理内容の個別 ZIP または正常なバックアップから、退避後に変更済みファイルの交換や欠落分の補充ができる。通常の更新時は従来どおり変更・欠落があれば保留する。復元時は古い版も選べる。異なる未管理ファイルを上書きしない。
- 更新・修復・復元・アンインストールは管理中の状態を変更する前にバックアップを作成する。元の管理情報と実ファイルが確認後に変わっていた場合や退避に失敗した場合は処理を止める。差し替えに失敗した場合は変更を逆順に戻す。履歴の保持期限は設けない。
