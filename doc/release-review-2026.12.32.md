# 全部入り 2026.12.32 の公開前確認例

**2026年12月30日・Windows x64・正式公開は保留。** [チェックリスト](release-checklist.md)を作成する際に、手元の仮キャラクター入り候補を照合した記録。公開版の承認やリリース済みの履歴には使わない。

## 今回照合したファイル

| ZIP | SHA-256 |
| --- | --- |
| NesoraFuruVoiceManager-0.22.0-win-x64.zip | 0aea4759df72b01180e4500329b03508903380caaebf0cacfce0f571624964bf |
| NesoraFuruVoiceMaker-0.15.0-win-x64.zip | 0958dcfaf484ca7d25ca1d54ee75c8ff96d1ede336c08d646ae989bf93e7e7ae |
| NesoraFuruProsodyMaker-0.15.0-win-x64.zip | af4ba8abf06295747666d1a3c70130a526cdeee9e3af9908baa9d1773338d241 |
| NesoraFuru-Engine-0-4.0.6.0-win-x64.zip | 2e956351ca15702588956a6fbffd6e368ccfc757c7d8d4298ad4ed508956221d |
| NesoraFuru-Dictionary-open_jtalk_dic_utf_8-1.11-1.0.2.zip | bbf9012db14cd3ec970e1835abab41a51d9c2f84a564d9eb748cfe7a86211147 |
| NesoraFuru-Full-2026.12.32-win-x64.zip | 00936c017f40619f13317d617424ea9422d62fb1861cda7920e10ffcdea2b940 |

## 今回確認した範囲

| 項目 | 結果 |
| --- | --- |
| 1a の版と履歴 | `release_notes.py --check` で6件の設定元と更新履歴が一致。すべて未公開 |
| 3a 個別版 | `PackageArchives.ps1` で5本の ZIP、照合ファイル、内外の管理 JSON、サイズとハッシュが一致 |
| 3b 全部入り | `bundle.json` がスキーマに適合。`PolicyArchives.py --voices` で個別版の合計112項目、全部入り137項目、うち仮キャラクター21ファイルを照合。画像2点は付加情報を取り除いた配布用の内容と一致 |
| 3d・5c の文書 | `ManualCheck.py` で初回案内とホームページ用原稿、マネージャー個別版・全部入りの文書構成を確認。公開サイトの実機確認は未実施 |
| 5a のローカル準備 | `github_releases.py --check` で5部品の原稿と添付物が一致。GitHub の下書き作成やアップロードは未実施 |

## 公開までに残る確認

- [ ] **1b・1c**　3アプリの作業ツリーに未コミットの変更がある。配布するソースと共通コードのコミット、ビルド条件を確定し、最終 ZIP で再検査する。
- [ ] **2a・2b**　[利用規約とガイドライン](nesora-license-review.md)の公開文面を確定する。対象ライブラリと[第三者表記](third-party-license-final.md)を最終構成で照合する。
- [ ] **2c・2d**　[プライバシーポリシー案](PRIVACY-POLICY.txt)の適用開始日と非公開の問い合わせ先を決める。[窓口の運用](support-operations.md)と、各アプリの既定ブランチでの報告フォームを確認する。
- [ ] **2e・3c・3d・4e**　現在は仮の3人・6話し方。[仮データの確認記録](character-review.md)にある標準ひな形との声 ID 重複、共通文で一致する音声、派生元の表記、未設定の利用条件を正式素材で再確認する。原稿・試験の対象も正式データに合わせる。
- [ ] **4a～4d・4f**　開発環境のない Windows でランタイムの要否、初回起動、試聴、WAV 保存、旧版からの更新・復旧を最終候補で確認する。[以前の WAV 保存試験](wav-export-investigation.md)は別の版での結果。
- [ ] **4g**　[前回の終了試験](privacy-review.md)では処理中の終了9通りを確認済み。韻律制作器で子プロセスが動き始める直前に親を強制終了すると子が残る件は別条件。再検証し、修正または残る影響と回避策を記録する。
- [ ] **5・6**　公式サイトの配布ページ・取扱説明書・各窓口、Release の最終原稿と公開設定を確認する。正式な版・ハッシュで公開可否を改めて判断する。

公開していないため、7 の実際の配布先からの取得と更新確認は未実施。正式候補に差し替えたら、この記録と区別して[原本](release-checklist.md)から新しい確認票を作る。
