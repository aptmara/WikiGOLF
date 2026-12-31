# 01. リンクDB・最短経路探索の全史（SQLite 2.6GB → 独自形式 119.8MB）

調査日: 2026-12-21 / 対象: master（623 コミット）のうち、記事間リンクの保持と「ゴールまで最短何手か」の計算に関わるすべて。
読んだもの: `git show` / `git log -S` による各コミットの差分、`3366763^` 時点の旧コード、`tools/linkgraph/*`、`src/game/systems/WikiLinkGraph.{h,cpp}`、
`WikiShortestPath*.{h,cpp}`、`src/game/scenes/AsyncPathEvaluator.*`、`test_wiki_link_graph.cpp`、同梱の実データ `Assets/data/jawiki.linkgraph`。

概要文書 `docs/portfolio-improvement-history.md` の 2.2 節（SQLite → リンクグラフ）を深掘りしたもの。
**概要文書の記述との違い**は末尾の「12. 概要文書への訂正」にまとめた。

## 0. 数値の印

| 印 | 意味 |
|---|---|
| 【実測】 | git / LFS pointer / 実コード / 同梱の実データを、この調査で直接測った値 |
| 【記載】 | コミット本文・README・コード中コメントに書かれていた値（当時の著者の計測） |
| 【計算】 | 【実測】【記載】どうしから計算した値 |
| 【概算】 | 前提つきの見積もり |
| 記録なし / 未確認 | どこにも数値が無い、またはコードだけでは確認できなかった |

【実測】のうち「この PC」とあるものは、AMD Ryzen 9 7945HX（16 コア・32 スレッド）/ RAM 約 31.7GB / Windows 11 での測定。
ゲーム本体ではなく、`WikiLinkGraph.cpp` を g++（MinGW-w64 16.2, `-O2`, zstd は C 実装のみ・asm 無効）で単体ビルドした小さなベンチ
（作業用のスクラッチに置いたもので、リポジトリには入れていない）で測った。ファイルは OS のキャッシュに載った状態。
MSVC のゲーム本体の値と完全には一致しない。

単位は MB = 10^6 バイト、MiB = 2^20 バイト。

---

## 1. 背景と問題

### 1.1 ゲームがリンクグラフに聞きたいこと

WikiGOLF は「スタート記事からゴール記事へ、リンク（ホール）をたどってゴルフする」ゲーム。リンクグラフに対する問いは次の 5 種類に増えていった。

| 問い | 使う場所 | 初出 |
|---|---|---|
| 現在の記事 → ゴールの最短手数（Par の元） | `LoadingScene` / `WikiPageLoader` の Par 計算 | 初期コミット `8b51a8a` から |
| 記事内の**全リンク**それぞれ → ゴールの手数（ホールの旗の色・ミニマップの色） | `WikiPageLoader` の経路評価（`hopsToTarget`） | `9d46800`（06-08）で代表リンクのみ、のち全リンク |
| ゴールにする人気記事の抽選 | `FetchPopularPageTitle` | 初期コミットから |
| 最短経路そのもの（リザルトの「実経路と最短経路の比較」、記事ごとの経路案内） | `FindShortestPath` → `next[]` をたどる | `bf3694f` / `e75846c`（11-12） |
| デイリーのスタート記事（「ゴールまで 3〜5 手・被リンク 100〜5000」を満たす記事をシードで抽選） | `FetchDailyStartPage` | `b80042f`（11-12） |

タイトルの引き方（転送ページ・括弧・大文字小文字）も問いの一部で、これは 2 回作り直されている（`0339948` → `5fdcbe6` → リンクグラフ）。

### 1.2 データの規模（現行ファイルから【実測】）

日本語版 Wikipedia のダンプ `jawiki-20261101`（`meta` の `source`）から作ったグラフ。

| 項目 | 値 | 出どころ |
|---|---|---|
| 記事数 | 1,520,523 | 【実測】`meta` / `wiki_ids` の長さ |
| リンク数（重複・自己リンク除去後） | 141,382,030 | 【実測】`meta`、全記事の入次数の合計とも一致 |
| タイトル数（転送ページ名を含む） | 2,472,855（うち転送ページ名 952,332） | 【実測】`meta`、【計算】差 |
| 入リンクが 0 本の記事 | 49,919 | 【実測】 |
| 入次数の中央値 / 上位10% / 上位1% | 18 / 196 / 876 | 【実測】 |
| 入次数 5,000 以上 / 10,000 以上 | 1,576 / 672 | 【実測】`popular` の件数と一致 |
| 入次数の最大 | 日本 417,173、ISBN 229,077、英語 186,081、地理座標系 175,062、アメリカ合衆国 167,402 | 【実測】 |

「日本」には全記事の 27.4%（417,173 / 1,520,523）がリンクしている。この**ハブ記事がゴールになる**ことが、後述の双方向 BFS（`7e0d3dd`）の動機。

### 1.3 旧方式（SDOW 形式の SQLite）の構造

**出どころ**: 初期コミット `8b51a8a`（2026-01-09）の `WikiShortestPath.cpp`。名前の SDOW は Six Degrees of Wikipedia。
DB 本体 `jawiki_sdow.sqlite` は初期は `.gitignore`（`*.sqlite`）でリポジトリに入っていない。**DB を作った道具は git に無い**（`tools/` が `.gitignore` 対象だった。旧版 `.Agents/README.md` に「dbbuildスクリプト」の記述のみ。未確認）。

コードから読めるスキーマ:

```
pages(id INTEGER PK, title TEXT, is_redirect INTEGER)      -- idx_pages_title あり（0c871cb の本文）
links(id PK, outgoing_links TEXT, incoming_links TEXT,      -- 記事ID を '|' 区切りで連結した文字列
      outgoing_links_count INT, incoming_links_count INT)
redirects(source_id PK, target_id)                          -- 5fdcbe6 で「あれば使う」扱い。実 DB にあったかは未確認
```

つまり 1 記事 1 行で、リンク先 ID の列を**十進数の文字列**で持つ。入リンクと出リンクの**両方向を二重に**持つ（逆向き BFS と順向き BFS の両方に使うため）。

旧コードの主なクエリ（`8b51a8a` → `fc42a84` → `3366763^`）:

| 目的 | SQL | 備考 |
|---|---|---|
| タイトル → ID | `SELECT id FROM pages WHERE title = ? COLLATE NOCASE` | `COLLATE NOCASE` は索引が効かず全件走査（`5fdcbe6` の本文と `WikiTitleLookup.h` の説明）【記載】 |
| 人気記事（起動時に1回） | `SELECT p.id FROM pages p INNER JOIN links l ON p.id = l.id WHERE l.incoming_links_count >= 10000 AND p.is_redirect = 0 ORDER BY l.incoming_links_count DESC LIMIT 2000` | `Initialize` の中で同期実行 |
| リンク取得 | `SELECT id, incoming_links FROM links WHERE id IN (?,?,…512個)` | `kLinkChunkSize = 512`。コメントに「ベンチでは 512〜1024 で差がほぼ無かった」（数値は記録なし） |
| 方向選び（初版のみ） | `SELECT SUM(outgoing_links_count) FROM links WHERE id IN (…)` | ID を文字列として SQL に直書き。`fc42a84` で廃止 |

SQLite 本体は 3.45.0 のアマルガメーション（`src/thirdparty/sqlite3/sqlite3.c` 255,636 行）をそのままコンパイルして同梱していた【実測】。
接続は `SQLITE_OPEN_READONLY` で開くだけで、`PRAGMA` やキャッシュ設定の呼び出しは**コード中に無い**（`git grep` で確認）。
→ ページキャッシュは既定の約 2MB（`SQLITE_DEFAULT_CACHE_SIZE -2000`）、mmap は既定で無効（`SQLITE_DEFAULT_MMAP_SIZE 0`）。2.6GB の DB に対して行単位のランダムアクセスをしていた。

### 1.4 旧方式で「どこで待たされたか」

| 待ち | 場所 | 解消したコミット |
|---|---|---|
| ① 描画スレッドで 1 リンクずつ `FindShortestPath`（1 回が長いと予算 24ms を守れない） | `WikiPageLoader::StepBuildPage` の `EvaluateHolePaths` | `06452d2`（予算つき・32 件に間引き）→ `e68dbb7`（非同期） |
| ② ロード画面のフェード完了時に `m_loadTask.get()` でブロック | `LoadingScene::UpdateFade` | `38514d0`（06-17） |
| ③ 新しいページ構築の開始時に `m_pathEvaluationTask.wait()` | `WikiPageLoader::BeginBuildPage`（`e68dbb7` で追加） | `bb04b2c`（退役キュー `RetireActivePathEvaluationTask`）|
| ④ リンクのタイトル 1 件ずつの全件走査 | `FetchPageId` ×リンク数 | `b5759cb`（512 件ずつの IN 句）→ `5fdcbe6`（NOCASE をやめる）→ 表引き |
| ⑤ ハブ記事をゴールにした片方向 BFS の辺の数 | `ComputeDistancesToTarget` | `7e0d3dd`（双方向化）→ 表引き |
| ⑥ 全スレッドが 1 本の再帰ミューテックスで直列化 | `g_sqliteMutex`（`e68dbb7` で追加）。非同期タスクのクエリ中、メインスレッドの SQLite 利用も待たされる | リンクグラフ化で消滅 |
| ⑦ 非同期タスクごとに DB を開き直す | `AsyncPathEvaluator::Start` → `Initialize(..., false)` | リンクグラフは `WikiLinkGraph::Shared` で共有 |

「どれだけ待たされたか」の秒数は、**旧 DB 版のロード・検索時間はどこにも記録されていない**（記録なし）。
残っているのは「90%台で止まる」（`e68dbb7` の件名）、「数十秒かかることがある」「数百万〜億単位のエッジ」（`7e0d3dd` のコメント）といった記述だけ。
その代わり 8 節に、**現行グラフの入次数から片方向 BFS が読む辺の数を計算**した【計算】値を置いた。

---

## 2. 時系列

### 2.1 初期: SDOW の移植（2026-01-09 `8b51a8a`、01-26 `fc42a84`）

- **何をしたか**: `WikiShortestPath` = SQLite を開いて、SDOW と同じ**単一ペアの双方向 BFS**（`FindShortestPath(source, target)`）を C++ で移植。
  【重要】この時点で既に双方向 BFS はあった。`7e0d3dd` の「双方向 BFS 化」は別物（2.8 節）。
- `8b51a8a` の実装: フロンティアを `unordered_map<int, vector<int>>` で持ち、各段で `SUM(outgoing_links_count)`/`SUM(incoming_links_count)` の SQL を 2 本投げて**辺の総数が少ない側**を広げる。
  リンクは 1 ページずつ `SELECT outgoing_links FROM links WHERE id = ?`（準備→実行→破棄を 1 ページごと）。経路は親の配列を全部持って再帰で全最短路を復元。
- `fc42a84`（件名は自動生成の「WikiComponents.h 等の変更を反映」、中身は +1,570 / −754 行のうち経路探索が 264 行）:
  - 1 ページ 1 クエリ → **IN 句 512 件ずつ**（`FetchLinks`）に。
  - 方向選びを SQL の SUM から「フロンティアの要素数が小さい側」（`frontierForward.size() <= frontierBackward.size()`）に。**クエリ 2 本/段を削減**。
  - 全最短路の復元（`ReconstructPaths`）をやめ、`NodeInfo{parent, depth}` で 1 本だけ復元（`BuildPath`）。
  - 開始記事が見つからない場合のエラー処理を追加。
- 数値: **記録なし**（ベンチしたというコメントのみ）。
- 検証: テストなし（この時点で経路探索のテストは存在しない。後述 9 節）。

### 2.2 経路評価をロードに載せる（06-07〜06-18）

リンクごとの「ゴールまでの手数」をホールの旗の色にする機能。ここから**ロード中に重い DB 検索が走る**ようになり、06-12 の 1 日だけで 5 回作り直している。

| 日付・時刻 | コミット | 方式 | 何が起きたか |
|---|---|---|---|
| 06-08 | `9d46800` | 記事内リンクのうち**代表 32 件**（`kMaxPlayableHoleSeeds = 32`、ホール間隔 4m 以上）だけ `FindShortestPath` で評価。結果は `m_pathHopCache`（キー: `リンク先\x1f目標ID`）。1 フレーム 1 件 | それ以前（06-07 まで）は 1 リンクずつ同期評価。32 件に絞ったのは「代表的なリンクのみを評価するように最適化」（本文）【記載】 |
| 06-12 15:50 | `18df7da` | **一括評価**（`ComputeDistancesToTarget` を新設）。全リンクのタイトルを集め、**ゴールから 1 回だけ逆向き BFS**（`incoming_links`、深さ上限 6）して、見つかった順に距離を確定。32 件の間引きを撤廃 | 発想の転換（N 回の双方向 BFS → 1 回の逆向き BFS）はこの時点で入っている。ただし**メインスレッドの 1 ステップで同期実行** |
| 15:56 | `84bc181` | ユーザー指定コースでもゴールの page_id を解決（`ResolvePageId`） | 経路評価が動くための前提 |
| 16:22 | `06452d2` | 一括評価を**取り消し**。32 件の代表選び（`SelectPathEvaluationCandidates`）に戻し、予算（`m_buildDeadline`）が残る間だけ 1 件ずつ評価。1 件が 100ms を超えたら `LOG_WARN` | 件名「経路評価のロード停止を防止」。同期の一括評価がロードを止めた、と読める（本文なし） |
| 16:35 | `e68dbb7` | **非同期化**。`std::async` のタスクが自前の `WikiShortestPath`（= 別の SQLite 接続）を開いて全候補を 1 件ずつ `FindShortestPath`。32 件の間引きを再び撤廃。`g_sqliteMutex`（グローバルな再帰ミューテックス）と `cachePopularPages=false` の引数を追加 | 件名「90%台の停止を抑制」。DB の接続は複数だが、ミューテックスで SQL は直列化される |
| 16:54 | `e9862f2` | タスクの中身を `ComputeDistancesToTarget` による**一括逆探索**に戻す（重複タイトルは `unordered_set` で除去、深さ 6） | 非同期 + 一括、の組み合わせがここで完成。以後 SQLite 時代の基本形になる |

コード上の要点（`18df7da` の `ComputeDistancesToTarget`、1 方向版）:

```cpp
std::vector<int> frontier = {targetId};            // ゴールだけから始める
for (int depth = 1; depth <= maxDepth && !frontier.empty() && !unresolvedPageIds.empty(); ++depth) {
  FetchLinks(m_db, frontier, "incoming_links", linkMap);   // frontier の入リンクを 512 件ずつ SELECT
  for (int pageId : frontier)
    for (int incomingId : linkMap[pageId])
      if (visited.insert(incomingId).second) {            // 初めて見た → 距離 = depth
        if (自分のリンク先タイトルに該当) distances[title] = depth;
        next.push_back(incomingId);
      }
  frontier = std::move(next);
}
```

数値: **記録なし**。このコミット群のどれにも秒数がない。

### 2.3 計測を入れ、深さを分割する（06-16〜06-18）

| 日付 | コミット | 変更の中身 | 数値 |
|---|---|---|---|
| 06-16 | `bb04b2c` | `FetchLinks` にチャンクごとの計測（準備・実行+解析の ms、行数、リンク数、バイト数）をログ出力。深さ 1 段ごとのログ（frontier・incomingEdges・visited・fetch ms）。`maxDepth` の既定を **6 → 4**。進捗を atomic で返す（ロード画面のバー用）。`RetireActivePathEvaluationTask`（実行中のタスクを待たず「退役」キューへ移す）を追加 | 計測の**仕組み**を作っただけ。値はコミットに無い |
| 06-17 | `38514d0` | ロード画面のフェード完了時、`m_loadTask.get()` を直接呼んでいたのをやめ、`OnUpdate` で `wait_for(0ms)` を見て結果を `m_loadedData` に取り出してから遷移 | 描画スレッドのブロック解消（秒数は記録なし） |
| 06-17 | `b2ae29d` | 経路評価を**2 段階**に分割。ロード中は `kLoadPathEvaluationMaxDepth = 2`（2 ホップ以内の記事だけ先に確定させてホールを作る）、ホール生成後に `kPathEvaluationMaxDepth = 4` で再実行（`StartAsyncPathEvaluation(targetPageId, maxDepth)`） | 記録なし |
| 06-17 | `55fc731` | `ComputeDistancesToTarget` に `onResolved(title, hops)` コールバックを追加。距離が確定するたびに部分結果をキューに積み、メインスレッドが順次ホールの色に反映（`TryConsumePathEvaluation`）。`linkTarget → 候補` の索引（`candidatesByTarget`）で、部分結果の生成時に全候補を走査しない | 記録なし |
| 06-17 | `b5759cb` | **タイトル → ID を 512 件ずつの IN 句に**（`FetchPageIdsBatch`、`title COLLATE NOCASE IN (…)`）。進捗をチャンクごとに更新。`EvaluateHolePaths` で future が先に別経路で消費された場合に永遠に待つバグを修正（`alreadyConsumed`） | コメントに「1 件ずつ呼ぶより大幅に高速」【記載】（数値なし） |
| 06-18 | `abd99c6` | 進捗の単位を「深さ 1 段 = 100 単位」に細分化（`kPathEvaluationDepthProgressUnits`）、ロードバーの割当を 0.88〜0.96 に拡大 | UI の滑らかさ（待ち時間そのものは不変） |

ここの設計意図（`b5759cb` のコメントとコードの対応）:

- **タイトル解決が隠れたボトルネックだった可能性が高い**。`18df7da` 〜 `bb04b2c` の `ComputeDistancesToTarget` は、リンクごとに `FetchPageId`（`WHERE title = ? COLLATE NOCASE`）を呼んでいた。
  `COLLATE NOCASE` は `idx_pages_title` を使えない（`5fdcbe6` の説明）ので、**リンク数ぶんの全件走査**になる。
  `b5759cb` が 512 件ずつにまとめたのは走査の回数を 1/512 にする効果があるが、`NOCASE` のままなので 1 チャンクごとの全件走査は残った（`5fdcbe6` まで）。
  これは「コードとコミット本文から読める構造」であって、秒数は計測されていない（推測を含む）。
- 退役キュー（`m_retiredPathEvaluationTasks`）は、`std::async` の future のデストラクタがタスク完了までブロックする仕様への対処と読める（`ResetForNewLoad` が待たずにタスクを脇へ移す）。

### 2.4 配布の問題: 2GB 超の DB（07-09 `6ee5f1a`）

- **動機**: GitHub の 2GB 制限（本文「GitHubの2GB制限回避のため、2.2GBのデータベースファイルを分割管理化」）【記載】。
- **変更の中身**:
  - `.gitattributes` に `Assets/data/*.sqlite filter=lfs`、`.gitignore` に `!Assets/data/*.sqlite`。
  - DB を **1000MiB（1,048,576,000B）× 2 + 端数**の 3 ファイル（`jawiki_sdow-001_part1..3.sqlite`）に分割して LFS 管理に。
  - `CMakeLists.txt` に `add_custom_command`（`copy /b part1+part2+part3 jawiki_sdow-001.sqlite`）と `combine_db` ターゲットを追加。ビルドのたびに結合物を `Assets/data` に作り、出力フォルダへ `copy_if_different`。
  - `WikiShortestPath::Initialize` に「`jawiki_sdow.sqlite` を開く → `sqlite_master` に `pages` が無ければ `jawiki_sdow-001.sqlite` にフォールバック」を追加。
- **数値**【実測】（LFS pointer の `size`）:
  - 分割 3 ファイル: 1,048,576,000 + 1,048,576,000 + 260,976,640 = **2,358,128,640B**（= 2.20 GiB。本文の「2.2GB」は GiB）。
  - 配布物には分割ファイルを削除して**結合後の 1 本（約 2.36GB）**が出力フォルダに入る（`CMakeLists.txt` の POST_BUILD、`3366763^` で確認）。
- 代償: **クローン後の最初のビルドで 2GB 超の `copy /b` が走る**。この結合処理（約 30 行の CMake）は `3366763` で削除された。

### 2.5 中断（08-19 `4ba63d4`、09-01 `5ab1892`）

ウィンドウを閉じても、DB を触っているバックグラウンドのタスクが動き続けると終了処理と競合する。

| 日付 | コミット | 変更の中身 |
|---|---|---|
| 08-19 | `4ba63d4`（件名「現行のゲームプレイと描画改善を保存」、本文なし） | **プロセス全体の中断**: `static void WikiShortestPath::RequestCancelAll()`。`g_activeDbs`（開いている `sqlite3*` の一覧、`g_activeDbMutex` で保護）に対し `sqlite3_interrupt(db)` を呼ぶ。実行中の `sqlite3_step` が `SQLITE_INTERRUPT` で即座に返る。`FetchLinks` のチャンクループ、`FetchPageIdsBatch`、`ComputeDistancesToTarget` の深さループが `IsCancelRequested()` を見て抜ける。`DX_GAME.cpp` の終了シーケンスから呼ぶ |
| 09-01 | `5ab1892` | **タスク単位の中断**: `WikiPageLoader` が `std::shared_ptr<std::atomic<bool>> m_pathEvaluationCancel` を持ち、`StartAsyncPathEvaluation` で作ってタスクに渡す。`RetireActivePathEvaluationTask` / `CancelAsyncPathEvaluations`（`WikiGolfScene::OnExit` から）で `true` にする。`ComputeDistancesToTarget` / `FetchLinks` / `FetchPageIdsBatch` が `cancelRequested` ポインタを見る。辺のたどり中も **4096 辺ごと**（`(traversedEdges++ & 4095U) == 0U`）にフラグを確認 |

注意: 概要文書は「`5ab1892` でキャンセル」としているが、**最初のキャンセルは `4ba63d4`**（アプリ全体用）。`5ab1892` はその上にタスク単位を足したもの。

### 2.6 双方向 BFS とキャッシュ（09-06 `7e0d3dd`）

- **動機**（本文）: 「ターゲットがハブ記事（都道府県等）の場合に片方向 BFS が致命的に遅くなる」【記載】。コード中コメント: 「2〜3 ホップ目でグラフのほぼ全体（実測で数百万〜億単位のエッジ）に達してしまい、致命的に遅い」。
  この「実測」の原データは**記録なし**だが、8 節の計算（日本をゴールにして深さ 3 まで広げると約 1 億 4,100 万本の入リンクを読む）と桁が合う。
- **変更の中身**（`WikiShortestPath.cpp` +329 行）:
  1. `ComputeDistancesToTarget` を**複数起点 × 1 ゴールの双方向 BFS** にした。
     - backward 側: ゴールから `incoming_links`。`backwardDepth[page]` = ゴールまでの距離。
     - forward 側: 未解決の起点**全部**から `outgoing_links`。`forwardInfo[page] = {originSourceId, depth}`（そのノードへ**最初に**届いた起点とその距離）。
     - 毎段、`frontierForward.size() <= frontierBackward.size()` なら forward、そうでなければ backward の**小さい側だけ**を 1 段広げる。
     - 出会ったとき（forward で `backwardDepth` に当たる、または backward で `forwardInfo` に当たる）に `resolveSource(origin, forwardDepth + backwardDepth)` で距離を確定。
  2. **`BackwardBfsCache`**（ゴール単位のプロセス内キャッシュ）: `targetId`、`depthByPageId`（ゴールまでの距離が分かったノード）、`frontier`（次に広げるべき境界）を保持。**続きから再開**できる。ゴールが変わると破棄。
  3. **`ResolvedDistanceCache`**: `(リンク先 page_id → 確定距離)` を `targetId` ごとに保持。同じ記事へのリンクが別ページに出てきたら BFS なしで即答。
  4. `ClearProcessCaches()`（`WikiGolfScene::OnExit` から）。
  5. `std::mutex` の二重ロック（`resolveSource` が内部でキャッシュのミューテックスを取る）を避けるため、キャッシュヒットの収集とロック解放を先に済ませる、という注意がコメントに残っている。
- **キャッシュのキーと無効化**:
  | キャッシュ | キー | 無効化 |
  |---|---|---|
  | `BackwardBfsCache` | `targetId`（1 つだけ保持） | `targetId` が変わった時に作り直し／`ClearProcessCaches()` |
  | `ResolvedDistanceCache` | `targetId` | 同上 |
  | 書き戻し | `backwardDepth.size() > cache.depthByPageId.size()` かつ `cache.targetId == targetId` の時だけ | 別ホールの呼び出しがゴールを切り替えていたら書き戻さない |
  → **セーフモード（除外記事）の ON/OFF はキーに入っていない**。`a514f8a`（11-04）が設定画面の確定時に `ClearProcessCaches()` を明示呼びして対処していた（コメント「確定済みの距離は切り替え前の除外範囲で計算されているため使わない」）。
- 数値: **記録なし**（前後の秒数なし）。
- 検証: テストは追加されていない。
- 同コミットの別件（リンク抽出とフォントの修正、ホール間引きの撤廃）は本テーマ外。

**コードを読んで気づいた懸念（動作は未確認）**:
- 複数起点の forward 側は `forwardInfo.try_emplace` で**最初に届いた起点だけ**を記録する。起点 A と起点 B が同じ中継ノード X を通る場合、X は A のものになり、
  B の探索は X で止まる（`inserted == false` なので次のフロンティアに入らない）。B は別の道で出会わない限り**未解決または遠回りの距離**になりうる構造に読める。
  `verify_linkgraph.py` の旧 DB 比較は単一ペアの双方向 BFS（`old_hops`）を使っており、この複数起点版は検証対象になっていない。
- キャンセルでループを抜けた後も、`backwardDepth` の書き戻しは実行される。backward 側の探索途中で中断すると、`frontier` は前の段のまま `backwardDepth` だけ次の段まで進んだ状態がキャッシュに残る。
  ただし終了処理・シーン離脱時の中断が主で、`OnExit` で `ClearProcessCaches()` されるため実害は小さいと思われる。

### 2.7 DB の作り直し（09-06 `0c871cb`）

- **動機**: 本文に動機の記載なし（日付が 2026-08-01 のダンプへ更新）。件名「最短経路 DB を 2026-08-01 時点の jawiki ダンプから再生成」。
- **変更の中身**: `dumps.wikimedia.org/jawiki/20260801/` の page / linktarget / redirect / pagelinks から再構築。**pagelinks の新スキーマ**（リンク先を `linktarget` テーブル経由の間接参照にする）に対応。リダイレクト先を最終ページまで解決してから outgoing / incoming に反映。スキーマと `idx_pages_title` は既存 DB と同一。
- **数値**【実測】: 3 ファイルの LFS pointer 合計 1,048,576,000 + 1,048,576,000 + 503,136,256 = **2,600,288,256B**（2.42 GiB）。`6ee5f1a` の 2,358,128,640B より **+242,159,616B（+10.3%）**【計算】。
  3 ファイルとも oid が変わったので、LFS ストレージには**この更新だけで約 2.6GB が新規に積まれた**【計算】（それまでの約 2.36GB は履歴に残る）。
- 副作用の推測: この再生成後も `0339948`（08-03）の「末尾の `)` を削って検索」が残り、`5fdcbe6`（11-06）で「古い前提」として外された。
  どの時点の DB で `)` が削られていたかは**未確認**（`0339948` のコメントは「DB 内のタイトルは末尾の `)` が削除されているため」）。

### 2.8 コードの整理（09-08 `85105da`、11-04 `a514f8a`）

- `85105da`: `WikiShortestPath.cpp`（895 行減）を `WikiShortestPath` / `Distances` / `Search` / `Popular` / `Internals.h` に分割。`WikiPageLoader` から経路評価の部分を `AsyncPathEvaluator`（`Start` / `Cancel` / `ResetForNewLoad` / `TryConsumeCompleted` / `ConsumePartial` / `GetProgress`）に切り出し、`test_wiki_page_layout.cpp` で「ゴール ID が無いときに評価を即終了して進捗が 1.0 になる」ことを検証。
- `a514f8a`（記事フィルターとセーフモード）: `ParseLinks` の中で**リンク 1 本ごとに** `ContentFilter::IsPageIdBlocked(pageId)`（ハッシュ引き）を呼び、除外記事を BFS から外した。**SQLite 時代の辺のたどりに 1 辺 1 回のハッシュ検索が加わった**（数値なし）。
  → リンクグラフ版では「除外」を `blocked[記事]` の 1 バイト配列にして BFS 側で見る（5 節）。

### 2.9 タイトルの引き直し（11-06 `5fdcbe6`）

- **動機**（本文）: ①末尾の `)` を削る古い前提のせいで括弧付きタイトルが引けない、②`COLLATE NOCASE` が索引を使えない、③転送ページをそのまま探索すると距離が 1 多く出る。
- **変更の中身**: 新規 `WikiTitleLookup.h`（`TitleCandidates` / `LookupResolvedIds` / `ResolveTitles`）。
  - 完全一致で引く（索引が効く）。ただし**先頭 1 文字だけ**は ASCII 小文字なら大文字にした候補も同時に引く（Wikipedia は先頭 1 文字の大小を区別しないため）。
  - SQL は `SELECT p.title, COALESCE(r.target_id, p.id) FROM pages p LEFT JOIN redirects r ON r.source_id = p.id WHERE p.title IN (…)`。`redirects` テーブルがある DB では転送先の ID に置き換える（`HasRedirectsTable` で検出）。
  - `FetchPageIdsBatch` は 70 行ほど短くなり、`ResolveTitles`（中断・進捗コールバック付き）に委譲。
- **検証**: `test_wiki_title_lookup.cpp`（104 行、新規）。インメモリ SQLite に `EU_(欧州連合)` / `Tokyo`（転送）/ `TOKYO`（別記事）/ `Apple` などを入れ、
  括弧を落とした表記は別物、大文字小文字違いの別記事を拾わない、先頭 1 文字だけ大小を無視、転送は転送先 ID、転送表が無い DB でも動く、中断で空が返る、3 件ずつのチャンク分割が 3 回、を `assert` する。
- 数値: 記録なし（NOCASE をやめた効果の秒数なし）。
- 翌日の `3366763` で SQLite ごと消えるので、**このコードの寿命は 1 日**。ただし「転送ページ名でも本来の記事が引ける」「先頭 1 文字だけ大小無視」という**仕様**はリンクグラフ版に引き継がれた（`wiki_title_lookup::TitleCandidates` は現行コードでも使用）。

### 2.10 リンクグラフ置き換え（11-07 01:27 `3366763`）

- **動機**（本文と README）: 「ゲームが知りたいのは『ある記事からゴールまで最短何手か』だけ。ゴールから入リンクを逆向きにたどる BFS を 1 回すれば全記事の答えが出る」。
  SQLite の汎用性（出リンク・件数・転送の表・インデックス）を全部捨て、**入リンク一覧だけ**を持つ。
- **変更の規模**【実測】: 35 ファイル、+3,107 / −270,520 行。うち `sqlite3.c` −255,636、`sqlite3.h` −13,355。
  新規: `WikiLinkGraph.{h,cpp}` 153 + 591 行、`test_wiki_link_graph.cpp` 439 行、`tools/linkgraph/*`（`build_linkgraph.py` 528 行、`linkgraph_order.cpp` 574 行、`verify_linkgraph.py` 274 行、`lzms.py` 101 行、README 82 行）。
  経路探索のソース行数（`WikiShortestPath*.cpp/.h` の内部ヘッダ類 + `WikiTitleLookup.h` + `WikiLinkGraph.*` の合計）は **1,577 → 1,295 行**【実測】（新しい読み込み処理 744 行を含めての値）。
- **データ**: `Assets/data/jawiki.linkgraph` **126,520,833B**（LZMS 版）。旧 3 分割（2,600,288,256B）に対し **約 20.6 倍小さい**【計算】。分割・結合の CMake も削除。
- **ゲーム側の変更**:
  - `WikiLinkGraph::Load`: ファイル全体をメモリに読み → セクションを**フレーム単位で全コアに配って展開**（展開の仕事を大きい順に並べて `ParallelFor`）→ 索引（行の開始位置、タイトルのブロック位置、`page_id → 記事番号` のソート表）を作る。本文では「約 0.5 秒・約 250MB」。
  - `WikiShortestPath`: ゴールごとに**逆向き BFS を全コアで 1 回**（本文で約 0.08 秒）→ 全記事の手数表 `hops[]` と「次に進む記事」`next[]` を作る。以後 `FindShortestPath` / `ComputeDistancesToTarget` / デイリーの抽選は**表を引くだけ**。セーフモードの除外は BFS の `blocked[]` で反映。
  - `ComputeDistancesToTarget` の引数（進捗・`onResolved`・中断）は互換のまま残した。`AsyncPathEvaluator` は呼び出し側の変更がほぼ無い（DB のパスを `kDefaultGraphPath` にしただけ）。
  - `test_wiki_title_lookup.cpp`（104 行）を削除し、`test_wiki_link_graph.cpp`（439 行）に置き換え。
  - exe が約 1MB 小さくなる【記載】。
- **検証**: `verify_linkgraph.py --old-db`（旧 SQLite と最短手数を比較）で**40 組中 38 組一致、残り 2 組はどちらも Wikipedia 側のリンクの変化**【記載】（README）。詳細な組の記録は残っていない。
  また 1 つ前の `5fdcbe6` で転送ページの扱いを直しておいたことが、この比較の前提になっていると読める（転送ページを経由して距離が 1 多く出る問題を先に潰した）。

### 2.11 除外リストの生成の付け替え（11-07 01:27 `57e6b0d`）

`docs/content-filter/build_filter_lists.py` が旧 SQLite からタイトル辞書・人気記事を読んでいたのを、`verify_linkgraph.py` の `LinkGraph` / `decode_titles` で新しいリンクグラフから読むように変更（81 行）。
転送ページの `page_id` はグラフに無いため、転送ページ名の行は**転送先の page_id** で書く（ゲームは page_id では転送先を、タイトルでは転送ページ名を判定する）。

### 2.12 LZMS → zstd（11-07 07:35 `d9865d7`）

- **動機**: 本文の「126.5MB → 119.8MB、読み込みは約 0.38 秒 → 約 0.25 秒」【記載】。
- **方向転換**: `3366763` の README は、zstd を**不採用**の表に入れていた（「5% 小さいが、ゲームに外部ライブラリを足す必要がある」）。約 6 時間後にそれを覆した。
  外部ライブラリが要らない利点（Windows 標準の Compression API の LZMS）より、サイズ 5% と展開速度を取った判断。
- **変更の中身**:
  - `libs/zstd-1.5.7`（v1.5.7 の**展開部分だけ**。`common/*` と `decompress/*` の C、アセンブリ版は除外。SHA-256 を README に記録。BSD ライセンスは `licenses/zstd-LICENSE` として同梱、`CREDITS.md` にも記載）を取り込み、CMake に `wikigolf_zstd` 静的ライブラリ（`ZSTD_DISABLE_ASM`、`ZSTD_LEGACY_SUPPORT=0`）を追加。
  - `WikiLinkGraph.cpp` は `codec` を見て `ZSTD_decompress` / LZMS / 無圧縮を切り替え。**LZMS 形式の旧ファイルも読める**（後方互換）。
  - ツール側: `lzms.py` を `frames.py` に置き換え（Python 3.14 標準の `compression.zstd`、レベル 22）。タイトル辞書を 4MiB フレームから**1 フレーム**に変更（zstd は展開が速いので分割しないほうが 0.8MB 小さい）。
- **数値**: 展開は 0.38 秒 → 0.25 秒【記載】。この PC で現行ファイルを読むと 215〜233ms【実測】（5 節）。
- 【注意】このコミットに**データファイルの更新は含まれない**（`Assets/data/jawiki.linkgraph` の pointer は次のコミット `b4e64a9` で zstd 版に変わった）。コミット時刻は 07:35:41 と 07:35:42 で 1 秒差。
  `d9865d7` 単体でチェックアウトすると、zstd 対応コードと LZMS 版データの組み合わせになる（動作はする）。

### 2.13 フィルターの作り直しとグラフの再生成（11-07 07:35 `b4e64a9`）

- **動機**: 常時除外の記事（レベル 1）はリンクグラフに**入っていない**ので、その転送ページ名も無い。`build_filter_lists.py` が転送名を Wikipedia の API（`prop=redirects`, 50 ページずつ）で取るようにし、**抜けていた約 1,900 件が戻った**【記載】。
- **変更**: `content_filter.tsv` 12,225 行の差分（+6,163 / −6,111）、`jawiki.linkgraph` を zstd 版 **119,833,590B** に差し替え。
- 現行ファイルの `meta`: `built_at = 2026-11-07T07:33:03+0900`【実測】。ビルドしたのは 2 分前。
- LZMS 版（`3366763`）と zstd 版（現行）で記事数・リンク数がわずかに違う（1,520,522 → 1,520,523 記事、141,381,210 → 141,382,030 リンク、タイトル 2,472,853 → 2,472,855）【記載】README の差分。
  フィルターの再生成で常時除外の集合が変わったため。**サイズ 126.5MB → 119.8MB の差には、圧縮方式だけでなくこの内容差も含まれる**（影響は小さい）。

### 2.14 リンクグラフが可能にした機能（11-12 以降）

| コミット | 機能 | 表引きとの関係 |
|---|---|---|
| `e75846c`（11-12）| ノーヒントモードと記事ごとの経路案内 | `next[]` で「次に進む記事」が引ける |
| `bf3694f`（11-12）| リザルトで実経路と最短経路を比較 | `FindShortestPath` が `next[]` をたどって経路を返す |
| `b80042f`（11-12）| デイリーのスタート記事をシードで抽選 | `PickDailyStartArticle`（最大 20,000 回）が `table->hops[candidate]` を引いて「ゴールまで 3〜5 手（なければ 2〜5 手）」「被リンク 100 以上 5000 未満」を判定。**ネットワーク不要で全員同じ組**になる（SQLite 版ではこの規模の抽選は現実的でない） |
| `85dc1e1`（11-20）| `WikiShortestPath` 系の読みにくい箇所の整理 | 挙動変更なし |

---

## 3. 現行ファイル形式 `*.linkgraph` の仕様（実コードと実データで確認）

`tools/linkgraph/build_linkgraph.py` 冒頭の仕様、`WikiLinkGraph::Load`（読み手）、`verify_linkgraph.py`（検証側の読み手）、
そして実際のファイルのヘッダを Python で読んだ結果が互いに一致することを確認した。リトルエンディアン。

### 3.1 全体

```
[ヘッダ 32B]  char[4] "WGLG", u32 版=2, u32 セクション数, u32 予約, u64 ファイル長, u64 予約
[セクション表 48B × 数]  char[16] 名前, u64 位置, u64 格納サイズ, u64 展開後サイズ,
                         u32 圧縮(0=なし, 2=LZMS, 3=zstd), u32 フレームの展開後サイズ(0=セクション全体で1フレーム)
[各セクションの本体]
圧縮セクション本体 = u32 フレーム数, u32 予約, u64 圧縮後サイズ[フレーム数], 各フレーム（独立した zstd フレーム）
```

読み込み時の検査（`Load`）: マジックと版、`ファイル長 == 実ファイルサイズ`（途中で切れたファイルの検出）、セクション表の範囲、7 つの必須セクション、
フレームの合計が格納サイズと一致、タイトル辞書の先頭ブロックの共通長が 0、タイトル数・記事番号の範囲、`popular` の長さ。**ゲーム側にチェックサムは無い**（長さと構造のみ）。

### 3.2 セクション（現行ファイルの【実測】）

| 名前 | 内容 | 格納 | 展開後 | 圧縮率 | フレーム |
|---|---|---|---|---|---|
| `meta` | JSON（形式名・版・元ダンプ・作成日時・記事数・リンク数・タイトル数・人気の下限） | 205B | 205B | 無圧縮 | — |
| `in_lists` | 記事ごとの入リンク一覧を新 ID 順に連結 | 97,243,031B（97.24MB） | 178,991,089B（178.99MB） | 1.84 倍 | 16MiB（16,777,216B）× 11（圧縮後 6,515,613〜12,170,157B） |
| `in_len` | `u32[記事数]` 各記事の入リンク一覧のバイト数 | 1,381,159B | 6,082,092B | 4.40 倍 | 1 |
| `titles` | タイトル辞書（前方圧縮） | 10,332,842B | 30,804,089B | 2.98 倍 | 1 |
| `title_ids` | 見出し順の記事番号（3 バイトを 3 面に分けて格納） | 5,984,410B | 7,418,565B | 1.24 倍 | 1 |
| `wiki_ids` | `u32[記事数]` 記事番号 → Wikipedia の `page_id` | 4,878,963B | 6,082,092B | 1.25 倍 | 1 |
| `popular` | `u32 件数` + (`u32 記事番号`, `u32 被リンク数`) を被リンク数の多い順に（下限 5,000） | 12,612B | 12,612B | 無圧縮 | — |
| 合計（ファイル全体） | ヘッダ 32B + 表 336B を含む | **119,833,590B** | | | |

派生値【計算】: 入リンク一覧は 1 リンクあたり**生で 1.266 バイト**（178,991,089 / 141,382,030）、zstd 後で**5.50 ビット**。
ファイル全体では 1 リンクあたり 0.848 バイト（6.8 ビット）。旧 DB の全体を同じリンク数で割った参考値は 18.4 バイト/リンク（2,600,288,256 / 141,382,030。旧 DB のリンク数は未計測なので参考）。
`popular` の件数は (12,612 − 4) / 8 = 1,576 で、1.2 節の「入次数 5,000 以上 = 1,576」と一致【実測】。

### 3.3 入リンク一覧のエンコード（LEB128 差分）

各記事 `v`（新 ID）の入リンク元は昇順の新 ID の列。**先頭は −1 からの差、以降は「前の ID との差 − 1」**を LEB128（7 ビットずつ、続きがあれば最上位ビットが 1）で並べる。
`gap = values[i] - prev - 1`（`linkgraph_order.cpp` `EncodeList`）。重複が無く昇順なので `gap ≥ 0`。

デコード（`WikiLinkGraph::ForEachIncoming`、テンプレートでヘッダに置いてインライン展開）:

```cpp
std::uint32_t prev = kInvalid;                       // -1 を符号なしで表現
while (p < end) {
  std::uint32_t gap = 0; int shift = 0; std::uint8_t byte;
  do { byte = *p++; gap |= (byte & 0x7F) << shift; shift += 7; } while (byte & 0x80);
  prev += gap + 1;  fn(prev);
}
```

**重要**: メモリ上でも `m_inLists` は **LEB128 のまま**（178,991,089B）で、`m_rowStart`（`u32[記事数+1]`）で行の位置を引く。BFS のたびにその場で復号する。
展開後の `u32` 配列（141,382,030 × 4 = 565MB）に戻さないので、**常駐メモリが約 250MB で済む**。
行の開始位置を `u32` にしているため、`in_lists` の合計は 4GiB 未満という制約がある（`Load` が `offset > 0xFFFFFFFF` なら失敗）。

`IncomingCount(article)` は `m_inLists` の該当範囲で**最上位ビットが 0 のバイトの数**＝要素数、という数え方（`(m_inLists[p] & 0x80) == 0`）。件数の別列を持たなくてよい。

### 3.4 タイトル辞書の前方圧縮

- 並び: **UTF-8 のバイト順**（Python の `bytes` 比較）。記事の本来のタイトルと、記事への転送ページ名の**両方**を含む。タイトルの空白はアンダースコア。
- 64 件ごとのブロック。各エントリ: `u8 見出し` + 残りのバイト + `0x00`。
  - 見出しの下位 7 ビット = 前のエントリと共通する先頭バイト数（**ブロック先頭は 0**、最大 127）。
  - 最上位ビット = 1 なら**転送ページ名**、0 なら記事の本来のタイトル。
- `title_ids`: 見出し順の記事番号を、下位・中位・上位バイトの 3 面（`plane[k][i]`）に分けて並べる。記事番号は 24 ビットに収まる前提（1,520,523 < 2^24）。
- 読み手（`Load`）が構築する索引: `m_blockOffset`（64 件ごとのブロック位置）、`m_titleIds`（見出し → 記事番号）、`m_ownTitle`（記事番号 → 本来のタイトルの見出し番号。最上位ビット 0 のエントリから逆引き）。
- 検索 `FindTitle(key)`: ブロックの**先頭タイトルを二分探索**して `key` 以下の最後のブロックを決め、そのブロックの 0〜63 件を前から復元しながら比較。見つかれば `m_titleIds[i]`。
  **完全一致のみ**（テストで `apple` が引けないことを確認）。先頭 1 文字の大文字化は呼び出し側（`WikiShortestPath::FindArticle`）が `TitleCandidates` でやる。
  この PC で `FindTitle("日本")` を 10,000 回呼んで 5.8ms = **1 回 0.58µs**【実測】（キャッシュに載った状態）。
- `Title(article)`: `m_ownTitle[article]` のブロック先頭から復元。転送ページ名ではなく**常に本来のタイトル**を返す（テスト済み）。
- 1 つのタイトル辞書に転送ページ名を混ぜた理由: ゲームは「転送ページ名でも本来の記事を引ける」必要があり（`Japan` → 日本）、その判定を別の表にしなくて済む。
  転送ページ名は 952,332 件【計算】で、タイトル全体の 38.5%。

### 3.5 そのほか

- `wiki_ids`: 記事番号（0 始まりの連番）→ `page_id`。逆引きは読み込み時に `(page_id, 記事番号)` のソート表 `m_wikiSorted`（1,520,523 × 8B ≒ 12.2MB）を作って `lower_bound`。
- `popular`: 入次数 5,000 以上を入次数の降順（同数は新 ID 順）。ゲーム側は 10,000 以上・上位 2,000 件に絞る（`kPopularMinIncoming` / `kPopularLimit`）。10,000 以上は 672 件【実測】なので、**実際のゴール候補は 672 件**（上限 2,000 は効いていない）。
- 現行ファイルを読み込んだ時の常駐メモリ（`MemoryBytes()`）: **238MiB = 250.3MB**【実測】。ゲームのログ（`Link graph ready: … memory={}MB`）は MiB で出力される。内訳【計算】: `in_lists` 179.0 + `titles` 30.8 + `wiki_sorted` 12.2 + `title_ids` 9.9 + `row_start` 6.1 + `wiki_ids` 6.1 + `own_title` 6.1 MB など。
  読み込み中は圧縮ファイル全体（119.8MB）を一度メモリに置き、展開が終わったら解放する（`data.clear(); data.shrink_to_fit();`）ので、一時的には約 370MB【概算】。

---

## 4. 作成ツール `tools/linkgraph`（`3366763`、`d9865d7` で zstd 化）

### 4.1 パイプライン（`build_linkgraph.py`）

1. **ダンプ取得**: `dumps.wikimedia.org` から page / redirect / linktarget / pagelinks の 4 つの `.sql.gz`。SHA-1 検証、同時 2 本（429 対策で待って再試行）、User-Agent に連絡先つき。完了済みの最新ダンプを `dumpstatus.json` で探す。
2. **解析**（全コア）: page / redirect / linktarget は 32MiB ブロックを `multiprocessing.Pool` で正規表現解析。**pagelinks（gz で約 1.5GB）は一度ディスクに展開**し、4MiB の範囲ごとに各プロセスが**直接ファイルを読む**（大きなブロックをプロセス間で送ると詰まった、という README の学び）。
   数字だけの行 `(a,b,c),` は numpy で一括変換（桁の重み `10^k` と `np.bincount`。`np.fromstring` が遅い、との理由）。
3. **グラフ化**（`build_graph`）: `page` から記事（名前空間 0・非転送）を抜き出し、`content_filter.tsv` のレベル 1（常時除外）の記事を取り除いて**連番の記事番号（dense ID）**に。転送は**最大 5 段**（`range(6)`）たどって記事に解決。pagelinks の旧スキーマ→新スキーマ対応（`linktarget` 経由）もここ。自己リンクと範囲外を除去。
4. **`linkgraph_order`（C++、全コア）**: 重複除去 → **BP による ID 振り直し** → 入リンク一覧の符号化（次の 5 節）。
5. **書き出し**（`write_file`）: 新 ID 順にタイトルを前方圧縮、`popular` と `meta` を作り、各セクションをフレームに分けて**ワーカースレッドで並列に zstd レベル 22 で圧縮**（`frames.py`）。`.tmp` に書いてから置き換え。

### 4.2 所要時間（README の【記載】、32 スレッド）

| 工程 | 時間 |
|---|---|
| 解析（pagelinks 展開を含む） | 約 56 秒 |
| 並べ替え（C++、BP 20 反復＋符号化） | 約 73 秒 |
| 書き出し（ほぼ全部がタイトル辞書 1 フレームの圧縮） | 約 70 秒 |
| 全体 | 約 2 分 20 秒（初版は約 70 分。うち numpy 版の BP が約 49 分） |

【注意】3 行の合計は 199 秒（約 3 分 20 秒）で、「約 2 分 20 秒」と合わない。LZMS 版の README も 56 + 73 + 70 = 199 秒に対し「約 2 分 40 秒」で、`d9865d7` で表の書き出し行を直さずに全体の値だけ 2 分 40 秒 → 2 分 20 秒に変えている。
どの時点の計測かは**未確認**（書き出しがほかの工程と重なっている可能性も、コード上は見当たらない）。ポートフォリオでは「約 70 分 → 数分」程度に丸めるのが安全。
初版の numpy 版 BP は git 履歴に存在しない（`tools/` が最初に入ったのが `3366763` で、C++ 版から）。**初版の 70 分という値の根拠は記録なし**。

### 4.3 つまずき（README の「つまずいた点」＝実装上の落とし穴）

pagelinks の各 INSERT の最後の組は `);` で終わるので `)` も区切りにしないと次の行と数字が繋がる／`np.fromstring` は 32MB で 3.8 秒、桁の重み方式で 0.7 秒／
32 プロセス × 64MiB 範囲はメモリ不足（4MiB 範囲 + `int32` の作業配列にした）／MSVC は `/utf-8` が無いと日本語コメントで壊れる。

---

## 5. BP（再帰的グラフ二分割）による ID 再割当ての実装（`linkgraph_order.cpp`）

### 5.1 何を最適化しているか

LEB128 差分は、**同じ入リンク一覧に載る記事の ID が近い**ほど短くなる。そこで Dhulipala ら（KDD 2016）の **Bisection Partitioning (BP)** を使う。

- 「データ」= 記事 `u`、「問い合わせ」= 各記事 `q` の入リンク一覧（`u` が `q` にリンクしていれば `u` が `q` の一覧に載る）。
  `dataToQuery` = 出リンクの CSR（`u → u がリンクしている q`）。
- 各二分割で、データを左右に分けたときの**対数ギャップコスト** `Σ_q [ d0·log2(n0/(d0+1)) + d1·log2(n1/(d1+1)) ]`（`d0`, `d1` = その問い合わせの一覧のうち左・右にある数、`n0`, `n1` = 左・右の大きさ）を減らすように、データを入れ替える。
  `MoveGain(from, to, logFromN, logToN)` が 1 つを動かしたときのコスト減少量（`log2Table[k] = log2(k)` の表引きで `log` の呼び出しを避ける）。

### 5.2 1 回の二分割（`Bisection::Split`）

1. 区間 `perm[lo, hi)` の前半を 0 側、後半を 1 側にする（`mid = lo + size/2`）。
2. 反復（既定 `iterations = 20`、`swaps == 0` なら早期終了）:
   - ① 問い合わせごとに、左右に何個あるかを数える（`deg0[q]`, `deg1[q]`）。
   - ② 各データについて、反対側へ動かしたときの**得**（`gain[i]`、そのデータが載る全問い合わせの `MoveGain` の合計）。
   - ③ 左側と右側をそれぞれ得の降順に並べ（同点は `perm` の値で決定的に）、**組にして `gain[left[k]] + gain[right[k]] > 0` の間だけ入れ替える**（バランスを保つため必ず 1 対 1）。
   - ④ 位置から側を決め直し、数えた個数を 0 に戻す。
3. 葉（`leafSize = 16`）になったら、初期順（被リンク数の降順）の `tieKey` で並べる。

初期の並び: **被リンク数の多い順**（同数は旧 ID 順）。葉の中でもこの順を使う。

### 5.3 並列化と決定性

- 上位の段（タスクがスレッド数より少ない間）: **1 つの二分割を全スレッドで**。問い合わせごとの個数は `std::atomic<int32_t>` の配列（`deg0` / `deg1`）への `fetch_add`、0 に戻すのも並列。
- 下位の段: 共有の**作業キュー**（`std::deque<Task>` + 条件変数）に積み、空いたスレッドが拾う。`shareAbove = perm.size() / (threads × 64) + leafSize` より大きい子タスクだけをキューに戻して他スレッドに回し、小さいものは手元のスタックで葉まで進める。各スレッドは**自分専用の `int32_t` 個数配列** `local0/local1`（記事数 × 4B × 2）と `touched` 一覧（0 に戻す問い合わせだけを記録）を持つ。
- 結果は**スレッド数に関係なく同じ**（README、コードの `tieKey` / `perm` による決定的な同点処理）。
- 二分割のあと `rank[perm[i]] = i`（旧 ID → 新 ID）、新 ID の入リンク CSR を作り直し（`BuildCsr`: 件数カウント→配置→行ごとにソートして重複除去、すべて `ParallelRanges`）、LEB128 のバイト数を数えて `in_len` を作ってから書く。

### 5.4 効果（README の【記載】。この調査では再現していない）

- 被リンク数順の ID に比べて**入リンク一覧が約 39% 小さい**。
- BFS 順の ID は被リンク数順より 3% しか縮まなかった。
- 同一一覧の重複排除は一覧の 0.07% しか該当しない（採らず）。
- 現行ファイルの入リンク一覧は生で 1.266B/リンクなので、この 1 本 1 本はすでに 1 バイト台に収まっていることが【実測】で分かる。
  BP をしなかった場合の実サイズは**未確認**（再現にはダンプの再取得が必要）。

---

## 6. 現行の最短手数計算（`WikiShortestPath` + `WikiLinkGraph::ComputeDistances`）

### 6.1 逆向き BFS（`WikiLinkGraph::ComputeDistances(target, blocked, threads, cancel)`）

- `hops[u8]`（`kUnreachable = 0xFF`）と `next[u32]`（ゴールへ 1 手近づく次の記事）の 2 配列。1 ゴール分で 1,520,523 × 5B = **約 7.6MB**【計算】（`DistanceCache` のコメントの「1 つ約 7.6MB」と一致）。
- レベルごとに、フロンティアの各ノード `v` の**入リンク一覧**（`ForEachIncoming(v)`）をその場で復号し、`hops[u]` がまだ `kUnreachable` で `blocked[u]` でなければ `hops[u] = level`、`next[u] = v`、次のフロンティアへ。
- **フロンティアが 2,048 未満なら 1 スレッド**、それ以上は 512 件ずつのチャンクを `atomic<size_t>` のカウンタで取り合う（`kParallelFrontier`, `kChunk`）。重複発見は `std::atomic_ref<uint8_t>(hops[u]).compare_exchange_strong(kUnreachable → level)` の**勝者だけ**が `next[u]` を書いて自分のローカル配列に入れる。
  次のフロンティアは全スレッドのローカルを連結して**記事番号順にソート**（次の段で入リンク一覧を読む位置が順に進んでキャッシュに優しい、とコメント）。
- 中断は 512 件のチャンクごとと各段の頭で確認。**除外（セーフモード）**は `blocked[]`（1 バイト配列）に「通さない記事」を立てるだけ。**ゴール自身は通す**（`hops[target] = 0` を先に入れるため）。
- スレッド数の既定: `hardware_concurrency − 1`（ただし 2 以下ならそのまま）、上限 32。

### 6.2 実測（この PC、`threads=0`＝31 スレッド / `threads=1`）【実測】

| ゴール | 到達 | 最大手数 | 各手数の記事数（0 手, 1 手, 2 手, …） | BFS 31 スレッド | BFS 1 スレッド |
|---|---|---|---|---|---|
| 日本 | 1,519,696 / 1,520,523（99.95%） | 5 | 1 / 417,173 / 1,069,805 / 32,654 / 62 / 1 | 68.5ms | 411.6ms |
| 東京都 | 同上 | 5 | 1 / 112,553 / 1,230,274 / 176,279 / 587 / 2 | 79.1ms | 435.3ms |
| アメリカ合衆国 | 同上 | 4 | 1 / 167,402 / 1,311,824 / 40,417 / 52 | 78.3ms | 418.4ms |
| 富士山 | 同上 | 5 | 1 / 3,692 / 776,133 / 732,643 / 7,210 / 17 | 78.1ms | 418.4ms |

- 到達しない 827 記事（0.054%）は孤立した記事。どのゴールでも**99.9% が 5〜6 手以内**（`verify_linkgraph.py` の出力で、ゴール 8 種の最大手数は 5〜6）。
- 並列化の効果は約 **5.3〜6.0 倍**【計算】（31 スレッドで、フロンティアが小さい序盤は 1 スレッドのため頭打ち）。README の「0.08 秒 / 1 スレッド 0.36 秒」と同じ桁。
- 1 回の BFS が「ゲーム中の 1 回の最大の待ち」でも **0.1 秒未満**になった。

### 6.3 手数表キャッシュ（`WikiShortestPathInternals.h`）

- キー: **(グラフのポインタ, ゴールの記事番号, セーフモードか)**。値は `std::shared_future<std::shared_ptr<const Distances>>`。
- 容量 `kCapacity = 4`（約 30MB）。LRU（使ったものを末尾へ）、溢れたら先頭を捨てる。ゴールを再抽選して数個を行き来するための余裕、とコメント。
- **同じゴールの表を別スレッドが計算中なら、その完了を待って同じ表を使う**（`promise`/`shared_future` で二重計算を防ぐ。待つのはロックの外）。
- 中断された計算は `nullptr` を返し、キャッシュのエントリも消す。
- 旧 2 種のキャッシュ（`BackwardBfsCache` / `ResolvedDistanceCache`）が「ゴール 1 つだけ・途中経過」だったのに対し、新しいキャッシュは**完成した表**を持つので、キャッシュの整合性（途中経過の書き戻し順など）の問題が消えた。
- セーフモードの切替は**キーに入れた**ので、無効化漏れが起きにくい（`SettingsScene` は今も `ClearProcessCaches()` を呼ぶが、安全のためと読める）。

### 6.4 呼び出し側（`AsyncPathEvaluator` と深さ 2 → 4 の二段）

現行の `WikiPageLoaderBuildStep.cpp` には、`b2ae29d` の二段構造（ロード中は `kLoadPathEvaluationMaxDepth = 2`、ホール生成後に `kPathEvaluationMaxDepth = 4`）が**そのまま残っている**。
表引きになった現在、`ComputeDistancesToTarget` の `maxDepth` は「その手数を超える記事を未解決として扱う」フィルターでしかない（BFS 自体は全体を 1 回やる）。
計算量の理由で二段にする必要はもう無いが、構造は残っている（意図は未確認）。`FindShortestPath` の `maxDepth` も同様に `hops > maxDepth` の判定だけ。

`AsyncPathEvaluator::Start` は今も自前の `WikiShortestPath` を作って `Initialize` するが、`WikiLinkGraph::Shared()` が**プロセス内で 1 つを共有**（2 つ目以降は一瞬）なので、SQLite 時代のような DB の開き直しは起きない。
テスト（`TestRealData`）に「2 つ目の `Initialize` は 50ms 未満」の検査がある。

タスク単位の中断フラグ（`5ab1892`）は `ComputeDistancesToTarget` の入口と出口でしか見ておらず、BFS の途中は**全体中断の `g_cancelRequested`** しか見ない（`GetDistances` が `&g_cancelRequested` を渡す）。BFS が 0.1 秒未満なので実害は無い。

---

## 7. 設計判断と、試して採らなかった案

### 7.1 設計判断の流れ

| # | 判断 | 代替案 | 決め手（記録のあるもの） |
|---|---|---|---|
| 1 | **逆向き BFS 1 回で全記事の手数表** | リンクごとに双方向 BFS／複数起点の双方向 BFS（`7e0d3dd`） | ゲームが聞くのは「ゴールまで」だけで、ゴールは 1 プレイ中固定。表 1 枚（7.6MB）で、手数・Par・リンク評価・経路・デイリー抽選が全部引ける |
| 2 | **入リンクだけを持つ** | 出リンクも持つ（SQLite 版は両方向） | 逆向き BFS しかしないので出リンクは不要。サイズが半分近くになる |
| 3 | **差分 + LEB128 + zstd** | Elias-Fano／ビットマップ混在 | 「LEB128 + zstd に比べて得が小さく、仕組みが複雑」【記載】 |
| 4 | **BP で ID を振り直す** | 被リンク数順 / BFS 順 | BP は被リンク数順より約 39% 小さい、BFS 順は 3%【記載】 |
| 5 | **メモリ上は LEB128 のまま BFS** | `u32` 配列に展開（565MB） | 常駐 250MB に収める |
| 6 | **フレーム分割で全コアで展開** | 全体を 1 フレーム | 16MiB フレーム（`in_lists` は 11 本）。展開は独立 |
| 7 | **zstd -22（展開部分だけ同梱）** | LZMS（Windows 標準、外部ライブラリ不要）／LZMA／XPRESS_HUFF | LZMS は zstd より約 5% 大きく展開も遅い。LZMA は少し小さいが展開に約 7.6 秒【記載】 |
| 8 | **転送ページ名もタイトル辞書に入れ、最上位ビットで区別** | 別の転送表を持つ | `Japan` → 日本 を同じ検索で引ける。本来のタイトルへの逆引きも同じ表で |
| 9 | **タイトル辞書は 1 フレーム** | 4MiB フレーム | zstd は展開が速く、4MiB 分割より 0.8MB 小さい【記載】 |
| 10 | **セーフモード除外は BFS の `blocked[]`** | リンク一覧を除外で作り直す | 1 バイト配列で済み、グラフ自体は 1 つのまま |

### 7.2 試して採らなかったもの（README ＋ 差分から）

| 案 | 理由 | 出どころ |
|---|---|---|
| Elias-Fano／ビットマップ混在 | LEB128 + zstd に比べて得が小さく、仕組みが複雑 | 【記載】README |
| LZMA | 少し小さいが展開に約 7.6 秒かかる | 【記載】README |
| zstd の long モード | 1〜2% しか縮まない | 【記載】README |
| BFS 順の ID | 被リンク数順より 3% 縮むだけ（BP は 39%） | 【記載】README |
| 同じ一覧の重複排除 | 該当が一覧の 0.07% しかない | 【記載】README |
| LZMS（Windows 標準） | 外部ライブラリは要らないが zstd より約 5% 大きく展開も遅い。**一度は採用していた**。XPRESS_HUFF は速いが LZMS より約 8% 大きい | 【記載】README、`3366763` → `d9865d7` で方向転換 |
| zstd の 32/64MiB フレーム | 入リンク一覧が 0.1〜0.3MB 縮むだけで、並列に展開しにくくなる | 【記載】README |
| タイトル辞書の 4MiB フレーム | 1 フレームのほうが 0.8MB 小さい | 【記載】README |
| ロードの 1 ステップで全リンクを同期一括評価 | ロードが止まる（`18df7da` → 32 分後の `06452d2` で取り消し） | 差分 |
| 32 件の代表リンクだけ評価 | 一時採用（`9d46800`、`06452d2`）。非同期化とともに撤廃（`e68dbb7`） | 差分 |
| 非同期 + 1 リンクずつ `FindShortestPath` | 一括逆探索に置換（`e9862f2`、19 分後） | 差分 |
| IN 句のチャンク 512 / 1024 | 差がほぼ無かったので 512 | 【記載】コメント（数値なし） |
| 複数起点の双方向 BFS + 2 種のプロセス内キャッシュ | リンクグラフの表引きに置換（`7e0d3dd` の 2 ヶ月後） | 差分 |

### 7.3 構想の変遷（要約）

1. 初期: 汎用 SQLite を開いて SDOW を移植 → 単一ペアの双方向 BFS。
2. 6 月: 「記事内の全リンクの手数」という**新しい問い**が生まれ、問いごとに BFS を回すとロードが止まった。→ **ゴール起点の逆向き BFS 1 回**＋ 非同期化・段階評価・部分結果の逐次反映で凌ぐ。
3. 9 月: ハブ記事がゴールだと逆向きでも辺が爆発 → 双方向化とキャッシュ。ここで「DB の問い合わせ回数と読む辺の量を減らす」限界に近づく。
4. 11 月: 問いを「表 1 枚」に還元できると気づき、**データ形式から作り直す**（SQLite を捨てる）。

---

## 8. 旧方式の辺の量を、現行グラフで計算した【計算】

目的: 「ハブがゴールだと片方向 BFS は致命的に遅い」（`7e0d3dd`）を数で確かめる。
方法: 現行グラフで、ゴールから逆向き BFS をして各ノードの手数を出し、**手数ごとのノードの入次数の合計**＝その層を展開するときに SQLite の `incoming_links` から読んで解析する辺の数を集計。
前提: 旧 DB の内容は新グラフと完全には一致しない（フィルターの有無、ダンプの時期）ので**桁の目安**。

| ゴール | 層 0（ゴール） | 層 1 を展開 | 層 2 を展開 | 層 0〜1（`maxDepth=2` のロード段階まで） | 層 0〜2（`maxDepth=3`） |
|---|---|---|---|---|---|
| 日本 | 417,173 | 65,655,254 | 74,955,414 | **66,072,427**（全リンクの 46.7%） | **141,027,841**（99.75%） |
| 東京都 | 112,553 | 25,032,015 | 110,591,322 | 25,144,568（17.8%） | 135,735,890（96.0%） |
| アメリカ合衆国 | 167,402 | 36,345,700 | 104,163,257 | 36,513,102（25.8%） | 140,676,359（99.5%） |
| 富士山 | 3,692 | 2,122,711 | 101,252,144 | 2,126,403（1.5%） | 103,378,547（73.1%） |

読み方: 「日本」をゴールにして、`b2ae29d` の**ロード段階（深さ 2）だけで約 6,600 万本、後段（深さ 4）まで行くと約 1 億 4,100 万本**＝グラフのほぼ全リンクを、SQLite のテキストから解析する計算になる。
`7e0d3dd` のコメントの「数百万〜億単位のエッジ」と桁が合う。ただしこれは**全リンクが解決するまで止まらない最悪ケース**の上限（途中で全部解決すれば早く終わる）。
リンクグラフ版は同じ 1 億 4,100 万本を LEB128 から復号しながら BFS しても、全コアで 0.07 秒（6.2 節）。

---

## 9. テストが何を保証するか

### 9.1 SQLite 時代

- 経路探索（BFS・キャッシュ）の**専用テストは無かった**。唯一あった `test_wiki_title_lookup.cpp`（`5fdcbe6`、11-06）はタイトルの引き方だけ。
- `test_wiki_page_layout.cpp`（`85105da`）は `AsyncPathEvaluator` について「ゴール ID が無いときに即終了し、進捗が 1.0 になり、候補の順序と内容が保たれる」ことだけを検証。

### 9.2 現行 `test_wiki_link_graph.cpp`（439 行、`3366763` で新規）

小さなグラフを**無圧縮（codec 0）の `.linkgraph` に書き出して**読み込むテスト 4 種＋実データ 1 種。
`WriteGraph` がテスト側にも書き出し実装を持ち（`build_linkgraph.py` と同じ形式）、**フォーマットの読み書きの食い違いを検出**できる。

| テスト | 保証すること |
|---|---|
| `TestGraphBasics` | 記事数・リンク数・`meta` の `source`。`FindTitle`: 完全一致、転送名（`Bee` → `B_(x)`、`Japan` → 日本）、括弧付き、小文字は別物（`apple` は引けない）、空文字・辞書の前後の範囲外。`Title()` は転送名ではなく本来の名前。`WikiPageId`/`FromWikiPageId`、`IncomingCount`、`Popular().size()`。`ComputeDistances` の手数・`next[]`・孤立記事の到達不能・`reached`。**除外（`blocked`）で迂回する**（Apple を塞ぐと A → 日本が 2 手から 3 手）|
| `TestShortestPath` | `ResolvePageId`（先頭小文字の大文字化、空白とアンダースコア、転送、未知は −1）。`FindShortestPath` の手数と**経路の中身**（`A → Apple → 日本`）、`maxDepth` 超えは失敗、孤立・未知の起点・未知のゴールは失敗、起点＝ゴールは 0 手。`ComputeDistancesToTarget` の件数・重複・空文字・`onResolved` 通知・**進捗の最終値**（`10 + 8 + 4 × 100`）。セーフモードの ON/OFF で手数が変わる（キャッシュのキーにセーフモードが入っていることの確認）。人気記事は 1 万以上だけから、シード指定で決定的 |
| `TestParallelBfsMatchesSerial` | **3 万ノードのランダムグラフ**（フロンティア 2,048 の並列化閾値を超える大きさ）で、ゴール 3 種について **1 スレッドと 8 スレッドで `hops` と `reached` が完全一致**、`reached > n/2`、「次の記事」が必ず 1 手近い（`hops[next[v]] + 1 == hops[v]`）。並列 CAS の正しさの保証 |
| `TestBrokenFiles` | 存在しないファイル、**途中で切れたファイル**（半分）、版違い（`version = 1`）が**エラーで読み込み失敗**し、`WikiShortestPath` 側も安全に失敗する |
| `TestRealData`（引数にファイルを渡した時） | 同梱の実データで、2 つ目の `Initialize` が 50ms 未満、`日本` / `日本国` / `Japan` が同じ ID、人気記事の抽選 50 回中 45 回以上で ID とタイトルが往復一致、東京都 → 日本 が 1 手、8 記事が 20 手以内で到達、10 リンクの一括評価の件数と進捗。CMake に `wiki_link_graph_real_data`（実体が無ければ SKIP） |

保証していないこと（コードから確認）:
- **zstd / LZMS の展開経路**は単体テストされていない（テストは codec 0 で書く）。実データのテスト（`TestRealData`）と `verify_linkgraph.py` の構造検証だけが zstd 経路を通る。
- BP の**符号化結果の最適性**（サイズ）はテストしていない。`verify_linkgraph.py` が「昇順・範囲内・件数が meta/popular と一致・タイトルが昇順で転送を含めて記事ごとにちょうど 1 件」を検証し、BFS の分布を出す（手動実行）。
- 日付更新などで DB を作り直した際の**回帰テストは手動**（`verify_linkgraph.py --old-db`）。

### 9.3 `verify_linkgraph.py`（作成後の検証ツール、手動実行）

ヘッダ・セクション表・展開後サイズ／入リンク一覧がすべて昇順・範囲内・件数一致／`popular` の被リンク数が一覧と一致し降順／タイトルが昇順・重複なし・記事の本来のタイトルが各記事 1 件／
代表的なゴール 8 つで numpy の BFS を回して到達率と手数の分布／`--old-db` で旧 SQLite の単一ペア双方向 BFS（`old_hops`）と**ランダムな記事ペアの手数を比較**。
この調査で現行ファイルに実行し、構造検証は **OK**（12.6 秒）、ゴール 8 種の到達率は 99.9%、最大 5〜6 手を確認した【実測】。

---

## 10. 数値の総括表

### 10.1 サイズ

| 項目 | 値 | 印 | 出どころ |
|---|---|---|---|
| 旧 DB（`6ee5f1a`、3 分割の合計） | 2,358,128,640B（2.36GB / 2.20GiB） | 【実測】 | LFS pointer の size の合計 |
| 旧 DB（`0c871cb` 再生成後） | 2,600,288,256B（2.60GB / 2.42GiB） | 【実測】 | 同上 |
| 旧 DB の再生成での増加 | +242,159,616B（+10.3%） | 【計算】 | |
| リンクグラフ（LZMS 版、`3366763`） | 126,520,833B | 【実測】 | LFS pointer |
| リンクグラフ（zstd 版、`b4e64a9` 以降の現行） | 119,833,590B | 【実測】 | LFS pointer と実ファイル |
| 縮小率（旧 2.60GB → 現行） | 約 21.7 倍（−95.4%） | 【計算】 | |
| 縮小率（旧 2.36GB → 現行） | 約 19.7 倍（−94.9%） | 【計算】 | |
| 1 リンクあたり（入リンク一覧のみ、生 / zstd 後） | 1.266B / 5.50 ビット | 【計算】 | |
| 1 リンクあたり（ファイル全体） | 0.848B | 【計算】 | |
| 常駐メモリ（`MemoryBytes`） | 238MiB（250.3MB） | 【実測】 | この PC、実データ |
| 読み込み中の一時ピーク | 約 370MB | 【概算】 | 圧縮ファイル 120MB + 常駐 250MB |
| 手数表 1 ゴール分 | 約 7.6MB（`hops` 1.52MB + `next` 6.08MB） | 【計算】 | |
| 削除したソース | `sqlite3.c` 255,636 行 + `sqlite3.h` 13,355 行 | 【実測】 | `3366763` の diff stat |
| exe | 約 1MB 縮小 | 【記載】 | `3366763` 本文 |

### 10.2 時間

| 項目 | 値 | 印 | 出どころ |
|---|---|---|---|
| 読み込み（LZMS） | 約 0.38 秒 | 【記載】 | `d9865d7` 本文・README（`3366763` 本文は「約 0.5 秒」、計測条件違いの可能性） |
| 読み込み（zstd） | 約 0.25 秒 | 【記載】 | `d9865d7` 本文・README |
| 読み込み（zstd、この PC・g++ -O2・キャッシュ済み） | 233ms（初回）、215〜227ms（再読み込み 3 回） | 【実測】 | 自作ベンチ |
| 展開だけ（Python の `compression.zstd`、全 15 フレーム、229.4MB 展開） | 逐次 0.343 秒 → 4 スレッド 0.146 / 8 スレッド 0.124 / 16 スレッド 0.094 / 31 スレッド 0.106 秒 | 【実測】 | 最大フレーム（`titles`）が 0.054 秒で下限を決める |
| 逆向き BFS（ゴール 1 つ） | 約 0.08 秒（1 スレッド 約 0.36 秒） | 【記載】 | README |
| 逆向き BFS（この PC） | 68.5〜79.1ms（31 スレッド）／411.6〜435.3ms（1 スレッド） | 【実測】 | 日本・東京都・アメリカ合衆国・富士山 |
| `FindTitle` 1 回 | 0.58µs | 【実測】 | 10,000 回で 5.8ms |
| 作成ツール | 約 70 分（初版）→ 約 2 分 20 秒（32 スレッド） | 【記載】 | README（内訳の合計と合わない。4.2 節） |
| 旧 SQLite 版のロード・検索・評価時間 | — | **記録なし** | |
| 旧 DB 起動時の人気記事クエリ時間 | — | **記録なし** | |

### 10.3 規模・精度

| 項目 | 値 | 印 |
|---|---|---|
| 記事数 / リンク数 / タイトル数（転送名込み） | 1,520,523 / 141,382,030 / 2,472,855 | 【実測】 |
| ゴールから全記事に届く割合 | 99.946%（日本ほか 4 ゴール）。他の 4 ゴールも 99.9% | 【実測】 |
| 旧 SQLite との最短手数の一致 | 40 組中 38 組（残り 2 組は Wikipedia 側のリンクの変化） | 【記載】 |
| ID 振り直し（BP）の効果 | 被リンク数順より約 39% 小さい（BFS 順は 3%） | 【記載】 |
| 入リンク一覧のフレーム | 16MiB × 11（圧縮後 6.5〜12.2MB） | 【実測】 |
| zstd 圧縮レベル | 22 | 【実測】`frames.py` の `ZSTD_LEVEL` |
| テスト | `test_wiki_link_graph.cpp` 439 行、テスト関数 5 本 | 【実測】 |

---

## 11. ポートフォリオで語れる要点

1. **「問いを絞って、データ形式から作り直した」**: 汎用 SQLite（2.6GB・両方向のテキスト）を、ゲームが本当に聞く 1 問「ゴールまで何手」に絞り、
   ゴール起点の逆向き BFS 1 回 = 手数表 1 枚（7.6MB）に還元。**2.6GB → 119.8MB（約 21.7 倍小さい）**、Git LFS の 3 分割・結合ビルドも不要に。
   クエリが変わらなければ「DB を作り直すと LFS に 2.6GB が積まれる」問題も消える（次の更新は 120MB）。
2. **「測って、段階的に潰した」**: 06-12 の 1 日だけで 5 通り（同期の一括 → 32 件に間引き → 非同期の 1 件ずつ → 非同期の一括）を試し、
   ロードが止まる原因を **(a) 描画スレッドの同期待ち (b) リンク数ぶんの全件走査 (c) future の暗黙の待ち** に分けて取り除いた。06-16 には先に**計測ログ**（チャンクごとの ms・行数・バイト数）を入れて原因を見えるようにした。
3. **「ハブ記事が支配する」**: 「日本」には全記事の 27% がリンクしており、ゴールが日本のとき逆向きに 2 段展開しただけで約 6,600 万本、3 段で約 1.4 億本（全リンクの 99.75%）を読む。
   これが双方向 BFS とキャッシュ（`7e0d3dd`）の動機で、最終的な解（全記事の表を 0.07 秒で 1 枚作る）の動機でもある。
4. **「圧縮の選択を何度も測って決めた」**: LEB128 差分 + BP の ID 振り直し（被リンク数順より約 39%、BFS 順は 3%）+ zstd。
   Elias-Fano・LZMA（展開 7.6 秒）・zstd long・32/64MiB フレーム・同一一覧の重複排除・XPRESS_HUFF を試して**理由つきで採らなかった**。
   「外部ライブラリを増やさない」を理由に LZMS を選んだ判断を、**6 時間後に測定結果で覆した**（zstd の展開部分だけを vendoring）という判断の軌跡も語れる。
5. **「全コア並列と決定性」**: 読み込みはフレーム単位で全コアに配って展開（展開の逐次 0.34 秒 → 16 スレッドで 0.09 秒）、BFS は CAS で並列化して**1 スレッドと 8 スレッドで結果が完全一致**することをテストで保証、BP もスレッド数に依らず同じ出力。
6. **「データが機能を生んだ」**: 表引きになって、デイリーのスタート記事（ゴールまで 3〜5 手・被リンク 100〜5000 をシードで抽選、ネットワーク不要で全員同じ組）、
   リザルトの実経路と最短経路の比較、ノーヒントモードの経路案内が実現した。
7. **「検証の仕組み」**: 作成後に必ず走らせる検証ツール（構造・昇順・件数・BFS の分布・旧 DB との手数比較）と、小グラフ・乱数グラフ・壊れたファイル・実データのテスト。

注意（誇張しないために）:
- 旧 SQLite 版の**ロード時間・評価時間の実測値は無い**。「N 秒 → 0.08 秒」の形では書けない。書けるのは「同期待ちによるロード停止」「数十秒かかることがある」（コード中のコメント）と、8 節の計算。
- 縮小率の比較（2.6GB → 119.8MB）は、旧 DB が**出入りの両方向リンク＋テキスト**、新形式が**入リンクのみ＋バイナリ圧縮**という前提の違いを含む。それが設計判断そのもの。
- 作成時間の「約 70 分 → 約 2 分 20 秒」は初版の記録がなく、内訳の合計とも合わない（4.2 節）。

---

## 12. 未確認・疑わしい点／概要文書への訂正

### 12.1 未確認

- 旧 DB の生成手順・スクリプト（`tools/` が `.gitignore` だったため git に無い）。`redirects` テーブルが実 DB にあったか（`5fdcbe6` の `HasRedirectsTable` は「あれば」の扱い）。
- `0339948` の「末尾の `)` を削って検索」が、どの DB（初代・`0c871cb` の再生成後）の実態に合っていたか。`5fdcbe6` で外した理由は「古い前提」とだけ書かれている。
- 旧 SQLite 版の各種所要時間（ロード、タイトル解決、BFS、評価）。`bb04b2c` で計測ログを入れたが、値は誰にも保存されていない。
- BP の ID 振り直しの効果（約 39%）、初版 70 分、LZMA 7.6 秒などの README の数値の再現。
- 作成ツールの所要時間の表と全体値の不整合の原因。
- `7e0d3dd` の複数起点の双方向 BFS が、共通の中継ノードを通る起点の距離を過大評価／未解決にするかどうか（2.6 節の懸念）。
- `d9865d7` と `b4e64a9` の間（1 秒差）のデータと zstd 対応コードの組み合わせ。

### 12.2 概要文書（`docs/portfolio-improvement-history.md`）との違い

| 概要文書 | この調査で分かったこと |
|---|---|
| 「双方向 BFS（小さい側のフロンティアだけ広げる）… `7e0d3dd`」 | **初期コミット（2026-01-09）から単一ペアの双方向 BFS はあった**。`7e0d3dd` は「複数起点 × 1 ゴールの距離表（`ComputeDistancesToTarget`）」を双方向化し、キャッシュを足したもの |
| 「タスク単位でキャンセル（`5ab1892`）」 | **最初のキャンセルは `4ba63d4`（08-19、`sqlite3_interrupt`）**。`5ab1892` はタスク単位の追加 |
| 「`bb04b2c` で何が遅いか分かるようにログ」 | ログに加えて `maxDepth` の既定を 6 → 4 に下げ、進捗の atomic 化、退役キューを同時に入れた |
| 経路評価の非同期化（`e68dbb7` ほか） | 同日 5 回の方式変更（一括同期 → 32 件 → 非同期 1 件ずつ → 非同期一括）という**行き来**があった |
| 旧 DB「約 2.5GB」 | 【実測】6ee5f1a 時点 2,358,128,640B、0c871cb 時点 2,600,288,256B。README は「約 2.5GB」 |
| 「読み込み約 0.25 秒」 | この PC の実測は 215〜233ms（g++ ビルド）。README の値と同じ桁 |
| 「`d9865d7` で 126.5 → 119.8MB」 | データの差し替えは次の `b4e64a9`。サイズ差にはフィルター再生成の内容差もわずかに含まれる |
