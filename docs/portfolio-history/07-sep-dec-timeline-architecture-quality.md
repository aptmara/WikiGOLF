# 07. 9〜12月の年表と、アーキテクチャ・テスト・開発ツール・堅牢性・ライセンスの改善

対象: master の 2026-09-01 〜 2026-12-20（月別コミット数 9月 133 / 10月 7 / 11月 94 / 12月 123）
根拠: `git log` / `git show --stat` / `git grep` / ソースコードそのもの。メモリや記憶は使っていない。
速度・サイズ・ロード・芝・描画表現は別担当の文書に任せ、ここでは触れても 1 行にとどめる。

## 0. 読み方

| 印 | 意味 |
|---|---|
| 【実測】 | この調査で git の差分・ファイル・行数を直接数えた値 |
| 【記載】 | コミット本文・コード中のコメントに書かれていた値（当時の本人の計測や説明） |
| 【計算】 | 【実測】どうしから計算した値 |
| 【概算】 | 見積もり（この文書ではほぼ使っていない） |
| 記録なし | git のどこにも数値や理由が残っていない |
| 未確認 | 調べたが裏が取れなかった／判断できなかった |

前提と注意:

- 日付は作者日付（`%ad`、作者のタイムゾーン）。**コミット時刻は作業時刻ではない**。例えば 09-15 は 13:38〜13:39 に 6 コミットが並ぶが、まとめてコミットしただけで、中身は数日分の作業。12-15 の 10 コミットも 01:06 の同一分に集中している。
- 行数は「src/*.{cpp,h,hlsl,hlsli} と Assets/shaders/*.{hlsl,hlsli}、src/thirdparty 除く」。概要文書（`docs/portfolio-improvement-history.md`）の表とは対象の取り方が少し違い、数字が一致しない（こちらは hlsli と Assets/shaders を含む）。
- 「変更ファイル延べ数」は、各コミットで触ったファイルを足し上げた値（同じファイルを 2 回触れば 2）。
- テスト本数は `test_*.cpp` の数（リポジトリ直下）。月末などの時点の数は、その日の最後の first-parent コミットの木で数えた。
- 数値が無いものは「記録なし」と書いた。推測で埋めていない。

---

## 1. 集中日ごとの年表

### 1.1 全体像: 日別の規模

【実測】作者日付ごと。「全」はマージコミットを含む数、「非マージ」はそれを除いた数。

| 日 | 全 | 非マージ | 変更ファイル延べ | 追加行 | 削除行 | ひとことで |
|---|---|---|---|---|---|---|
| 09-02 | 1 | 1 | 19 | 1,039 | 214 | 画質プリセット・GPU 選択 |
| 09-03 | 1 | 1 | 23 | 929 | 213 | 着弾点プレビュー |
| 09-04 | 3 | 3 | 9 | 238 | 64 | 軌跡専用 VS、モーダル入力遮断 |
| 09-06 | 3 | 3 | 37 | 2,930 | 368 | 経路探索 BFS・サムネイル看板 |
| 09-07 | 3 | 3 | 13 | 632 | 48 | 音・旗・芝の境界 |
| **09-08** | 14 | 12 | 551 | 33,532 | 25,197 | **責務分割・Entity ID・HTML コース** |
| 09-09 | 8 | 6 | 45 | 2,581 | 139 | HTML コースの調整・早送り |
| **09-10** | 54 | 49 | 337 | 9,027 | 701 | **デバッグツール一式・エイムピン** |
| 09-11 | 4 | 3 | 142 | 7,538 | 1,438 | 実績・ランキング・ロボット骨格 |
| 09-12 | 11 | 11 | 120 | 4,393 | 1,140 | ビルド時間短縮・逆投影修正・影 |
| 09-13 | 3 | 2 | 54 | 813 | 1,035 | ティーピン固定・HUD 整理 |
| 09-14 | 16 | 16 | 153 | 5,813 | 817 | カップ・ミニマップ・遠景 |
| 09-15 | 7 | 7 | 119 | 5,424 | 812 | TAA/DLSS・紹介演出 |
| 09-19 | 2 | 2 | 4 | 33 | 7 | ログ無効化オプション |
| 10-02 | 6 | 6 | 6 | 147 | 147 | Actions リリース workflow（試行錯誤） |
| 10-27 | 1 | 1 | 3 | 99 | 21 | カメラ寄せ |
| **11-04** | 15 | 15 | 478 | 34,914 | 12,795 | **体験版・ライセンス・Wikimedia 規則・起動エラー** |
| 11-06 | 5 | 5 | 41 | 2,409 | 1,314 | 作業領域・検索の修正 |
| **11-07** | 26 | 25 | 283 | 45,672 | 286,925 | **リンクグラフ・芝 GPU 駆動・計測基盤** |
| 11-08 | 7 | 6 | 32 | 1,425 | 68 | ログのプライバシー・ベンチ録画 |
| 11-10 | 2 | 1 | 17 | 2,786 | 325 | チュートリアル再設計 |
| **11-12** | 22 | 17 | 364 | 2,562 | 369 | **スコア・クラブ・ノーヒント・デイリー公平化** |
| 11-13 | 6 | 5 | 83 | 4,250 | 839 | 記事ローディング短縮・予測表示作り直し |
| 11-20 | 11 | 7 | 66 | 2,373 | 1,272 | 可読性レビューと整理 |
| 12-01 | 11 | 10 | 70 | 1,095 | 959 | OnUpdate 分割ほか |
| **12-10** | 47 | 47 | 221 | 13,388 | 2,019 | **タイトル演出（深夜 28 コミット＋夜 19 コミット）** |
| 12-12 | 13 | 13 | 75 | 6,494 | 894 | タイトル演出の続き |
| 12-15 | 10 | 10 | 126 | 9,897 | 8,774 | タイトル演出の分割 |
| **12-20** | 42 | 42 | 425 | 8,874 | 6,648 | **GameContext を狭める作業（36 コミット）** |

読み方の注意（【実測】）:

- 11-07 の削除 286,925 行のうち `src/thirdparty/sqlite3/sqlite3.c` が 255,636 行、`sqlite3.h` が 13,355 行。SQLite の取り込みを外した分で、自前コードの削減ではない。
- 11-04 の追加 34,914 行のうち、クラス図 `.mmd` 一式で 15,044 行、記事フィルター `content_filter.tsv` の 16,770 行が入っている。
- 09-08 の +33,532/−25,197 は、ファイル分割（責務別分割）による「移動」を含む。
- 09-10〜09-14 の 5 日間は 88 コミット（54＋4＋11＋3＋16）。

静かな期間: 09-16 〜 11-03 の 49 日間は、コミットが 9 件だけ（09-19 に 2、10-02 に 6、10-27 に 1）。理由は git には記録なし（未確認）。

### 1.2 09-02 〜 09-07（立ち上がりの週）

| 日 | コミット | 中身 | 実測した規模 |
|---|---|---|---|
| 09-02 | `3956187` | 画質プリセット（Auto/Low/Medium/High/ExHigh/Ultra/Custom）、検出した VRAM からの自動推定、GPU アダプタ選択、VRAM 連動の芝 LOD、ポストプロセス定数を GraphicsDevice へ集約 | 19 ファイル、`GraphicsDevice.cpp` 228 行、`DisplaySettings.cpp` 207 行 |
| 09-03 | `b934d0d` | 着弾点プレビュー。予測線とキャリー距離表が**同じ 1 サブステップの物理更新関数**を参照するように統一（`TrajectorySimulation.h`、`GameplayPhysicsConstants.h` を新設） | 21 ファイル。テスト `test_trajectory_simulation.cpp` 121 行を同時に追加 |
| 09-04 | `ce06547` `695beda` `eaa526f` | トレイル専用 VS／モーダルシーン中は背面 UI の入力を遮断（`Scene::BlocksUnderlyingInput`）／レイと OBB 判定のバグ修正（半サイズではなく全サイズをスラブ判定に渡していた）とプリセットのテスト追加 | 小さい 3 コミット |
| 09-06 | `7e0d3dd` `0c871cb` `b68b899` | 最短経路探索を双方向 BFS 化・キャッシュ化／最短経路 DB を 2026-08-01 のダンプから再生成／記事画像のサムネイル看板と本文の float レイアウト | `WikiShortestPath.cpp` 329 行、`WikiTextureGenerator.cpp` 635 行 |
| 09-07 | `3e2fea0` `df1287c` `1ba4081` | オーディオ拡張／全リンクホールに旗／芝パッチの境界フェザリング。`.Agents/README.md`（開発者・AI エージェント向けの規約と構成、319 行）を追加 | 小さい 3 コミット |

【記載】`7e0d3dd` は、ハブ記事（都道府県など入次数が巨大）が目的地のとき片方向 BFS が致命的に遅くなる問題を、逆方向 BFS の結果と確定距離をプロセス内キャッシュすることで解消、と説明している。DirectWrite が複合フォント名（"Barlow Condensed Medium" など）を引けない問題の修正と、毎秒出る Perf ログを専用ファイル（`*_perf.log`）へ分離する変更も同じコミットに入っている。

### 1.3 09-08（コードの形が変わった日）

【実測】12 コミット、変更ファイル延べ 551、+33,532/−25,197。同日にマージされた PR は 2 本（#1 `chore/ecs-entity-18-14`、#2 `feat/html-course-rendering`）。

| 時刻 | コミット | 束ねた意味 |
|---|---|---|
| 04:29 | `85105da` | **責務別分割**（→ 2.1）。149 ファイルを新設 |
| 08:55 | `ad7e3a7` | Doxygen 文書と生成環境（198 の game ファイル、42 の graphics ファイルのコメントを揃える。+1,706/−1,190） |
| 09:53〜10:04 | `66136a0` `2133daf` `547e3ef` `6b03f8e` `a06a594` `de9a707` `595dfc4` `1978211` | **ECS Entity ID を 18bit + 14bit へ**（→ 2.2）。8 コミットが 11 分間に並ぶ |
| 10:53 | `868d3ed` | **HTML/CSS コース描画**（litehtml、`WikiTextureGeneratorHtml.cpp` 272 行、`CourseHtml.cpp` 182 行）。テスト 2 本・CI workflow を同時に追加 |
| 10:59 | `f134851` | 外周壁をコライダー寸法に合わせる／芝パッチ輪郭／Doxygen PDF ターゲット |
| 11:18〜11:19 | `167f49c` `f750523` | PR #1、PR #2 のマージ |

同じコミット `868d3ed` で `.github/workflows/wiki-html.yml` も作られている（→ 3.5）。

### 1.4 09-09

【実測】6 コミット、+2,581/−139。

- `4aceddc` `4dfbb55` `8589ecb`: HTML コースの地形多様性・寸法（`HtmlTerrainRules.cpp/.h` を新設、`test_terrain_generation.cpp` に 58 行）、外周壁の描画（`WallPS.hlsl` 145 行、`WallVS.hlsl` 59 行）とカメラ判定。
- `b69c1cb`: 設計資料 `docs/WikiGOLF_Architecture_and_Design_Document.html`（1,273 行）と Doxygen 出力。
- `4b9bc68`: 着地後の物理を段階的に倍速化する機能（【記載】着地から 10 秒で 1.5 倍、15 秒で 2.0 倍）。`BallFastForwardTimer` と `BallFastForwardIndicator` を責務分けして実装（→ 7 章）。

### 1.5 09-10（49 コミット・2 つの束）

【実測】作者日付 01:18〜17:42。マージ 5（PR #3 のマージと、master の取り込み 4 回）。

**束 A: デバッグツール一式（約 35 コミット）。** `src/game/devtools/` に触れる 09-10 のコミットが 32 件【実測】。ブランチ `feature/debug-toolkit` で作られ、`ba5b2e4`（PR #3）でマージ。

- 土台: `c3c3c0c` Dear ImGui を「デバッグ専用ビルドだけ」に統合、`a95d7df` ビルド定義を `cmake/WikiDebugTools.cmake` に分離。
- 機能: ポーズ・1 フレーム送り・時間倍率、ログビュー、シーン選択、コライダーのワイヤー表示、衝突点と法線、ボール速度ベクトル・軌跡・坂道判定、ホールイン判定表示、プロファイラー専用グラフ、衝突履歴と自動停止、ボールのテレポート・Impulse・物理パラメーター編集、フリーカメラ、地形マテリアル可視化、Entity Inspector、ゲーム状態スナップショット、ボール挙動グラフ。
- 詳しくは 4 章。

**束 B: ゲーム機能。**

- `ee26ef3` エイムピン（中クリック照準）とインパクト精度の連動。【記載】視点操作を統一（左ドラッグで視点回転・マップパン、中クリックはピン設置専用）。全体マップが傾いた透視投影で描かれていることを反映し、ボール・着弾プレビュー・ピンの投影をオルソ前提から直した。
- `0068043` `f1c4270` `1f15cfb` パター保持時のグリーン傾斜オーバーレイ（青→赤の色分けと流れるシェブロン模様）。裏面カリングで完全に見えなかった巻き順バグ、ページ遷移中に表示状態が固定される問題、0.3 秒のクロスフェードを順に修正。
- `0068043` 同梱: `ClubController::GetRecommendedCameraDistance/Height` が日本語名（`m_currentClub.name`）を "Putter" や "Wedge" と比べていて**常に false** だったバグを `categoryEN` で比べる形に直した【記載】。
- `6b26d16` コース紹介演出と注目ホール案内、`7b2a9b4` 草描画を視点追従チャンク生成へ。
- `f16069d` ライセンス表記の同梱と Wiki 画像の CC0/PD 限定（→ 6 章）。
- `04df7ce` インパクト判定帯がバーからはみ出す描画の修正、ゲージ速度を従来の 2/3 へ緩和【記載】。

### 1.6 09-11 〜 09-13

| 日 | コミット | 中身 | 実測 |
|---|---|---|---|
| 09-11 | `62a33d9` | **実績システム**（`AchievementManager`/`Store`/`EventBus`、トースト、一覧画面）と、PlayFab のランキング・デイリーチャレンジ | 61 ファイル +3,445/−638。テスト 3 本（achievement 78 行、daily 35 行、playfab 29 行）を同時追加 |
| 09-11 | `2bb5967` | クラブモデルを、アニメーション付きのロボットゴルファーに置き換え（`SkeletalModel.cpp` 528 行を新設） | 12 ファイル +890/−152 |
| 09-12 | `96c1f1f` `58ac89d` `5924688` | プロファイラー改善（`ProfilerReports.cpp` 425 行）、HTML タイル描画の部分木カリング（litehtml へ当てるパッチ `cmake/patches/litehtml-render-subtree-culling.patch` と、それを適用する `ApplyGitPatch.cmake`）、折り返しインライン要素の判定バグ修正 | |
| 09-12 | `f988a2e` | **ビルド時間短縮**（PCH 共有・/MP・重複ソース共通化）。【記載】静的リンクのクリーンビルドで 500 秒→253 秒 | → 5.9 |
| 09-12 | `023b77a` | **エイムピンの高低差と逆投影の修正**（4 つのバグ） | → 5.4 |
| 09-12 | `26c6f52` `b3862cd` | シャドウマップ描画、エイムピンのクラブ自動選定、地表材質別の接地エフェクト、トレイル。38 ファイル +1,236/−213 | 描画は別担当 |
| 09-12 | `dc187bb` `ea4bce0` | exe アイコンと出力名（`DX_GAME` → `WikiGolf`）、ビルド構成別の `.bat` 4 本 | |
| 09-13 | `2c6520a` `e11f451` `5c9517e` | 開始時、タイトルと同じデザインのティーピンでボールを固定／WIP「HUD リファクタリング作業中」／マージ | |

### 1.7 09-14 〜 09-15（機能の追い込み）

【実測】09-14 は 16 コミット +5,813/−817、09-15 は 7 コミット +5,424/−812。

- 09-14 ゲームプレイ: `652a10f` ゴルフカップの 3D メッシュ・シェーダーくり抜き・精密な接触物理（22 ファイル +706、`test_cupin_utils.cpp` 192 行、`GolfCupPhysics.h` 188 行）、`98ee198` リンクホールの間引きを撤廃し自然なカップ判定へ、`ecbeab9` カップ接近のスロー演出、`5d47633` エイムピンとゲージ連携。
- 09-14 UI: `c3014eb` ミニマップ（旗フィルター・逆投影・ツールチップ）15 ファイル +645、`a17a49e` 実績画面のスクロールバー、`38843ad` 設定のモーダル、`46c5f12` マップビューの案内、`7f0d199` UI テキスト・画像のレイヤー統合描画。
- 09-14 地形: `f90996e` 遠景の山並み・地形造形（`TerrainGeneratorLandforms.cpp` 802 行、`test_terrain_generation.cpp` 431 行、25 ファイル +2,574）、`4478fc1` 傾斜可視化のメッシュ構築を TerrainData へ分離（テスト `test_slope_visualization_mesh_builder.cpp` 92 行）。
- 09-15: `5ea137c` TAA・DLSS・解像度スケーリング（38 ファイル +2,562。`GraphicsDeviceTemporal.cpp` 419 行、`DlssUpscaler.cpp` 293 行）、`d136f8a` スタート・ゴール紹介演出パネル（530＋148＋120 行）、`42e4769` 記事遷移トランジション。

後日談: `d136f8a` が作った `StartGoalIntroductionPanel`（約 800 行）は、11-06 の `f387ff7` で削除されている（→ 2.7）。

### 1.8 09-19 〜 10-27（静かな期間）

- 09-19: `516ec78` `WIKIGOLF_DISABLE_LOGGING`（ログを一切出さないビルドオプション）、`a0383d3` 設定ファイルの保存先を SaveFilePath へ。
- 10-02: GitHub Actions の Windows リリース workflow を 6 コミット／21 分（20:23〜20:44）で作って最後に削除（→ 5.8）。
- 10-27: `acce29b` 狙い先へのカメラ寄せで距離と画角を考慮して角度を決める。

### 1.9 11-04（公開に向けた整備の日）

【実測】15 コミット 11:28〜21:35、変更ファイル延べ 478。

| 束 | コミット | 中身 |
|---|---|---|
| 体験版 | `d397881` `456a03f` | 体験版ビルド、ランキングと実績を体験版から除外（→ 5.7）。`d397881` は 1,151 ファイル +1,033/−13,850（未使用アセットの削除を含む。サイズ担当の範囲） |
| 起動・表示 | `0ab7fee` `1c8b61c` | 起動失敗のダイアログ、高 DPI 対応（→ 5.1、5.3） |
| ライセンス・規約 | `0c34a15` `82ebeed` `a514f8a` `5297dbf` | 帰属表示と画像ライセンス確認、Wikimedia のロボットポリシー準拠、記事フィルターとセーフモード（→ 6 章） |
| 品質 | `3da41a1` `18dd902` `c7baf51` | FPS 上限の待機を FramePacer へ、プロファイラの区間計測、山並み生成の別スレッド化 |
| ゲーム | `4260908` `5dad54e` `3008b66` | 打撃ゲージをヤード定規へ、**曲がりの基準を修正**（ワールド +X 固定だった打球の曲がりを、狙った方向に対する左右へ）【記載】、チュートリアル後の接続確認の表示 |
| 資料 | `ae68b9b` | 全クラス図の生成スクリプトと、Wikimedia への商標確認の下書き |

### 1.10 11-06 〜 11-13

- **11-06**: `f387ff7` ウィンドウを表示先モニターの作業領域に収める、`5fdcbe6` 記事タイトル検索が括弧付き・転送ページでも引ける、`1ad8a1f` 記事到着を「紙が倒れる」演出に。
- **11-07**（25 コミットを 7 つの束に整理）:
  - A リンクグラフ: `3366763` `57e6b0d` `d9865d7` `b4e64a9`（SQLite → 独自形式。概要文書 2.2 を参照）
  - B 起動・ロード: `b1737c3` `1a18dff` `5bc3fed` `9b30a9b` `d454174`
  - C 芝: `4ef751d` `68d066d`（GPU 駆動化。概要文書 4.3）
  - D 610M の最適化と計測: `dc01d31` `34e940e` `e166ef3` `9ba2271` `01ec12a` `ef52787`（→ 4.4）
  - E 視界: `c05815c` `a57b711` `b0385b3`（カメラとボールの間に入った物をドット状フェード。判定は `OcclusionFadeRules.h`、テスト付き）
  - F 資料・クレジット: `17d1c1a` `8d89575` `1e0c59d`
  - G 演出: `3c7a8c8` `5d40275`（描画テスト `test_particle_rendering` を追加。→ 3.5）
- **11-08**: `953f114` ログのプライバシー、`467a999` 標準フォントの誤警告、`a8bdfa1` ベンチ録画、`1e9e346` `e61744b` フィードバックボタン、`20b39f0` 計測駆動の最適化。
- **11-10**: `f7598d0` チュートリアルの案内を Wikipedia の目次の形に再設計（PR #6）。
- **11-12**（17 コミット、9:42〜23:42）: スコア・クラブ・ノーヒント・デイリー公平化・早送り 8 倍速など（→ 7 章）。`9e0bc7b` exe にバージョン情報、`d6845ac` 起動エラーに実際の exe 名、`b243e0e` テストが起動できなかった問題（assimp DLL をテストの隣へ）。
- **11-13**: `39df441` 記事ローディング短縮と Wikimedia ポリシー準拠、`a11dece` ショット予測表示の作り直し（→ 7 章）、`66be2ca` ボール停止判定の修正、`7708347` 紹介動画。

### 1.11 11-20 〜 12-01（可読性レビューと整理）

【実測】11-20 は 7 コミット +2,373/−1,272、12-01 は 10 コミット +1,095/−959。調査結果 `2c260f2`（285 行）→ 並列の 4 本のブランチで直し → `02a4911` で master へ（12-01）。詳細は 2.6。

### 1.12 12-10 〜 12-15（タイトル演出の 3 日間）

【実測】12-10 は 47 コミット、12-12 は 13、12-15 は 10。描画表現は別担当なので、ここでは作業の流れだけを書く。

- **12-10 02:11〜07:36（深夜、28 コミット）**: ベースラインの記録（`efe06e1`）→ 数学物理コアと自動フレームキャプチャ基盤（`8a3d844`、→ 4.6）→ 「Act 1〜5」の演出（`5f82360` は 2D 記事 UI を廃止し 3D 記事ページ・布物理・モーフィング・5 幕カメラ。13 ファイル +2,246/−403）。約 5〜10 分おきに 1 コミットが続く。
- **12-10 21:47〜23:34（夜、19 コミット）**: タイトル導入演出の刷新（`05e747f` は 26 ファイル +3,203/−605）、雨と晴れ間、リンクへの誘導を光で、打球時の視野など。
- **12-12**: `eeaea59`（40 ファイル +5,615）で 3D 記事・風・降下の演出、そのあと 12 コミット。
- **12-15**: **分割**。`fbfcb51` 導入演出を軌道・記事・環境・光など処理別に分割（25 ファイル +6,417/−5,372）、`9927ed4` タイトルメニューの構築・検索・描画を分離（+1,764/−1,471）、`e02d3d2` コースの静的モデルを GLB 化し地形と配置データを分離、`cf878db` 地形とロボットを事前読み込みしてメニュー登場時の解析を廃止、`1d72e52` タイトル撮影をデバッグ版に限定し終了時に垂直同期を復元。

現在の `src/game/scenes/title_cinematic/` は 40 ファイル超【実測】（Director・Terrain・Water・Wind・Particles・Shards・Portal・Lighting・FrameCapture など）。

### 1.13 12-20（GameContext を狭める日）

【実測】42 コミット、16:00〜19:23。そのうち 36 コミット（`0657d53`〜`6f88cbc`）は 16:00〜18:53 の約 3 時間。

| 時間 | 中身 |
|---|---|
| 16:00 | `0657d53` ECS の部品（EntitiesWith / Events / RunSystem）を追加し、物理・HUD・ショット入力を移行（→ 2.4） |
| 16:13〜16:19 | 音・草・演出の口を GameContext から外す（`71b36e8` `f441636` `1ab8b42` `0b7427d`）、`f803c0b` |
| 16:19〜16:27 | **死コード削除**（`fc75c31` `9662cfc` `5f42e6a` `216c5a4` `c352f0f`）と設計書の修正 |
| 16:55〜16:58 | 入力・フレームの堅牢性 4 件（`925f1c4` `8150aa0` `346e962` `5e866d4`、→ 5 章） |
| 17:28〜18:14 | システム・コントローラ・描画・devtools を順に移行（`9bbaa7d` … `3592b16`） |
| 18:21〜18:30 | 地形・ミニマップ・記事遷移の 3 大物（`11c609e` `297779b` `6549b0b`） |
| 18:34〜18:53 | 時間（`FrameTime`）、終了要求と参照メンバー化、シーン遷移（`SceneSwitch`） |
| 19:00〜19:23 | 後始末（`1d7f0ca`）、CoursePreviewDump をビルド対象に、定数化（`ee5096b`）、CREDITS.md の整理（`a4c7883`）、プロモ素材（`9c9bba4`） |

---

## 2. アーキテクチャ

### 2.1 09-08 責務別分割（`85105da`）

【実測】`85105da^`（09-07）→ `85105da`:

| 指標 | 分割前 | 分割後 |
|---|---|---|
| src と shaders のファイル数 | 176 | 311（+135） |
| 同・行数 | 47,853 | 52,002（+4,149、+8.7%） |
| 最大のファイル | `WikiPageLoader.cpp` 2,374 行 | `RenderSystem.cpp` 796 行 |
| 1,700 行超のファイル | 5 本（2,374 / 2,049 / 1,943 / 1,848 / 1,733） | 0 本 |
| 新設ファイル | | 149（うちテスト 14。src・shaders は 135） |
| 同時に追加したテスト | | 14 本・1,186 行 |

主なファイルの前後【実測】:

| ファイル | 分割前 | 分割後（そのコミット時点） |
|---|---|---|
| `WikiPageLoader.cpp` | 2,374 | 401 |
| `WikiTerrainSystem.cpp` | 2,049 | 471 |
| `WikiGolfHUD.cpp` | 1,943 | 156 |
| `WikiGolfScene.cpp` | 1,848 | 244 |
| `TitleScene.cpp` | 1,200 | 119 |
| `MinimapController.cpp` | 1,104 | 127 |
| `DisplaySettings.cpp` | 666 | 32 |
| `AudioSystem.cpp` | 563 | 179 |

分け方（新設ファイル名から読める分割の軸）:

- シーンは「ライフサイクル／更新／結果演出／UI／終了処理」に: `WikiGolfSceneEntry/Lifecycle/Update/HudEffects/ResultEffects/Trajectory/Support.cpp`、`TitleSceneStartup/Update/CourseSelect/Lifecycle.cpp`、`ResultSceneUI/Visuals/Environment/Exit.cpp`、`LoadingSceneLoop/Physics/Gameplay/Presentation.cpp`。
- HUD は 1 枚のクラスから、パネルごとに: `controllers/hud/` に ClubSelectionPanel・CourseInfoPanel・LiePanel・ShotGaugePanel・WindPanel・MinimapDecorationPanel・HudStyles など。
- 設定・計測・音も内部を割った: `DisplaySettingsQuality/Window/Persistence.cpp`、`ProfilerMetrics/Reports.cpp`、`AudioSystemBgm/Effects.cpp`。
- ページ読み込みから判定ロジックを独立: `PageLinkSelector`、`HolePlacementPlanner`、`HoleVisualRules`、`AsyncPathEvaluator`、`TutorialCourseLayout`、`WikiPageDataFetcher`。
- ECS に `EntityOwner`（所有）を追加（→ 2.3）。

【実測】行数は増えている（+8.7%）。小さくしたのではなく「読む単位を小さくした」変更で、削減ではない。【記載】コミットメッセージは「責務別分割と回帰テストを整備」の 1 行のみで、分け方の方針は本文に書かれていない（上の軸は新設ファイル名からの読み取り）。

### 2.2 ECS の Entity ID 18bit + 14bit 化（09-08）

**変更前**（`66136a0^:src/ecs/Entity.h`）: `[Generation(16bit)][Index(16bit)]`。`GetEntityIndex` は `uint16_t` を返し、上限は 65,536 スロット。

**変更後**（現在の `src/ecs/Entity.h`）:

```cpp
constexpr uint32_t ENTITY_INDEX_BITS = 18;
constexpr uint32_t ENTITY_GENERATION_BITS = 14;
constexpr uint32_t ENTITY_INDEX_MASK = (1u << ENTITY_INDEX_BITS) - 1u;
constexpr uint32_t ENTITY_GENERATION_MASK = (1u << ENTITY_GENERATION_BITS) - 1u;
constexpr uint32_t MAX_ENTITY_COUNT = ENTITY_INDEX_MASK + 1u;            // 262,144
constexpr uint16_t MAX_ENTITY_GENERATION =
    static_cast<uint16_t>(ENTITY_GENERATION_MASK - 1u);                    // 16,382

static_assert(ENTITY_INDEX_BITS + ENTITY_GENERATION_BITS == 32);
static_assert(MAX_ENTITY_COUNT == 262144u);

inline constexpr bool IsValidEntity(Entity entity) noexcept {
    return entity != NULL_ENTITY &&
           GetEntityGeneration(entity) != ENTITY_GENERATION_MASK;
}
static_assert(GetEntityIndex(MakeEntity(65536u, 1u)) == 65536u);
static_assert(!IsValidEntity(MakeEntity(0u, static_cast<uint16_t>(ENTITY_GENERATION_MASK))));
```

【実測】変化: スロット数 65,536 → 262,144（4 倍）、世代の数 65,536 → 16,383（Generation の全ビット 1 は `NULL_ENTITY`（0xFFFFFFFF）と衝突するので予約し、使えるのは 0〜16,382）。

9 コミットの役割（09-08 09:53〜10:04）:

| コミット | 内容 |
|---|---|
| `66136a0` | `Entity.h` のビット構成を 18/14 へ、取り出し関数の戻り値を `uint32_t` に |
| `2133daf` | `World.h` の上限判定と世代更新を新構成へ |
| `547e3ef` | `ComponentPool.h` の Sparse Set のインデックス型を 32bit 固定（`SparseIndex = uint32_t`）へ。旧は `std::vector<size_t>`（x64 で 8 バイト）だった【計算】: 1 要素 8 → 4 バイト |
| `6b03f8e` | ビット構成をコンパイル時に検証（`static_assert`） |
| `a06a594` | 予約された世代値（全ビット 1）を拒否 |
| `de9a707` | 上限到達時は無効 ID を返さず `std::overflow_error` を投げる（`LOG_ERROR` も出す） |
| `595dfc4` `1978211` | テスト（下記）と、その軽量化 |
| `167f49c` | PR #1 マージ |

`World::DestroyEntity` は世代を進め、上限（`MAX_ENTITY_GENERATION`）に達したら 0 に戻す（`generation >= MAX_ENTITY_GENERATION ? 0 : generation + 1`）。

【実測】`test_scene_entity_lifecycle.cpp` に 3 つの検査を追加（68 行）:

- `TestEntityCapacityAndValidity`: `MAX_ENTITY_COUNT` 回 `CreateEntity` して index が 0,1,2… と wrap せず増えること、次の 1 回が `overflow_error` になること、`NULL_ENTITY` と予約世代を無効扱いすること。
- `TestGenerationWrap`: 1 つのエンティティを `MAX_ENTITY_GENERATION+1` 回破棄・再生成し、世代が期待どおり増え、最後に 0 へ循環すること。
- `TestDeadEntityComponentAccess`: 破棄済みエンティティから部品が取れず、`Add` が `invalid_argument` で拒否されること。

18bit/14bit を選んだ理由は git に記録なし（未確認）。65,536 に届く具体的な場面（例えば芝や記事のエンティティ数）も記録なし。

### 2.3 `EntityOwner`（所有と一括破棄）

【実測】`85105da` で新設（`src/ecs/EntityOwner.h/.cpp`、計 117 行）。「一つの機能が生成したエンティティを追跡し、一括破棄するクラス」。`Create(World&)` / `Track(Entity)` / `DestroyAll(World&)`（破棄数を返す）/ `Owns` / `GetTrackedCount`。コピー不可・ムーブ可。`World` の寿命は持たないと明記。

関連: `03c7247`（09-10）「リザルト終了時の所有 Entity を全破棄」、`Scene::DestroyAllEntities(GameContext&)`（`OnExit` の既定動作）。`CMakeLists.txt` では `wikigolf_common`（Logger・StringUtils・EntityOwner）を共有の OBJECT ライブラリにして、20 個以上のテスト／ツールで重複コンパイルしないようにしている（→ 5.9）。

### 2.4 12-20 GameContext を狭める（36 コミット、`0657d53`〜`6f88cbc`）

#### 何を直したか（前後の型）

**変更前**（`0657d53^:src/core/GameContext.h`）: 全システムがこの 1 つの入れ物を受け取って、中身を何でも触れた。

```cpp
struct GameContext {
  resources::ResourceManager &resource;
  ecs::World &world;
  graphics::GraphicsDevice &graphics;
  core::Input &input;
  game::systems::AudioSystem *audio = nullptr;        // null かもしれない
  core::SceneManager *sceneManager = nullptr;         // 全操作が可能
  core::DisplaySettings *displaySettings = nullptr;
  game::systems::AchievementEventBus *achievementEvents = nullptr;
  game::systems::AchievementManager *achievements = nullptr;
  bool shouldClose = false;                           // 誰でも書ける
  float dt = kInitialFrameDt;                         // 誰でも書ける
  float time = 0.0f;
  graphics::TextRenderer *textRenderer = nullptr;
  game::systems::PostProcessSystem *postProcess = nullptr;
  ...
};
```

**変更後**（現在の `GameContext.h`）: 参照メンバーは 10 個で null にならない。null があり得るのは実績の 2 つだけ（体験版）。

```cpp
struct GameContext {
  resources::ResourceManager &resource;
  ecs::World &world;
  graphics::GraphicsDevice &graphics;
  core::Input &input;
  const FrameTime &frame;               // 読み取り専用。実体はメインループが持つ
  game::systems::AudioSystem &audio;
  core::SceneSwitch &sceneSwitch;       // シーン遷移の要求だけができる窓口
  graphics::TextRenderer &textRenderer;
  game::systems::PostProcessSystem &postProcess;
  core::DisplaySettings &displaySettings;
  game::systems::AchievementEventBus *achievementEvents = nullptr; // 体験版では null
  game::systems::AchievementManager *achievements = nullptr;       // 体験版では null
  void RequestQuit() { m_quitRequested = true; }
  bool QuitRequested() const { return m_quitRequested; }
private:
  bool m_quitRequested = false;
};
```

【実測】`src` 配下で `GameContext` に触れるもの:

| 指標 | 12-20 16:00 の前 | 18:53（`6f88cbc`） |
|---|---|---|
| `GameContext` を含むファイル | 242 | 109 |
| `GameContext` の出現回数 | 1,444 | 688 |
| `#include "…GameContext.h"` する src ファイル | 138 | 64 |

36 コミットの合計【実測】: src 217 ファイル +6,058/−6,005（差し引き **+53 行**。前掲の行数集計では 104,637 → 104,694 で +57）、テスト 10 ファイル +1,315/−32。つまり大規模な書き換えなのに、コード量はほとんど変わっていない。加えて同じ範囲で死コード約 1,800 行を削除している（→ 2.7）ので、実質は「消した分だけ型の窓口を足した」形。

#### 規則（コード中に明文化されたもの）

`GameContext.h` の冒頭コメント（実物）:

> シーンは配線する場所なので GameContext を受け取ってよいが、システムやコントローラは受け取らず、触るものだけを引数に書く。

`RunSystem.h` の冒頭:

> システムは World や GameContext を受け取らず、触るものだけを引数に書く。引数に書いたものだけ触れ、const を付けたものは読むだけになる。

`.Agents/README.md` には、移行途中である旨と、GameContext を受け取ってよい場所（シーン、devtools の入口、メインループ）が書かれている。

#### 実際の型定義（`src/ecs/`）

**`Events<T>`**（29 行。「何が起きたか」を渡す置き場）

```cpp
template <typename T> class Events {
public:
  void Send(T event) { m_events.push_back(std::move(event)); }
  void Clear() { m_events.clear(); }
  bool Empty() const { return m_events.empty(); }
  auto begin() const { return m_events.begin(); }
  auto end() const { return m_events.end(); }
private:
  std::vector<T> m_events;
};
```

使い方の規則はヘッダーのコメントに書かれている: world の共有データとして置く、消すのは**書く側**で毎回の処理の始めに `Clear()`（自動では消えない）、読む側は同じフレームで書く側が走ったあとにだけ呼ぶ（走らなかったフレームに読むと前回の出来事を読み直す）。

**`EntitiesWith<Ts...>`**（88 行。指定した部品を持つエンティティだけを読み書きする窓口）

```cpp
template <typename... Ts> class EntitiesWith {
  static_assert(sizeof...(Ts) > 0, "EntitiesWith には部品を1つ以上書く");
public:
  explicit EntitiesWith(World &world)
      : m_pools(world.FindPool<std::remove_const_t<Ts>>()...) {}
  template <typename Func> void Each(Func &&func) const;     // (Entity, Ts&...) を受ける
  template <typename T> auto *Get(Entity entity) const;       // 一覧に書いた型だけ引ける
  bool Contains(Entity entity) const;
private:
  std::tuple<ComponentPool<std::remove_const_t<Ts>> *...> m_pools;
};
```

`const T` と書いた部品は `const T&` で渡る（読み取り専用）。`Get` は一覧に書かなかった型を `static_assert("EntitiesWith の一覧に書いていない型は Get できない")` でコンパイルエラーにする。作った時点のプールを持つので、メンバーに持ち続けないことがコメントで求められている。

**`RunSystem`**（154 行。関数の引数型を見て world から必要なものを取り出して呼ぶ）

```cpp
template <typename Fn, typename... CallerArgs>
bool RunSystem(World &world, Fn &&fn, CallerArgs &&...callerArgs);
```

- 呼ぶ側が渡す引数が先頭、残りを world から渡す。渡せる型は 4 種: `EntitiesWith`（**値渡し**）、`Events<T>&` / `const Events<T>&`（無ければ空のものを作る）、`T&`（必須の共有データ）、`T*`（なくてもよい共有データ）。
- 必須の共有データが world に無ければ関数を呼ばず `false` を返し、型ごとに 1 回だけ `LOG_ERROR("required global data is missing: …")` を出す。
- 渡せない引数型は `static_assert` で止める（`EntitiesWith` を参照で受けると「値渡しで受け取る」というメッセージでコンパイルエラー）。

**`FrameTime`**（`src/core/FrameTime.h`、`1e2ebb4`）

```cpp
inline constexpr float kInitialFrameDt = 0.016f;
inline constexpr float kMaxFrameDt = 0.1f;
constexpr float ClampFrameDt(float frameDt) { return frameDt < kMaxFrameDt ? frameDt : kMaxFrameDt; }
struct FrameTime {
  float dt = kInitialFrameDt;          // 上限をかけた値
  float unclampedDt = kInitialFrameDt; // 実時間を数える用途だけが使う
  float time = 0.0f;
};
```

実体はメインループが持ち、シーンは `ctx.frame` で `const` 参照として読む。

**`SceneSwitch`**（`src/core/SceneSwitch.h`、`6f88cbc`）

```cpp
class SceneSwitch {
public:
  void PushScene(std::unique_ptr<Scene> scene);   // 要求を積むだけ
  void PopScene();
  void ChangeScene(std::unique_ptr<Scene> scene);
  void ResetToScene(std::unique_ptr<Scene> scene);
private:
  friend class SceneManager;
  enum class Op { Push, Pop, Change, Reset };
  std::vector<Request> TakeRequests() { return std::exchange(m_requests, {}); }
  std::vector<Request> m_requests;
};
```

【実測】`SceneManager` は変更前、保留中の操作を **1 つだけ**（`m_pendingOp` と `m_pendingScene`）持っていた。同じフレームに 2 回要求すると後の代入が前を上書きする作りだった。変更後は要求を `std::vector` に積み、次のフレームの先頭（`ProcessPendingOps`）で積まれた順に適用する。適用中（`OnEnter`/`OnExit` の中）に出た要求は次のフレームへ回る。テスト `test_scene_switch.cpp`（194 行）の 5 項目: 1 要求が次の Update で適用される／同フレームの複数要求が順に適用される／`OnEnter` 中の要求が残る／`OnExit` 中の要求が残る／`Reset` がスタックを空にする。

#### 段階ごとの内容

【実測】`0657d53^..6f88cbc` の 36 コミットは次のように分けられる（件名の「GameContext」を含むのが 22、残り 14）。

| 段階 | コミット | 中身 |
|---|---|---|
| 0: 土台と最初の移行 | `0657d53` | ecs に EntitiesWith/Events/RunSystem を追加。物理は `MoveBalls` に変え、音・演出・実績は**出来事として書き出し**て `BallReactions` がつなぐ。HUD パネルは `UiParts` の部品を持つ形に、`WikiGolfHUD` は `Initialize` 以外で world を受け取らない。`ShotController` は結果を戻り値で返し、音・HUD・実績・草・時刻は `ShotFeedback` がつなぐ。60 の game ファイル、テスト 5 本（`test_ui_parts` 177 行、`test_shot_controller` 259 行、`test_run_system` 257 行、`test_physics_events` 168 行、`test_ball_reactions` 118 行）を同時に追加 |
| 1: 横断の口を外す | `71b36e8` `f441636` `1ab8b42` `0b7427d` | `AudioSystem`（`ResourceManager` と dt だけ）、`AddGrassImpulse`（芝の出来事置き場と時刻）、`GameJuiceSystem` の Trigger 系（粒子の配置を「次の Update の頭」に予約する形）、`BallReactions`/`ShotFeedback`（音・演出・草・実績の口だけ） |
| 2: 全システム・コントローラ | `9bbaa7d` `0252860` `ab4154b` `8cc140f` `fca4a6c` `798984d` `bae5b18` `14fbe5a` `c03f09c` `3592b16` ほか | 演出・カメラ・ミニマップ描画・UI・描画（メッシュ・影・空・芝）・早送り表示・クラブ・ゴール演出・utils・チュートリアル・ショット予測表示・傾斜可視化・実績・devtools の部品 |
| 3: 大物 3 つ | `11c609e` `297779b` `6549b0b` | `WikiTerrainSystem`（生成・破棄は World と ResourceManager、芝の踏み跡は結果を返してシーンが World へ書く）、`MinimapController`（毎フレームの部品を `Parts` にまとめて渡す）、`ArticleTransitionController`（ページ構築はシーンが包んだ呼び出しで進める） |
| 4: 入れ物そのものを締める | `1e2ebb4` `8a308c7` `6f88cbc` | `FrameTime`（時間を読み取り専用に分離）、終了要求を `RequestQuit/QuitRequested` に・null にならない 5 つを参照メンバーに（「意味のない null 確認」を削除）、`SceneSwitch` |

段階 2〜3 で繰り返し出る方針（コミット件名から）: 「**結果は戻り値で返し、シーンが適用する**」。例えば、マップを閉じる操作（`798984d`）、傾斜メッシュの作り直しの合図（`14fbe5a`）、マップを開いたときのカーソル解放（`297779b`）、紹介演出に入るときのカーソル解放（`6549b0b`）はコントローラが戻り値で知らせ、シーンが `ctx` を使って実行する。副作用の入口をシーンに集める設計。

残したもの【実測・件名より】: シーン、メインループ、devtools の入口（`Overlay`・`UiLayer`・`SceneNavigator`・`TitleInspector`）。`AimPin` と `GoalRouteEffect` は「一部」だけ移行（`8cc140f` の件名）。

#### `BallReactions`（物理と音・演出・実績の切り離し）

物理は何が起きたかだけを `Events<T>` に書く（`PhysicsEvents.h`）:

```cpp
struct BallLanded { XMFLOAT3 position; TerrainMaterial material; float strength; float impactSpeed; float ballRadius; };
struct BallRolled { bool isGrounded; float speed; TerrainMaterial material; };   // 最後のサブステップごと、30Hz まで
struct BallNearedCup { float normalized; };                                      // 吸引範囲に入った
struct BallStoppedInHazard { TerrainMaterial material; };                        // OB 地形で止まった
```

`BallReactions.h` の 3 つの関数が、その出来事を読む側になる:

```cpp
void PlayBallSounds(AudioSystem &audio, const ecs::Events<BallLanded> &landings, const ecs::Events<BallRolled> &rolls);
void ShowBallEffects(GameJuiceSystem &juice, const ecs::Events<BallLanded> &landings, const ecs::Events<BallNearedCup> &cupApproaches);
void ReportBallAchievements(AchievementEventBus &bus, const ecs::Events<BallStoppedInHazard> &hazards);
```

【実測】物理（`PhysicsSystem`）は音・演出・実績のクラスを知らなくなった。テストは `test_physics_events`（物理が出す出来事）と `test_ball_reactions`（出来事から音・演出・実績へ）の 2 本に分かれている。

#### `PrepareRendering`（描画状態の置き場）

【実測】`RenderSystem.h/.cpp`。描画は GPU 資源を持つ 4 つの状態（`RenderState`・`ShadowRenderState`・`SkyboxRenderState`・`GrassFieldRendererState`）を world の共有データに持つ。

```cpp
void PrepareRendering(ecs::World &world) {
  if (!world.GetGlobal<RenderState>())              world.SetGlobal(RenderState{});
  if (!world.GetGlobal<ShadowRenderState>())        world.SetGlobal(ShadowRenderState{});
  if (!world.GetGlobal<SkyboxRenderState>())        world.SetGlobal(SkyboxRenderState{});
  if (!world.GetGlobal<GrassFieldRendererState>())  world.SetGlobal(GrassFieldRendererState{});
}
```

空の状態を置くだけで、GPU 資源は最初の描画呼び出しの中で作る（コメントより）。影・空・メッシュの描画を呼ぶ直前に毎回呼ぶ規則で、呼び出し元は `DX_GAME.cpp`（2 箇所）と `TitleCinematicPortal.cpp`。`RenderSystem` の引数は `RenderState &state, const ShadowRenderState *shadow, …` と、触るものを列挙した形になった。

### 2.5 `WikiGolfScene::OnUpdate` の分割（`40d5714`、12-01）

【記載】コミット本文: 689 行あった `OnUpdate` を、遷移・チュートリアル・ミニマップ・入力・ショット・物理・ボール静止の判定・結果表示の各段に切り出し、本体は順に呼ぶだけにした。途中の `return` は `bool` を返して呼び出し側で `return` する形にし、**処理の順序は変えていない**。段をまたぐ値は `TutorialFrameState` / `MapViewFrame` にまとめた。

【実測】`WikiGolfSceneUpdate.cpp` の `OnUpdate`: 分割前はファイル 57 行目から末尾まで 692 行（コミット本文の 689 行と一致）。分割後の本体は約 68 行で、`UpdateDailyChallengeTimer` → `UpdatePageLoaderAsync` → `UpdateTransitionPhase` → `UpdateTutorialOverlay` → `UpdateMapView` → `HandlePauseAndBackKeys` → `UpdateAimPinInput` → `UpdateClubInput` → `UpdateCameraInput` → `UpdateShotInput` → `LaunchPendingShot` → `StepPhysics` → `UpdateFollowCamera` → `CheckCupIn` → `ResolveBallStop` → `UpdateShotResultPhases` → `UpdateTrajectoryAndGuide` → `UpdateHudAndEffects` → `UpdateResultVisuals` と順に呼ぶだけ。差分は +779/−441（`WikiGolfScene.h` に 138 行増）。

分割の動機は 11-20 のレビュー（→ 2.6）で「500 行超の関数が 9 個、100 行超が 106 個」と数えたこと。

### 2.6 11-20 可読性レビュー → 12-01 までの整理

【実測】`2c260f2`（11-20）が調査結果 `docs/readability-review.md`（285 行）を追加。対象は約 8.8 万行（`src`・`Assets/shaders`・`DX_GAME.cpp`・`tools`）、方法は正規表現で数えたあと、多い箇所は実際に読んで確認。結論（文書より）:

1. 実害が出ているもの 1 件（シェーダー名の衝突）
2. ずれると不具合になるもの 3 系統（物理定数の二重管理、材質番号の二重定義、biome の番号）
3. 三項演算子は約 470 か所、直す価値があるのは 20 か所前後
4. 影響が最も大きいのは長い関数（100 行超が 106 個、500 行超が 9 個）と、同じ条件で分岐を繰り返す粒子設定

数えた値（レビュー文書より【記載】）: 関数 2,052 個中、60 行超が 211 個、100 行超が 106 個。ヘッダーに `using namespace DirectX;` が 6 ファイル。C スタイルキャスト約 70 か所。

調査 → 4 本の並列ブランチ（`worktree-agent-*`）で修正 → `worktree-readability-review` に統合（11-20 に 4 回のマージ）→ 12-01 に master へ（`02a4911`）。修正の内訳:

| コミット | 中身 | 挙動不変の確認 |
|---|---|---|
| `85dc1e1` | **実害バグの修正**: `ResourceManager::LoadShader` はシェーダーを**名前だけでキャッシュ**するため、`"Basic"` という名前で `UnlitPS` を読もうとした 4 か所（リザルト演出）は、先に登録された `BasicPS` で描かれ、`UnlitPS` が一度も使われていなかった。`"Unlit"` という名前にし、同名で別パスの要求は警告を出す。入れ子の三項演算子などを関数・変数に | |
| `1ec0c42` | biome を `Biome` 列挙型に、材質番号を `TerrainMaterial`（`ToMaterialId`）へ一本化。`TerrainPS.hlsl` の層番号に名前を付ける。21 ファイル +269/−203 | 【記載】地形生成の**出力ハッシュ**と `TerrainPS.hlsl` の**バイトコード**が変更前と一致 |
| `06d333c` | 粒子の形の番号を `ParticleShapes.h` / `.hlsli` に定義し C++ とシェーダーで共有 | |
| `a853545` | `ShotGuideShapes.hlsli` と `BasicInstanceFlags.hlsli` を追加し、`Flags.w` の比較を名前付きの式に | 【記載】コンパイル結果の**バイトコードが変更前と一致** |
| `094094f` | 環境粒子の設定を材質ごとの**表**（`GameJuiceSystemEnvironmentProfiles.h`）にまとめ、生成処理を小さな関数に。4 ファイル +957/−780 | |
| `97008a1` | **物理定数の一元化**（下記）。【記載】「動作変更」を 1 点明記 | |
| `c65e310` `7013fcf` | 仮想画面 1280×720 を `core/ScreenConstants.h` の `kVirtualScreenWidth/Height` に一本化（Input・CameraProjection・ミニマップ・TextRenderer・ArticlePaperEffect・GoalRouteEffect・UIBarGaugeRenderSystem の独自定数と直書きを置き換え） | 【記載】値は変わらない |
| `c2147c5` `767370f` | ヘッダーのファイルスコープの `using namespace`（DirectX、`game::components`）を外す | |
| `c3db19c` | Particle / Trail / GameScene のシェーダーパスを `Assets/shaders/` 始まりにそろえる | 【記載】読まれるファイルは変わらない |
| `71b45af` | SE の音量を `SoundCues.h`（`game::sound_volume`）の表にまとめる。同じ SE の音量をそろえた（`se_cancel` 0.5、`se_shot_soft` の操作音 0.5、`se_warp` 0.75） | |
| `40d5714` | OnUpdate の分割（→ 2.5） | 【記載】処理順は変えていない |
| `0fa10a0` | 文字化けしたコメントを直す | |
| `8863df3` | **副産物で見つかった不具合の修正**（→ 2.8） | |
| `e50f430` | 指摘が対応済みになったので `docs/readability-review.md` を削除 | |

**物理定数の一元化（`97008a1`、11-20）**【実測】`GameplayPhysicsConstants.h`（+64 行）に、本番の物理（`PhysicsSystemSimulation.cpp`）と打球予測（`TrajectorySimulation.h`、`ShotGuidePath.h`）が別々に直書きしていた値を集約。名前が付いた値の例: `kGravity = 9.8f`、`kAirDragCoefficient = 0.000876f`、`kWindForceScale = 0.1f`、`kMinBodyMass = 0.001f`、`kSettleSpeed`、`kSettleFlatness`、`kCreepStopSpeed`、`kRestSpeed`、`kRestFlatness`、`kStaticFrictionMargin` など。ヘッダーに「値がずれると予測線と実際の打球が食い違うため、必ずここを参照すること」と書かれている。【記載】**動作変更が 1 点**: 空気抵抗で質量を割る箇所を、予測側と同じく下限付き（`kMinBodyMass`）にそろえた。

09-03 の `b934d0d` で「予測と実際の弾道のズレを防ぐ」ために 1 サブステップの更新関数を共通化したが、定数は直書きのまま残っていた。それを 11-20 のレビューが見つけて一元化した、という順序（【実測】09-03 の同コミットで `GameplayPhysicsConstants.h` は作られているが、重力などの値は 11-20 まで本番側に直書きが残っていたとレビュー文書と `97008a1` の本文が述べている）。

12-20 の `ee5096b` も同じ系統で、地形ルール・物理サブステップ・テクスチャタイル高さの数値を名前付き定数にした（3 ファイル +26/−9）。

### 2.7 デッドコードの削除（12-20）

【実測】16:19〜16:27 の 5 コミットで、呼び出し元のないコードを削除:

| コミット | 削除したもの | 削除行 |
|---|---|---|
| `fc75c31` | `ecs` の `Pipeline.h`・`System.h`（`ISystem`） | 147 |
| `9662cfc` | キューブのデモ `GameScene.h` | 77 |
| `5f42e6a` | ピンボール一式（`WikiPinballScene.h`・`WikiPinballLogic.cpp` 551 行・`WikiGameSystem`・`PinballBall`・`Flipper`・`WikiGameState`） | 805（追加 1） |
| `216c5a4` | 未使用の HUD パネル 3 つ（`LiePanel`・`AimDistancePanel`・`GameplayControlsPanel`） | 587 |
| `c352f0f` | 呼び出し元のない `GameJuiceSystem::TriggerShotEffect` と `SpawnShotEffect` | 184（追加 1） |
| 合計 | | **約 1,800 行** |

あわせて `8f1263f`（設計書と `.Agents/README.md` から Pipeline とピンボールの記述を削除）、`fa20bf5`（`GameContext.h` の重複した前方宣言・コメント整理）、`805832e`（`ParticleRenderSystem.h` の未使用 include）。

経緯の読み取り（【実測】コミット日）:

- `AimDistancePanel` は 09-10 の `ee26ef3` で追加し、12-20 に未使用として削除。約 100 日。
- `StartGoalIntroductionPanel`（530＋148＋120 行）は 09-15 の `d136f8a` で追加し、11-06 の `f387ff7` で削除（件名は「ウィンドウを表示先モニターの作業領域に収める」で、この削除は件名に出ていない。同コミットの削除行 886 の大半）。同日の `1ad8a1f` は紹介演出を「紙が倒れる」形に作り直している。置き換えかどうかはコミットから断定できない（未確認）。
- ピンボールは `0657d53` の本文に「フリッパーのキー入力は物理からピンボールのシーンへ移動」とあり、ECS 移行の過程でまだ残っていたが、同日中に使われていないと判定されて消えた。

### 2.8 リファクタリング中に見つかった不具合

リファクタが「ついでに」不具合を見つけた例を、**コミット本文で確認できたものだけ**挙げる。

| 日 | コミット | 不具合 | 見つけた経緯 |
|---|---|---|---|
| 11-20 | `85dc1e1` | `UnlitPS` が一度も使われていなかった（シェーダー名の衝突） | レビューの調査 |
| 11-20 | `97008a1` | 本番と予測で空気抵抗の質量除算の下限が違った | 定数の一元化 |
| 12-01 | `8863df3` | OB で止まったとき、`se_OB` と地形の着地音の両方が鳴っていた。`ShowTerrainResult` の条件が、`JudgeBallStopTerrain` で `isOB` を false に戻したあとの `state.isOB` を見ていたため常に真。【記載】**分割前（`719994f`）の OnUpdate からある不具合** | OnUpdate の分割 |
| 12-20 | `77f7040` | ショット判定の Great の色が、ゲージ側（`kColorJudgeGreat`）と `ShotFeedbackRules` で食い違っていた | 移行 |
| 12-20 | `f803c0b` | カップインしたフレームで、着地と祝いの粒子が出なかった。粒子の配置を「次の Update の頭」へ予約する形にした副作用で、そのフレームは Update に進まず return するため（`SpawnPendingEffects` を return 前に直接呼ぶように） | 移行 |
| 12-20 | `ad5b860` | リザルトの花火が描かれず色も乗らなかった。Unlit が BasicVS を使うのにインスタンス描画の対象に入っておらず、UnlitPS は色を定数バッファから読むのでインスタンス描画では常に白になっていた | 11-20 で `UnlitPS` が実際に使われるようになった影響（本文に明記はない。推測を含むので「関連の可能性」） |
| 12-20 | `72b87dd` | `UIImageRenderSystem` の引数名がローカル変数と重なっていた | 移行 |

### 2.9 設計文書の整備

- 09-07 `.Agents/README.md`（319 行。構成・設計規約・AI エージェント向けのコーディング規約。7 章に「ECS の分離原則」「テストの併設」「コメントは Doxygen 形式で最小限」などが書かれている）
- 09-08〜09 Doxygen（`Doxyfile`、PDF 出力ターゲット `doxygen-pdf`、`docs/doxygen_latex_header.tex`）、`docs/WikiGOLF_Architecture_and_Design_Document.html`（1,273 行）
- 11-04 `docs/architecture/`（クラス図 `.mmd` と生成スクリプト `generate_class_full.py` 545 行。画像は大きいので含めず、生成元だけ管理）
- 11-07 `17d1c1a` クラス図の配色を themeCSS へ
- 12-20 `8f1263f` 設計書を実態へ

---

## 3. テスト

### 3.1 本数の推移

【実測】`test_*.cpp`（リポジトリ直下）の本数と総行数。first-parent の木で数えた。

| 時点 | 本数 | 総行数 | src 行数に対する比（【計算】） |
|---|---|---|---|
| 08-31 | 13 | | |
| 09-07（分割の前） | 16 | 1,129 | 2.4% |
| 09-08（`85105da`） | 30 | 2,315 | 4.5% |
| 09-10 終わり（デバッグツール統合後） | 60 | 3,669 | 6.0% |
| 09-15（TAA） | 71 | 5,328 | 7.2% |
| 11-04 終わり | 77 | 6,162 | 7.9% |
| 11-13 | 89 | 8,149 | 9.5% |
| 12-10 夜 | 90 | 8,399 | 8.6% |
| 12-20 16:00 の前 | 90 | 8,399 | 8.0% |
| 12-20（HEAD） | 97 | 9,682 | 9.2% |

月ごとの増加【実測】: 9月 +60（13→73。うち 09-08 に +16、09-10 に +28）、10月 0、11月 +16（73→89）、12月 +8（89→97。12-10 に +1、12-20 に +7）。つまり**9 月の 3 日間（09-08〜09-10）だけで 44 本**、12-20 の 3 時間で 7 本。

テスト登録は `CMakeLists.txt` の `add_test` が 69 行、`cmake/WikiHtml.cmake` に 2 行、`WikiDebugTools.cmake` に関数経由の 1 行。ネットワークに依存する `test_wiki_client_live.cpp` は `EXCLUDE_FROM_ALL`（ctest に含まれない手動ツール）。

【未確認】現在の ctest が全件通るかは、この調査では実行していない。

### 3.2 種類別の分類（97 本）

ファイル名と中身の冒頭から分類（【実測】本数）:

| 種類 | 本数 | 代表 |
|---|---|---|
| ゲームの根幹・基盤（ECS・シーン・フレーム・設定・リソース） | 14 | `scene_entity_lifecycle`、`run_system`、`scene_switch`、`frame_dt_clamp`、`frame_pacer`、`resource_manager_rules`、`display_settings_rules`、`graphics_preset`、`anti_aliasing_mode`、`loading_scene_*` |
| 物理・弾道・ショットの規則 | 13 | `trajectory_simulation`、`shot_guide_path`、`physics_events`、`physics_friction`、`physics_system_rules`、`ball_stop_rules`、`cupin_utils`、`aim_pin_solver`、`aim_pin_club_selection`、`shot_gauge_rules`、`shot_controller`、`ball_reactions` |
| 地形・描画のルールと生成物 | 16 | `terrain_generation`、`terrain_layout_rules`、`grass_field_builder`、`grass_field_rules`、`occlusion_fade_rules`、`flag_fade_rules`、`slope_visualization_mesh_builder`、`screen_raycast`、`camera_framing_rules`、`title_cinematic_math`、**`particle_rendering`（GPU）** |
| Wikipedia 連携・HTML コース | 12 | `course_html`、**`course_html_d3d`（GPU）**、`wiki_client_json`、`wiki_request_policy`、`wiki_link_graph`、`wiki_page_layout`、**`wiki_texture_links`（GPU）**・**`wiki_texture_generation`（GPU）**、`content_filter`、`playfab_rules`、`page_history_utils` |
| ゲームルール（採点・実績・チュートリアル） | 7 | `achievement_rules`、`daily_challenge_rules`、`par_rules`、`return_penalty_rules`、`goal_notice_rules`、`tutorial_guide_rules`、`course_introduction_rules` |
| UI | 4 | `ui_parts`、`ui_image_has_texture`、`wiki_golf_hud_lifecycle`、`game_juice_time` |
| ログ・計測 | 5 | `logger_warning_output`、`logger_warnings_only`、`log_privacy`、`profiler_output`、`profiler_statistics` |
| デバッグツール自体（`test_debug_*`） | 26 | → 4 章 |

特徴: 3 分の 1 近い 26 本が「テスト用ツール自体のテスト」で、残りの大半は **GPU・ウィンドウを使わない純粋な規則のテスト**（`*_rules`・`*_utils`）。ルールを `*Rules.h` や `*Utils.h` に切り出して、DirectX なしでテストする作りになっている。

### 3.3 GPU を使うテスト（WARP）

【実測】`D3D11CreateDevice` を **`D3D_DRIVER_TYPE_WARP`** で呼ぶテストは 4 本（`test_course_html_d3d`、`test_particle_rendering`、`test_wiki_texture_generation`、`test_wiki_texture_links`）。WARP は Microsoft のソフトウェアラスタライザなので、GPU やドライバーが無い環境（例えば CI）でも動く。`test_wiki_texture_links.cpp` のコメントは「DirectX デバイスを WARP で生成（GPU 依存を避ける）」。デバッグビルドでは `D3D11_CREATE_DEVICE_DEBUG` を付け、デバッグレイヤー未インストール環境では外して作り直すフォールバックがある。

`test_particle_rendering`（11-07、`5d40275`）の中身:

1. `Assets/shaders` の `ParticleVS`・`TrailVS`・`ParticlePS` を**テスト時に HLSL からコンパイル**する。
2. 128×128 のセルを 10 個並べたオフスクリーンの描画先に、粒子の形 10 種（`mode` 0〜9。8 番は軌跡専用 VS）を 1 つずつ描く。
3. ステージングテクスチャへコピーして**画素を読み戻し**、セルごとに (a) 明るい画素（RGB の和が 12 超）が 20 個以上あること、(b) セルの境界の画素が暗い（RGB の和が 3 以下）こと＝「粒子が四角い縁を持たないこと」を検査する。失敗時は例外で終了コード 1。
4. 結果を BMP に書き出す（目視用。引数でパス指定）。

つまり描画の「見た目の品質」のうち、形が出ているか・四角い縁が見えていないか、という崩れやすい部分を自動で検査している。

### 3.4 「挙動が変わらない」ことを確かめる手法の使用箇所

リファクタリングや高速化で、テストを書く代わりに（またはそれに加えて）**出力そのものを前後で比べる**方法を使った箇所。いずれも**コミット本文の記載**（【記載】）で、比較に使ったスクリプトや値はリポジトリに残っていない（`test_terrain_generation.cpp` などを `hash` で grep しても該当なし）。

| コミット | 比べたもの | 結果（本文より） |
|---|---|---|
| `b1737c3`（11-07） | 事前コンパイルした `.cso` と、実行時に HLSL からコンパイルした結果 | 34 個すべてバイト単位で一致。ゲームは**ソース全体のハッシュが一致するときだけ** `.cso` を使い、違えば従来どおりコンパイルする（仕組みとして残る） |
| `5bc3fed`（11-07） | 山並み生成を並列化した前後の出力 | **ビット単位で一致**（4 種のバイオームで確認）。約 265ms → 約 19ms |
| `1a18dff`（11-07） | 地形テクスチャ配列の PNG 展開を並列化した前後のピクセル | 一致。1 配列あたり約 160ms の展開を並列化 |
| `a853545`（11-20） | `Flags.w` の番号に名前を付けたシェーダー | コンパイル結果の**バイトコードが変更前と一致** |
| `1ec0c42`（11-20） | biome・材質番号の整理 | 地形生成の**出力ハッシュ**と `TerrainPS.hlsl` の**バイトコード**が一致 |
| `9b30a9b`（11-07） | 文字の縁取りのキャッシュ | 「作り方は同じなので描かれる線は変わらない」（理屈による説明。比較の記載はない） |
| `c3db19c`（12-01） | シェーダーパスの書き換え | 「読まれるファイルは変わらない」 |
| `20b39f0`（11-08） | 地形の細部計算を飛ばす | 「絵は同じ」 |

最も構造的なのは `b1737c3`: 「ハッシュが一致しなければ従来経路に戻る」フェイルセーフを製品側に組み込んでいる。高速化が元の挙動を壊す危険を、実行時に自動で避ける設計。

### 3.5 CI（GitHub Actions）とポータブルテスト

【実測】`868d3ed`（09-08）で `.github/workflows/wiki-html.yml` を追加。`ubuntu-latest` と `windows-latest` の両方で、`cmake -S . -B build-html -DWIKIGOLF_HTML_TESTS_ONLY=ON` → ビルド → `ctest --output-on-failure` を行う。`WIKIGOLF_HTML_TESTS_ONLY=ON` は DirectX を使わない HTML コース（litehtml）のテストだけを作るオプションで、`CMakeLists.txt` 中でそこで `return()` する。トリガは `feat/html-course-rendering` ブランチへの push と、`src/**`・`test_course_html*`・`cmake/**` などを変える PR。

【実測】現在の `.github/workflows/` に残っているのはこの 1 本のみ（リリース用は 10-02 に削除。→ 5.8）。

### 3.6 テストを書いた順序の特徴

- 09-08 の分割は、14 本のテスト（1,186 行）を**同じコミット**で追加している。分割の前後で同じテストが通る、という形での安全網。ただし、分割の前にテストを書いて通した、という順序までは記録なし（未確認）。
- 12-20 の移行は、土台のコミット `0657d53` に新しい型のテストを同梱している（`test_run_system` 257 行、`test_physics_events` 168 行、`test_ball_reactions` 118 行、`test_ui_parts` 177 行、`test_shot_controller` 259 行）。型を作ると同時にテストを書く。
- 11-12 の `b243e0e` は、DLL 版の assimp をリンクしているのにテストの隣に DLL がコピーされず、`resource_manager_rules` が**起動できずに失敗**していた、という不具合の修正。テストが壊れていることに気づける状態だった例。
- 09-04 の `eaa526f` は「`test_graphics_preset.cpp` は CMakeLists.txt には登録済みだったが本体のコミットが漏れていた」と本文にある。

---

## 4. 開発ツール

### 4.1 ImGui デバッグオーバーレイ（09-10）

【実測】`src/game/devtools/` は 70 ファイル・4,227 行。作成は 09-10（最初の `c3c3c0c` は 02:54、`3b74e78` は 02:55）。09-10 のコミット 32 件が `devtools` に触れている。

**製品に入らない作り**:

- `cmake/WikiDebugTools.cmake`: `WIKIGOLF_DEBUG_TOOLS=OFF`（既定）のとき、`list(FILTER … EXCLUDE REGEX "/game/devtools/.*")` で**ソースの一覧から devtools を丸ごと除外**する。ON のときだけ ImGui を `FetchContent` で取得（`GIT_TAG v1.92.9`、`GIT_SHALLOW`）して静的ライブラリ `wikigolf_imgui` にし、`WIKIGOLF_DEBUG_TOOLS=1` と `WIKIGOLF_PROFILING=1` を定義、ライセンスを `licenses/` へ出力。
- `DebugBuildConfig.h`: `inline constexpr bool kDebugToolsEnabled`（`WIKIGOLF_DEBUG_TOOLS` で切り替え）。`test_debug_build_config` が検証。
- `build-debugtools.bat`（09-12）で専用ビルドを作る。

**12 のタブ**（`DebugOverlay.cpp`）: シミュレーション／ゲーム状態／ホール判定／ボール操作／ボールグラフ／カメラ／Entity／スナップショット／ログ／プロファイラー／衝突／シーン。UI は日本語化（`8178311`、`test_debug_japanese_font`）。ImGui 表示中はゲーム入力を遮断する（`d844332`、`test_debug_input_capture`）。

**機能の中身**（件名から。いずれも 09-10）:

| 分野 | 機能 | 対応するテスト |
|---|---|---|
| 時間 | ポーズ（`F5`）、1 フレーム送り、シミュレーション速度の切り替え | `debug_pause`、`debug_frame_step`、`debug_time_scale` |
| 可視化 | コライダーのワイヤー（球・ボックス・円柱・地形境界・地形マテリアル・ゴールホール・Entity ID）、接触点・衝突法線、ボール速度ベクトル・軌跡、坂道判定、ホールイン判定範囲、中クリックのレイキャスト（`F9`） | `debug_collider_geometry`、`debug_terrain_material_geometry`、`debug_slope_rules`、`debug_ball_trail`、`debug_cup_in_status` |
| 操作 | ボールのテレポート・Impulse・物理パラメーター編集、フリーカメラ、シーン選択 | `debug_ball_teleport`、`debug_ball_impulse`、`debug_ball_physics_tuning`、`debug_free_camera_motion`、`debug_scene_rules` |
| 観察 | Entity Inspector、ゲーム状態スナップショットとチェックポイント、ボール挙動グラフ、衝突履歴と**条件一致で自動停止**（任意の衝突／ホール／地形／指定 Entity）、ログビュー、プロファイラーの履歴グラフ | `debug_entity_snapshot`、`debug_gameplay_snapshot`、`debug_gameplay_checkpoint`、`debug_ball_telemetry`、`debug_collision_history`、`debug_collision_break_rules`、`debug_logger_buffer`、`debug_profiler_history` |

大きなファイル: `DebugOverlay.cpp` 405 行、`DebugColliderRenderer.cpp` 376 行、`DebugTitleInspector.cpp` 296 行（12-15 に追加）、`DebugProfilerInspector.cpp` 209 行。

**設計上の特徴**: 描画する部分（ImGui の呼び出し）と、判断ロジック（`*Rules`・`*History`・`*Geometry`・`*Motion`）を分けてあり、後者だけを GPU なしでテストできる。`test_debug_*` が 26 本あるのはこのため。

### 4.2 計測用の自動操作（環境変数）

`DebugAutoStart.h`（73 行）が「同じ条件で何度も測り比べるため」に、環境変数で起動直後のシーン移動と自動終了を指定する。製品ビルドには含まれない。

| 環境変数 | 意味 |
|---|---|
| `WIKIGOLF_DEBUG_START=golf` | 起動直後に標準のコースへ入る（`settings`・`result` も） |
| `WIKIGOLF_DEBUG_EXIT_AFTER=秒` | 起動からその秒数で終了（計測結果を書き切る） |
| `WIKIGOLF_DEBUG_COURSE_START` / `_COURSE_GOAL` | タイトルのコース選択でページを入れて「確認」「スタート！」まで進む |
| `WIKIGOLF_DEBUG_AUTO_SHOT=秒` | 構えられる状態からその秒数待って自動で打つ（パワー 7 割、インパクトはパーフェクト付近。重くて判定帯を飛び越えても 3 秒で打つ）【記載】 |
| `WIKIGOLF_DEBUG_GRASS_FULL=1` | 芝の自動間引きを止める |
| `WIKIGOLF_TITLE_CAPTURE_*` ほか | タイトル演出のフレームキャプチャ（→ 4.6） |

追加の経緯: `dc01d31`（11-07）が起動・終了・コース指定・芝間引き停止、`34e940e`（11-07）が自動ショットを足した。

### 4.3 プロファイラ（計測基盤）

【実測】作成と成長:

| 日 | コミット | 中身 |
|---|---|---|
| 09-08 | `85105da` | `Profiler.cpp` を `ProfilerMetrics/Reports.cpp` などに分割 |
| 09-10 | `27d1fe1` | プロファイラーを専用化し詳細グラフ（`DebugProfilerInspector`・`DebugProfilerHistory`） |
| 09-12 | `96c1f1f` | プロファイラーと描画ボトルネックの改善（`ProfilerReports.cpp` 425 行） |
| 11-04 | `18dd902` | `PROFILE_SECTION` による連続処理の区間計測（`OnEnter` の内訳）、GPU スコープの同名合算（`GPU.Meshes` をシェーダーごとに） |
| 11-07 | `dc01d31` | **GPU 時間の計測が AMD で常に無効になっていた不具合**を直す（時刻クエリの結果待ち）【記載】 |
| 11-08 | `20b39f0` | GPU 区間ごとの三角形・頂点・画素の数を `performance_scopes.csv` に出力 |

出力ファイル（`ProfilerReports.cpp`）: `performance_frames.csv`、`performance_scopes.csv`、`performance_counters.csv`、`performance_slow_frames.csv`、`performance_summary.txt`。`PROFILE_SCOPE` / GPU スコープの記述は src で 64 行【実測】。テストは `test_profiler_output`・`test_profiler_statistics`・`test_debug_profiler_history`。

### 4.4 `tools/bench`（計測スクリプト）

【実測】`Run-Benchmark.ps1`（175 行）と `BenchRecording.ps1`（123 行）。履歴: `34e940e`（11-07、最初）→ `e166ef3`（管理対象に）→ `ef52787`（`-Preset`）→ `a8bdfa1`（11-08、`-Record`）。

やること（スクリプトの説明文と本体より）:

1. 上の環境変数でコースへ自動で入り、`-AutoShot` で自動で打ち、`-Seconds` で自動終了。
2. `-Preset LOW/MEDIUM/HIGH/EXHIGH/ULTRA` を付けると、**計測の間だけ** `save\settings.ini` の画質・解像度倍率・MSAA・FXAA を書き換え、終わったら（`finally` で）元に戻す。
3. `performance_frames.csv` から、最後の `-Frames`（既定 600）フレームを集計し、GPU の平均・p50・p95・CPU 平均・FPS を出す。
4. `performance_scopes.csv` から GPU スコープを「.」区切りの階層で出す（直接計った親が無ければ子の合計を親の値にする。入れ子の二重計上を避ける）。三角形・頂点・画素の平均も出す。
5. `-Record` で、ゲームの描画範囲だけを ffmpeg（`ddagrab`）で 720p・30fps で録画する。`BenchRecording.ps1` が離席中のスリープ（マウスを 1 画素動かして画面を起こし、`SetThreadExecutionState`）、ゲームが裏に隠れる問題（録画中だけ TOPMOST）、最前面で GDI（gdigrab）が黒くなる問題（Desktop Duplication の `ddagrab` に切り替え）に対処する。【記載】録画の負荷が乗るので数字は録画なしで取る。

ノウハウは `docs/gpu-profiling-and-bench-recording.md` にまとめられた（11-08）。このスクリプトで、610M（AMD 内蔵 GPU）の「変更前後を交互に計測」する最適化が行われた（数値は概要文書 4.4 に既出）。

### 4.5 ビルドとリリースの補助

- 09-12 `ea4bce0`: `build.bat`・`build-debugtools.bat`・`build-static-release.bat`・`build-vs2026.bat`。各 `build*` ディレクトリに `CMakeCache.txt` が無ければ configure し、あれば `--parallel` ビルド。`.gitignore` が既定で全無視の許可リスト方式のため、この 4 本だけ例外を明示した【記載】。
- 11-04 `build-trial.bat`（体験版）。
- 09-14 `4a7e925` ビルド完了後に出力フォルダーを開く。
- 11-12 `9e0bc7b` `WIKIGOLF_VERSION`（`1.2.3` か `1.2.3.4` 形式を正規表現で検証、既定 `0.0.0`）から `version.rc.in` で VERSIONINFO リソースを生成。診断ログの Game 行にも載せる。体験版は製品名「WikiGOLF Trial」。CMake のコメントは `build_all.ps1` の `-Version` に言及するが、このスクリプトはリポジトリに無い（未確認）。

### 4.6 タイトル演出の自動フレームキャプチャ（12-10）

【実測】`8a3d844`（12-10 02:15）が `TitleCinematicMath.h`（332 行、数学・物理の核）と `TitleFrameCapture.cpp/.h`（384＋91 行）を追加。テスト `test_title_cinematic_math.cpp`（146 行）も同時。

`TitleFrameCapture`（`WIKIGOLF_DEBUG_TOOLS` 限定のシングルトン）は、**Present の直前にバックバッファを読み戻して画像（PNG/BMP）に保存**し、演出のタイムライン時刻・キーフレーム時刻・**音声の発火イベント（時刻・キュー名・音量）**を記録する。固定刻みのデルタ時間（`OverrideDeltaTime`、既定 30fps）で演出を進めるので、**フレームレートに左右されない撮影**ができる。終了時に垂直同期を元に戻す（`EndTimeline`、`1d72e52` で整備）。環境変数は `WIKIGOLF_TITLE_CAPTURE_MODE/DIR/FPS/DURATION/AUTOEXIT`、ほかに `WIKIGOLF_TITLE_DEBUG_GLOBE/TOUCH`。

12-10 の深夜（02:11〜07:36）に 28 コミットが約 5〜10 分おきに続いたのは、この撮影基盤で結果を見ながら調整を繰り返すためだったと読めるが、本人の意図は記録なし（未確認）。12-15 の `59fb787` で、タイトルのカメラ軌道と UI 配置をデバッグ画面で調整可能にした（`DebugTitleInspector`）。

---

## 5. 堅牢性

### 5.1 起動失敗をダイアログで伝える（`0ab7fee`、11-04）

【実測】`DX_GAME.cpp` +43/−10。【記載】ログが無効な配布ビルドでも原因が分かるよう、素材の不足や初期化の失敗を表示する。

- `ShowStartupError`（`MessageBoxW`、タイトル「WikiGolf - 起動エラー」）を新設。
- 表示する場面: `Assets/shaders` が exe の隣に無い（「ZIP ファイルをすべて展開してから、展開先の WikiGolf.exe を起動してください。」）／ウィンドウ作成失敗／COM 初期化失敗／GraphicsDevice 初期化失敗（「DirectX 11 に対応した GPU とドライバーが使えるか、Assets フォルダが欠けていないかを確認してください。」）／Direct2D・DirectWrite 初期化失敗。以前は COM 失敗で英語の `MessageBox(… L"COM Initialization Failed" …)` が出るだけだった。
- ログの初期化を最初に移し、以降の初期化失敗が記録されるようにした。作業フォルダ名は、システムの文字コードに変換できない文字で例外を投げる `path::string()` をやめ、UTF-8 に変換して出力。
- 11-12 `d6845ac`: 「WikiGolf.exe を起動してください」の固定文言をやめ、実行中の exe のファイル名を表示（配布物の exe 名にバージョンが付くため）。

### 5.2 ログのプライバシー（`953f114`、11-08）

【実測】12 ファイル +876/−2。コミット本文の 4 本柱:

1. **警告とエラーだけを書く**: `WIKIGOLF_LOG_WARNINGS_ONLY`（製品版・体験版の `.bat` で ON）。`LOG_INFO` を消し、`game_startup_warnings.log` にだけ書く。**最初の警告までファイルを作らず、何も起きなければ残さない**。
2. **診断情報を最初に 1 回**: `SystemDiagnostics`（237 行）が、ゲームの版とビルドしたコミット・OS・言語・CPU・メモリ・GPU とドライバー・画面・起動時の画質設定を、最初の警告・エラーの前に書く。Windows の版は、互換モードの値を返す `GetVersionEx` ではなく `ntdll!RtlGetVersion` と、レジストリの `DisplayVersion`/`UBR` から読む。GPU は DXGI で列挙し、**ソフトウェアアダプタは除く**。`Logger` から呼ばれるので「この中でログを出してはいけない」とコメントされている。
3. **個人情報を伏せる**（`LogPrivacy`、189 行）: ゲームのフォルダ、`%USERPROFILE%`、`%OneDrive%`、ユーザー名（`<USER>`）、PC 名（`<PC>`）、ドメイン名を置き換える。`PrivacyReplacement` の `wholeWord` で、短い名前が英数字の途中にある場合は置き換えない（誤爆防止）。**長いものから順に 1 回の走査で置き換え**、置き換えた後の文字（`<USER>` など）を再び書き換えない。最後に、環境変数に無い別ユーザーの `\Users\<名前>\` 形式のパスも `<USER>` にする（`\` と `/` のどちらにも一致）。
4. **機器の識別子は集めない**（ユーザー名・PC 名・IP アドレス・機器のシリアル番号・フォルダのパスを含めないとヘッダーに明記）。

テスト: `test_log_privacy.cpp`（80 行）、`test_logger_warnings_only.cpp`（112 行）。関連: 09-04 `eaa526f`（終了時の `std::endl` をフラッシュなしの改行へ）、09-06 `7e0d3dd`（Perf ログを専用ファイルへ）、09-19 `516ec78`（`WIKIGOLF_DISABLE_LOGGING`）、11-08 `467a999`（標準フォントを使うときの誤警告を止め、どこにも無いフォントだけ警告）。

### 5.3 高 DPI とウィンドウ配置（`1c8b61c` 11-04、`f387ff7` 11-06）

- `1c8b61c`【実測】8 ファイル +69/−2: `DX_GAME.manifest` を追加し **PerMonitorV2**（`dpiAware true/pm`＋`dpiAwareness PerMonitorV2, PerMonitor`）を宣言。【記載】ウィンドウサイズを実ピクセルで保つ。初回起動の解像度は、枠を含めて作業領域に収まる最大のプリセットを選ぶ。記事テクスチャの大きさは OS の表示スケールに左右されないようにする（`WikiTextureGenerator.cpp`）。テストを `test_display_settings_rules.cpp` に追加（+13）。
- `f387ff7`: 起動時もウィンドウモードの配置を適用し、主モニターより狭いモニターでは枠ごと縮めて中央に置く。DPI の違うモニターへ移ったときも作業領域からはみ出さないようにする。
- 09-12 `26c6f52`: ウィンドウモードで画面サイズを超えるときにアスペクト比を維持して縮小する処理（先行する小さな修正）。

### 5.4 逆投影のバグ（`023b77a`、09-12）

【実測】16 ファイル +1,021/−131。「エイムピンのクラブ選択・バー表示で高低差を考慮し、投影ズレを修正」。【記載】修正した 4 つの問題:

1. 画面→ワールドの**逆投影が仮想解像度（1280×720）のまま**、実クライアント解像度のビューポートへ渡っていて、16:9 以外のウィンドウで横方向にずれていた → `CameraProjection.h` に変換規則を一本化。
2. レイキャストのアスペクト比が、カメラの保存値のままで、リサイズ後に実描画とずれていた。
3. 水平に近い上向きレイを一律で足切りしていて、遠方の高い地形を見上げる角度で反応しなかった。
4. フィールド外（高さ未定義＝0）に誤って交差していた。

あわせて、エイムピンの必要パワー比を「水平距離÷平坦基準飛距離」ではなく、**実地形上の弾道シミュレーションから逆算**する `AimPinSolver` に変えた（打ち上げ・打ち下ろしで実際の必要な強さと乖離していたため）。テスト `test_aim_pin_solver`・`test_aim_pin_club_selection`・`test_screen_raycast` を同日追加。

### 5.5 入力・カーソル管理（12-20、`8150aa0` `346e962`）

- `8150aa0`: **フォーカスを失ったとき**（`WM_KILLFOCUS`）に、押されているキー・マウスボタンの状態をすべて解除（`Input::ReleaseAll`）。UP が届かず押しっぱなしになるのを防ぐ。「離された瞬間」のフラグは**立てない**（離した瞬間に確定する処理が Alt+Tab で意図せず発火しないように）【記載】。また、マウスボタン押下中は `SetCapture` して**ウィンドウ外で離しても UP を受け取る**。全ボタンが離れたら `ReleaseCapture`。
- `346e962`: `ShowCursor` は呼ぶたびに内部カウンタが増減するため、表示・非表示を何度も切り替えるとずれる。**望む表示状態（`m_cursorVisible && !m_cursorLocked`）が変わるときだけ**、カウンタを 0 以上／−1 以下にそろえる形で呼ぶ `ApplyCursorVisibility` に集約（`while (ShowCursor(TRUE) < 0) {}` の形）。カーソルのロック・表示の 2 系統から呼ばれていたものを 1 か所にした。
- `925f1c4`: **ロード画面の ESC スキップを削除**。【記載】読み込み未完了のまま次のシーンへ進むとデータが揃わず、スレッド待ちで固まるため。

### 5.6 dt の上限（`5e866d4`、12-20）

【実測】`GameContext` に `ClampFrameDt` と `kMaxFrameDt = 0.1f`、`unclampedDt` を追加（後に `FrameTime.h` へ移動）。メインループは `dt` に 0.1 秒の上限をかけた値を `ctx.dt`・`ctx.time` に使う。ウィンドウのドラッグや読み込みで止まった直後に dt が大きくなり、ゲージやアニメーションが飛ぶのを防ぐ。

**例外**: デイリーチャレンジの計測だけは上限前の実時間（`unclampedDt`）で数える（`UpdateDailyChallengeTimer(*state, ctx.unclampedDt)`）。一時停止中（デバッグのポーズ）は `unclampedDt` も 0 にして実時間を進めない。テスト `test_frame_dt_clamp.cpp`（38 行）を追加。物理の 1 ステップの上限は別に `kMaxSimulationDeltaTime = 0.033f`（`GameplayPhysicsConstants.h`）がある（0.1 秒の上限との関係、追加された日は未確認）。

### 5.7 体験版ビルド（`d397881` `456a03f`、11-04）

【記載】`WIKIGOLF_TRIAL_BUILD` と `build-trial.bat` を追加し、チュートリアルと 1 プレイのみ遊べる体験版を用意。

- `BuildEdition.h`: `inline constexpr bool core::kTrialBuild`（`WIKIGOLF_TRIAL_BUILD` で切り替え）。体験版ではタイトルからチュートリアルだけ開始でき、チュートリアル後の 1 プレイを終えるとタイトルへ戻る。
- **ランキングと実績の画面・送信処理をビルドから外す**（`CMakeLists.txt` で `RankingScene`・`AchievementScene`・`PlayFabClient` を `list(FILTER … EXCLUDE REGEX …)` で除外）。【記載】呼び出しが残っていればリンクエラーで検出できる。`GameContext` の実績ポインタが「体験版では null」なのはこのため（→ 2.4）。
- 体験版は単体で配布できるよう**静的リンク**（`-DWIKIGOLF_STATIC_BUILD=ON -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`）、ログは警告のみ（`-DWIKIGOLF_LOG_WARNINGS_ONLY=ON`）。
- 11-12 `9e0bc7b`: exe の製品名を「WikiGOLF Trial」にする。

### 5.8 GitHub Actions のリリース workflow（10-02）

【実測】21 分（20:23〜20:44）で 6 コミット。`.github/workflows/release-windows.yml` を作っては直し、最後に削除した。

| 時刻 | コミット | 内容 |
|---|---|---|
| 20:23 | `1d7ce51` | Windows リリース build workflow を追加（90 行。LFS 取得、静的リリース、`-DWIKIGOLF_DISABLE_LOGGING=ON`、タグ `v0.1.0`、zip `WikiGOLF-Windows-x64.zip`） |
| 20:33 | `6425e91` | WikiGOLF のリリースターゲットだけをビルド |
| 20:38 | `5483133` | 再現可能な動的 Assimp ビルドに（39 行変更） |
| 20:40 | `aac3eaf` | **Drive のパッケージから**リリースを公開する形に作り直し（73 行削除） |
| 20:41 | `2df4f90` | GitHub Release の対象リポジトリの指定を修正 |
| 20:44 | `44f91a6` | 「使い捨てのリリース公開 workflow」として削除（54 行） |

つまりリリース公開のための使い捨ての workflow だったと読める。結果として、ビルド成果物をどこで配布したか（Drive からの公開）は件名から推測できるが、実際の公開物は未確認。成功した実行の記録は git からは分からない。

### 5.9 ビルド時間の短縮（`f988a2e`、09-12）

【記載】各ターゲットが個別に `src/pch.h` をコンパイルしていたのを `wikigolf_pch` に一本化し `REUSE_FROM` で使い回し、全ターゲットに `/MP` を追加して並列コンパイルを有効化。さらに `Logger.cpp`・`StringUtils.cpp`・`EntityOwner.cpp` や `WikiTextureGenerator*`・`WikiClientJson*` 系が多数のテスト・ツールターゲットで重複コンパイルされていたのを、共有 OBJECT ライブラリ（`wikigolf_common`・`wiki_texture_generator_common`・`wiki_client_json_common`）にまとめた。**静的ランタイム・静的リンク構成のクリーンビルドで 500 秒 → 253 秒（約 49% 減）を確認**。【実測】3 ファイル +159/−127（`CMakeLists.txt` 226 行変更、`src/PchOwner.cpp` 新設）。

背景: テストが 30 本前後に増え、各テストが同じソースをコンパイルし直す構成だったため（09-08 に 16 本増えた直後）。`CMakeLists.txt` のコメントは「PCH を何十回も再生成してしまう」と書く。

### 5.10 そのほかの堅牢性

- 09-04 `695beda` モーダルシーンの背面 UI への入力を遮断（`Scene::BlocksUnderlyingInput`）。一時停止メニュー中に裏のショットボタンが反応するのを防ぐ。
- 09-04 `eaa526f` レイと OBB の衝突判定（ボックスの半サイズではなく全サイズをスラブ判定に渡していた）。
- 09-10 `04df7ce` インパクト判定帯がバーからはみ出す描画を、バー本体の範囲でクリップ。
- 09-12 `5924688` litehtml に当てた部分木カリングパッチが、折り返しで複数行に分かれるインライン要素を最後の行だけで判定していた不具合（描画が消える）。
- 11-04 `3008b66` チュートリアル後の接続確認に 1 秒以上かかるときは「確認中」を表示、失敗したらタイトルで理由を知らせる。
- 11-06 `5fdcbe6` 括弧付きタイトルや転送ページでも記事を引ける（旧 DB 時代の修正）。
- 11-12 `454c9da` ビルボード全体の透過判定、`677c6e5` マップを閉じたら操作ヘルプ（?）も消す（表示フラグを戻しておらず、`static` のフェード値を持ち越していた）、`1bd126e` クラブ切替時に折り返し行の縁取りだけが残る。
- 11-13 `66be2ca` ボール停止判定と復帰時の固定。
- 12-20 `ad5b860`・`77f7040`・`f803c0b`（→ 2.8）。

---

## 6. ライセンス・コンテンツ

### 6.1 画像の CC0 / パブリックドメイン絞り込み（`f16069d`、09-10）

【実測】7 ファイル +347/−11。`WikiClientContent.cpp` に `FilterImagesByAllowedLicense` を追加（+96 行）。

- MediaWiki API（`action=query&prop=imageinfo&iiprop=extmetadata`）で各画像の `LicenseShortName` を取得し、**小文字化して `cc0` か `public domain` を含むものだけ**許可（`IsAllowedImageLicense`）。
- 【記載】`imageinfo` が取得できなかった画像は不許可のまま扱う（ライセンス不明は**安全側に倒して非表示**）。帰属表示が必須の CC BY-SA などは除外。
- 同コミットで litehtml・gumbo に加え、Wikipedia 本文・Kenney アセット・assimp のライセンス表記を `licenses/` に追加し、ビルド出力にも同梱。静的リンクビルド（`WIKIGOLF_STATIC_BUILD`）向けの CMake 設定も整備した。

### 6.2 帰属表示と、画像ライセンス確認の強化（`0c34a15`、11-04）

【記載】コース、プレイ中のパネル、リザルト、タイトルに **CC BY-SA 4.0 の帰属**を表示。本文の画像は、ライセンスを確認できたものだけ残し、`thumb.wikimedia.org` の配信にも対応。【実測】11 ファイル +318/−18。`CourseHtml.cpp` に 66 行（帰属）、テスト `test_course_html.cpp` +30、手動ツール `test_wiki_client_live.cpp` 133 行を新設。

### 6.3 Wikimedia への規則準拠（09-06 → 11-04 → 11-13）

| 日 | コミット | 変更 |
|---|---|---|
| 09-06 | `b68b899` | User-Agent を連絡先付きの識別子に変更（Wikimedia API ポリシー準拠）【記載】 |
| 11-04 | `82ebeed` | `WikiRequestPolicy.h`（新設 52 行）: ホストごとの間隔制限（既定 220ms ≒ 毎秒 5 件未満）、429/503 のときは `Retry-After`（無ければ 5 秒・10 秒・20 秒…の指数バックオフ）に従って最大 3 回再試行、10 秒より長い待機は失敗扱い（ゲーム終了を止めないため）、gzip、記事 HTML は REST API から取得、Windows のプロキシ設定に従う `AUTOMATIC_PROXY`、画像ライセンス確認の分割送信。ヘッダーの出典は `wikitech.wikimedia.org/wiki/Robot_policy` と Rate limits のページ。テスト `test_wiki_request_policy`（39 行） |
| 11-13 | `39df441` | **同時 1 件・開始間隔 340ms（毎分 200 件以下）**に厳しくする。Action API の応答が 1 秒を超えたら次の Action API まで 5 秒空ける。画像配信ホストは同時 2 件まで。看板サムネイルは記事の取得に順番を譲る。間隔や再試行の待ちの間も他のリクエストを止めない。記事 HTML は通常ページ（`/wiki/記事名`）から取得（REST API の HTML は未キャッシュ記事で応答が 13〜40 秒滞ることがあった【記載】） |

### 6.4 記事フィルターとセーフモード（`a514f8a` 11-04、`b4e64a9` 11-07）

【実測】`a514f8a`: 17 ファイル +16,770/−28（大半が `Assets/data/content_filter.tsv`）。`ContentFilter.h`（133 行）、`test_content_filter.cpp`（144 行）。

- 形式: `level<TAB>page_id<TAB>title`。`level 1` = **常時除外**（【記載】明確に性的な記事のみ）、`level 2` = **セーフモードで追加除外**。現在の件数【実測】: 全体 15,817 行（level 1 が 7,264、level 2 が 8,553）。
- 除外の効く場所（コミット本文）: カップ（ゴール）、ランダムな記事、最短経路、コース指定の対象。セーフモードは、設定画面から**確認ダイアログ付き**で切り替える。
- 起動時に一度だけ読み込み、読み込み後は変更しない（非同期ロードや経路探索のスレッドから安全に参照するため。ヘッダーのコメント）。
- リストの作り方: `docs/content-filter/build_filter_lists.py`（日本語版 Wikipedia のカテゴリをたどり、リダイレクトを展開）。常時除外は「性行為そのものの記事と、ポルノ産業の記事だけに絞る（最小限）」と書かれ、カテゴリごとの深さを指定する。上位カテゴリを深くたどると、ピンク映画に出演した俳優や暗殺に関わった歴史上の人物など無関係な記事が大量に混ざる、というスクリプト内の注意書きがある。誤判定はカテゴリ単位で除外に、個別の記事は許可リスト（`ALLOW_TITLES`）に追加する。
- `b4e64a9`（11-07）: 記事フィルターを最新の Wikipedia で作り直し。常時除外の記事はリンクグラフに入っていないため、その転送名を API で取る。【記載】抜けていた約 1,900 件が戻る。
- デイリーチャレンジは、**セーフモード OFF の記録だけ**ランキングへ送る（11-12 `b80042f`）。
- 経路探索への反映: 概要文書 2.2 の逆 BFS でセーフモードの除外を反映。

### 6.5 商標の確認（`ae68b9b`、11-04）

【実測】`docs/steam/wikimedia-trademark-inquiry.md`（37 行）。宛先 `trademarks@wikimedia.org` 向けの**下書き**。確認したい要素: (1) ゲーム名「WikiGOLF」、(2) パズルピース模様の自作ゴルフボール（Wikipedia のロゴに似すぎていないか）、(3) 百科事典記事風のタイトル画面パネル、(4) 帰属表示・「Wikipedia へ」リンク・ストア説明文での "Wikipedia" の語の使用。質問は 3 つ（ライセンスが要るか、要るなら申請方法と推奨変更、「独立したゲームで Wikimedia 財団とは提携・承認していません」の表示で足りるか）。下書きの宛名や連絡先は `[ ]` が埋まっていない。

**送信したか・返信があったかは git からは分からない（未確認）**。代わりに、`docs/steam/store-page.md` には、独立したゲームで提携・承認を受けていないこと、記事本文は CC BY-SA 4.0 で改変して利用していることが、日英で書かれている（11-07 `8d89575`）。

### 6.6 CREDITS.md の変遷

【実測】コミット履歴: `f16069d`（09-10、`licenses/` を作る）→ `d397881`（11-04、フォントと効果音のライセンス表記と `CREDITS.md` を追加）→ `0c34a15`（11-04）→ `5297dbf`（11-04、地球儀パズルモデルのクレジットを追記）→ `3366763` / `d9865d7`（11-07、zstd のライセンス `licenses/zstd-LICENSE` を追加）→ `1e0c59d`（11-07、「自作（開発者本人）」の節を外し、HUD 画像の一覧を今の素材に合わせる）→ `a4c7883`（12-20、「生成AIの使用」の節 9 行を削除）。

現在の `CREDITS.md` は「第三者素材」（Wikipedia 記事データ・タイトル画面の写真・OtoLogic と効果音ラボの音・Kenney・フォント 3 種）と「ライブラリ」（Assimp、zstd、litehtml/gumbo、stb_image_write、Dear ImGui）の 2 つの表で、`licenses/` に全文を置く。`licenses/` は 9 ファイル（Barlow Condensed・Kiwi Maru・Share Tech Mono の OFL、Kenney、assimp、zstd、Wikipedia、効果音、タイトル写真）。

注意: 「生成AIの使用」の節は 12-20 に削除されたので、**現在の CREDITS.md には生成 AI の使用に関する記載が無い**。ポートフォリオで AI の使用をどう書くかは、この文書では判断しない（事実関係は本人の確認事項。使用していない素材について「使用した」と書かないこと、使用した素材を隠さないことの両方に注意）。

### 6.7 そのほかのコンテンツ関連

- 11-06 `3efa945` 右上の記事表示と操作案内を日本語に、帰属表示を共通の定数にまとめる。
- 11-08 `1e9e346` `e61744b` タイトル左下のフィードバックボタン（Google フォームを既定のブラウザで開く。体験版・製品版の両方）。【記載】下部バーで他のボタンにまぎれていたので、金色の枠付きに。
- 11-07 `8d89575` Steam ストアページの下書き、カプセル画像、スクリーンショット。11-13 `7708347` 紹介動画（67.9 秒・1920×1080・約 115MB、Git LFS）。12-20 `9c9bba4` プロモ素材一式。

---

## 7. ゲームデザイン機能の導入表

導入日は初出のコミット日（作者日付）。強化や作り直しは別行にした。

| 機能 | 導入日（コミット） | 要点 |
|---|---|---|
| 画質プリセット・GPU 選択 | 09-02 `3956187` | Auto/Low/Medium/High/ExHigh/Ultra/Custom。検出した VRAM からの自動推定。11-07 `4ef751d` で「VRAM 16GB 以上なら AUTO で ULTRA」 |
| 着弾点プレビュー | 09-03 `b934d0d` | 予測線とキャリー距離表を、同じ物理更新関数で共通化。マップビューで着弾予測（中心とばらつき範囲の円） |
| 予測表示の作り直し | 11-13 `a11dece` | `ShotGuidePath` が実ショットと同じ刻みで静止まで進め、外周壁・障害物では実物理と同じ当たり判定で跳ね返す。一点の印をやめ、**判定の規則（Nice のぶれ）から求めた「止まりそうな範囲」**（`ShotGuideZone`）を地面に沿って表示。描画部品は互いを知らず `ShotGuideController` の 1 行で足し外し。テスト `test_shot_guide_path` |
| 着地後の早送り | 09-09 `4b9bc68` → 11-12 `be6b7cc` | 初版: 着地から 10 秒で 1.5 倍、15 秒で 2.0 倍（`BallFastForwardTimer` と `Indicator`）。11-12 に **4 倍・8 倍**まで拡張 |
| エイムピン（中クリック照準） | 09-10 `ee26ef3` | 設置距離に最も近いクラブを自動選択、視線をピンへ。3D 旗とミニマップのマーカー。インパクトの「パーフェクト」中心をパワー確定位置に連動。09-12 `023b77a` で高低差を考慮（`AimPinSolver`）、09-14 `5d47633` でゲージ表示と連動 |
| グリーン傾斜オーバーレイ | 09-10 `0068043` | パター保持時に、勾配の大きさで青→赤、下る方向へ流れるシェブロン。09-12 に加算ブレンドと円形フェード（半径 9m→13m） |
| 実績 | 09-11 `62a33d9` | `AchievementManager`／`Store`／`EventBus` の独立システム。既存ロジックは EventBus へイベントを送るだけ。現在 **22 個**（`Progress`・`Skill`・`Hazard`・`Daily`・`Online`・`Exploration` の 6 カテゴリ）。保存データは数値 ID で持つため、新しい実績は必ず `Count` の直前に足すと明記 |
| デイリーチャレンジ・ランキング | 09-11 `62a33d9`（PlayFab） | 日付を seed（`year*10000+month*100+day`）に。11-12 `b80042f` でスタート記事を seed から決める（ゴールまで 3〜5 手、被リンク 100〜5000）、風を「日付 seed と記事名」から決める（同じ日の同じ記事なら同じ風）、時間は打てる状態の間だけ数える、ランキングに送るのは**その日の 1 回目・セーフモード OFF** の記録だけ |
| ロボットゴルファー（骨格アニメ） | 09-11 `2bb5967` | クラブモデルを、アニメーション付きのロボットゴルファーに置き換え。`SkeletalModel`（528 行）を新設 |
| コース紹介演出 | 09-10 `6b26d16`、09-14 `87f60a3`、09-15 `d136f8a` | 注目ホール案内、スプライン補間のカメラ（地形貫通防止）、スタート・ゴール紹介（のちに削除）。11-06 `1ad8a1f` で「紙が倒れる」演出 |
| ティーピン固定 | 09-13 `2c6520a` | 最初のショットまでボールをティーピンの上に固定。タイトル画面と同じ意匠 |
| ミニマップ・マップビュー | 09-10、09-14 `c3014eb` | 旗フィルター、逆投影、地形マテリアル描画、ツールチップ、`M` キーで開閉（09-12） |
| カップの 3D 化と精密接触 | 09-14 `652a10f` `98ee198` `ecbeab9` | 3D メッシュ、シェーダーくり抜き、`GolfCupPhysics.h`、リンクホールの間引きを撤廃（全リンクにホール）。カップ接近のスロー演出 |
| 打撃ゲージ（ヤード定規） | 11-04 `4260908` | 確定した距離の線を残して先端に判定帯を出し、2 段階の入力を 1 本の定規で見せる。曲がりの基準も修正（`5dad54e`） |
| チュートリアル | 09-12 `26c6f52`（接続確認）、11-10 `f7598d0`（再設計） | 案内パネルを Wikipedia の目次の形に（［隠す］で縮められる）、地形・旗の説明中は操作を止めイベントカメラで映す、初めての 1 打は判定が出るまで見せる、違う旗に入ったとき理由を案内 |
| 体験版 | 11-04 `d397881` | チュートリアルと 1 プレイ（→ 5.7） |
| フィードバック導線 | 11-08 `1e9e346` | Google フォームを開くボタン |
| スコア設計 | 11-12 `b80042f` | **通算打数**（記事を移っても戻らない）、**ラウンドパー**（開始時に 1 回決める。最短経路でプレイする記事のコース長 ÷（ドライバー飛距離×0.8）、下限は記事数）、評価名をパーとの差に合わせたゴルフの呼び名に、実績「最短経路」を開始時の最短リンク数と比べる形に |
| クラブ構成 6 本 | 11-12 `fde5d94` `e8d8007` | AW・LW を削除し、DR/FW/IR/PW/SW/PT の 6 本に。名前から番手の番号を外す（ウッドとアイアンは 1 本ずつなので「5 番」「7 番」は区別に使われていない）。PW・SW の数値も同じコミットで整理 |
| ノーヒントモード・経路案内 | 11-12 `e75846c` | ノーヒント（「鬼モード」）と記事ごとの経路案内。デイリーは設定に関係なく常にヒントあり（`b816d3f`） |
| リザルトの経路比較 | 11-12 `bf3694f` | 実経路と最短経路を比べる `ResultRouteScene`（270 行） |
| 「戻る」の罰打 | 11-12 `b816d3f` | 前のページへ戻ると通算に 1 打罰。ゴールへ届くリンクが無い記事と、経路評価が終わっていない記事からは無償。ポーズ画面に罰打の有無を出す |
| ショット判定のバランス | 11-12 `b816d3f` | Special の飛距離倍率 1.1→1.0（ピンを越えない）、Nice を距離×0.95・約 2.9°に軽く、Special の判定幅 ±0.015→±0.02、パワー 100% なら判定中心も 100%。【記載】Great はわずかに曲がり、Special だけ完全にまっすぐ |
| 3D 記事ページ・タイトル演出 | 12-10 `5f82360` ほか | 2D の記事 UI を廃止し 3D の記事ページ・布物理・モーフィング・5 幕のカメラ（描画表現は別担当） |

---

## 8. 語れる要点（ポートフォリオ向け）

数字つきで言えること（全て【実測】か【記載】で、出どころは上の章）:

1. **「コードの形を変える日」を意図して作った。**09-08 は 1 日で、巨大ファイルの分割（最大 2,374 行 → 796 行、1,700 行超が 5 本 → 0 本）、ECS の Entity ID の拡張（65,536 → 262,144 スロット、世代の取り扱いと上限超過の失敗を明示）、新機能（HTML コース）の統合まで進めた。
2. **規則を型で強制する設計へ移った。**12-20 の約 3 時間で、システムは「`GameContext` を受け取らず、触るものだけを引数に書く」と決め、`EntitiesWith`（`const` で読み取り専用）・`Events<T>`・`RunSystem` で実現した。`GameContext` に触れるファイルは 242 → 109、出現回数は 1,444 → 688。正しくない使い方（一覧に無い部品を `Get`、`EntitiesWith` を参照渡し）は **`static_assert` でコンパイルエラー**になる。
3. **同じ規則で時間・終了・遷移も締めた。**`FrameTime`（読み取り専用）、`RequestQuit`、`SceneSwitch`（要求を積むだけ。旧実装は 1 スロットで、同じフレームの 2 つ目の要求が 1 つ目を上書きする作りだった）。
4. **挙動を変えない変更を、出力で証明した。**バイトコード一致（シェーダー）、ビット単位一致（山並み生成）、ピクセル一致（PNG 展開）、出力ハッシュ一致（地形生成）。高速化では、ハッシュ不一致のときに従来の経路へ戻るフェイルセーフを製品側に持たせた（シェーダーの `.cso`）。
5. **レビューで実害のあるバグを見つけた。**シェーダー名のキャッシュ衝突で `UnlitPS` が一度も使われていなかった（11-20）。物理と予測の定数の二重管理も同じレビューで見つけ、一元化し、動作変更が 1 点あることを本文に明記した。
6. **リファクタ中に既存の不具合が見つかり、直した。**OB で止まったとき地形の着地音まで鳴る不具合は、分割前から潜んでいたものだと本文に書いて修正した（12-01）。
7. **死コードを確認して消した。**約 1,800 行（ECS の Pipeline、ピンボール、未使用 HUD パネル 3 つなど）を 8 分で削除し、設計書の記述も実態に合わせた。
8. **テストは 13 → 97 本。**9 月の 3 日間（09-08〜09-10）で 44 本。純粋な規則を GPU なしでテストできるよう切り出す作りで、GPU が要るものは WARP（ソフトウェアラスタライザ）で動かす。粒子の描画は「画素を読み戻して四角い縁が無いことを検査する」。テストの総行数は 1,129 → 9,682 行。
9. **自分用のツールを作って、他の改善の土台にした。**ImGui デバッグオーバーレイ（70 ファイル・12 タブ。製品ビルドには**ソースごと含めない**）、環境変数で起動から自動ショット・自動終了まで進めて測る `tools/bench`（画質プリセットを自動で切り替えて元に戻す）、タイトル演出を固定刻みで自動撮影するキャプチャ基盤。
10. **配布を意識した堅牢性。**起動失敗のダイアログ（素材不足・GPU 非対応を案内）、個人情報を伏せた診断ログ（ユーザー名・PC 名・パスを置き換え。最初の警告までファイルを作らない）、Per-Monitor V2 の高 DPI、フォーカス喪失・ウィンドウ外のマウス解放・`ShowCursor` カウンタのずれ、フレーム時間の上限 0.1 秒（デイリーの計測だけ実時間）、体験版でランキングと実績をリンク段階で外す。
11. **法とコンテンツへの配慮。**画像は CC0/パブリックドメインだけ（ライセンス不明は非表示）、CC BY-SA 4.0 の帰属を 4 画面に表示、Wikimedia のロボットポリシーに沿った間隔制限と 429/503 の再試行（毎分 200 件以下）、15,817 件の記事フィルターと確認ダイアログ付きのセーフモード、商標確認の下書き。
12. **ビルド時間を半分にした。**500 秒 → 253 秒（約 49%）。PCH 共有・`/MP`・重複ソースの共通化。

正直に書いておくこと:

- 09-08 の責務分割は、**行数は増えている**（+8.7%）。「小さくした」のではなく「読む単位を小さくした」と書くのが正確。
- 11-07 の「削除 286,925 行」の大半は SQLite の取り込み（約 27 万行）で、自前のコード削減ではない。
- 12-20 の 36 コミットは**コードの総量がほぼ変わらない**（src の差し引きで +53 行）。価値は、触れる範囲を型で絞ったこと。
- 09-15 のように、コミット時刻は作業時刻ではなく、まとめてコミットした日が多い。「1 日に 88 コミット」を作業量の指標にしてはいけない。
- 10-02 のリリース workflow は 6 コミットを作って**削除した**（使い捨て）。成功させた実績は git からは分からない。
- `StartGoalIntroductionPanel`（約 800 行）や `AimDistancePanel` は、追加から約 50〜100 日で削除された。作ったものを後で捨てた例として書ける。

### 未確認・疑わしい点

- Entity ID を 18/14 にした理由、65,536 に届く具体的な場面。
- 09-16〜11-03 のコミットが少ない理由（49 日間で 9 件）。
- 商標確認の下書きを送ったか、返信があったか。リリース workflow の公開が実際に成功したか。
- `ad5b860`（花火が描かれない問題）が 11-20 の `UnlitPS` 修正の影響だったかは、本文からは断定できない。
- 3.4 の比較（バイトコード・ハッシュなど）は、コミット本文の記載のみ。比較用のスクリプトや値はリポジトリに無い。
- 現在のテストが全件通るかは未実行。
- `build_all.ps1` はコメントで言及されているがリポジトリに無い。
- 09-10 の 32 コミットの時刻が示すとおり、デバッグツールは別ブランチで作られ 09-10 に取り込まれた。実際の作業日は 09-10 より前の可能性がある（作者日付しか見ていない）。
- 公開前に本人が判断する点: `CREDITS.md` の「生成AIの使用」節が 12-20 に削除されている事実（6.6）と、9〜12 月のコミットのうち 117 件に `Co-Authored-By: Claude …` のトレーラーがある事実（【実測】）をポートフォリオにどう書くか。この文書は書き方を決めていない。
