# WikiGOLF 改善の歴史 — 詳細文書の索引

作成日: 2026-12-21 / 対象: master 623 コミット（2026-01-09 〜 2026-12-20）

ポートフォリオに「何をどう改善したか」を書くための、差分とコードまで読んだ詳細版。
先に読む概要は [../portfolio-improvement-history.md](../portfolio-improvement-history.md)。

## 文書の一覧

| ファイル | 主題 | 向いている使い方 |
|---|---|---|
| [01-linkgraph-and-pathfinding.md](01-linkgraph-and-pathfinding.md) | 旧 SQLite から linkgraph への置換、ファイル形式、最短経路探索 | 「2.6GB を 120MB の表引きにした」の根拠 |
| [02-loading-and-startup.md](02-loading-and-startup.md) | ロード・起動・待ち時間の短縮 | 時間予算、先読み、並列化、シェーダー事前コンパイル、通信制御 |
| [03-grass-rendering.md](03-grass-rendering.md) | 芝描画の全世代 | CPU 管理から GPU 駆動への作り替えと、その実測の読み方 |
| [04-rendering-performance.md](04-rendering-performance.md) | 芝以外の実行時パフォーマンス | 計測基盤、610M キャンペーン、効いた/効かなかった変更 |
| [05-size-and-assets.md](05-size-and-assets.md) | サイズの全期間推移 | 配布データ 約 2.8GB → 約 223MB の内訳 |
| [06-early-development-jan-aug.md](06-early-development-jan-aug.md) | 1〜8 月の開発史 | 自動生成の件名を差分から復元した初期の姿 |
| [07-sep-dec-timeline-architecture-quality.md](07-sep-dec-timeline-architecture-quality.md) | 9〜12 月の年表、アーキテクチャ、品質 | GameContext 縮小、テスト、堅牢性、ライセンス |
| [08-rendering-techniques.md](08-rendering-techniques.md) | 描画表現の技法 | HTML→コース、地形生成、シェーダー、タイトル演出 |
| [09-sqlite-weight-and-load-improvements.md](09-sqlite-weight-and-load-improvements.md) | 旧 SQLite の重さが生んだロード改善 | 固まった場所→対処の対応表、旧/新の実測（深さ 4 で 17〜53 秒 → 72ms） |
| [../portfolio-guide/index.html](../portfolio-guide/index.html) | 面接官向けの図解ガイド（8 節、図 5 つ。Mermaid 同梱で外部通信なし。HTTP サーバー越しに開くと図が出る） | 面接・資料の説明の下敷き。数字は 01・09 の【実測】【記載】に限る |
| [index.html](index.html) | 数値とグラフの一枚ページ（外部通信なし。ブラウザで開くだけ） | 全体像を見せる・ポートフォリオの下敷き |
| [data/bench-sqlite-vs-linkgraph/RESULTS.md](data/bench-sqlite-vs-linkgraph/RESULTS.md) | 旧 SQLite 版と現行リンクグラフ版の実測比較（ソース・生データ・再現手順つき） | 旧 DB は LFS 実体から再生成。g++ -O2 の単体ベンチ |
| [data/bench-sqlite-vs-linkgraph/RESULTS_older_versions.md](data/bench-sqlite-vs-linkgraph/RESULTS_older_versions.md) | 最終形より前の版（06 月・09-01）の実測。1 条件 100〜220 s、「20 分」は再現せず | 当時の DB は無く 0c871cb の DB で代用 |
| [data/size_daily.csv](data/size_daily.csv) | 日次のサイズ集計 | グラフ化（142 日、単位 B） |

`index.html` は `index.template.html` に `data/size_daily.csv` を埋め込んで作る（`python build_index.py <このフォルダの絶対パス>`）。年表や前後比の数値を直すときはテンプレート側を編集して作り直す。

## 数値の印

| 印 | 意味 |
|---|---|
| 【実測】 | git や、この PC での計測から直接得た値 |
| 【記載】 | コミット本文・README・docs・コード中のコメントに書かれていた値（当時の計測） |
| 【概算】 | 設計時の見積もりなど、実測ではない値 |
| 【計算】【算出】 | 実測値どうしから式で求めた値 |
| 記録なし／未確認 | どこにも残っていない、または確かめられていない。推測では埋めていない |

## 書く前に知っておくこと（調査で見つかった落とし穴）

数値の誤解を避けるため、ポートフォリオに書くときは次を守る。

1. **芝の GPU 駆動化で GPU 時間は縮んでいない。** 実プレイの `GPU.Meshes.Grass` は平均 1.39 → 1.16ms、p95 は 2.47 → 2.70ms。書くなら「CPU 側の管理とひっかかりをなくし、密度を上げても同程度のコストに収めた」。設計書の三角形数・密度の値は【概算】で、再現できていない（03）。
2. **旧 SQLite 版の時間は、当時の記録がどこにもない。** 代わりに今回、LFS に残っていた旧 DB を再生成し、旧コードと現行コードを同条件の g++ ベンチで測った（09、`data/bench-sqlite-vs-linkgraph/RESULTS.md`）。書くなら「g++ -O2 の単体ベンチでの相対比較」と明記し、**ゲーム実機のロード秒数とは書かない**。小さい問題では旧が速い（新は 70〜90 ms 固定）点も隠さない。最終形の旧版（`5fdcbe6` 時点）に加え、06 月の版も DB 代用で測った（`RESULTS_older_versions.md`：1 条件 100〜220 s。「日本で 20 分」という記憶は再現せず、書かない）。
3. **古いコミットはビルドして測っていない。** 8〜9 月の改善（インスタンシング、カリング、ミニマップの変化駆動、影、文字キャッシュ）には前後の数値が無い（04）。数値が欲しければ過去コミットのビルドと計測が要る。
4. **旧トレーラー動画の「削除」は改名（R100）で、容量は変わっていない**（05）。
5. **効果音の「MP3 統一」には例外がある**（`se_OB.wav` が WAV のまま）。BC 圧縮は未着手（05）。
6. **`docs/steam/store-page.md` の「ストレージ 3GB」は旧 DB 時代の数字の名残。** 現在の配布データは約 223MB（exe・DLL 別）（05）。
7. **コミット数は作業量の指標にならない。** 空コミット 56 件と複製 112 件を含み、コミット時刻は作業時刻と一致しない（06・07）。
8. **docs の記述が古い箇所がある**: `docs/WikiGOLF_Architecture_and_Design_Document.html`（テスト 32 本など）、`docs/html-course-rendering.md` の上限値（現行コードは入力 6MiB・出力 64Mpixels）（08）。
9. **「ロード画面で最大 3.7 秒待ち」は数字が合わない**（1200 件 ÷ 12 個 = 100 フレーム ≒ 1.7 秒）。引用するときは元の記述として扱う（02）。
10. **コミットの共同署名**: 9〜12 月のコミットのうち 117 件に `Co-Authored-By: Claude` がある。`CREDITS.md` の「生成 AI の使用」節は 12-20 に削除済み（`a4c7883`）。制作体制をポートフォリオにどう書くかは本人が決めること（この調査では判断していない）。

## 調査の限界

- この調査は読み取り専用で、ゲーム本体のビルド・実行はしていない。コードを動かしたのは、01 の linkgraph ベンチと、09 の旧/新の単体ベンチ（g++。ゲームの MSVC ビルドとは別物）だけ。
- 各文書の末尾にある「未確認」の一覧は、そのままポートフォリオに載せる前の確認リストになる。
- 数値を載せる項目だけ、`git show <hash>` で原文を確かめてから使うこと。
