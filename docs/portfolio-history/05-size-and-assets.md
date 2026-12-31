# 05. サイズ・アセット容量の推移（git 実測）

作成日: 2026-12-21 / 対象: master 623 コミット（2026-01-09 〜 2026-12-20、先頭 `9c9bba4`）
担当テーマ: 配布サイズ・アセット容量・データ・VRAM/メモリ・リポジトリ容量の完全な推移。
DB の仕組み（SQLite → リンクグラフ）の中身は別担当のため、ここでは「サイズの推移」だけを扱う。

## 0. 読み方

| 印 | 意味 |
|---|---|
| 【実測】 | この調査で `git ls-tree` / `git cat-file` / `git diff-tree` / PNG・GLB のヘッダ読み取りから直接得た値 |
| 【記載】 | コミット本文・README・docs・コード中のコメントに書かれていた値（当時の計測や宣言） |
| 【概算】 | 実測ではない見積もり、または前提を置いた見積もり（前提を併記） |
| 【計算】 | 【実測】どうしから式で求めた値（式を併記） |
| 記録なし | どこにも数値が残っていない。推測では埋めていない |

- 単位: **MB = 10^6 バイト**、**MiB = 2^20 バイト**。表の「MB」はすべて 10^6。GB も 10^9。MiB を使うのは、コードが `128u * 1024 * 1024` のように MiB で書かれている箇所と、GiB でコミット本文が語っている箇所だけ（その旨を明記）。
- 「LFS 実体」: Git LFS の pointer ファイル（約 130 バイト）ではなく、pointer に書かれた `size` を使った実サイズ。
- 日付はコミッター日付の年月日部分（本線の並びに合わせて単調になるよう補正。1.1 の 5）。年は 2026。

## 1. 集計方法

### 1.1 手順

1. 全 623 コミットについて `git -c core.quotepath=false ls-tree -r -l --full-tree <commit>` を実行（blob 名・サイズ）。
2. blob サイズが 300 バイト以下のものは `git cat-file --batch` で中身を読み、`version https://git-lfs.github.com/spec/v1` で始まる LFS pointer なら、`size` 行の値に置き換える。全履歴で LFS pointer は **13 個**だった（5 節）。
3. パスを次の区分に分けて合計する（CSV の列名と対応）。

| 区分（CSV 列） | 含むパス |
|---|---|
| `assets_B` | `Assets/` 配下のうち `Assets/data/` 以外（テクスチャ・モデル・音・フォント・シェーダー・動画） |
| `data_B` | `Assets/data/`（旧 SQLite・リンクグラフ・`content_filter.tsv`） |
| `legacy_asset_B` | 旧配置の素材 `sounds/` `models/` `shaders/`（2026-03-15 に `Assets/` へ移すまでルート直下にあった） |
| `src_resources_data_B` | `src/resources/` のうち .cpp/.h 以外（実行時に読まれない画像・フォント。6・9 節） |
| `libs_B` / `thirdparty_B` | `libs/` / `src/thirdparty/`（SQLite 本体 `sqlite3.c` など） |
| `src_B` / `docs_B` / `promo_B` / `other_B` | `src/`（上記を除く）/ `docs/` / `promo/` / それ以外 |
| `ext_*_B` | `assets_B`＋`legacy_asset_B`＋`src_resources_data_B` を拡張子の種類別に分けたもの（png / jpg / model=glb・stl・fbx / audio=mp3・wav / font=ttf・otf / video=mp4 / other） |
| `ship_assets_plus_data_B` | `assets_B` ＋ `data_B`。**配布ビルドへコピーされるデータ**の近似（6 節で根拠） |

4. 「日次」はその日の最後の **first-parent コミット**（master 本線 530 件）の木。側枝 93 コミットは本線にマージされた形で反映される。確認として、側枝コミットの親との差が ±3MB を超えるものは 0 件、マージコミットが first-parent との差で ±1MB を超えるものも 0 件だった【実測】。
5. 日付: 本線のコミッター日付を使い、順序の乱れは前日の値に丸めた。author date が本線の並びと合わない 3 件（`f3c935d` と `a69d6c4` は author が 01-10 で committer が 06 月、`3956187` は author 09-02 で本線上は 09-06 の並び）があるため。
6. 「大きく動いた日」は、本線で隣り合うコミットの総量差が **±5MB 以上** のものを機械抽出（27 件、3 節）。ファイル別の増減は `git diff-tree -r -M -l0 --raw <親> <子>` で出し、サイズは ls-tree の値（`git cat-file -s` と同じ。LFS は実体サイズ）を使った。
7. 集計スクリプトは一時置き場にある（`C:/Users/aptma/AppData/Local/Temp/claude/s/083834434447/scratchpad/` の `scan.py` `lib.py` `daily.py` `detail.py` など。再現は上記コマンドで足りる）。集計結果の生データは `docs/portfolio-history/data/size_daily.csv`（142 日 × 24 列、単位はバイト）。

### 1.2 既存文書 `docs/portfolio-improvement-history.md` との定義の違い

既存文書の「Assets 容量」は LFS pointer の大きさで測っており、**Assets 配下の LFS 実体（STL）を含まず、`content_filter.tsv`（0.5MB）を含む**。このため 2026-03 〜 10 月の値が 15.7 〜 23.9MB 小さい。本書は LFS 実体込み・`Assets/data` 除きで揃えた。

| 日付 | 既存文書の Assets | 本書の `assets_B`（LFS 実体込み） | 差の理由 |
|---|---|---|---|
| 2026-03-31 | 88.9 | 104.6 | `Assets/models/…globe_3D_render.stl` 15.63（LFS） |
| 2026-10-27 | 192.1 | 216.0 | STL 3 本 23.9（15.63 + 6.71 + 1.56、LFS） |
| 2026-11-06 | 122.9 | 122.4 | tsv 0.5 を含むかどうか |
| 2026-12-20 | 103.2 | 102.7 | 同上 |
（単位 MB【実測】。既存文書の他の値は本書と一致する）

## 2. 全期間の推移

### 2.1 局面ごとの要約

| 期間 | 全体（MB） | 何が起きたか |
|---|---|---|
| 01-09〜01-27 | 51.2 | 初回。libs 19.5（assimp 12.2 + Effekseer 7.3）、`src/thirdparty/sqlite3` 9.7、`sounds/` 13.8、`src/resources` 7.5、コード 0.35 |
| 01-28 | 174.1 | 高ポリ地球儀 STL **122.5MB を LFS で追加**（`d9ad27b`） |
| 02-12〜03-14 | 199〜178 | `runtime_skybox` 150 枚（24.2）追加・全削除・再追加の往復 |
| 03-15 | 105.4 | STL を 15.6MB に再書き出し（−122.5 + 15.6）。素材を `Assets/` へ移動（`06f0d39`） |
| 03-16〜04-14 | 112〜213 | kenney 4,626 ファイル出し入れ、地形マテリアル 16 枚 52.3、クラブ画像 9 枚 14.8、地球儀 GLB 16.8 |
| 05-15〜07-01 | 206 前後 | ほぼ一定（GolfCart −5.4 のみ） |
| 07-09 | 2,564.4 | **旧 DB（3 分割・LFS）+2,358.1**（`6ee5f1a`） |
| 08-19〜09-15 | 2,582〜2,859 | フォント +17.0、DB 再生成 +242.2、ロボット +10.0、地球儀 STL +8.3、地形 UI アイコン +15.4。**ピーク 2,858.8MB（09-15）** |
| 11-04 | 2,756.4 | 未使用整理（`d397881`）−102.4 |
| 11-07 | 340.3 | **DB 撤去 −2,483.4**、同日 docs の図・Steam 素材 +71.4（`3366763` ほか） |
| 11-12 | 315.2 | 軽量化（`550f4aa`）−25.7 |
| 11-13〜12-20 | 437〜455 | プロモ動画 +121.5（配布外）、タイトル用 GLB +5.5、プロモ画像 +11.3 |

### 2.2 週次（月〜日の最終コミット時点の木、単位 MB）【実測】

「旧配置の素材」は `legacy_asset_B` + `src_resources_data_B`。日次は CSV（142 行）を参照。


| 週(月〜日)の最終日 | 最終コミット | ファイル数 | 全体 | うち LFS 実体 | Assets(data除く) | Assets/data | 旧配置の素材※1 | libs+thirdparty | docs | promo | 配布データ(Assets+data) |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 2026-01-11 | `720dcd6` | 228 | 51.2 | 0.0 | 0.0 | 0.0 | 21.6 | 29.1 | 0.0 | 0.0 | 0.0 |
| 2026-01-17 | `396e5c8` | 232 | 51.2 | 0.0 | 0.0 | 0.0 | 21.6 | 29.1 | 0.0 | 0.0 | 0.0 |
| 2026-01-22 | `eaaf5d9` | 234 | 51.3 | 0.0 | 0.0 | 0.0 | 21.6 | 29.1 | 0.0 | 0.0 | 0.0 |
| 2026-01-29 | `da82258` | 251 | 174.1 | 122.5 | 0.0 | 0.0 | 144.2 | 29.2 | 0.0 | 0.0 | 0.0 |
| 2026-02-07 | `7a6c18a` | 253 | 174.1 | 122.5 | 0.0 | 0.0 | 144.2 | 29.2 | 0.0 | 0.0 | 0.0 |
| 2026-02-14 | `8842797` | 411 | 199.2 | 122.5 | 24.2 | 0.0 | 145.2 | 29.2 | 0.0 | 0.0 | 24.2 |
| 2026-02-22 | `51f0e39` | 413 | 199.3 | 122.5 | 24.2 | 0.0 | 145.2 | 29.2 | 0.0 | 0.0 | 24.2 |
| 2026-03-01 | `6ce4bff` | 436 | 199.9 | 122.5 | 24.2 | 0.0 | 145.7 | 29.2 | 0.0 | 0.0 | 24.2 |
| 2026-03-08 | `83d957e` | 288 | 176.4 | 122.5 | 0.0 | 0.0 | 146.3 | 29.2 | 0.0 | 0.0 | 0.0 |
| 2026-03-15 | `747c9a2` | 350 | 105.4 | 15.6 | 50.0 | 0.0 | 25.3 | 29.2 | 0.0 | 0.0 | 50.0 |
| 2026-03-22 | `967ca8f` | 5,254 | 118.0 | 15.6 | 61.8 | 0.0 | 25.3 | 29.2 | 0.0 | 0.0 | 61.8 |
| 2026-03-28 | `2a2ac79` | 5,418 | 160.8 | 15.6 | 104.6 | 0.0 | 25.3 | 29.2 | 0.0 | 0.0 | 104.6 |
| 2026-04-05 | `6cd4387` | 5,434 | 213.1 | 15.6 | 156.9 | 0.0 | 25.3 | 29.2 | 0.0 | 0.0 | 156.9 |
| 2026-04-12 | `51d67f4` | 5,414 | 203.0 | 15.6 | 156.9 | 0.0 | 15.1 | 29.2 | 0.0 | 0.0 | 156.9 |
| 2026-04-17 | `8777803` | 1,579 | 210.8 | 15.6 | 169.6 | 0.0 | 10.2 | 29.2 | 0.0 | 0.0 | 169.6 |
| 2026-04-26 | `190b898` | 1,579 | 210.8 | 15.6 | 169.6 | 0.0 | 10.2 | 29.2 | 0.0 | 0.0 | 169.6 |
| 2026-05-03 | `0ef209d` | 1,580 | 211.6 | 15.6 | 170.4 | 0.0 | 10.2 | 29.2 | 0.0 | 0.0 | 170.4 |
| 2026-05-10 | `817cec1` | 1,580 | 211.6 | 15.6 | 170.4 | 0.0 | 10.2 | 29.2 | 0.0 | 0.0 | 170.4 |
| 2026-05-17 | `c8a4ac9` | 1,580 | 206.2 | 15.6 | 165.0 | 0.0 | 10.2 | 29.2 | 0.0 | 0.0 | 165.0 |
| 2026-05-24 | `a0dcb2a` | 1,582 | 206.8 | 15.6 | 165.6 | 0.0 | 10.2 | 29.2 | 0.0 | 0.0 | 165.6 |
| 2026-05-31 | `834b2d3` | 1,570 | 206.0 | 15.6 | 165.6 | 0.0 | 10.2 | 29.2 | 0.0 | 0.0 | 165.6 |
| 2026-06-07 | `09470dd` | 1,573 | 206.0 | 15.6 | 165.6 | 0.0 | 10.2 | 29.2 | 0.0 | 0.0 | 165.6 |
| 2026-06-12 | `e9862f2` | 1,575 | 206.0 | 15.6 | 165.6 | 0.0 | 10.2 | 29.2 | 0.0 | 0.0 | 165.6 |
| 2026-06-18 | `abd99c6` | 1,578 | 206.1 | 15.6 | 165.6 | 0.0 | 10.2 | 29.2 | 0.0 | 0.0 | 165.6 |
| 2026-06-27 | `fe19a7c` | 1,578 | 206.2 | 15.6 | 165.6 | 0.0 | 10.2 | 29.2 | 0.0 | 0.0 | 165.6 |
| 2026-07-01 | `ebcc86d` | 1,579 | 206.2 | 15.6 | 165.6 | 0.0 | 10.2 | 29.2 | 0.0 | 0.0 | 165.6 |
| 2026-07-09 | `6ee5f1a` | 1,593 | 2,564.4 | 2,373.8 | 165.6 | 2,358.1 | 10.2 | 29.2 | 0.0 | 0.0 | 2,523.7 |
| 2026-08-09 | `d023d5c` | 1,593 | 2,564.4 | 2,373.8 | 165.6 | 2,358.1 | 10.2 | 29.2 | 0.0 | 0.0 | 2,523.7 |
| 2026-08-14 | `9f765b5` | 1,596 | 2,564.5 | 2,373.8 | 165.6 | 2,358.1 | 10.2 | 29.2 | 0.0 | 0.0 | 2,523.7 |
| 2026-08-23 | `249a228` | 1,620 | 2,581.6 | 2,373.8 | 182.6 | 2,358.1 | 10.2 | 29.2 | 0.0 | 0.0 | 2,540.7 |
| 2026-08-30 | `06db672` | 1,621 | 2,581.6 | 2,373.8 | 182.6 | 2,358.1 | 10.2 | 29.2 | 0.0 | 0.0 | 2,540.7 |
| 2026-09-06 | `0c871cb` | 1,636 | 2,824.0 | 2,615.9 | 182.6 | 2,600.3 | 10.2 | 29.2 | 0.0 | 0.0 | 2,782.9 |
| 2026-09-13 | `5c9517e` | 1,998 | 2,834.1 | 2,615.9 | 191.7 | 2,600.3 | 10.2 | 29.2 | 0.1 | 0.0 | 2,792.0 |
| 2026-09-19 | `516ec78` | 2,035 | 2,858.8 | 2,624.2 | 216.0 | 2,600.3 | 10.2 | 29.2 | 0.1 | 0.0 | 2,816.2 |
| 2026-10-02 | `44f91a6` | 2,035 | 2,858.8 | 2,624.2 | 216.0 | 2,600.3 | 10.2 | 29.2 | 0.1 | 0.0 | 2,816.2 |
| 2026-10-27 | `acce29b` | 2,035 | 2,858.8 | 2,624.2 | 216.0 | 2,600.3 | 10.2 | 29.2 | 0.1 | 0.0 | 2,816.2 |
| 2026-11-08 | `972125b` | 1,100 | 340.3 | 119.8 | 122.4 | 120.3 | 6.9 | 13.2 | 74.1 | 0.0 | 242.7 |
| 2026-11-13 | `7708347` | 1,133 | 436.7 | 240.2 | 97.0 | 120.3 | 6.9 | 13.2 | 74.2 | 121.4 | 217.3 |
| 2026-12-01 | `02a4911` | 1,142 | 436.8 | 240.2 | 97.0 | 120.3 | 6.9 | 13.2 | 74.2 | 121.4 | 217.3 |
| 2026-12-12 | `cf5ca9f` | 1,183 | 437.7 | 240.2 | 97.2 | 120.3 | 6.9 | 13.2 | 74.2 | 121.4 | 217.6 |
| 2026-12-20 | `9c9bba4` | 1,242 | 454.6 | 240.2 | 102.7 | 120.3 | 6.9 | 13.2 | 74.2 | 132.7 | 223.0 |


※1 旧配置の素材 = `sounds/` `models/` `shaders/`（〜03-15）と `src/resources/` の画像・フォント（6・9 節）。
週の途中に大きな変化がある週（例: 01-28、03-15、11-04、11-07）は、週の最終日の値しか出ないため、3 節の個別コミットを見ること。

**ピークと現在**【実測】: 全体のピークは 09-15〜10-27 の **2,858.8MB**、現在（12-20）は 454.6MB。配布データ（`Assets/` 配下）はピーク 2,816.2MB（10-27）→ 現在 223.0MB（**−92.1%、約 12.6 分の 1**【計算】）。11-12 の底は 217.3MB で、その後 +5.7MB（`e02d3d2` のタイトル用 GLB +5.46 が大半）。

### 2.3 素材の種類別の推移（単位 MB）

素材は `Assets/`（data 除く）＋旧配置＋`src/resources` の合計。2026-03-15 前後は同じ BGM などが 2 か所に複製されるため合計が膨らむ（`06f0d39` の行の audio 29.3 は 13.8 の複製を含む）。

| 時点 | コミット | png | jpg | モデル | 音声 | フォント | 動画 | その他 | 素材合計 | Assets/data | 配布データ |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 初回 | `8b51a8a` 01-09 | 4.5 | 0.0 | 0.1 | 13.8 | 3.2 | 0.0 | 0.0 | 21.6 | 0.0 | 0.0 |
| STL 追加 | `d9ad27b` 01-28 | 4.6 | 0.0 | 122.6 | 13.8 | 3.2 | 0.0 | 0.0 | 144.2 | 0.0 | 0.0 |
| 素材を Assets/ へ | `06f0d39` 03-15 | 23.2 | 0.5 | 15.7 | 29.3 | 6.5 | 0.0 | 0.0 | 75.3 | 0.0 | 50.0 |
| Assets/ 再構成後 | `1bed948` 04-14 | 116.6 | 0.4 | 38.5 | 16.0 | 6.6 | 1.4 | 0.3 | 179.8 | 0.0 | 169.6 |
| DB 追加の直前 | `ebcc86d` 07-01 | 117.2 | 0.4 | 33.1 | 16.0 | 6.6 | 2.2 | 0.3 | 175.8 | 0.0 | 165.6 |
| 旧 DB 追加 | `6ee5f1a` 07-09 | 117.2 | 0.4 | 33.1 | 16.0 | 6.6 | 2.2 | 0.3 | 175.8 | 2,358.1 | 2,523.7 |
| 未使用整理の直前 | `acce29b` 10-27 | 131.0 | 0.4 | 51.9 | 16.7 | 23.6 | 2.2 | 0.4 | 226.1 | 2,600.3 | 2,816.2 |
| 未使用整理 | `d397881` 11-04 | 91.6 | 0.4 | 21.2 | 8.2 | 5.5 | 2.2 | 0.1 | 129.3 | 2,600.3 | 2,722.6 |
| リンクグラフ置換 | `3366763` 11-07 | 91.6 | 0.4 | 21.2 | 8.2 | 5.5 | 2.2 | 0.1 | 129.3 | 127.0 | 249.4 |
| 軽量化 | `550f4aa` 11-12 | 68.8 | 0.1 | 19.3 | 7.8 | 5.5 | 2.2 | 0.2 | 103.9 | 120.3 | 217.3 |
| 現在 | `9c9bba4` 12-20 | 68.8 | 0.1 | 24.8 | 8.0 | 5.5 | 2.2 | 0.3 | 109.6 | 120.3 | 223.0 |

`Assets/` 配下だけ（data 除く、単位 MB、括弧内はファイル数）で時点を比べる【実測】【計算】:

| 種類 | 04-14 `1bed948` | 10-27 `acce29b` | 11-04 `d397881` | 11-12 `550f4aa` | 12-20 `9c9bba4` | 10-27→12-20 |
|---|---|---|---|---|---|---|
| png | 109.6 (978) | 124.0 (1,001) | 84.7 (216) | 61.8 (203) | 61.8 (205) | −50.2% |
| モデル（glb/stl/fbx） | 38.5 (9) | 51.9 (12) | 21.2 (6) | 19.3 (6) | 24.8 (20) | −52.2% |
| 音声 | 16.0 (27) | 16.7 (32) | 8.2 (20) | 7.8 (20) | 8.0 (21) | −52.1% |
| フォント | 3.4 (3) | 20.3 (25) | 5.5 (6) | 5.5 (6) | 5.5 (6) | −72.7% |
| jpg | 0.4 (1) | 0.4 (1) | 0.4 (1) | 0.1 (1) | 0.1 (1) | −75% |
| 動画 | 1.4 (1) | 2.2 (1) | 2.2 (1) | 2.2 (1) | 2.2 (1) | ±0 |
| その他（シェーダー・kenney の非画像など） | 0.3 (272) | 0.4 (295) | 0.1 (36) | 0.2 (43) | 0.3 (60) | |
| 合計 | 169.6 (1,291) | 216.0 (1,367) | 122.4 (286) | 97.0 (280) | 102.7 (314) | **−52.4%** |

12-20 のモデル 24.8MB（20 ファイル）の内訳【実測】: ロボット 10.51、地球儀 GLB 3 本 8.42（6.998 + 1.069 + 0.354）、タイトル用 GLB 14 本 5.47（`e02d3d2` で追加）、`golfball.glb` 0.31 + `golf_club.glb` 0.06（計 24.80）。`golfball_n.png`（0.28MB）は png 側に数えている。

### 2.4 現在（12-20、`9c9bba4`）の内訳【実測】

| 区分 | MB | 備考 |
|---|---:|---|
| `promo/` | 132.7 | うち動画 120.4（LFS）。配布外 |
| `Assets/data` | 120.3 | linkgraph 119.83（LFS）+ tsv 0.51。配布に入る |
| `Assets/`（data 除く） | 102.7 | textures 61.5 / models 25.1 / sounds 8.0 / Fonts 5.5 / videos 2.2 / shaders 0.26 / UI アイコン 0.11 |
| `docs/` | 74.2 | 図 PNG/SVG・Steam 素材。配布外 |
| `libs/` | 13.1 | assimp 12.2（うち `.dll.bak` 5.8）+ zstd 0.9 |
| `src/resources` の画像・フォント | 6.9 | どのコードからも参照されず、CMake もコピーしない（6・9 節） |
| `src/` コード | 3.7 | 546 ファイル |
| その他 | 0.9 | ルート直下・tools・cmake など |
| **合計** | **454.6** | 1,242 ファイル。LFS 実体は 240.2（linkgraph + 動画） |

## 3. 大きく動いた日の分析（±5MB 以上、27 件）

### 3.1 一覧【実測】

| # | 日付 | コミット | 変化 MB | 全体 前→後 MB | 原因（実測したファイルから） |
|---|---|---|---:|---|---|
| 1 | 01-28 | `d9ad27b` | +123.33 | 50.7→174.1 | `models/Wikipedia_puzzle_globe_3D_render.stl` **+122.48**（LFS、初追加）。ほかは skybox 4 枚 +2.17、UI 画像の再エンコード −1.69 |
| 2 | 02-12 | `9c1105f` | +25.18 | 174.1→199.2 | `runtime_skybox` 150 枚 **+24.15**（512²、158 ファイル追加） |
| 3 | 03-06 | `505c789` | −23.65 | 199.4→175.7 | `runtime_skybox` 150 枚を**全削除** −23.67（改善ではない。#7 で戻る） |
| 4 | 03-15 | `06f0d39` | −72.77 | 178.2→105.4 | ルートの STL **−122.48**、`Assets/models/` に STL を作り直し **+15.63**（別 oid の LFS）。同時に `Assets/` へ素材をコピー（textures +16.49 〔GRASS 3 枚 10.69 ほか〕、sounds +14.22、フォント +3.24。旧配置の `sounds/` は 04-13 まで残る） |
| 5 | 03-16 | `26daf16` | +6.18 | 105.4→111.6 | `kenney_input-images_1.5` **4,626 ファイル**追加（1 ファイルは 0.2MB 以下） |
| 6 | 03-20 | `757ab71` | +6.43 | 111.6→118.0 | `GolfCart.glb` **+5.65**（19.8 万頂点・125 メッシュ）。ルート直下の作業用 .cpp 5 本 +0.78 |
| 7 | 03-24 | `bdf2294` | +42.60 | 118.0→160.6 | `Wikipedia_puzzle_globe_3D_render.glb` **+16.75**、`runtime_skybox` 156 枚 **+24.22**（#3 で消えた分の再追加）、`aptma_intro.mp4` +1.23 |
| 8 | 04-03 | `37fdcfa` | +52.30 | 160.8→213.1 | `terrain_materials` 16 枚 **+52.29**（1254² の RGB PNG、各 1.7〜3.8） |
| 9 | 04-12 | `51d67f4` | −10.16 | 213.1→203.0 | `src/resources/textures` の素材 21 ファイルを削除 −10.17（#11 で戻る） |
| 10 | 04-13 | `480c124` | −17.11 | 203.0→185.9 | `sounds/`（旧配置）の BGM 3 本など −14.34、kenney 1,919 ファイル −2.76 |
| 11 | 04-14 | `1bed948` | +24.94 | 185.9→210.8 | `Club_*.png` 9 枚 **+14.77**（1254²）ほか textures +16.38 / `src/resources` 21 ファイルを復元 +10.17 / kenney −2.67 |
| 12 | 05-15 | `4ddf242` | −5.43 | 211.6→206.2 | `GolfCart.glb` 5.65→0.22（**−96.1%**、数少ない純粋な軽量化） |
| 13 | 07-09 | `6ee5f1a` | **+2,358.18** | 206.2→2,564.4 | 旧 DB **3 分割（LFS）** 1,048.58 + 1,048.58 + 260.98 |
| 14 | 08-19 | `4ba63d4` | +17.12 | 2,564.5→2,581.6 | フォント 22 ファイル **+16.97**（Kiwi Maru 3 本 15.09 + Barlow Condensed 18 本 1.84 + Share Tech Mono） |
| 15 | 09-06 | `0c871cb` | **+242.16** | 2,581.8→2,824.0 | DB 再生成（2026-08-01 のダンプ）。part3 260.98→503.14。part1/2 は**同サイズで中身だけ入れ替え** |
| 16 | 09-11 | `2bb5967` | +10.05 | 2,825.2→2,835.2 | `G01_Robot_Golfer_Phases.glb` **+9.98**（クラブモデルの置き換え） |
| 17 | 09-15 | `42e4769` | +8.29 | 2,834.6→2,842.9 | `wiki_globe_lod1.stl` +6.71 / `lod2.stl` +1.56（LFS） |
| 18 | 09-15 | `f5f4804` | +15.37 | 2,842.9→2,858.2 | 地形 UI アイコン 8 枚（1254²、各 1.84〜2.08MB） |
| 19 | 11-04 | `d397881` | **−102.43** | 2,858.8→2,756.4 | 未使用アセットの一括整理（5 節に全内訳） |
| 20 | 11-07 | `3366763` | **−2,483.35** | 2,757.8→274.4 | 旧 DB 3 分割 **−2,600.29**、`jawiki.linkgraph` **+126.52**、`sqlite3.c/.h` −9.66 |
| 21 | 11-07 | `b4e64a9` | −6.69 | 275.4→268.7 | リンクグラフ本体を zstd 版（新フィルターで再生成）に置換 126.52→119.83。zstd の展開コード `libs/zstd-1.5.7`（0.93）は直前の `d9865d7` |
| 22 | 11-07 | `17d1c1a` | +45.98 | 268.7→314.7 | `docs/architecture` のクラス図 28 ファイル（`class-full.png` **21.32**、`.svg` 3.57ほか）。配布外 |
| 23 | 11-07 | `8d89575` | +25.47 | 314.7→340.2 | `docs/steam` のカプセル画像・スクリーンショット 15 ファイル。配布外 |
| 24 | 11-12 | `550f4aa` | −25.71 | 340.9→315.2 | アセット軽量化・SE の MP3 化（5 節に全内訳） |
| 25 | 11-13 | `7708347` | **+121.46** | 315.3→436.7 | `promo/wikigolf_trailer_final.mp4` **+120.41**（LFS）。配布外 |
| 26 | 12-15 | `e02d3d2` | +5.46 | 437.7→443.2 | `Assets/models/title/*.glb` 14 ファイル（DistantForest 2.01、Pine 1.29、Cypress 1.29、Oak 0.67 ほか） |
| 27 | 12-20 | `9c9bba4` | +11.34 | 443.3→454.6 | `promo/thumbnails` ほか PNG 7 枚 **+11.28**。旧トレーラーは **R100（改名）で 0**（9 節） |

補足【実測】: 1〜5MB の動きは 2 件だけ（`9d8d68f` 03-13 +1.80、`e11f451` 09-13 −1.36）。11-07 は 1 日で 4 コミットが ±5MB を超え、その日の最後の本線コミット時点では 2,757.8→340.3（−2,417.5）。
重複を除く正味では、改善と言えるのは #12（GolfCart）、#19、#20、#21、#24 と、5 節で内訳を出す 2 件。#3 と #7、#9 と #11、#4 の複製は往復で、実質的な増減はほぼ相殺される。

### 3.2 純増減の見方（往復を相殺する）

| 往復 | 減った | 戻った | 正味 |
|---|---|---|---|
| `runtime_skybox` | #3（03-06）−23.67 | #7（03-24）+24.22（156 枚。6 枚増） | +0.55 |
| `src/resources` の素材 | #9（04-12）−10.17 | #11（04-14）+10.17 | 0 |
| STL の作り直し | #4 −122.48 | #4 +15.63 | −106.85（これは実質の縮小。3.3 参照） |
| kenney | #10 −2.76（1,919）、#11 −2.67（1,930）、`d397881` −0.74（777） | #5 +6.18（4,626） | 0（1,919 + 1,930 + 777 = 4,626 ファイルで完全に相殺） |

### 3.3 主要コミットの「上位 15 件」【実測】

形式: `ファイル名(親ディレクトリ付き)` 増減 MB（新規/変更/削除/改名）。カバー率はそのコミットの全ファイルの増減絶対値の合計に占める上位 15 件の割合。


1. `d9ad27b` 2026-01-28（+123.33MB、68 ファイル A17 D0 M51 R0、カバー率 100%）: `models/Wikipedia_puzzle_globe_3D_render.stl` +122.48(新規) / `textures/skybox_space_px_1767953250213.png` +0.65(新規) / `textures/skybox_sunset_px_1767953266575.png` +0.60(新規) / `textures/skybox_default_px_1767953230432.png` +0.48(新規) / `textures/skybox_ocean_px_1767953283667.png` +0.45(新規) / `textures/ui_judge_nice.png` -0.43(変更) / `textures/ui_judge_great.png` -0.32(変更) / `textures/ui_gauge_marker.png` -0.26(変更) / `textures/ui_gauge_fill.png` -0.25(変更) / `textures/ui_wind_arrow.png` -0.23(変更) / `textures/ui_judge_miss.png` -0.19(変更) / `Assets/icon_driver.png` +0.16(変更) / `thirdparty/stb_image_write.h` +0.07(新規) / `graphics/SkyboxTextureGenerator.cpp` +0.04(新規) / `scenes/WikiGolfScene.cpp` +0.03(変更)
2. `9c1105f` 2026-02-12（+25.18MB、175 ファイル A158 D0 M17 R0、カバー率 13%）: `Assets/icon_iron.png` +0.28(変更) / `textures/ui_judge_perfect.png` +0.28(新規) / `Assets/icon_putter.png` +0.26(変更) / `Assets/icon_wedge.png` +0.25(新規) / `runtime_skybox/skybox_volcano_py.png` +0.20(新規) / `runtime_skybox/skybox_space_py.png` +0.20(新規) / `runtime_skybox/skybox_space_px.png` +0.20(新規) / `runtime_skybox/skybox_volcano_px.png` +0.19(新規) / `runtime_skybox/skybox_music_py.png` +0.19(新規) / `runtime_skybox/skybox_space_nz.png` +0.19(新規) / `runtime_skybox/skybox_volcano_nz.png` +0.19(新規) / `runtime_skybox/skybox_space_nx.png` +0.19(新規) / `runtime_skybox/skybox_horror_py.png` +0.19(新規) / `runtime_skybox/skybox_volcano_ny.png` +0.19(新規) / `runtime_skybox/skybox_space_pz.png` +0.18(新規)
3. `505c789` 2026-03-06（-23.65MB、153 ファイル A0 D151 M2 R0、カバー率 12%）: `runtime_skybox/skybox_volcano_py.png` -0.20(削除) / `runtime_skybox/skybox_space_py.png` -0.20(削除) / `runtime_skybox/skybox_space_px.png` -0.20(削除) / `runtime_skybox/skybox_volcano_px.png` -0.19(削除) / `runtime_skybox/skybox_music_py.png` -0.19(削除) / `runtime_skybox/skybox_space_nz.png` -0.19(削除) / `runtime_skybox/skybox_space_nx.png` -0.19(削除) / `runtime_skybox/skybox_volcano_nz.png` -0.19(削除) / `runtime_skybox/skybox_horror_py.png` -0.19(削除) / `runtime_skybox/skybox_volcano_ny.png` -0.19(削除) / `runtime_skybox/skybox_space_pz.png` -0.18(削除) / `runtime_skybox/skybox_religion_py.png` -0.18(削除) / `runtime_skybox/skybox_volcano_pz.png` -0.18(削除) / `runtime_skybox/skybox_horror_ny.png` -0.18(削除) / `runtime_skybox/skybox_sunset_ny.png` -0.18(削除)
4. `06f0d39` 2026-03-15（-72.77MB、75 ファイル A49 D1 M22 R3、カバー率 98%）: `models/Wikipedia_puzzle_globe_3D_render.stl` -122.48(削除) / `models/Wikipedia_puzzle_globe_3D_render.stl` +15.63(新規) / `sounds/bgm_result.mp3` +6.67(新規) / `sounds/bgm_title.mp3` +4.99(新規) / `textures/GRASS_BASE.png` +3.95(新規) / `textures/GRASS_RCUGHNESS.png` +3.57(新規) / `Fonts/Mamelon-5-Hi-Regular.otf` +3.24(新規) / `textures/GRASS_NOMAL.png` +3.18(新規) / `sounds/bgm_game.mp3` +1.88(新規) / `textures/skybox_space_px_1767953250213.png` +0.65(新規) / `textures/skybox_sunset_px_1767953266575.png` +0.60(新規) / `textures/skybox_default_px_1767953230432.png` +0.48(新規) / `textures/skybox_ocean_px_1767953283667.png` +0.45(新規) / `textures/icon_iron.png` +0.39(新規) / `textures/icon_putter.png` +0.39(新規)
5. `26daf16` 2026-03-16（+6.18MB、4628 ファイル A4626 D0 M2 R0、カバー率 16%）: `kenney_input-images_1.5/Overview.html` +0.22(新規) / `Keyboard & Mouse/keyboard-&-mouse_sheet_double.png` +0.08(新規) / `Fonts/kenney_input_keyboard_&_mouse.ttf` +0.06(新規) / `PlayStation Series/playstation-series_sheet_double.png` +0.06(新規) / `Fonts/kenney_input_keyboard_&_mouse.otf` +0.06(新規) / `Nintendo Switch 2/nintendo-switch-2_sheet_double.png` +0.06(新規) / `Steam Controller/steam-controller_sheet_double.png` +0.05(新規) / `Nintendo Switch/nintendo-switch_sheet_double.png` +0.05(新規) / `Fonts/kenney_input_playstation_series.ttf` +0.05(新規) / `Xbox Series/xbox-series_sheet_double.png` +0.05(新規) / `Fonts/kenney_input_playstation_series.otf` +0.05(新規) / `Fonts/kenney_input_steam_deck.ttf` +0.04(新規) / `Steam Deck/steam-deck_sheet_double.png` +0.04(新規) / `Fonts/kenney_input_nintendo_switch_2.ttf` +0.04(新規) / `Nintendo Gamecube/nintendo-gamecube_sheet_double.png` +0.04(新規)
6. `757ab71` 2026-03-20（+6.43MB、25 ファイル A22 D0 M3 R0、カバー率 99%）: `models/GolfCart.glb` +5.65(新規) / `WikiGolfScene_HEAD.cpp` +0.30(新規) / `old_WikiGolfScene.cpp` +0.29(新規) / `old_WikiGolfScene_utf8.cpp` +0.16(新規) / `scenes/WikiGolfScene.cpp` -0.13(変更) / `scenes/WikiPageLoader.cpp` +0.02(新規) / `debug_loadpage.cpp` +0.02(新規) / `controllers/WikiGolfHUD.cpp` +0.01(新規) / `ui_init.cpp` +0.01(新規) / `controllers/MinimapController.cpp` +0.01(新規) / `controllers/CameraController.cpp` +0.01(新規) / `controllers/ArticleTransitionController.cpp` +0.01(新規) / `controllers/ClubController.cpp` +0.01(新規) / `controllers/TrajectoryPredictor.cpp` +0.01(新規) / `controllers/ShotController.cpp` +0.01(新規)
7. `bdf2294` 2026-03-24（+42.60MB、191 ファイル A164 D0 M27 R0、カバー率 48%）: `models/Wikipedia_puzzle_globe_3D_render.glb` +16.75(新規) / `videos/aptma_intro.mp4` +1.23(新規) / `models/golfball.glb` +0.31(新規) / `runtime_skybox/skybox_volcano_py.png` +0.20(新規) / `runtime_skybox/skybox_space_py.png` +0.20(新規) / `runtime_skybox/skybox_space_px.png` +0.20(新規) / `runtime_skybox/skybox_volcano_px.png` +0.19(新規) / `runtime_skybox/skybox_music_py.png` +0.19(新規) / `runtime_skybox/skybox_space_nz.png` +0.19(新規) / `runtime_skybox/skybox_space_nx.png` +0.19(新規) / `runtime_skybox/skybox_volcano_nz.png` +0.19(新規) / `runtime_skybox/skybox_horror_py.png` +0.19(新規) / `runtime_skybox/skybox_volcano_ny.png` +0.19(新規) / `runtime_skybox/skybox_space_pz.png` +0.18(新規) / `runtime_skybox/skybox_religion_py.png` +0.18(新規)
8. `37fdcfa` 2026-04-03（+52.30MB、30 ファイル A16 D0 M14 R0、カバー率 97%）: `terrain_materials/terrain_02_bunker_albedo.png` +3.84(新規) / `terrain_materials/terrain_02_bunker_normal_dx.png` +3.78(新規) / `terrain_materials/terrain_00_fairway_albedo.png` +3.77(新規) / `terrain_materials/terrain_01_rough_albedo.png` +3.75(新規) / `terrain_materials/terrain_07_stone_albedo.png` +3.58(新規) / `terrain_materials/terrain_03_green_normal_dx.png` +3.56(新規) / `terrain_materials/terrain_03_green_albedo.png` +3.50(新規) / `terrain_materials/terrain_00_fairway_normal_dx.png` +3.48(新規) / `terrain_materials/terrain_06_lava_albedo.png` +3.42(新規) / `terrain_materials/terrain_06_lava_normal_dx.png` +3.35(新規) / `terrain_materials/terrain_04_ice_albedo.png` +3.13(新規) / `terrain_materials/terrain_07_stone_normal_dx.png` +3.12(新規) / `terrain_materials/terrain_01_rough_normal_dx.png` +3.04(新規) / `terrain_materials/terrain_04_ice_normal_dx.png` +2.89(新規) / `terrain_materials/terrain_05_water_albedo.png` +2.34(新規)
9. `51d67f4` 2026-04-12（-10.16MB、39 ファイル A1 D21 M17 R0、カバー率 87%）: `Fonts/Mamelon-5-Hi-Regular.otf` -3.24(削除) / `textures/skybox_space_px_1767953250213.png` -0.65(削除) / `textures/skybox_sunset_px_1767953266575.png` -0.60(削除) / `textures/skybox_default_px_1767953230432.png` -0.48(削除) / `textures/skybox_ocean_px_1767953283667.png` -0.45(削除) / `textures/ui_terrain_bunker.png` -0.40(削除) / `Assets/icon_iron.png` -0.39(削除) / `Assets/icon_putter.png` -0.39(削除) / `textures/ui_judge_miss.png` -0.38(削除) / `textures/ui_terrain_green.png` -0.37(削除) / `Assets/icon_driver.png` -0.34(削除) / `textures/ui_judge_ob.png` -0.33(削除) / `textures/ui_judge_great.png` -0.33(削除) / `textures/ui_judge_perfect.png` -0.28(削除) / `textures/ui_gauge_marker.png` -0.27(削除)
10. `480c124` 2026-04-13（-17.11MB、1934 ファイル A0 D1934 M0 R0、カバー率 87%）: `sounds/bgm_result.mp3` -6.67(削除) / `sounds/bgm_title.mp3` -4.99(削除) / `sounds/bgm_game.mp3` -1.88(削除) / `sounds/judge_Bad.wav` -0.59(削除) / `kenney_input-images_1.5/Overview.html` -0.22(削除) / `sounds/judge_Good.mp3` -0.08(削除) / `sounds/se_charge.mp3` -0.08(削除) / `Nintendo Switch 2/nintendo-switch-2_sheet_double.png` -0.06(削除) / `Xbox Series/xbox-series_sheet_double.png` -0.05(削除) / `Fonts/kenney_input_playstation_series.otf` -0.05(削除) / `Fonts/kenney_input_steam_deck.ttf` -0.04(削除) / `Nintendo Gamecube/nintendo-gamecube_sheet_double.png` -0.04(削除) / `Nintendo Wii/nintendo-wii_sheet_double.png` -0.04(削除) / `Flairs/flairs_sheet_double.png` -0.04(削除) / `Fonts/kenney_input_nintendo_switch.ttf` -0.04(削除)
11. `1bed948` 2026-04-14（+24.94MB、2025 ファイル A44 D1945 M31 R5、カバー率 66%）: `Fonts/Mamelon-5-Hi-Regular.otf` +3.24(新規) / `textures/Club_09_PT_Putter.png` +1.68(新規) / `textures/Club_07_PW_PitchingWedge.png` +1.68(新規) / `textures/Club_08_SW_SandWedge.png` +1.67(新規) / `textures/Club_04_5I_Iron.png` +1.67(新規) / `textures/Club_06_9I_Iron.png` +1.65(新規) / `textures/Club_01_1W_Driver.png` +1.63(新規) / `textures/Club_02_3W_Wood.png` +1.60(新規) / `textures/Club_03_5W_Wood.png` +1.60(新規) / `textures/Club_05_7I_Iron.png` +1.58(新規) / `textures/skybox_space_px_1767953250213.png` +0.65(新規) / `textures/skybox_sunset_px_1767953266575.png` +0.60(新規) / `sounds/judge_Bad.wav` +0.59(新規) / `textures/skybox_default_px_1767953230432.png` +0.48(新規) / `textures/skybox_ocean_px_1767953283667.png` +0.45(新規)
12. `4ddf242` 2026-05-15（-5.43MB、1 ファイル A0 D0 M1 R0、カバー率 100%）: `models/GolfCart.glb` -5.43(変更)
13. `6ee5f1a` 2026-07-09（+2358.18MB、50 ファイル A14 D0 M36 R0、カバー率 100%）: `data/jawiki_sdow-001_part1.sqlite` +1048.58(新規) / `data/jawiki_sdow-001_part2.sqlite` +1048.58(新規) / `data/jawiki_sdow-001_part3.sqlite` +260.98(新規) / `utils/ProceduralFlag.cpp` +0.01(新規) / `systems/RenderSystem.cpp` +0.01(変更) / `scenes/PauseScene.cpp` +0.01(新規) / `controllers/ArticleTransitionController.cpp` +0.00(変更) / `shaders/FlagVS.hlsl` +0.00(新規) / `scenes/WikiGolfScene.cpp` +0.00(変更) / `core/Profiler.cpp` +0.00(新規) / `CMakeLists.txt` +0.00(変更) / `utils/ProceduralFlag.h` +0.00(新規) / `systems/WikiShortestPath.cpp` +0.00(変更) / `core/SceneManager.h` +0.00(変更) / `shaders/FlagPS.hlsl` +0.00(新規)
14. `4ba63d4` 2026-08-19（+17.12MB、61 ファイル A24 D0 M37 R0、カバー率 96%）: `Kiwi_Maru/KiwiMaru-Medium.ttf` +5.10(新規) / `Kiwi_Maru/KiwiMaru-Regular.ttf` +5.04(新規) / `Kiwi_Maru/KiwiMaru-Light.ttf` +4.95(新規) / `Barlow_Condensed/BarlowCondensed-ExtraBoldItalic.ttf` +0.11(新規) / `Barlow_Condensed/BarlowCondensed-BlackItalic.ttf` +0.11(新規) / `Barlow_Condensed/BarlowCondensed-SemiBoldItalic.ttf` +0.11(新規) / `Barlow_Condensed/BarlowCondensed-BoldItalic.ttf` +0.11(新規) / `Barlow_Condensed/BarlowCondensed-Black.ttf` +0.11(新規) / `Barlow_Condensed/BarlowCondensed-ExtraBold.ttf` +0.10(新規) / `Barlow_Condensed/BarlowCondensed-MediumItalic.ttf` +0.10(新規) / `Barlow_Condensed/BarlowCondensed-Bold.ttf` +0.10(新規) / `Barlow_Condensed/BarlowCondensed-Italic.ttf` +0.10(新規) / `Barlow_Condensed/BarlowCondensed-SemiBold.ttf` +0.10(新規) / `Barlow_Condensed/BarlowCondensed-LightItalic.ttf` +0.10(新規) / `Barlow_Condensed/BarlowCondensed-ExtraLightItalic.ttf` +0.10(新規)
15. `0c871cb` 2026-09-06（+242.16MB、3 ファイル A0 D0 M3 R0、カバー率 100%）: `data/jawiki_sdow-001_part3.sqlite` +242.16(変更) / `data/jawiki_sdow-001_part1.sqlite` +0.00(変更) / `data/jawiki_sdow-001_part2.sqlite` +0.00(変更)
16. `2bb5967` 2026-09-11（+10.05MB、20 ファイル A3 D0 M17 R0、カバー率 100%）: `models/G01_Robot_Golfer_Phases.glb` +9.98(新規) / `graphics/SkeletalModel.cpp` +0.02(新規) / `controllers/ClubController.cpp` +0.01(変更) / `controllers/CameraController.cpp` +0.01(変更) / `graphics/SkeletalModel.h` +0.01(新規) / `controllers/ClubController.h` +0.01(変更) / `resources/ResourceManagerTextures.cpp` +0.00(変更) / `scenes/WikiGolfScene.cpp` +0.00(変更) / `controllers/CameraController.h` +0.00(変更) / `graphics/Mesh.cpp` +0.00(変更) / `scenes/WikiGolfScene.h` +0.00(変更) / `scenes/WikiGolfSceneUpdate.cpp` +0.00(変更) / `resources/ResourceManager.h` +0.00(変更) / `graphics/Mesh.h` +0.00(変更) / `controllers/ArticleTransitionController.cpp` +0.00(変更)
17. `42e4769` 2026-09-15（+8.29MB、11 ファイル A2 D0 M9 R0、カバー率 100%）: `models/wiki_globe_lod1.stl` +6.71(新規) / `models/wiki_globe_lod2.stl` +1.56(新規) / `controllers/ArticleTransitionController.cpp` +0.01(変更) / `systems/SkyGlobeLayout.h` +0.00(変更) / `shaders/TransitionPS.hlsl` +0.00(変更) / `controllers/ArticleTransitionController.h` +0.00(変更) / `scenes/WikiGolfSceneHudEffects.cpp` +0.00(変更) / `utils/ScreenFade.h` +0.00(変更) / `utils/ScreenFade.cpp` -0.00(変更) / `scenes/WikiGolfSceneEntry.cpp` +0.00(変更) / `systems/SkyboxRenderSystem.cpp` +0.00(変更)
18. `f5f4804` 2026-09-15（+15.37MB、20 ファイル A8 D0 M12 R0、カバー率 100%）: `all_terrain_ui_assets/rough.png` +2.08(新規) / `all_terrain_ui_assets/bunker.png` +2.04(新規) / `all_terrain_ui_assets/water.png` +1.94(新規) / `all_terrain_ui_assets/fairway.png` +1.89(新規) / `all_terrain_ui_assets/ice.png` +1.86(新規) / `all_terrain_ui_assets/green.png` +1.86(新規) / `all_terrain_ui_assets/lava.png` +1.86(新規) / `all_terrain_ui_assets/rock.png` +1.84(新規) / `hud/WindPanel.cpp` +0.00(変更) / `controllers/WikiGolfHUD.cpp` +0.00(変更) / `graphics/TextRendererText.cpp` +0.00(変更) / `controllers/TutorialOverlayControllerUI.cpp` +0.00(変更) / `controllers/WikiGolfHUD.h` +0.00(変更) / `graphics/TextRenderer.h` +0.00(変更) / `controllers/TutorialOverlayControllerUpdate.cpp` +0.00(変更)
19. `d397881` 2026-11-04（-102.43MB、1151 ファイル A18 D1092 M41 R0、カバー率 69%）: `models/Wikipedia_puzzle_globe_3D_render.glb` -16.75(削除) / `models/Wikipedia_puzzle_globe_3D_render.stl` -15.63(削除) / `models/golf_puzzle_baked_lod0.glb` +7.00(新規) / `models/wiki_globe_lod1.stl` -6.71(削除) / `sounds/bgm_result.mp3` -6.67(削除) / `Kiwi_Maru/KiwiMaru-Regular.ttf` -5.04(削除) / `Kiwi_Maru/KiwiMaru-Light.ttf` -4.95(削除) / `Effekseer/Effekseer.lib` -3.67(削除) / `textures/GRASS_RCUGHNESS.png` -3.57(削除) / `Effekseer/EffekseerRendererDX11.lib` -3.35(削除) / `Fonts/Mamelon-5-Hi-Regular.otf` -3.24(削除) / `Fonts/Mamelon-5-Hi-Regular.otf` -3.24(削除) / `textures/GRASS_NOMAL.png` -3.18(削除) / `models/golf_puzzle_baked_lod1.glb` +2.44(新規) / `all_terrain_ui_assets/rough.png` -2.06(変更)
20. `3366763` 2026-11-07（-2483.35MB、35 ファイル A10 D6 M19 R0、カバー率 100%）: `data/jawiki_sdow-001_part1.sqlite` -1048.58(削除) / `data/jawiki_sdow-001_part2.sqlite` -1048.58(削除) / `data/jawiki_sdow-001_part3.sqlite` -503.14(削除) / `data/jawiki.linkgraph` +126.52(新規) / `sqlite3/sqlite3.c` -9.02(削除) / `sqlite3/sqlite3.h` -0.64(削除) / `linkgraph/build_linkgraph.py` +0.02(新規) / `linkgraph/linkgraph_order.cpp` +0.02(新規) / `systems/WikiLinkGraph.cpp` +0.02(新規) / `test_wiki_link_graph.cpp` +0.02(新規) / `systems/WikiShortestPathDistances.cpp` -0.02(変更) / `linkgraph/verify_linkgraph.py` +0.01(新規) / `systems/WikiShortestPath.cpp` -0.01(変更) / `systems/WikiLinkGraph.h` +0.01(新規) / `linkgraph/README.md` +0.01(新規)
21. `b4e64a9` 2026-11-07（-6.69MB、3 ファイル A0 D0 M3 R0、カバー率 100%）: `data/jawiki.linkgraph` -6.69(変更) / `content-filter/build_filter_lists.py` +0.00(変更) / `data/content_filter.tsv` -0.00(変更)
22. `17d1c1a` 2026-11-07（+45.98MB、40 ファイル A28 D0 M12 R0、カバー率 94%）: `architecture/class-full.png` +21.32(新規) / `architecture/class-full.svg` +3.57(新規) / `architecture/class-overview.png` +3.05(新規) / `class-modules/game-systems.png` +2.79(新規) / `class-modules/graphics.png` +2.37(新規) / `class-modules/game-controllers.png` +1.84(新規) / `class-modules/game-scenes.png` +1.74(新規) / `architecture/class-overview.svg` +1.29(新規) / `class-modules/game-systems.svg` +1.03(新規) / `class-modules/core.png` +0.85(新規) / `class-modules/graphics.svg` +0.75(新規) / `class-modules/game-debug.png` +0.69(新規) / `class-modules/game-components.png` +0.67(新規) / `class-modules/game-scenes.svg` +0.62(新規) / `class-modules/game-controllers.svg` +0.62(新規)
23. `8d89575` 2026-11-07（+25.47MB、15 ファイル A15 D0 M0 R0、カバー率 100%）: `capsules/library_hero_3840x1240.png` +5.07(新規) / `screenshots/screenshot_3_1920x1080.png` +3.95(新規) / `screenshots/screenshot_4_1920x1080.png` +3.17(新規) / `screenshots/screenshot_2_1920x1080.png` +2.89(新規) / `screenshots/screenshot_5_1920x1080.png` +2.88(新規) / `screenshots/screenshot_1_1920x1080.png` +2.58(新規) / `capsules/main_capsule_1232x706.png` +1.25(新規) / `capsules/vertical_capsule_748x896.png` +1.00(新規) / `capsules/library_capsule_600x900.png` +0.81(新規) / `capsules/header_capsule_920x430.png` +0.61(新規) / `capsules/library_header_920x430.png` +0.61(新規) / `screenshots/screenshot_6_1920x1080.png` +0.49(新規) / `capsules/small_capsule_462x174.png` +0.13(新規) / `capsules/library_logo.png` +0.03(新規) / `steam/store-page.md` +0.01(新規)
24. `550f4aa` 2026-11-12（-25.71MB、223 ファイル A2 D17 M203 R1、カバー率 68%）: `models/golf_puzzle_baked_lod1.glb` -1.37(変更) / `terrain_materials/terrain_02_bunker_albedo.png` -1.32(変更) / `terrain_materials/terrain_02_bunker_normal_dx.png` -1.31(変更) / `terrain_materials/terrain_00_fairway_albedo.png` -1.29(変更) / `terrain_materials/terrain_01_rough_albedo.png` -1.26(変更) / `terrain_materials/terrain_03_green_albedo.png` -1.24(変更) / `terrain_materials/terrain_07_stone_albedo.png` -1.20(変更) / `terrain_materials/terrain_03_green_normal_dx.png` -1.17(変更) / `terrain_materials/terrain_00_fairway_normal_dx.png` -1.15(変更) / `terrain_materials/terrain_06_lava_albedo.png` -1.12(変更) / `terrain_materials/terrain_04_ice_albedo.png` -1.07(変更) / `terrain_materials/terrain_06_lava_normal_dx.png` -1.07(変更) / `terrain_materials/terrain_07_stone_normal_dx.png` -1.04(変更) / `terrain_materials/terrain_04_ice_normal_dx.png` -1.03(変更) / `terrain_materials/terrain_01_rough_normal_dx.png` -0.93(変更)
25. `7708347` 2026-11-13（+121.46MB、6 ファイル A4 D0 M2 R0、カバー率 100%）: `promo/wikigolf_trailer_final.mp4` +120.41(新規) / `promo/wikigolf_thumbnail.png` +1.03(新規) / `steam/trailer-plan.md` +0.01(新規) / `promo/build_trailer.py` +0.01(新規) / `.gitignore` +0.00(変更) / `.gitattributes` +0.00(変更)
26. `e02d3d2` 2026-12-15（+5.46MB、26 ファイル A17 D0 M9 R0、カバー率 100%）: `title/DistantForest.glb` +2.01(新規) / `title/Pine.glb` +1.29(新規) / `title/Cypress.glb` +1.29(新規) / `title/Oak.glb` +0.67(新規) / `title/Azalea.glb` +0.05(新規) / `title_cinematic/TitleCourseScenery.cpp` -0.05(変更) / `title_cinematic/TitleCoursePlacements.h` +0.04(新規) / `title/Tee.glb` +0.03(新規) / `title/RiverRockA.glb` +0.02(新規) / `title/RiverRockB.glb` +0.02(新規) / `title/RiverRockC.glb` +0.02(新規) / `title/MeadowFlower.glb` +0.02(新規) / `title/Reeds.glb` +0.01(新規) / `title/FloweringLilyPad.glb` +0.01(新規) / `title/LilyPad.glb` +0.01(新規)
27. `9c9bba4` 2026-12-20（+11.34MB、10 ファイル A9 D0 M0 R1、カバー率 100%）: `thumbnails/2_play1.png` +2.84(新規) / `thumbnails/5_course_variety.png` +1.86(新規) / `promo/wikigolf_course_variety.png` +1.72(新規) / `thumbnails/4_title.png` +1.62(新規) / `thumbnails/3_play2.png` +1.34(新規) / `thumbnails/1_main.png` +1.03(新規) / `promo/wikigolf_course_variety_1280.png` +0.87(新規) / `docs/tutorial-flow-redesign.md` +0.05(新規) / `promo/build_course_variety.py` +0.00(新規) / `promo/プロモーション動画.mp4` +0.00(改名)


## 4. 資産ごとの履歴【実測】

サイズは byte 値から MB（10^6）に換算。「前→後」は同じ資産の直前の版との比較。PNG/JPEG の解像度は IHDR/SOF から、GLB の頂点数・テクスチャ寸法は GLB の JSON チャンクから読んだ。

### 4.1 地形マテリアル（`Assets/textures/terrain_materials/`、albedo 8 + normal 8）

| 日付 | コミット | 出来事 | 合計 | 備考 |
|---|---|---|---|---|
| 04-03 | `37fdcfa` | 16 枚を追加 | 52,291,903B（52.29MB） | 1254×1254、RGB 8bit・非インターレース PNG。1 枚 1.73〜3.84MB。コミット件名は自動生成（`chore(backup)`） |
| 11-12 | `550f4aa` | 1024×1024 に縮小 | 34,753,954B（34.75MB） | **−17.54MB（−33.5%）**。面積比 (1024/1254)² = 0.667 に一致。コミット件名は「アセットを軽量化し効果音をMP3へ統一」 |

16 枚の内訳（MB、前→後）:

| 素材 | albedo | normal_dx |
|---|---|---|
| 00 fairway | 3.77→2.47 (−34.3%) | 3.48→2.33 (−33.0%) |
| 01 rough | 3.75→2.50 (−33.5%) | 3.04→2.12 (−30.4%) |
| 02 bunker | 3.84→2.52 (−34.4%) | 3.78→2.47 (−34.6%) |
| 03 green | 3.50→2.27 (−35.3%) | 3.56→2.39 (−32.9%) |
| 04 ice | 3.13→2.06 (−34.3%) | 2.89→1.86 (−35.7%) |
| 05 water | 2.34→1.58 (−32.5%) | 1.73→1.15 (−33.6%) |
| 06 lava | 3.42→2.29 (−32.8%) | 3.35→2.28 (−32.0%) |
| 07 stone | 3.58→2.38 (−33.5%) | 3.12→2.09 (−33.2%) |

### 4.2 空（skybox）

| 日付 | コミット | 出来事 | 数 / 合計 | 備考 |
|---|---|---|---|---|
| 01-28 | `d9ad27b` | `src/resources/textures/skybox_{default,ocean,space,sunset}_px_*.png` 4 枚 | 4 / 2,169,732B | タイムスタンプ付き名の単独画像。`skybox_space_px_…png` は拡張子が png だが**中身は JPEG**（1024×1024） |
| 02-12 | `9c1105f` | `Assets/textures/runtime_skybox/` 150 枚（25 テーマ × 6 面、512×512 RGBA） | 150 / 24,153,282B | 生成ツール `SkyboxGen`（`CMakeLists.txt` 454 行付近）で作れる種類の画像。生成物をそのままコミットしたかは未確認 |
| 03-02〜03-05 | `7a093d8` `75e5fae` `80b0492` | 一部の面を再生成 | 23,994,700 → 23,884,602 → 23,667,913B | 各 −0.16 / −0.11 / −0.22MB |
| 03-06 | `505c789` | 150 枚を全削除 | 0 | −23.67MB（理由は記録なし。03-24 に戻る） |
| 03-24 | `bdf2294` | 156 枚を再追加（`skybox_golf_course_clear_*` 6 面 723,738B を含む） | 156 / 24,216,936B | |
| 11-04 | `d397881` | 単独の `skybox_*_px` 3 枚（ocean/space/sunset）を削除、`skybox_default_px` のみ残す | `Assets/textures` 側 1 枚 480,386B | タイトルが使用（`TitleScene.cpp`）。`src/resources` 側の 4 枚は残存 |
| 11-12 | `550f4aa` | 150 枚を**可逆再圧縮**、`golf_course_clear` 6 面を削除 | 150 / 19,546,162B | 150 枚の画素は**全枚が前版と完全一致**（RGBA 比較で 150/150）。23,493,198→19,546,162B（−16.8%）。1 枚あたり −0.6%〜−24.4% |

### 4.3 地球儀（タイトル・遷移・空に浮かぶ地球儀）

| 日付 | コミット | 出来事 | サイズ | 備考 |
|---|---|---|---|---|
| 01-28 | `d9ad27b` | `models/Wikipedia_puzzle_globe_3D_render.stl`（LFS） | **122,482,334B（122.48MB）** | 二値 STL とみなすと (B−84)/50 = **2,449,645 三角形**【計算】（端数ゼロで整合） |
| 03-15 | `06f0d39` | ルートの STL を削除し `Assets/models/` に作り直し（LFS） | 15,634,584B（15.63MB） | −87.2%。**312,690 三角形**【計算】（同率）。中身を変えた再書き出し |
| 03-24 | `bdf2294` | 同名の `.glb` を追加 | 16,752,816B（16.75MB） | 545,336 頂点・305,317 三角形、テクスチャなし【実測】 |
| 09-15 | `42e4769` | `wiki_globe_lod1.stl`（LFS）6,710,334B / `lod2.stl` 1,563,484B | 計 8.27MB | 134,205 / 31,268 三角形【計算】 |
| 11-04 | `d397881` | 上記 4 本を削除し、テクスチャ埋め込みの `golf_puzzle_baked_lod0/1/2.glb` | 6,997,864 + 2,442,460 + 841,528 = 10,281,852B | 三角形 16,128 / 3,968 / 960【実測】。LOD0 は 4096×2048 の base color と normal を埋め込み（法線マップで高ポリの陰影を再現） |
| 11-12 | `550f4aa` | LOD1 の埋め込みテクスチャを 2048×1024→1024×512、LOD2 を 1024×512→512×256 に縮小 | 1,068,876B（−56.2%）/ 354,124B（−57.9%）。3 本計 8,420,864B | 頂点数・三角形数は不変【実測】。LOD0 は不変 |

地球儀の合計の推移【実測】: 122.48（01-28）→ 15.63（03-15）→ 32.39（03-24、glb と stl 併存）→ 40.66（09-15）→ 10.28（11-04）→ **8.42（11-12）**。ピーク 122.48 に対し **−93.1%**、03-24 以降の併存時の 40.66 に対し −79.3%。

### 4.4 ロボットゴルファー（`Assets/models/G01_Robot_Golfer_Phases.glb`）

| 日付 | コミット | サイズ | 備考 |
|---|---|---|---|
| 09-11 | `2bb5967` | 9,981,028B（9.98MB） | クラブモデルを置き換え |
| 09-15 | `1a8a414` | 10,509,328B（10.51MB、+0.53） | 「ロボットモデル更新」。以降変更なし |

現行 GLB の中身【実測】: 104,681 頂点・161,298 三角形・38 ノード・1 スキン・アニメーション 11 本。埋め込み PNG は 512×512（313KB）と 1024×1024（30KB）だけで、**BIN チャンク 10.28MB（97.8%）が頂点・アニメーション・スキン**。つまりサイズの支配項はテクスチャでなくメッシュとアニメーション。圧縮・間引きは未着手。

### 4.5 フォント

| 日付 | コミット | 出来事 | サイズ |
|---|---|---|---|
| 01-09 | `8b51a8a` | `src/resources/textures/Assets/Fonts/Mamelon-5-Hi-Regular.otf` | 3,242,436B |
| 03-15 | `06f0d39` | `Assets/Fonts/` に複製（重複 2 か所に） | 計 6.48MB |
| 04-12〜14 | `51d67f4` `1bed948` | `src/resources` 側を一度削除→復元 | 往復 |
| 08-19 | `4ba63d4` | Kiwi Maru 3 本（Light 4,954,872 / Regular 5,037,676 / Medium 5,095,864B）、Barlow Condensed 18 本（計 1,843,412B）、Share Tech Mono 1 本（約 0.04MB） | +16.97MB |
| 11-04 | `d397881` | Mamelon 2 本（−6.48）、Kiwi Maru Light/Regular（−9.99）、Barlow 14 本（−1.44）を削除 | −17.92MB |
| 現在 | | Kiwi Maru Medium 5.10 + Barlow 4 本 0.40 + Share Tech Mono 0.04 = **5.54MB（6 ファイル）** | |

Kiwi Maru Medium（5.10MB）だけで配布フォントの 92%。日本語フォントの**サブセット化は未着手**（候補。やっていないので成果としては書かない）。

### 4.6 BGM・効果音

| 資産 | 日付 | コミット | 出来事 | サイズ |
|---|---|---|---|---|
| `bgm_game.mp3` | 01-09 | `8b51a8a` | 初回から（`sounds/`） | 1,875,619B（以降**一度も再エンコードしていない**） |
| `bgm_result.mp3` | 01-09 | `8b51a8a` | 初回から | 6,669,376B。**11-04 に未使用として削除**（−6.67MB） |
| `bgm_title.mp3` | 01-09 | `8b51a8a` | 初回から | 4,993,566B（`sounds` で最大） |
| 3 本の複製 | 03-15〜04-13 | `06f0d39` / `480c124` | `Assets/sounds/` へコピーし、旧 `sounds/` を 04-13 に削除 | 一時 27.08MB |
| `se_Fairway` | 11-12 | `550f4aa` | wav→mp3 | 222,054→15,086B（−93.2%） |
| `se_Rough` | 11-12 | `550f4aa` | wav→mp3 | 195,766→16,628B（−91.5%） |
| `se_OB.wav` | — | — | **現在も WAV のまま** | 274,068B（SE で最大） |

`Assets/sounds` は 21 ファイル 7.98MB（BGM 2 本が 6.87MB = 86%）。初回の `sounds/` 13.8MB に対し −42%【計算】。

### 4.7 UI 画像（地形アイコン・タイトル写真・小物）

| 資産 | 日付 | コミット | 出来事 | 前→後 |
|---|---|---|---|---|
| 地形 UI アイコン 8 枚 `all_terrain_ui_assets/` | 09-15 | `f5f4804` | 追加（1254×1254） | 0→15,367,678B（1 枚 1.84〜2.08MB） |
| 同上 | 11-04 | `d397881` | 実表示サイズに縮小（1000×940） | 15.37→0.103MB（**−99.3%**、1 枚 11〜15KB） |
| 同上 | 11-12 | `550f4aa` | さらに 400×376 | 103,269→109,888B（**ファイルは +6.6KB**。rough +4.0KB、lava・water +2.4KB、fairway +0.8KB は再エンコードで増えた。VRAM は約 6.3 倍小さくなる、8 節） |
| タイトル写真 `Golfer_swing.jpg` | 03-15 | `06f0d39` | 追加（1296×968 JPEG。タイトルの記事テクスチャに使用）。`Golfer_swing_(cropped).jpg` 119,886B は 03-18 `28d9567` で削除 | 354,384B |
| 同上 | 11-12 | `550f4aa` | 480×359 に縮小 | 354,384→63,697B（**−82.0%**） |
| `golf_ball_icon_transparent.png`（ミニマップ） | 11-12 | `550f4aa` | 1254²→128² | 307,916→7,561B（−97.5%） |
| `ui_wind_arrow.png` | 11-12 | `550f4aa` | 1024²→128² | 184,676→3,790B（−97.9%） |
| `ui_speedup_*` 4 枚 | 11-12 | `550f4aa` | 2310×1774→512×393 | 計 336,331→121,001B（−64.0%） |
| `Club_01〜09_*.png`（クラブ画像 9 枚、1254²） | 04-14 → 11-04 | `1bed948` → `d397881` | 追加 → 未使用として削除 | 0→14,770,203B→0（現在の `Assets/textures/Clubs/*.png` は 1KB 前後） |
| `GRASS_BASE/NOMAL/RCUGHNESS.png` | 03-15 → 11-04 | `06f0d39` → `d397881` | 追加（計 10.69MB）→ NOMAL・RCUGHNESS を削除（−6.75MB） | `GRASS_BASE.png` は**残存**（3,904,258B。`550f4aa` で可逆再圧縮 −44,546B）。**コードからの参照なし**（9 節） |

### 4.8 動画

| 資産 | 日付 | コミット | 出来事 | サイズ |
|---|---|---|---|---|
| `Assets/videos/aptma_intro.mp4`（タイトルの導入映像、配布に入る） | 03-24 / 03-28 / 05-03 | `bdf2294` / `d1430f4` / `0ef209d` | 追加 → 差し替え → 差し替え | 1,229,425 → 1,445,329 → **2,247,352B** |
| `promo/wikigolf_trailer_final.mp4`（LFS、配布外） | 11-13 | `7708347` | 紹介動画の完成版を追加 | 120,407,255B（120.41MB） |
| `promo/プロモーション動画.mp4` | 12-20 | `9c9bba4` | **R100（改名）**。同じ oid。サイズ増減 0 | 120,407,255B |
| `promo/` の画像 | 11-13 / 12-20 | `7708347` / `9c9bba4` | サムネイル 1.03 → 7 枚 +11.28 | 現在 12.32MB |

### 4.9 データ（旧 DB とリンクグラフ。仕組みは別担当、サイズだけ）

| 日付 | コミット | 出来事 | サイズ（LFS 実体） |
|---|---|---|---|
| 07-09 | `6ee5f1a` | `jawiki_sdow-001_part1/2/3.sqlite` を追加（1000MiB ずつ 3 分割、CMake ビルド時に結合） | 1,048,576,000 + 1,048,576,000 + 260,976,640 = **2,358,128,640B** |
| 09-06 | `0c871cb` | 2026-08-01 のダンプから再生成 | part3 → 503,136,256B。合計 **2,600,288,256B（2.60GB）**。part1/2 は同サイズで別 oid |
| 11-04 | `a514f8a` | `content_filter.tsv`（記事フィルターの除外リスト）を追加（配布に入る） | 約 0.5MB（現在 0.514MB） |
| 11-07 | `3366763` | SQLite を削除し `jawiki.linkgraph`（LZMS）を追加。`sqlite3.c` 9,015,946B + `.h` 639,887B も削除 | 126,520,833B |
| 11-07 | `d9865d7` → `b4e64a9` | zstd の展開コード（`libs/zstd-1.5.7` 934,616B）を追加 → データを zstd 版に置換・再生成 | 119,833,590B（−5.3%。**現行**） |

DB: 2.60GB → 0.12GB = **−95.4%（約 21.7 分の 1）**【計算】。ただし配布物の比較では `sqlite3.c` 9.0MB の撤去と exe −約 1MB【記載、`3366763` 本文】も含まれる。

### 4.10 libs・サードパーティ・docs

| 資産 | 日付 | コミット | 出来事 | サイズ |
|---|---|---|---|---|
| Effekseer（`libs/Effekseer`） | 01-09〜11-04 | `8b51a8a`〜`d397881` | `.lib` 2 本 7.02MB を含む。未使用のため `d397881` で削除 | 7.31MB（−7.31） |
| assimp（`libs/assimp-6.0.2`） | 01-09〜 | | `.dll` 4.86 + **`.dll.bak` 5.78** + `.lib` 0.57 + ヘッダ 0.95。変更なし | 12.16MB（`.bak` は配布外・不要の疑い。未確認） |
| `src/thirdparty/sqlite3` | 01-09〜11-07 | | `sqlite3.c` 9.0MB | 9.66MB（−9.66、`3366763`） |
| zstd（展開部のみ） | 11-07 | `d9865d7` | 追加 | +0.93MB |
| `docs/architecture` の図 | 11-04〜11-07 | `d397881` +1.69 / `17d1c1a` +45.98 | クラス図の再生成。`class-full.png` 1 枚で 21.32MB | 配布外 |
| `docs/steam` の素材 | 11-07 | `8d89575` | カプセル・スクリーンショット 15 ファイル +25.47 | 配布外 |
| ルート直下の作業用 .cpp | 03-20 | `757ab71` | `old_WikiGolfScene*.cpp` など 5 本 0.78MB（現在のツリーには無い） | 配布外 |

その他の単独資産: `GolfCart.glb` は 03-20 追加 5,654,760B（19.8 万頂点・125 メッシュ）→ 05-15 の `4ddf242` で 222,216B（−96.1%）→ 11-04 `d397881` で削除。


## 5. `d397881` と `550f4aa` の全内訳（Bin A→B）【実測】

### 5.1 `d397881`（2026-11-04「体験版ビルドの追加と地球儀モデルの刷新、未使用アセットの整理」）

1,151 ファイル（追加 18 / 削除 1,092 / 変更 41）、**115.0MB → 12.5MB（−102.43MB）**。本線の親は `acce29b`。`Assets/`（data 除く）は 1,367 → 286 ファイル、215,958,532 → 122,352,609B（−93.6MB、**−43.3%**）。

カテゴリ別小計（MB）:

| カテゴリ | ファイル数 | 前 | 後 | 増減 |
|---|---|---:|---:|---:|
| 3D モデル（`Assets/models`） | 12（+3 / −9） | 40.99 | 10.28 | −30.71 |
| フォント（Kiwi Maru 2 + Barlow Condensed 14 + Mamelon 2〔`Assets/Fonts` と `src/resources` に複製〕） | 18（−18） | 17.92 | 0 | −17.92 |
| 地形 UI アイコン | 8（変更 8） | 15.37 | 0.10 | −15.26 |
| クラブ画像 `Club_*.png` | 9（−9） | 14.77 | 0 | −14.77 |
| 効果音・BGM | 12（−12） | 8.51 | 0 | −8.51 |
| 旧 `GRASS_*`・`skybox_*_px` 単体 | 5（−5） | 8.44 | 0 | −8.44 |
| `libs/Effekseer` | 6（−6） | 7.31 | 0 | −7.31 |
| kenney_input-images | 777（−777） | 0.74 | 0 | −0.74 |
| `Assets/textures` その他（`ui_gauge_fill/marker`） | 2（−2） | 0.41 | 0 | −0.41 |
| `Assets/ui` | 253（−253） | 0.09 | 0 | −0.09 |
| `Assets/data`（0 バイトの空ファイル） | 1（−1） | 0 | 0 | 0 |
| コード・設定・その他 | 42（+9 / 変更 33） | 0.43 | 0.46 | +0.03 |
| `docs/architecture`（クラス図 PNG 3 + mmd 3） | 6（+6） | 0 | 1.69 | +1.69 |
| **合計** | **1,151** | **114.97** | **12.54** | **−102.43** |

50KB 以上の 73 ファイル（全体の増減絶対値の 99.4%）は全部個別に示す（B）。残り 1,078 ファイル（kenney 774、`Assets/ui` 253、コード・図ほか 51）は各 50KB 未満で、合計 1,135,090B → 414,401B（−0.72MB）。

| ファイル | 前 B | 後 B |
|---|---:|---:|
| `Assets/models/Wikipedia_puzzle_globe_3D_render.glb` | 16,752,816 | 削除 |
| `Assets/models/Wikipedia_puzzle_globe_3D_render.stl`（LFS） | 15,634,584 | 削除 |
| `Assets/models/golf_puzzle_baked_lod0.glb` | 新規 | 6,997,864 |
| `Assets/models/wiki_globe_lod1.stl`（LFS） | 6,710,334 | 削除 |
| `Assets/sounds/bgm_result.mp3` | 6,669,376 | 削除 |
| `Assets/Fonts/Kiwi_Maru/KiwiMaru-Regular.ttf` / `-Light.ttf` | 5,037,676 / 4,954,872 | 削除 |
| `libs/Effekseer/Effekseer.lib` / `EffekseerRendererDX11.lib` | 3,673,418 / 3,346,986 | 削除 |
| `Assets/textures/GRASS_RCUGHNESS.png` / `GRASS_NOMAL.png` | 3,570,616 / 3,175,048 | 削除 |
| `Assets/Fonts/Mamelon-5-Hi-Regular.otf` / `src/resources/textures/Assets/Fonts/` 側の複製 | 3,242,436 / 3,242,436 | 削除 |
| `Assets/models/golf_puzzle_baked_lod1.glb` | 新規 | 2,442,460 |
| 地形 UI アイコン 8 枚（rough / bunker / water / fairway / ice / green / lava / rock） | 2,079,143 / 2,043,000 / 1,938,061 / 1,891,344 / 1,863,154 / 1,856,608 / 1,855,996 / 1,840,372 | 14,592 / 12,559 / 12,792 / 13,585 / 13,039 / 11,239 / 12,804 / 12,659 |
| `Club_01〜09_*.png` 9 枚 | 1,628,464 / 1,603,814 / 1,598,494 / 1,668,541 / 1,578,818 / 1,652,135 / 1,682,035 / 1,674,785 / 1,683,117 | 削除 |
| `Assets/models/wiki_globe_lod2.stl`（LFS） | 1,563,484 | 削除 |
| `Assets/models/golf_puzzle_baked_lod2.glb` | 新規 | 841,528 |
| `Assets/textures/skybox_space_px_…` / `_sunset_px_…` / `_ocean_px_…` | 645,751 / 597,944 / 445,651 | 削除 |
| `Assets/sounds/judge_Bad.wav` | 592,408 | 削除 |
| `Assets/textures/ui_gauge_marker.png` / `ui_gauge_fill.png` | 270,270 / 135,147 | 削除 |
| `docs/architecture/class-wikigolf-scene.png` / `class-runtime.png` / `module-dependencies.png` | 新規 | 735,245 / 555,596 / 395,045 |
| `Assets/models/GolfCart.glb` | 222,216 | 削除 |
| 効果音 10 本（se_Fairway.mp3 219,008 / se_judge_fairway.wav 222,054 / se_judge_rough.wav 195,766 / se_Rough.mp3 127,894 / se_judge_bunker.mp3 125,184 / se_Bunker.mp3 98,058 / judge_Good.mp3 83,840 / se_charge.mp3 77,739 / se_judge_green.mp3 75,360 / se_judge_ob.mp3 25,703） | 計 1,250,606 | 削除 |
| `Assets/Fonts/Barlow_Condensed/` の 14 本 | 1 本 94,972〜107,176、計 1,439,116 | 削除 |
| `libs/Effekseer/Effekseer.h` / `Effekseer.SIMD.h` | 124,843 / 101,823 | 削除 |
| kenney の `.png`/`.ttf`/`.otf` 3 本（75,432 / 64,988 / 61,372）、`golf_club.fbx` 68,860 | | 削除 |

解像度の変化も同時に起きている【実測】: 地形 UI アイコン 1254×1254 → 1000×940、クラブ画像・`GRASS_*` は 1254×1254（削除）、skybox 単体は 1024×1024（削除）。

### 5.2 `550f4aa`（2026-11-12「アセットを軽量化し効果音をMP3へ統一」）

223 ファイル（追加 2 / 削除 17 / 変更 203 / 改名 1）、**88.74MB → 63.03MB（−25.71MB、−29.0%）**。親は `1bfc2ad`（マージコミット）。`Assets/`（data 除く）は 122,665,833 → 96,958,530B（−21.0%）。画像（PNG/JPEG 199 枚）は前後の画素を実際に比べて「縮小」と「可逆再圧縮」を分けた（PIL で全ファイルを RGBA に展開して比較）。

| 方法 | ファイル数 | 前 MB | 後 MB | 増減 MB | 全体に占める割合 |
|---|---:|---:|---:|---:|---:|
| 地形マテリアル 1254²→1024²（縮小） | 16 | 52.29 | 34.75 | −17.54 | 68.2% |
| `runtime_skybox` 150 枚（**画素完全一致の可逆再圧縮**、512² のまま） | 150 | 23.49 | 19.55 | −3.95 | 15.4% |
| 地球儀 LOD1/LOD2 の埋め込みテクスチャ縮小（GLB） | 2 | 3.28 | 1.42 | −1.86 | 7.2% |
| 縮小した UI 画像（アイコン 8、`ui_speedup` 4、ボール・ホール・風、タイトル写真） | 16 | 1.30 | 0.31 | −0.99 | 3.8% |
| 可逆再圧縮した他の PNG（`ui_judge` 4、`ui_terrain` 5、`GRASS_BASE`、`golfball_n`、Clubs 6） | 17 | 7.05 | 6.80 | −0.25 | 1.0% |
| 削除: `golf_course_clear` skybox 6 面 | 6 | 0.72 | 0 | −0.72 | 2.8% |
| 効果音 wav→mp3（`se_Fairway` / `se_Rough`。mp3 追加 2 + wav 削除 2） | 4 | 0.42 | 0.03 | −0.39 | 1.5% |
| 削除: Clubs 8 + `mark_check.png` | 9 | 0.016 | 0 | −0.016 | 0.1% |
| 改名 `se_Bunker_new.mp3`→`se_Bunker.mp3`（R100）、コード 2 本 | 3 | 0.17 | 0.17 | 0 | 0 |
| **合計** | **223** | **88.74** | **63.03** | **−25.71** | |

→ **可逆でない変更（縮小・変換・削除）が −21.5MB（84%）、可逆再圧縮が −4.2MB（16%）**。軽量化の大半は「解像度を落とした」ことで、PNG の圧縮条件の改善ではない（`550f4aa` 本文は件名のみで、手法の説明は無い。手法はファイルの実測から判定した）。

地形マテリアルの 16 枚は 4.1 節の表。`runtime_skybox` の内訳: 150 枚は 1 枚 75,174〜201,768B → 58,022〜179,039B（−0.6%〜−24.4%）。主要な個別ファイルの前後（B）:

| ファイル | 前 | 後 | 方法 |
|---|---:|---:|---|
| `golf_puzzle_baked_lod1.glb` | 2,442,460 | 1,068,876 | 埋め込み 2048×1024→1024×512（3 枚とも） |
| `golf_puzzle_baked_lod2.glb` | 841,528 | 354,124 | 同 1024×512→512×256 |
| `GRASS_BASE.png` | 3,948,804 | 3,904,258 | 可逆 |
| `Golfer_swing.jpg` | 354,384 | 63,697 | 1296×968→480×359 |
| `golf_ball_icon_transparent.png` | 307,916 | 7,561 | 1254²→128² |
| `ui_wind_arrow.png` | 184,676 | 3,790 | 1024²→128² |
| `ui_speedup_1_5x / 2_0x / 4_0x / 8_0x.png` | 90,530 / 81,131 / 79,366 / 85,304 | 34,754 / 27,910 / 26,798 / 31,539 | 2310×1774→512×393 |
| `golf_hole_icon_transparent.png` | 10,661 | 4,297 | 512²→128² |
| 地形 UI アイコン 8 枚（合計） | 103,269 | 109,888 | 1000×940→400×376（個別は 4.7 節） |
| `ui_judge_great / miss / nice / perfect` | 325,109 / 378,713 / 207,595 / 280,907 | 291,142 / 374,164 / 185,500 / 240,183 | 可逆 |
| `ui_terrain_bunker / fairway / green / ob / rough` | 404,058 / 269,721 / 365,030 / 325,357 / 244,913 | 391,045 / 253,618 / 345,305 / 308,114 / 220,910 | 可逆 |
| `golfball_n.png` | 287,877 | 276,500 | 可逆 |
| `se_Fairway.wav` → `.mp3` | 222,054 | 15,086 | −93.2% |
| `se_Rough.wav` → `.mp3` | 195,766 | 16,628 | −91.5% |
| `Clubs/*.png` 14 本（1.1〜1.4KB） | 計 17,882 | 計 6,322 | 8 本削除、6 本は可逆（7,631→6,322） |

## 6. 配布ビルドに入るもの・入らないもの

根拠: `CMakeLists.txt` の POST_BUILD（`WIKIGOLF_STATIC_BUILD=ON` のとき `Assets/{Fonts, all_terrain_ui_assets, models, shaders, sounds, textures, ui, videos}` をフォルダごと、`Assets/data` からは `jawiki.linkgraph` と `content_filter.tsv` だけをコピー。OFF のときは `Assets/` 全体）。`licenses/` と `CREDITS.md` も出力へコピーされる。

| 区分 | 現在の MB | 配布に入るか |
|---|---:|---|
| `Assets/data/jawiki.linkgraph` | 119.83 | **入る**（LFS） |
| `Assets/textures` | 61.50 | 入る（`runtime_skybox` 19.55、`terrain_materials` 34.75、直下 7.2） |
| `Assets/models` | 25.05 | 入る（ロボット 10.51、地球儀 8.42、title 5.47、ボール・クラブほか 0.65） |
| `Assets/sounds` | 7.98 | 入る |
| `Assets/Fonts` | 5.54 | 入る |
| `Assets/videos` | 2.25 | 入る |
| `Assets/shaders`（.hlsl）、`all_terrain_ui_assets`、`ui`、`content_filter.tsv` | 0.26 + 0.11 + 0.0004 + 0.51 | 入る（shaders は出力側でビルド時に `.cso` も作られる。`.cso` のサイズは**記録なし**） |
| **配布データ合計（`Assets/`）** | **223.05** | |
| `libs/assimp-6.0.2/assimp-vc143-mt.dll` | 4.86 | **非 static ビルドだけ**出力にコピー。static ビルドは `libs/assimp-6.0.2/static/*.lib`（`.gitignore` 済み＝リポジトリ外）を exe に静的リンクする |
| exe 本体 | 記録なし | `3366763` 本文に「SQLite 撤去で約 1MB 小さくなる」【記載】があるだけ。ビルド成果物のサイズ記録はどこにも無い |
| `promo/`（動画 120.41 + 画像 12.32） | 132.73 | **入らない**（リポジトリ容量だけ） |
| `docs/`（クラス図 40 + Steam 素材 25 ほか） | 74.24 | 入らない |
| `src/resources/` の画像・フォント 20 ファイル | 6.93 | 入らない（CMake はコピーせず、コードの参照もない） |
| `libs/`（上記 DLL 以外: `.dll.bak` 5.78、`.lib`、ヘッダ、zstd） | 8.2 | 入らない（ビルド時リンク用） |
| `src/`（コード）・`tools/`・テスト・その他 | 約 4.5 | 入らない |

【計算】リポジトリ全体 454.6MB のうち配布データは 223.0MB（49%）。残り 231.6MB（promo 132.7、docs 74.2、libs 13.1、`src/resources` 6.9、コード等 4.6）は配布外。
過去の配布データ（同じ式、`assets_B` + `data_B`）: 04-14 169.6MB → 07-09 2,523.7MB（DB 追加）→ 10-27 **2,816.2MB** → 11-07 249.4MB → 11-12 217.3MB → 12-20 223.0MB。旧静的ビルドは結合済みの `jawiki_sdow-001.sqlite`（約 2.6GB）を出力に置いていた（`acce29b` の CMake）ので、旧 DB 期の配布は DB 2.6GB + Assets 0.2GB で約 2.8GB だった。

## 7. リポジトリ（.git）と Git LFS の容量

### 7.1 LFS: 履歴に出てくる実体は 13 個、合計 5,471,569,310B（5.47GB）【実測】

`git lfs ls-files --all` と、全 623 コミットの pointer（blob サイズ 300B 以下かつ `version https://git-lfs…`）から数えた。

| # | パス | サイズ B | 追加 | 置換・削除 |
|---|---|---:|---|---|
| 1 | `models/Wikipedia_puzzle_globe_3D_render.stl` | 122,482,334 | `d9ad27b` 01-28 | `06f0d39` 03-15 |
| 2 | `Assets/models/Wikipedia_puzzle_globe_3D_render.stl` | 15,634,584 | `06f0d39` | `d397881` 11-04 |
| 3, 4 | `jawiki_sdow-001_part1/2.sqlite`（第 1 版） | 1,048,576,000 ×2 | `6ee5f1a` 07-09 | `0c871cb` 09-06 で別 oid に置換 |
| 5 | `…part3.sqlite`（第 1 版） | 260,976,640 | `6ee5f1a` | `0c871cb` |
| 6, 7 | `…part1/2.sqlite`（第 2 版） | 1,048,576,000 ×2 | `0c871cb` | `3366763` 11-07 |
| 8 | `…part3.sqlite`（第 2 版） | 503,136,256 | `0c871cb` | `3366763` |
| 9, 10 | `wiki_globe_lod1.stl` / `lod2.stl` | 6,710,334 / 1,563,484 | `42e4769` 09-15 | `d397881` |
| 11 | `jawiki.linkgraph`（LZMS） | 126,520,833 | `3366763` | `b4e64a9` |
| 12 | `jawiki.linkgraph`（zstd、現行） | 119,833,590 | `b4e64a9` | — |
| 13 | `promo/…mp4`（現行名は `プロモーション動画.mp4`） | 120,407,255 | `7708347` 11-13 | 改名のみ（同 oid） |

- DB の 6 オブジェクト（版違い含む）だけで **4,958,416,896B = 履歴 LFS の 90.6%**。DB は「同じ 2.6GB を再生成のたびに丸ごと別実体で保存した」ことになる（part1/2 は同サイズでも別 oid）。
- 現在（`HEAD`）が参照する LFS 実体は 2 個、**240,240,845B（240.2MB）**: linkgraph 119.83 + 動画 120.41。
- `.gitattributes` の推移: `d9ad27b` で `*.stl` → `6ee5f1a` で `Assets/data/*.sqlite` を追加 → `3366763` で `*.linkgraph` に置換 → `7708347` で `promo/*.mp4` を追加（現行は `*.stl` / `Assets/data/*.linkgraph` / `promo/*.mp4`）。

### 7.2 .git のサイズ（この PC のローカル。リモートの使用量ではない）【実測】

| 項目 | サイズ |
|---|---|
| `.git/objects`（通常の git オブジェクト。全ブランチ・worktree 分を含む） | 350,054,324B（350.1MB）。`git count-objects -v`: pack 3 本 340,742KiB、緩いオブジェクト 199 個 700KiB、pack 内 11,751 オブジェクト |
| `.git/lfs/objects`（ローカルの LFS 実体キャッシュ） | **11,138,112,341B（11.14GB）、98 ファイル** |
| `.git` 全体 | 11,489,351,705B（11.49GB） |

LFS キャッシュ 98 個のうち、履歴の pointer が参照する 13 個のうちローカルにあるのは 9 個（2,990,958,336B）。**残り 89 個（8,147,154,005B = 8.15GB）は履歴のどの pointer からも参照されていない**（200MB 前後のファイルが 40 個ある。開発中の試作ファイルと思われるが、由来は未確認）。「.git が 11GB」は clone サイズでもリモート容量でもないので、ポートフォリオに書かない。
通常の git オブジェクトが 350MB に収まっているのは、大きな資産がほぼ LFS（pointer）か、PNG のような追加以外で変化しない資産のため。**GitHub 上の LFS 使用量・clone サイズ・帯域は記録なし**（リモートを見ていない）。


## 8. VRAM・メモリの概算

### 8.1 前提（コードで確認した事実）

- 画像テクスチャはすべて **`DXGI_FORMAT_R8G8B8A8_UNORM`（1 画素 4 バイト、無圧縮）**。PNG/JPEG はファイルサイズに関係なく**原寸のまま展開**される（`ResourceManagerTextures.cpp`。読み込み時の縮小処理なし）。BC 圧縮（DDS）は未着手。
- ミップ: 11-07 の `dc01d31`（件名「610M の MEDIUM で重い箇所を軽くし…」）より前は `MipLevels = 1`（ミップなし）。以降、通常の画像は CPU で全段のミップを作り（`CreateMippedTexture2D`）、地形テクスチャ配列は `MipLevels = 0` ＋ `GenerateMips` で全段。空のキューブマップ（512²×6 面）と影のデプスはミップなしのまま。
- ミップ連鎖の合計 = Σ（max(1, w≫k) × max(1, h≫k) × 4）。ほぼ基底の 4/3 倍。ドライバのアライメント・パディングは含まない。
- 地形マテリアルは albedo 配列（8 層）と normal 配列（8 層）の 2 本。地球儀は 3 LOD すべて、タイトルとプレイ中に先読みされる（`LoadingSceneGameplay.cpp`「全 LOD を先に読み込んでおく」）。LOD ごとに base color と normal の 2 枚を読む（ORM 画像は読まない）。

### 8.2 計算（常駐サイズ）【計算】

| 対象 | 構成 | 式 | 計算値（MB / MiB） |
|---|---|---|---|
| 地形配列 〜11-06 | 1254²×16 層、ミップなし | 1254×1254×4 B = 6,290,064 B/層 × 16 | **100.64MB**（96.0MiB） |
| 同 11-07〜11-11（`dc01d31` 後） | 1254²、全 11 段 | 8,384,072 B/層 × 16 | **134.15MB**（127.9MiB） |
| 同 11-12〜現行（`550f4aa` 後） | 1024²、全 11 段 | 5,592,404 B/層 × 16 | **89.48MB**（85.3MiB） |
| 地球儀 LOD0（4096×2048 ×2 枚） | 全 13 段 | 44,739,244 B × 2 | **89.48MB**（85.3MiB）。不変 |
| 同 LOD1: 11-04〜11-11 | 2048×1024 ×2 | 11,184,812 × 2 | 22.37MB |
| 同 LOD1: 現行 | 1024×512 ×2 | 2,796,204 × 2 | 5.59MB |
| 同 LOD2: 11-04〜11-11 | 1024×512 ×2 | 2,796,204 × 2 | 5.59MB |
| 同 LOD2: 現行 | 512×256 ×2 | 699,052 × 2 | 1.40MB |
| 地球儀 3 LOD 合計 | 11-04〜11-11 → 現行 | 117,440,520 → 96,469,000 B | 117.44MB → **96.47MB**（−17.9%） |
| 空のキューブマップ（1 テーマ分） | 512²×6 面、`R8G8B8A8_UNORM`、ミップなし | 512×512×4×6 | 6.29MB（6.0MiB）。25 テーマのうち記事に合う 1 つを読む |
| シャドウマップ | 2048²、`R32_TYPELESS`（D32_FLOAT）、ミップなし | 2048×2048×4 | 16.78MB（16.0MiB）。`ShadowRenderSystem.cpp` |
| 地形 UI アイコン 8 枚（`LoadingSceneGameplay` で先読み） | 1254² → 1000×940 → 400×376 | 全段で 8 枚 | 67.07MB → 40.10MB → **6.42MB**（ミップあり）【概算: 8 枚すべて常駐】 |
| ミニマップのボール画像 | 1254² → 128² | 全段 | 8.38MB → 0.087MB（−99%）【概算: 先読み対象】 |
| `ui_speedup_*` 4 枚 | 2310×1774 → 512×393 | 全段 ×4 | 87.40MB → 4.29MB【概算: `BallFastForwardIndicator` が倍速の段階ごとに 1 枚ずつ読む。4 段階すべて使った後の最大値。PNG は 1 枚 80KB 程度なのに展開後は 1 枚 16.4MB（ミップなし）】 |
| タイトル写真 | 1296×968 → 480×359、D2D の 32bpp PBGRA | 1296×968×4 → 480×359×4 | 5.02MB → 0.69MB【概算: Direct2D ビットマップ、ミップなし】 |
| 画面依存（例） | 1920×1080、MSAA 4x、`R8G8B8A8` + `D24S8` | カラー 1920×1080×4×4、深度も同じ、解決先 1920×1080×4 | 33.18 + 33.18 + 8.29MB【概算: 実際の内部解像度とサンプル数は画質プリセットで変わる】 |

【計算】上位の合計（地形配列 + 地球儀 + 空 + 影）: 11-07〜11-11 の 134.15 + 117.44 + 6.29 + 16.78 = **274.65MB** → 現行 89.48 + 96.47 + 6.29 + 16.78 = **209.02MB**（**−65.6MB、−23.9%**）。

読み取れること:
- `550f4aa` の地形配列の縮小（1254²→1024²）は、**ミップ追加（+33.5MB）で増えた分を取り戻し、ミップ導入前（100.64MB）よりも 11.2MB 小さく**した。「−33%」はミップなしどうしの比（100.64→67.11MB）でもミップありどうしの比（134.15→89.48MB）でも同じ。
- 現行の VRAM の最大項目は**地球儀 LOD0 の 4096×2048 テクスチャ 2 枚（89.48MB）で、上位合計の 43%**。ファイルは 6.4MB の PNG（base 395KB + normal 5.78MB）だが、展開すると 67.1MB（ミップなし）〜89.5MB。4.3 節のとおり LOD0 は変更していない。ここが次の削減余地（【計算】BC7 なら 1 画素 1 バイトなので同じ 2 枚が約 22.4MB）。ただし**未着手**であり成果としては書かない。
- ファイルサイズと VRAM は別物。`ui_speedup`（PNG 80KB）は展開後 16.4MB、地球儀 LOD0 の normal（PNG 5.78MB）は展開後 33.6MB（ミップなし）。

### 8.3 RAM 側のキャッシュ・上限【記載】【計算】

| 項目 | 値 | 出どころ |
|---|---|---|
| 記事データのキャッシュ（戻るときは通信しない） | 上限 **128MiB**（134,217,728B = 134.2MB）。画像の画素が大半 | `WikiPageDataFetcher.cpp` の `kRememberedPagesByteBudget`。**`39df441`（11-13）で新設**。それ以前に同種の上限は無い。1 記事の画像は 1 通信 8MiB、画素合計 48MiB まで |
| HTML コーステクスチャの上限 | BGRA8 で最大 128MiB（32Mi 画素 × 4B）。キャッシュは最大 2 記事・合計 128MiB。生成中は現在分 + キャッシュで最大 **256MiB**【計算: docs の上限の和】 | `docs/html-course-rendering.md`「上限・キャッシュ」。【記載】 |
| 文字のラスタキャッシュ | 上限 24MiB（25.2MB） | `TextRenderer.h` の `kMaxRasterCacheBytes`（文字描画のバッチ処理を最適化した `d023d5c`、08-09 の時点でのキャッシュ上限。導入コミットの特定まではしていない） |
| リンクグラフ展開後 | **約 250MB** | `tools/linkgraph/README.md`、`3366763` 本文【記載】 |
| 旧 SQLite のメモリ使用量 | **記録なし** | — |
| 芝の葉のバッファ（試作 ExpandCS、不採用） | 最大 98MB | `docs/grass-gpu-driven-design.md` 12 章【記載】。採用しなかった案の数値 |

リンクグラフの展開後 250MB は、配布サイズ（119.8MB）の約 2.1 倍【計算】。zstd（119.8MB）の前の LZMS 版（126.5MB）の展開後メモリは記録なし。

## 9. 誤解されやすい点（確認結果）

1. **旧トレーラー動画の「削除」は改名（R100）**【実測】。`9c9bba4` の `git diff-tree -M` は `R100 promo/wikigolf_trailer_final.mp4 → promo/プロモーション動画.mp4`、120,407,255B、LFS の oid も同一。コミット件名の「旧トレーラー動画を削除」を「容量を減らした」とは書けない。`promo/` は 132.7MB のまま。このコミットの総量は **+11.34MB**（PNG 7 枚 +11.28MB）。
2. **「効果音を MP3 に統一」には例外がある**【実測】。`550f4aa` で wav→mp3 にしたのは `se_Fairway` と `se_Rough` の 2 本だけ（−0.39MB）。現行の `Assets/sounds` は 21 本中 `se_OB.wav`（274,068B）が WAV のまま。件名は「統一」だが、実際は 2 本の変換 + 1 本の改名。
3. **`docs/steam/store-page.md` の「ストレージ 3GB」は旧 DB 時代の名残**【実測】。この行は `8d89575`（11-07、リンクグラフ置換と同日）で書かれた下書き。DB 時代の配布は約 2.8GB（DB 2.6GB + Assets 0.2GB）だったので「3GB」は妥当だったが、現在の配布データは **223.0MB**（exe は別途、記録なし）。同じ表のプロセッサー・メモリ・グラフィック欄は `[要確認]` のまま。Steam 申告前に見直す。
4. **既存文書の Assets 容量は LFS 実体を含まない**（1.2 節）。「192.1MB → 122.4MB（−36%）」は pointer 基準。LFS 実体込みでは 216.0 → 122.4MB（**−43.3%**）。また `d397881` の総量 −102.43MB は Assets 以外（`libs` −7.31、`src/resources` −3.24）を含む。
5. **GB の単位が混ざっている**: `3366763` 本文の「旧 SQLite 約 2.5GB」は実測 2,600,288,256B ＝ 2.60GB（**2.42GiB**）、`6ee5f1a` 本文の「2.2GB」は 2,358,128,640B ＝ 2.36GB（**2.20GiB**）。ポートフォリオでは「2.6GB（LFS 実体、`0c871cb` 以降）→ 0.12GB」と書くのが安全。
6. **`550f4aa` の 25.7MB 軽量化の 68% は地形マテリアルの解像度縮小**で、画質を変えない可逆再圧縮は 16%（4.2MB）だけ。「PNG を最適化した」ではなく「1254² → 1024² に落とした」と書く。
7. **2〜5 月の増減は出し入れの往復**（3.2 節）。`505c789` −23.65MB と `bdf2294` +24.22MB、`51d67f4` −10.16MB と `1bed948` +10.17MB、kenney 4,626 ファイルの追加と削除は改善に数えない。実質の軽量化は STL の再書き出し（122.48→15.63MB）と GolfCart（5.65→0.22MB）。
8. **地形 UI アイコンは 2 段階**: `d397881` で 1254²→1000×940（−99.3%）、`550f4aa` で 400×376（ファイルは +6.6KB の微増）。1 回の「縮小」ではない。
9. **「GolfCart を軽量化」は一度きりで、のち削除**（`4ddf242` 5.65→0.22MB、`d397881` で未使用として削除）。現行の配布サイズには効いていない。
10. **未参照のまま配布に入っている資産が残る**【実測】: `Assets/textures/GRASS_BASE.png`（3,904,258B）は、リポジトリ内のテキストファイルのどこからも参照されていない（`src`・シェーダー・CMake・tools を検索）。`Assets/` で参照のないファイルは他に無い（`runtime_skybox` はテーマ名から動的に組み立てるため検索から除外）。`src/resources/textures` 等 20 ファイル 6.93MB も未参照（配布外）。ポートフォリオで「未使用アセットを全部整理した」とは書かない。
11. **コード中のコメントが古い**: `GlobeModel.h` の「LOD1 は 2K テクスチャ、LOD2 は 1K」は `550f4aa` 以前の値（現行は LOD1 1024×512、LOD2 512×256）。
12. **日付の注意**: `f3c935d` と `a69d6c4` は author date が 01-10 だが committer date は 06 月。履歴の書き換え（rebase）の跡と思われる。本書は committer date を使った。
13. **`.git` の 11.5GB はローカルの LFS キャッシュ**（7.2 節）。リポジトリの大きさとして書かない。リモート側の LFS 使用量は記録なし。
14. **`libs/assimp-6.0.2/assimp-vc143-mt.dll.bak`（5.78MB）** はリポジトリ容量を使っているが配布には入らない。不要の疑い（未確認）。
15. **exe のサイズ・`.cso` のサイズは記録なし**。「配布全体が X MB」と書くなら、実際にビルドして測る必要がある（`tools` に計測手段は無い）。

## 10. ポートフォリオで語れる要点（数値の裏が取れているもの）

1. **「配布データを約 2.8GB から約 223MB へ（−92%、約 12.6 分の 1）」**（2.4 節、6 節）。10-27 の 2,816.2MB（DB 2,600.3 + Assets 216.0）→ 12-20 の 223.0MB（linkgraph 119.8 + Assets 102.7）。全部 git の実測。DB の仕組みは別章、ここでは「2.6GB → 120MB（−95.4%）」と「Assets 216.0 → 102.7MB（−52.4%）」の 2 本立てにすると誠実。
2. **「素材の棚卸し（`d397881`）」**: 1,367 → 286 ファイル、Assets −93.6MB（−43.3%）。内訳（フォント −17.9、モデル −30.7、地形 UI アイコン −15.3、クラブ画像 −14.8、効果音 −8.5、Effekseer −7.3）まで全部出せる。地形 UI アイコンは 1 枚 2MB → 12KB（−99.3%）。
3. **「解像度を実際の使い方に合わせて決め直した（`550f4aa`）」**: 地形マテリアル 1254²→1024²（−17.5MB）、地球儀の埋め込みテクスチャを LOD ごとに半分に（−1.9MB）、UI 画像を表示サイズへ（−1.0MB）、skybox は画素が一致する可逆再圧縮（−3.9MB、画質ゼロ影響）。**VRAM は地形配列 134.15→89.48MB（−33.3%）**。
4. **「高ポリ地球儀を 245 万三角形・122MB から 1.6 万三角形 + ベイクした法線マップ（約 10MB）に」**（4.3 節）。122.48MB（STL、LFS）→ 15.63MB（03-15 再書き出し、31 万三角形）→ LOD0/1/2 の GLB 計 8.42MB（1.6 万 / 4 千 / 1 千三角形）。ピーク比 −93.1%。ただし VRAM は 4096×2048 の法線マップで逆に重い（8 節）。
5. **「LFS の履歴を見て、DB が 5.47GB のうち 90.6% を占めていたと数字で言える」**（7.1 節）。同じ DB を再生成のたびに別実体で積んだ結果。リンクグラフ化後は新規 LFS は 120MB 級の 2 個だけ。
6. **「測って判定した」**: 可逆かどうかを画素比較で確認（150/150 一致）、PNG のヘッダ・GLB の JSON を読んで解像度・三角形数を実測、LFS pointer を実体サイズに置換して推移を作った。コミット件名が自動生成の期間（1〜6 月）でも、サイズの推移は git から復元できる。
7. **「次の一手」が言える**: 地球儀 LOD0 の 4096×2048 法線マップ（展開後 67〜90MB）、全テクスチャが無圧縮 RGBA8（BC 圧縮未着手）、日本語フォント 5.1MB（サブセット未着手）、ロボット GLB 10.5MB（97.8% がメッシュ・アニメーション）、未参照の `GRASS_BASE.png` 3.9MB。いずれも未着手なので「やった」とは書かない。
8. **書いてはいけないこと**: 旧トレーラー動画の削除による軽量化（改名）、効果音の完全な MP3 統一、「3GB」、「.git 11GB」、「未使用アセットは全て整理した」、exe サイズ。

## 11. 未確認・記録なし

- exe・`.cso`・配布フォルダ全体のバイト数（ビルド成果物は git に無く、ビルドして測っていない）。
- 旧 SQLite 版のメモリ使用量、旧 LZMS 版の展開後メモリ。
- GitHub 上の LFS 使用量・clone サイズ。
- 実行中の実際の VRAM 使用量（8 節は式による計算で、GPU デバッガ等での実測はしていない）。
- `.git/lfs/objects` の未参照 89 ファイル（8.15GB）の由来。
- `505c789` で `runtime_skybox` を全削除した理由、`1a8a414` のロボット GLB が +0.53MB になった理由（件名は「ロボットモデル更新」）。
- static ビルドで使う `libs/assimp-6.0.2/static/*.lib` のサイズ（git 管理外）。
- 体験版ビルド（`WIKIGOLF_TRIAL_BUILD`）の配布データの違い。
