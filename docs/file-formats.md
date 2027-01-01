# 音諳ふるの配布ファイル仕様

本体 0-4.0.4.0 と対応する制作器で使用する形式。JSON は UTF-8 で保存します。キーの大小文字は区別します。

| 配置（キャラクターフォルダーからの相対パス） | formatVersion | 保存するアプリ |
| --- | --- | --- |
| `profile.json` | 1 | ボイスマネージャー |
| `voices/<話し方>/voice.json` | 2 | 声制作器 |
| `voices/<話し方>/prosody.json` | 1 | 韻律制作器 |

キャラクターは本体の `voices/<キャラクター>/` に置きます。キャラクター名や話し方の表示名を変えてもフォルダー名や ID は変わりません。マネージャーでの新規作成時にはキャラクターの ID をフォルダー名に使い、`voices/default/` に最初の話し方を作ります。従来のキャラクター直下の声もマネージャーから開けます。

各ファイルの `formatVersion` は独立した整数です。未対応の形式は編集・上書きできません。声とキャラクターの `version` は作者が自由に決める文字列で、保存しても自動では上がりません。新規 ID は UUID v4 のハイフンを除いた小文字の16進数32桁です。既存の ID は文字列として保持します。新しい話し方には声制作器の「名前を付けて保存」で新規フォルダーを指定してください。

## キャラクターと話し方の利用規約（任意）

`profile.json` の最上位にキャラクター共通の規約、`voice.json` の最上位にその話し方の個別規約を設定できます。どちらも同じ形式です。規約を設定しない場合は `license` を省略できます。従来の形式番号のまま使えます。

```json
{
  "license": {
    "name": "サンプル 利用規約",
    "version": "第1版",
    "file": "TERMS-OF-USE.txt",
    "url": "https://example.org/terms"
  }
}
```

各項目は任意の1行の文字列です。例は既存 JSON に追加する部分だけを示しています。

| キー | 値と扱い |
| --- | --- |
| `name` | 規約の名称 |
| `version` | 規約の版。キャラクターや声の版とは独立して自由に記入 |
| `file` | 指定した JSON と同じフォルダーに置く規約ファイルの名前。UTF-8 の .txt、.md、または拡張子のない README・LICENSE・COPYING。フォルダー名や絶対パスは指定不可 |
| `url` | 規約を掲載したページの HTTP または HTTPS の URL。保存時に通信はしません |

共通規約と個別規約で同じファイル名を指定しても、基準はそれぞれの JSON の場所です。従来の直下形式で両方の JSON が同じ場所にあるときは、内容が異なる文書に別のファイル名を付けます。個別規約は対象と変更箇所を明記し、共通条件も確認してください。規約の有無や ID から利用の可否は判定しません。

共通規約はマネージャーのキャラクター作成・編集画面の「利用規約」、個別規約は声制作器の「基本情報」で編集します。ファイルは別途用意します。規約ファイルを作成する前にも情報を保存できます。欄を空にすると対応する情報を解除できます。規約ファイルの削除や、適用される条件の解除は行いません。

## キャラクターの複製と削除

「キャラクターを複製」は、保存済みのキャラクターフォルダー全体をコピーし、キャラクターと各話し方に新しい ID を発行します。複製元で既定だった話し方の新しい ID を defaultVoiceId に設定します。派生元には元のキャラクターと声の名前を記録し、ID を一意に特定できる場合は ID も記録します。

元のキャラクター名と一致する声の名前は新しい名前に合わせます。個別の声名、話し方の表示名、バージョン、読み、試聴文、作者、著作権表記は引き継ぎます。画像や韻律、その他の同梱ファイルも独立したコピーになります。リンクや読み込めない声がある場合は複製を中止します。

「キャラクターを削除」を確定すると、本体直下の `.deleted-characters/<退避ID>/files/` にキャラクターフォルダー全体を移動します。手動で戻す場合は同じ退避IDの `restore.json` にある `originalFolder` を確認してください。本体フォルダーからの相対パスです。戻し先が存在しないことを確認し、files フォルダーを元の場所に元のフォルダー名で移動して、マネージャーの「再読み込み」を押します。

## 話し方の追加と削除

マネージャーの「新規作成」と「複製」では、新しい声の ID をフォルダー名に使い、入力した表示名を styleName に保存します。複製の対象は保存済みの voice.json と prosody.json、および声の `license.file` に指定した同じフォルダー内の規約ファイル（存在する場合）です。韻律がない場合は初期値を使います。話し方を追加しても既定は変わりません。

声制作器で別のフォルダーに「名前を付けて保存」すると、編集中の規約情報が声に引き継がれます。規約本文はコピーしないため、保存先の文書と適用範囲を確認してください。

削除を確定すると、本体直下の `.deleted-styles/<退避ID>/files/` に話し方フォルダーの内容を移動します。キャラクター直下にある従来形式では、voice.json と存在する場合の prosody.json だけを移動します。確認画面で既定の変更が必要なときは、代わりの話し方を選びます。

手動で戻すには、同じ退避IDの `restore.json` にある `originalFolder` を本体フォルダーからの相対パスとして確認します。その場所に同名のファイルがないことを確認して files の中身を戻し、マネージャーで「再読み込み」を押します。以前の既定に戻す場合は「キャラクターを編集」から指定してください。

## キャラクター（profile.json）

新規作成では名前を入力します。ID、形式番号、最初の声への参照はマネージャーが設定します。

| キー | 値と扱い |
| --- | --- |
| `ID`, `name`, `version` | キャラクター固有の ID、表示名、配布版。新規の版は 1.0.0 |
| `reading`, `author`, `description`, `copyright` | 読み、作者、説明、著作権表記。空欄可 |
| `defaultVoiceId` | このキャラクターに属する声の ID。指定した声を先頭に表示。未設定・不一致なら default フォルダーを優先 |
| `parentCharacterId`, `parentCharacterName` | 任意の派生元。ID が分からない場合は名前だけでも可 |
| `profile.age` | 任意の 0 以上の整数 |
| `profile.color.primary`, `secondary`, `accent` | color 内の任意の色。各値は #RRGGBB |
| `resources.icon`, `resources.character` | アイコンと立ち絵。キャラクター内の相対パス。未指定時は画像なし |

画像選択時は PNG または JPEG を保存時に resources へコピーします。「解除」は参照だけを外します。キャラクターの編集では声と韻律を書き換えません。形式番号のないプロフィールは保存時に移行します。プロフィールがない従来の声にも追加できます。ID のない声は声制作器で保存してから既定に指定してください。

## 声（voice.json）

配布時は上表の形式番号、`ID`、`name`、`styleName`、`version`、および合成用の `f0`、`fricative`、`formants`、`consonants` を含めます。配布用のひな形はボイスマネージャーの resources/templates/NesoraFuru.json にあります。音声合成ライブラリのサンプルは、アプリで使用する表示名・試聴文・推奨本体などの管理項目を省いています。

| キー | 値と扱い |
| --- | --- |
| `name`, `styleName` | 声の名前と話し方の表示名。表示名がないときはフォルダー名を利用。制作器では default は「通常」 |
| `author`, `copyright`, `description` | 作者、著作権表記、声の説明 |
| `parentVoiceId`, `parentVoiceName` | 派生元の声。別フォルダーへの新規保存では元の ID を記録 |
| `engine.recommendedVersion`, `engine.minimumVersion` | 推奨本体と最低対応本体。例は 0-4.0.4.0。制作器は最低版を満たす対応 DLL から声の推奨版、マネージャーの既定版、残りの新しい版の順に試す |
| `sampleText.text`, `sampleText.aques` | 通常文と AquesTalk 記法の試聴文。どちらも任意 |
| `f0`, `matchVoiceF0`, `intonationScale` | 基本周波数（Hz）、平均音程を声に合わせるか（既定 false）、抑揚倍率（既定 1） |
| `fricative`, `fricativeResponse` | 摩擦音の強さと任意のフィルター設定。lowPass と highPass の各設定は hz と q |
| `formants` | u, i, A, a, m, n ごとに frequency, intensity, width の数値を持つ点の配列 |
| `consonants` | 子音別の volumes, fricatives, frequencies, vowelVectors。時刻 time は秒、負値は終端基準。各点に value または3要素の vector を指定 |
| `harmonics`, `phonation` | 任意の倍音・発声設定。intensities は数値配列。jitter, shimmer などは数値 |

### 旧キーの読み替え

形式 1 と形式番号なしの声も読み込めます。読み込みだけではファイルを変更しません。新旧のキーが両方ある場合は現行キーを優先します。

| 旧キー | 保存時のキー |
| --- | --- |
| parent | author |
| parentVoice | parentVoiceName |
| parentNesora, parent_Nesora | parentCharacterName |
| intencity | intensity |
| vowelVetors, frequencys | vowelVectors, frequencies |
| intensitys, intencitys | intensities |
| evenIntencity, oddIntencity | evenIntensity, oddIntensity |
| simmer, creakProsobability, creakIntencity | shimmer, creakProbability, creakIntensity |
| lowpass | lowPass |

## 韻律（prosody.json）

`type` は文字列 `rule`、`formatVersion` は整数 1 です。旧指定の `version` が整数 1 の場合と未指定の場合も読み込めます。形式番号の片方でも未対応なら読み込みを中止します。音諳のルール設定専用で、発話ごとの解析結果とは別のファイルです。

| グループ | 項目数 | 内容 |
| --- | ---: | --- |
| duration | 54 | 無音・休止・長音や音素ごとの長さ（ms）、句末や文末の伸縮倍率など |
| pitch | 11 | 基準音程（Hz）、高低・下降・文末補正（半音）、時間による下降量（半音/秒）など |
| microprosody | 41 | 強さ、減衰・先行時間（ms）、子音による補正 onsetSt と局所補正 localSt（半音） |

制作器が声と同じフォルダーの韻律を選んで本体へ渡します。ファイルがない場合や項目を省略した場合は本体の初期値を使います。本体 0-4.0.6.0 以降の DLL は隣接ファイルを自動で読み込みません。未知のパラメーターは読み込みエラーです。全106項目のキーと初期値は本体の prosody.json と韻律制作器の data/defaults.json にあります。配布時には韻律制作器の「全パラメーターを展開して保存」で現在の値を明示できます。
