# 音諳ふる 配布構成と更新単位（第2段階）

初回の対象は Windows x64 の ZIP 版。アプリの実行時配置は現行版に合わせる。[パッケージ管理 JSON 仕様1](packages/README.md)を採用する。各アプリと[本体・辞書用の配布プロジェクト](../doc/build.md)の CMake ターゲット `nesora-package` で個別 ZIP と管理情報を生成できる。全部入りはマネージャーの `nesora-bundle` で作成する。Windows 版マネージャーは[導入状況の確認と個別 ZIP からの更新](../README.md#個別-zip-を導入更新するwindows-x64)に対応する。

## 配布の入口

| 利用場面 | 配布元 | 受け取るもの |
| --- | --- | --- |
| 初めて使う | 音諳のホームページ | 動作確認を済ませた一式を収めた ZIP 1個 |
| アプリを更新する | 各アプリの GitHub Releases | 更新するアプリの ZIP だけ |
| 合成器を追加する | 本体の GitHub Releases | 指定した版の本体 ZIP |
| 辞書だけを導入・更新する | 本体の GitHub Releases | 辞書単体の ZIP |
| キャラクターを追加・更新する | 音諳のホームページや各作者の配布ページ | 利用者が必要なものを手動でダウンロード |

ホームページは全部入りのダウンロードと、同梱版の一覧、各個別配布先へのリンクを掲載する。個別公開が先行しても、検証が済むまで全部入りの内容は変えない。全部入りは、新規の空のフォルダーに展開して使う。既存環境の上書き更新には使わない。

## 展開結果

~~~text
NesoraFuru/
├─ NesoraVoiceManager.exe
├─ applications/
│  ├─ VoiceMaker/
│  │  ├─ NesoraFuruVoiceMaker.exe
│  │  └─ abstract-controls/              付属の編集定義
│  └─ ProsodyMaker/
│     └─ NesoraFuruProsodyMaker.exe
├─ nesora/
│  └─ 0-4.0.4.0/
│     ├─ NesoraFuruLib.dll
│     └─ manifest.json                   本体の互換性情報
├─ dictionaries/
│  └─ open_jtalk_dic_utf_8-1.11/         COPYING を含む
├─ voices/
│  └─ <キャラクター>/
│     ├─ profile.json
│     ├─ resources/
│     └─ voices/<話し方>/
│        ├─ voice.json
│        └─ prosody.json
├─ packages/                             個別パッケージの導入情報
├─ licenses/                             各部品のライセンス・同梱物の表記
├─ docs/                                 操作説明とファイル仕様
├─ README.txt                            最初に読む案内
└─ bundle.json                           初回配布時の組み合わせ
~~~

- 全部入りだけが ZIP 最上位に `NesoraFuru/` を持つ。各個別 ZIP はこの直下を基準にした相対パスで作る。例えば声制作器の ZIP は `applications/VoiceMaker/`、`packages/voice-maker.json`、`licenses/voice-maker/` を含む。ルート名を変更しても二重にネストしない。
- 初回はユーザーが書き込める場所に展開し、ルートのマネージャーを起動する。Windows では現行の `%LOCALAPPDATA%\Nesora\NesoraFuru\location.txt` 形式1を維持する。このファイルは配布に含めない。
- 両制作器は同じルートの本体 DLL と辞書を利用する。制作器の隣に DLL を同梱しない。辞書は両制作器が現在の名前を直接参照しているため、新しい辞書のフォルダー名に切り替えるには制作器側の対応も必要。
- 配布物を作る作業場所と普段使うインストール先を分ける。各リポジトリは自分が担当するファイルだけを空の出力先に並べ、全部入りの作成時は採用済みの個別 ZIP を空のフォルダーに集める。同じファイルを複数の ZIP が持っていたら生成を止める。初回用のキャラクターだけは別途選んで voices/ に加える。

## 個別パッケージと更新範囲

| 単位 | 公開元 | 含めるもの | 更新時の扱い |
| --- | --- | --- | --- |
| マネージャー | [NesoraFuruVoiceManager](https://github.com/MucchoSp/NesoraFuruVoiceManager/releases) | ルートの EXE、初回案内、共通の説明書 | 0.7.0 以降は終了後に自動で交換・再起動 |
| 声制作器 | [NesoraFuruVoiceMaker](https://github.com/MucchoSp/NesoraFuruVoiceMaker/releases) | EXE と標準の編集定義（現状12件） | まとめて更新。自作・改変済みの定義は保持 |
| 韻律制作器 | [NesoraFuruProsodyMaker](https://github.com/MucchoSp/NesoraFuruProsodyMaker/releases) | EXE。初期値はビルド時に埋め込み | 単独で交換。作成済みの prosody.json は対象外 |
| 本体 | [NesoraFuru](https://github.com/MucchoSp/NesoraFuru/releases) | 1版分の DLL とその manifest.json | 版別に追加。旧版は残す。同じ版の内容を差し替えない |
| 辞書 | 本体リポジトリで別ファイルとして配布 | Open JTalk 辞書一式と COPYING | 同一辞書の修正は単独で更新。別の辞書版は互換性を確認して追加 |

キャラクターは上の5種類とは別に扱う。初回用の全部入りにのみ選定したキャラクターを同梱し、その後の導入・更新は利用者が各配布ページから手動で行う。作者や初期同梱の有無で扱いを変えない。キャラクターにはパッケージ管理用の JSON を追加しない。

各個別 ZIP にその部品の導入情報と利用条件を含める。外部アプリ用プラグインは別配布とする。開発用の CLI、テスト、サンプル設定は初回の利用者向け ZIP から外す。

### 配布ファイル名の例

~~~text
NesoraFuru-Full-<配布版>-win-x64.zip
NesoraFuruVoiceManager-<アプリ版>-win-x64.zip
NesoraFuruVoiceMaker-<アプリ版>-win-x64.zip
NesoraFuruProsodyMaker-<アプリ版>-win-x64.zip
NesoraFuru-Engine-0-4.0.4.0-win-x64.zip
NesoraFuru-Dictionary-open_jtalk_dic_utf_8-1.11-<配布版>.zip
~~~

辞書のデータ版（上の例では 1.11）と辞書 ZIP の配布版を分ける。ファイル名は利用者が識別するための表示用とし、更新対象は管理情報で識別する。

## オンライン更新確認用の公開手順

1. 各アプリとマネージャーの `packaging/engine` で `nesora-package` を実行し、配布する版の個別 ZIP と同名の `.zip.sha256` を検証する。
2. 上表の配布元に GitHub Release を作り、生成した2ファイルを名前を変えずに添付する。本体と辞書は同じ Release にも別々の Release にも載せられる。アプリの管理 JSON は ZIP 内に含める。別途更新情報をホストする必要はない。
3. 正式版として公開する。下書き、プレリリース、ソースコードだけの Release、アップロード中・空のファイル、初回用の全部入りは更新候補に含めない。公開テストのためだけに大きな版番号を正式公開しない。
4. 配布版マネージャーの「更新を確認…」で公開版と ZIP 名を確認する。「ZIPを保存…」で取得できること、テスト用の導入先で「導入・更新…」を実行し、表示される版と内容が正しいことを確認する。

マネージャーはボタン操作時に [GitHub REST API のリリース一覧](https://docs.github.com/en/rest/releases/releases#list-releases) を読み取る。各リポジトリで最大5ページ、1ページ100件、1応答8 MiB までとする。上限に達して全件を確認できない場合、アクセス制限や通信エラー時は該当するリポジトリを「確認失敗」とし、他の取得結果は残す。

一覧では ZIP 名から対象と版を仮判定し、リリースタグや掲載順に依存せず各版の数値を比較する。本体は 0-4 系の最大の導入版と比較する。辞書は導入先で扱う dictionaryId ごとに配布版を比較する。照合ファイルの掲載有無は表示用で、この時点では ZIP の内容もハッシュも未検証。実際の導入処理では改めて ZIP 内の管理情報と対象ファイルを検証する。

### オンライン取得と適用

マネージャー 0.6.0 以降の「導入・更新…」「ZIPを保存…」では、同じ正式 Release にある個別 ZIP と照合ファイルを組で取得する。照合ファイルは生成ツールが出力する小文字の SHA-256、空白2個、正確な ZIP 名の1行とする。ZIP は 1 GiB 以下、照合ファイルは 4 KiB 以下。片方でも欠けている場合は取得できない。

- 配布元は上表のリポジトリに固定する。リリース一覧で取得した添付ファイル ID を使い、[GitHub のリリースアセット取得 API](https://docs.github.com/en/rest/releases/assets#get-a-release-asset) に HTTPS でアクセスする。自動転送を無効化し、転送先は HTTPS の `release-assets.githubusercontent.com` と `objects.githubusercontent.com` に限定する。パッケージやリリース本文に含まれる URL は使用しない。
- ダウンロード時に公開サイズを検査し、GitHub の digest がある場合はファイルごとに照合する。照合ファイルの ZIP 名と SHA-256 を確認し、個別 ZIP と同じ検査に加えて管理 JSON の対象・版が選択行と一致することを確認する。照合は配布元の電子署名ではない。
- 「導入・更新…」では確認画面で実行を選んだ後に、ローカル ZIP と共通の適用処理を使う。管理中の版の更新前にはバックアップを保存する。本体は別版を追加し、既定版は変えない。起動中のマネージャーは「更新して再起動」で自己更新する。
- 「ZIPを保存…」は導入先を変更せずに検証した2ファイルを保存する。同名ファイルがあれば停止する。公開前のテストは CTest の `OnlineUpdateCheck` で行える。ローカルの模擬応答を使うため、公開や API トークンは不要。

### マネージャーの自己更新

Windows x64 版 0.7.0 以降が対象。管理中のマネージャーを新しい版に更新するときだけ、オンラインとローカル ZIP の両経路で共通の処理を使う。更新専用の常駐アプリや追加の配布ファイルは不要。

1. 「更新して再起動」を選ぶと、現在の EXE のコピーを導入先で一時起動する。コピーは元のプロセスと配置場所を確認し、検証済み ZIP の SHA-256 と管理情報、変更予定を再検査する。準備が整うまでは元のマネージャーを終了しない。
2. コピーは元のプロセスが終了するまで最大 30 秒待つ。終了を確認できなければ差し替えない。終了後に導入先をロックし、確認時から変更がないことを確かめ、通常の更新と同じバックアップ・差し替え処理を行う。
3. 新しい EXE の起動に失敗したり、初期化完了の通知前にプロセスが終了したりした場合は、差し替えを取り消して元の EXE の再起動を試みる。起動確認を 30 秒待ってもプロセスが生きている場合は強制終了や巻き戻しをしない。正常時は再起動したマネージャーが更新用コピーの終了を確認して削除する。

公開前は CTest の `ManagerSelfUpdate` で、独立したテスト用フォルダー内での終了待ち、再起動、変更検出、起動失敗時の復旧を検証できる。公開するバージョン同士でも、再起動と一時ファイルの削除を確認する。

## バージョンと管理情報

| ファイル | 記録すること | いつ変わるか |
| --- | --- | --- |
| `bundle.json` | 全部入りの配布版、対象OSとCPU、採用した個別パッケージの ID・版・配布ファイル名・SHA-256 | 全部入りを作り直した時だけ。個別更新後も初回構成の記録として保持 |
| `packages/<単位>.json` | そのパッケージの ID、配布版、対象環境、依存条件、配布ファイルの相対パスと元の SHA-256 | 個別導入・更新に成功した時。現在の状態はこちらとファイル実体を照合 |
| `nesora/<本体の版>/manifest.json` | 本体の版、ABI、対応する声形式、機能、ライブラリ名 | DLL と対で固定。現行の読み込み判定を維持 |
| `profile.json`、`voice.json`、`prosody.json` | 作者の情報、表示用の版、形式番号、内容 | 制作者が保存した時。更新の新旧判定には使用しない |

個別パッケージは各リポジトリで独立して版を管理する。全部入りの版は年月と月内の連番で表す。版の書式、管理 JSON の配置、ファイルごとの管理範囲は[パッケージ管理 JSON 仕様1](packages/README.md)を参照。

## 互換性とデータ保護

1. 両制作器の現行の試聴要件は、本体 0-4.0.4.0 以降の対応版、ABI 1、声形式2と独自韻律への対応、Open JTalk 辞書 1.11。声の最低対応版を満たす候補から、声の推奨版、導入先の既定版、残りの新しい版の順に試す。利用者の設定 `settings/engines.json` は初回配布にも更新にも含めない。マネージャーの一覧・編集機能は試聴用 DLL や辞書を必要としない。
2. 個別更新は、そのパッケージが配布したファイルだけを対象にする。同じフォルダーにある利用者の追加ファイルを削除しない。前回の配布時と内容が異なるもの、管理情報のない既存ファイルは自動で置き換えない。
3. voices/ と退避済みデータは更新・修復・削除の対象外。初回同梱のキャラクターについても更新確認や自動復元をしない。
4. 更新時は別の作業場所で対象・依存関係・配布内容を確認し、差し替え失敗時は更新前に戻す。自己更新では起動中のマネージャーの終了後に差し替える。オンライン更新の配布元は上表のリポジトリに限定し、個別 ZIP は利用者が選択する。

導入後に作成される [`.package-backups/` の履歴](packages/README.md#9-ローカルバックアップwindows-版)はローカル専用とし、配布物に含めない。

## 全部入りの生成手順

1. 各アプリとマネージャーの `packaging/engine` の `nesora-package` で個別 ZIP と同名の `.sha256` を作る。公開済みの個別 ZIP と対応するチェックサムを使うこともできる。
2. [作成用設定](../packaging/bundle-inputs.json)で `version` を `YYYY.MM.連番` にし、`archives` に採用する ZIP を5個指定する。各パスの基準はマネージャーのリポジトリ直下。配布済みの版の内容を変える場合は新しい版にする。
3. `characters` に同梱するキャラクターを列挙する。`folder` は入力用 voices 直下の名前、`styles` はその中の voices 直下の話し方フォルダー名の配列、`documents` はキャラクター内の README、LICENSE、COPYING などの相対パスの配列。選んだ全話し方に voice.json と prosody.json が必要。プロフィールで既定に指定した話し方も選ぶ。画像は profile.json の resources が参照する PNG・JPEG を収録する。現在の選定は動作確認用。公開前に正式な入力元に切り替える。
4. マネージャーのリポジトリ直下で、Python 3.9 以降の標準ライブラリで実行する。下記は入力先の例。

~~~powershell
python -I -X utf8 packaging/build_bundle.py --voices "D:/Nesora/NesoraFuru/voices"
Test-Json -LiteralPath out/bundle/bundle.json -SchemaFile docs/packages/bundle.schema.json
~~~

同じ処理を CMake から実行するには、構成時に `-DNESORA_BUNDLE_VOICES:PATH=<voicesフォルダー>` を指定し、`cmake --build <ビルド先> --config Release --target nesora-bundle` を実行する。個別 ZIP を再ビルドしない。通常ビルドで意図せず作業中のキャラクターを収集しないよう、全部入りの生成は専用ターゲットに分けている。

| Python 引数 | CMake 設定 | 用途 |
| --- | --- | --- |
| `--voices` | `NESORA_BUNDLE_VOICES` | キャラクター入力元。環境変数 NESORA_BUNDLE_VOICES でも指定できる |
| `--inputs` | `NESORA_BUNDLE_INPUTS` | 公開用などの別の設定ファイルを選ぶ |
| `--archives` | `NESORA_BUNDLE_ARCHIVES` | 選定した ZIP とチェックサムを1か所に集めた場合の入力先。設定ファイル内の ZIP ファイル名で検索する |
| `--output` | `NESORA_BUNDLE_DIR` | 出力先。既定は out/bundle |

出力は `NesoraFuru-Full-<版>-win-x64.zip`、その `.sha256`、`bundle.json`。入力 ZIP 自体は同梱せず、中身を `NesoraFuru/` 以下にまとめる。作成用の設定ファイルは配布に含めない。チェックサムや互換性の不一致、収録パスの衝突、必要な声や画像の欠落などがあれば生成を止める。公開前には [個別 ZIP の仕様検証](packages/README.md#7-生成した-zip-の検証)と展開後の動作確認も行う。

## 初回配布の確認事項

- 配布対象だけを明示して収集する。MMDAgent、旧版 DLL、プラグイン用の直下 DLL、開発メモ、バックアップ、削除済みデータ、編集中のプリセット、仮画像は入れない。素材・辞書・ライブラリごとに同梱する説明と利用条件を確認する。
- 初回同梱するキャラクターと話し方は公開時に決定する。仮の収録一覧と素材は公開前に見直す。
- 空の環境で、全部入りだけを展開した場合と、同じ個別パッケージを組み合わせた場合の配布ファイルが一致することを確認する。全部入り固有の bundle.json と初回用の voices/ を除く。
- その環境でマネージャー起動、声の一覧、両制作器での試聴、保存・再起動を確認する。既存の声、独自の編集定義、削除済みの項目がアプリ更新後も保持されることを確認する。
