# 04. 描画・実行時パフォーマンス改善の全履歴（芝を除く）

対象: WikiGOLF（C++ / DirectX11 / 自作エンジン）の実行時 CPU・GPU 性能改善。芝の GPU 駆動化は別章。
調査範囲: master 623 コミット（2026-01-09〜2026-12-20）のうち、描画・物理・文字描画・計測基盤に関わるもの。
調べ方: 各コミットの `git show <hash>^:<path>` と `git show <hash>` の差分、現行コード、`docs/gpu-profiling-and-bench-recording.md`、`docs/grass-gpu-driven-design.md`（12 章）、コミットメッセージ。

## 0. この文書の読み方

### 数値の出典タグ

| タグ | 意味 |
|---|---|
| 【実測】 | この調査で自分が計測した値。今回は git の静的調査だけで、古いコミットをビルドして計測していないため、**この章に【実測】の性能値は無い** |
| 【記載】 | コミットメッセージ・docs に書かれていた実測値。作者が当時計測したもので、本調査では再現していない |
| 【概算】 | コードの定数や構造から導いた計算値（例: バッファのバイト数）。推論であることを明記する |
| 記録なし | 数値が git・docs のどこにも残っていない |
| 未確認 | 読んだが断定できなかった、または確認していない |

### 計測環境（【記載】の共通条件）
- 主な計測機: Intel 内蔵 GPU 搭載のノート PC（コミットメッセージ中の表記は「610M」。GPU 名の正式表記は未確認）。
- 条件: コース「日本」、AutoShot（自動ショット）、プリセット MEDIUM または LOW、`tools/bench/Run-Benchmark.ps1`。
- 芝の計測だけは RTX 4070 Laptop 8GB（`docs/grass-gpu-driven-design.md` 12 章）。

### 重要な前提
2026 年 7〜9 月の改善（インスタンス化、カリング、ミニマップ、文字キャッシュ、シャドウ最適化など）は、**コミットメッセージにも docs にも前後の数値が無い**。計測基盤（Run-Benchmark.ps1、パイプライン統計、GPU スコープ）が整ったのは 2026-11-07 以降で、数値が残っているのは 11 月の 610M 最適化キャンペーンだけ。7〜9 月分は「何をどう変えたか」はコードから確定できるが、「何 ms 速くなったか」は記録なし。

---

## 1. 現行の描画パイプライン（コードから）

メインループ（`src/DX_GAME.cpp`）と `RenderSystem` から読み取った、1 フレームの順序。括弧内は GPU タイマー名（`ScopedGpuTimer`）。CPU 側には同名の `PROFILE_SCOPE` が付いている。

| 順 | 段階 | 内容 |
|---|---|---|
| 0 | `graphics.BeginFrame` | 古い GPU クエリの回収、Disjoint/frameStart 開始、シーン RT と深度のクリア、ビューポート設定、`BeginTemporalFrame`（TAA/DLSS 用の Halton ジッター計算、速度 RT クリア） |
| 1 | `Render.Offscreen`（`GPU.Minimap`） | ミニマップを 256x256 のオフスクリーンへ描画。変化があったときだけ |
| 2 | `Render.ShadowMap`（`GPU.ShadowMap`、`.Terrain` / `.Other`） | 2048x2048 の深度のみ。近傍 50m + 視錐台内のキャスターだけ |
| 3 | `Render.Meshes`（`GPU.Meshes`） | 下記 3a〜3f |
| 3a | カップクリップ定数更新 | 最寄り最大 32 個のカップ（150m 以内）を cbuffer b3 へ |
| 3b | 芝（`GPU.Meshes.Grass` / `GPU.Grass.Compute`） | 手前に密に立つ芝を先に描く。GPU 駆動（別章） |
| 3c | 地形深度プリパス（`GPU.Meshes.TerrainDepth.CupClip` / `.Fast`） | 深度だけ書く。カップ穴のあるタイルだけ discard 付きシェーダー、他は空の PS |
| 3d | 不透明バケット（`GPU.Meshes.Terrain.Field/.Backdrop/.HtmlOverlay/.Flag/.Basic/.GolfBall/.Other`） | 地形は深度 EQUAL・深度書き込み OFF で、プリパスで残った画素だけ塗る |
| 3e | 空（`GPU.Skybox`） | 不透明の後、深度 LESS_EQUAL・書き込み OFF で、空いている画素だけ塗る |
| 3f | 半透明（`GPU.Meshes.Transparent.Particle/Trail/ShotGuide/Basic/GolfBall/Wall/Paper/Other`） | `viewDepth` の降順で `std::stable_sort`（奥から手前）、隣り合うキーが同じならバッチ化。深度書き込み OFF。最後に「手前描き」バケット（ビューポート MaxDepth 0.001） |
| 4 | `GPU.ResolveScene` | MSAA 解決 →（TAA/DLSS 時: 速度解決 + TAA/DLSS）→ `.PostProcess`（フォグ・トーンマップ・ビネット・ブルーム）→ `.Fxaa`（非テンポラルで FXAA ON）→ `.Upscale`（描画解像度 → 出力解像度、自動シャープ） |
| 5 | UI | `GPU.UI2D`（D2D の文字・画像・ゲージ・ボタン、FPS 表示）→ `GPU.SceneOverlay` → 実績トースト → デバッグ UI |
| 6 | `EndFrame` | 終了タイムスタンプ、`Present`（vsync なら syncInterval 1）、GPU クエリ解決 |
| 7 | フレーム末 | `profiler.EndFrame()` + `SubmitGpuFrame` → `FramePacer.Wait(fpsLimit)`（`Frame.FpsLimitSleep`） |

### 描画のしくみ（現行コード）
- **インスタンス化**: `RenderKey{mesh, shader, textureSRV, normalMapSRV, blendMode, isTransparent, articleOverlaySRV, twoSided, usesHtmlTerrainSampler, terrainCupClip, drawsInFront}` をキーにした `unordered_map` のバケットへ集め、`DrawIndexedInstanced` で 1 バケット 1 ドロー。インスタンスデータは StructuredBuffer を VS の t15 にバインド。対象シェーダーは Basic / Particle / Trail / ShotGuide / FlagCloth / GolfBall / Unlit。それ以外は 1 インスタンスずつ cbuffer 更新 + ドロー。
- **InstanceData のサイズ**: 現行は 160 バイト（world 64 + color 16 + flags 16 + prevWorld 64）【概算：構造体フィールドの合計】。導入当初（6ee5f1a）は 96 バイト（world 64 + color 16 + flags 16）。prevWorld（TAA/DLSS の速度バッファ用）は 5ea137c（2026-09-15）で追加された（差分で確認）。
- **バッファ**: `D3D11_USAGE_DYNAMIC` + `WRITE_DISCARD`。初期 8192 要素、足りなければ倍々。
- **カリング（CPU）**: ①`maxDrawDistance`（LOD 距離）②メッシュ境界球の視錐台判定（境界の壁は除外）③半透明は 220m 超を捨てる（穴フラグ・遠距離保持フラグ・読ませるオーバーレイは例外）④alpha ≤ 0.01 を捨てる。結果は `Render.Candidates / VisibleCandidates / DrawnInstances / DrawCalls / InstancedDrawCalls / NonInstancedDrawCalls / OpaqueBuckets / TransparentBuckets / HoleFlags / SkippedInvisible / SkippedTransparentDistance / SkippedLodDistance / SkippedFrustum` のカウンターに出る。
- **サンプラー**: テクスチャは LINEAR + `MipLODBias = GetTextureMipBias()`（テンポラル有効かつ描画解像度が出力より小さいとき `log2(描画幅/出力幅)` で負）。HTML 地形は ANISOTROPIC(8) + CLAMP。
- **影**: `kShadowMapSize=2048`、`kShadowCoverage=90`、光は (0.5,-1,0.5) 方向で 110m 後ろ、正射影 90x90、near 1 / far 240、ラスタライザ DepthBias 1400 / SlopeScaled 2.0 / Clamp 0.01、D32（R32_TYPELESS）、比較サンプラー。影の描画は**インスタンス化していない**（キャスターごとに cbuffer 更新 + ドロー）。受け側は `ShadowSampling.hlsli` の 3x3 = 9 回の `SampleCmpLevelZero`（PCF）。

---

## 2. 計測基盤

### 2.1 Profiler（`src/core/Profiler.h/.cpp`）
| 機能 | 内容 |
|---|---|
| CPU スコープ | `PROFILE_SCOPE` / `PROFILE_SECTIONS` / `PROFILE_SECTION`。包含時間・自己時間・呼び出し回数。`WIKIGOLF_PROFILING` 未定義ならマクロは `((void)0)` でゼロコスト |
| GPU スコープ | `ScopedGpuTimer`。TIMESTAMP_DISJOINT + TIMESTAMP の 2 点。`GraphicsDevice` が 8 フレーム分のリングで保持（`kGpuQueryBufferCount = 8`、9f765b5 で導入）。結果は数フレーム遅れで回収（最大 16 フレーム `kMaximumGpuLatencyFrames`） |
| 同名スコープ統合 | 同じ名前の GPU スコープは合算（`AccumulateGpuScope`、18dd902 で導入） |
| パイプライン統計 | 8 フレームごと（`kPipelineStatisticsInterval = 8`）に IA 頂点・IA プリミティブ・VS 呼び出し・ラスタライズ済みプリミティブ・PS 呼び出しを取得。20b39f0 から GPU スコープ単位で取れる |
| 軽量 GPU フレーム時間 | `m_gpuFrameTimers`。常時有効で `GetLatestGpuFrameMs()`（芝の負荷追従制御が使う） |
| プロセス指標 | 250ms ごとに CPU%、ワーキングセット、プライベートメモリ |
| 統計 | `BoundedStatistics`: 4096 サンプルまで厳密なパーセンタイル、超えたら xorshift のリザーバサンプリング。直近 512 フレームは詳細をメモリに保持 |
| ログ | 1 秒ごとに `Perf` 行（FPS、CPU 平均/p95/最大、GPU 平均/p95、自己時間上位 6 スコープ） |

出力ファイル（`profiling/` のセッションフォルダ）:
- `performance_frames.csv`: frame, scene, cpu_frame_ms, fps, profiler_overhead_ms, process_cpu_percent, working_set_mb, private_mb, entity_count, gpu_valid, gpu_frame_ms, ia_vertices, ia_primitives, vs_invocations, ps_invocations, process_metrics_sampled, pipeline_stats_valid, gpu_query_latency_frames
- `performance_scopes.csv`: frame, scene, domain, name, inclusive_ms, exclusive_ms, calls, function, file, line ＋（20b39f0 で追加）ia_vertices, ia_primitives, vs_invocations, rasterized_primitives, ps_invocations（統計を取っていないフレームは空欄）
- `performance_counters.csv`、`performance_slow_frames.csv`（CPU フレーム ≥ 1000/60 ms、自己時間上位 8 スコープ）、`performance_summary.txt`（シーン別 avg/p50/p95/p99/max、CPU/GPU スコープの順位、遅い 20 フレーム）

### 2.2 計測基盤の導入時系列
| 日付 | ハッシュ | 内容 |
|---|---|---|
| 2026-06-16 | bb04b2c | 各リソースロード（Mesh/Texture/Shader/Audio）の所要時間ログ、シーン遷移とビルドステップごとの経過時間、RenderSystem の描画統計（描画数、スキップ理由）の定期ログ、WikiShortestPath のプロファイル。+1108/-156 行 |
| 2026-08-05 | c4ee756 | 詳細プロファイラー導入（+611/-52）。スコープ階層、カウンター、GPU 提出、プロセス指標 |
| 2026-08-14 | 9f765b5 | GPU タイムスタンプのリング、`Render.Offscreen / Skybox / Meshes / UI2D / SceneOverlay` の段階別 CPU+GPU スコープ、`GPU.DriverIsWarp` / `GPU.DedicatedVideoMemoryMB` カウンター、アダプタ情報ログ |
| 2026-09-10 | 27d1fe1 | ImGui のプロファイラー履歴・詳細グラフ（`DebugProfilerHistory/Inspector`、テスト `test_debug_profiler_history.cpp`） |
| 2026-11-04 | 18dd902 | `PROFILE_SECTIONS` と同名 GPU スコープの合算、`test_profiler_output.cpp` +17 行 |
| 2026-11-07 | 34e940e | 自動ショット `WIKIGOLF_DEBUG_AUTO_SHOT=秒`（`ShotController::UpdateDebugAutoShot`、パワー 0.7、インパクトはパーフェクト付近、3 秒待っても帯に入らなければ強制的に打つ）。計測を無人で同じ条件にするため |
| 2026-11-07 | e166ef3 | `tools/bench/Run-Benchmark.ps1`（94 行）追加 |
| 2026-11-07 | ef52787 | `-Preset` で `save\settings.ini` の GraphicsPreset/RenderScale/MSAA/FXAA を一時的に書き換えて走らせ、終了後に復元 |
| 2026-11-07 | dc01d31 | AMD GPU タイマーのバグ修正、`WIKIGOLF_DEBUG_START` 等のデバッグ自動起動、`WIKIGOLF_DEBUG_GRASS_FULL=1`、コース自動開始 |
| 2026-11-08 | 20b39f0 | GPU スコープ単位のパイプライン統計、ベンチの階層 GPU 表（Tri(k) / VS(k) / PS(k)） |
| 2026-11-08 | a8bdfa1 | `-Record`（ffmpeg ddagrab で録画）、`BenchRecording.ps1`（123 行）、`docs/gpu-profiling-and-bench-recording.md` |

### 2.3 AMD で GPU タイマーが取れなかった問題（dc01d31）
- 変更前: `ResolveGpuProfilerQueries` が Disjoint クエリの結果だけで `sample.valid` を決め、タイムスタンプを `D3D11_ASYNC_GETDATA_DONOTFLUSH` で読んでいた。タイムスタンプが `S_FALSE`（未到着）だと無効サンプルとして消費してしまっていた。
- 原因（コードのコメント）: 「AMD のドライバは Disjoint の結果を先に返し、タイムスタンプが後から揃うことがある」。
- 変更後: Disjoint が OK でも start/end のどちらかが `S_FALSE` なら `continue`（消費せず次のフレームで再度待つ）。有効条件は「Disjoint OK・周波数 ≠ 0・両タイムスタンプ S_OK」。
- 効果: AMD 系 GPU で GPU 時間が取れるようになった。数値は記録なし。

### 2.4 ベンチ手順（`tools/bench/Run-Benchmark.ps1`、`docs/gpu-profiling-and-bench-recording.md`）
- 引数: `-Course -Seconds（既定 75）-Frames（既定 600）-AutoShot -Preset -GrassFull -Record`。
- 実行: 環境変数を設定し `build-perf\Release\WikiGolf.exe` を起動、`-Seconds` 秒で自動終了。シーン `WikiGolfScene` かつ `gpu_frame_ms > 0` のフレームの末尾 `-Frames` 枚を集計。
- 出力: GPU 平均/p50/p95、CPU 平均、FPS 平均、階層 GPU スコープ表（Tri(k)/VS(k)/PS(k)）、`GrassBudget|DrawCalls$|Text\.` に合うカウンター、自動ショットのログ行数。
- ビルド: `-DWIKIGOLF_DEBUG_TOOLS=ON -DWIKIGOLF_PROFILING=ON`。
- プリセット指定値: LOW 0.6/MSAA1/FXAA ON、MEDIUM 0.8/1/ON、HIGH 1.0/1/OFF、EXHIGH 1.0/4/OFF、ULTRA 1.0/8/OFF。

### 2.5 診断の考え方（docs 1.2 / 1.3 の要約）
- CPU フレーム時間 ≒ GPU 時間なら GPU 待ち。ここから先はスコープ別に比べる。
- **画素あたりのコストで比べる**（ms ÷ PS 呼び出し数 = ns/pixel）。解像度やカバー率が違っても比べられる。
- PS 呼び出し数 ≒ 画面画素数なら重ね塗り（オーバードロー）は無い。
- 地形の画素コストは約 5.6 ns/pixel、DXBC 約 800 命令【記載】。
- A/B は交互に 2〜3 周。外れ値は取り直す。アブレーションは正規表現で該当コードを消して比べる。
- 命令数: `fxc /T ps_5_0 /E main /O3 /Fc out.asm TerrainPS.hlsl` の "Approximately N instruction slots used"。

---

## 3. 時系列（コミットごと）

### 3.1 2026-05〜06 地ならし（ロード分散・物理の空間グリッド）
**70e0e7f（2026-05-24）** テクスチャ生成の 1 フレームあたりタイルサイズを縮小してロード中の負荷を分散。数値は記録なし。

**9d46800（2026-06-08）** ミニマップのリンク穴アイコンを重要度（ターゲット/プレイ可能）でフィルタ。`WikiPageLoader` のビルドをインクリメンタル化（大量リンクの負荷分散）。最短経路探索の結果をキャッシュし代表リンクだけ評価。数値は記録なし。

**18df7da（2026-06-12）** インゲーム最適化（13 ファイル +662/-291）。物理の最初の空間グリッド。
- ボトルネック: 物理が毎フレーム、全静的ボディを総当たりしていた（変更前 `PhysicsSystem.cpp` に `for (auto &other : staticBodies)` の全走査）。サブステップも固定 4。
- 変更: `HoleSpatialGrid`（セル 5.0m）、`StaticBodySpatialGrid`（セル 8.0m）を新設。キーは `(x<<32) ^ z` の 64bit、`GridCoord = floor(値/セル)`。静的ボディは AABB が重なる全セルに登録し、クエリで重複を除く。サブステップを球の速さで可変化（<0.75m/s → 1、<8m/s → 2、それ以外 4、静止して打てる状態なら 0）。`PhysicsPerfStats`（terrainSamples / holeCandidates / staticCandidates / staticChecks）でログ。
- 同コミットで RenderSystem に「半透明は 220m 超を捨てる」を追加、MapSys にミニマップ範囲外（`orthoWidth*0.5 + 12`）のスキップ。
- 数値: 記録なし。
- 注意: この時点のグリッドは毎フレーム作り直し（1ad6107 でキャッシュ化）。静止判定の `subSteps = 0` は、現行コードでは見当たらない（`kSlowSubSteps = 1` が最小）。いつ消えたかは未確認。

**bb04b2c（2026-06-16）** 計測ログの拡充（2.2 参照）。TerrainPS のマテリアル層選択とサンプリング処理の整理（+9/-… 行）。

### 3.2 2026-07-09 6ee5f1a: D3D11 ハードウェアインスタンシング導入
- 日付/規模: 2026-07-09、50 ファイル +1712/-352。
- ボトルネック（コードから）: 変更前の `RenderSystem` は、エンティティごとに `DrawRenderer`（cbuffer を Map して `mesh->Draw`）を呼んでいた。不透明のクエリ → 半透明のクエリの順で、同じメッシュが何百個あっても同数のドロー。
- 変更前→後:
  - 変更前: 1 エンティティ = cbuffer Map 1 回 + ドロー 1 回。
  - 変更後: `RenderKey{mesh, shader, textureSRV, normalMapSRV, blendMode, isTransparent}` で `unordered_map<RenderKey, vector<RenderInstance>, RenderKeyHash>`（`opaqueBuckets` / `transparentBuckets`）に集約。バケットごとにインスタンスデータを StructuredBuffer へ書き込み、`DrawIndexedInstanced` を 1 回。
- コード要点:
  - `InstanceData = {XMFLOAT4X4 world; XMFLOAT4 color; XMFLOAT4 flags}` = **96 バイト**（導入当初。現行の 160 バイトは 5ea137c で prevWorld を足した後の値）。
  - `checkInstancedBuffer`: 初期 8192 要素、倍々、`D3D11_USAGE_DYNAMIC`、構造化バッファ、SRV を VS の t15 へ。
  - `BasicVS` / `BasicPS`: 旧 cbuffer の `World` / `MaterialColor` / `MaterialFlags` を `*_unused` に退役させ、`StructuredBuffer<InstanceData> g_instances : register(t15)` と `SV_InstanceID` で読む。マテリアルフラグは `TEXCOORD4` で PS へ渡す（`output.materialFlags.w = inst.Color.a`）。
  - 当時のインスタンス対象は `Basic` と `Particle` のみ（`supportsInstancing = key.shader==basicHandle||particleHandle`）。それ以外は従来の 1 つずつの経路。
  - 同コミットで `FlagVS/PS` と `ProceduralFlag.cpp`（旗の布）、`ParticleVS` のインスタンス化も追加。
  - 半透明は当時、`unordered_map` の列挙順で描いていた（深度ソート無し）。現行は奥から手前の `stable_sort`。
- 同コミットの別件: FullHD 1920x1080 起動、UI を仮想 1280x720 へスケーリング、DB を 3 分割（2.2GB）。
- 数値: ドロー数・フレーム時間とも前後の記録なし。

### 3.3 2026-08-07 1ad6107: 地形メッシュ描画・近傍物理の最適化
- 規模: 13 ファイル +554/-116（RenderSystem +105、WikiTerrainSystem +157、WikiPageLoader +48、MeshRenderer.h +19、PhysicsSystem 他）。
- **(a) CPU カリング**（RenderSystem）: 変更前は距離判定が半透明の 220m だけ。変更後、収集時に
  1. `r.maxDrawDistance > 0` かつ距離の 2 乗が超過 → `lodDistanceSkipped`
  2. `Mesh::GetBounds()`（BoundingSphere）をワールド変換し `boundsScale` を掛け、`worldFrustum.Contains() == DISJOINT` → `frustumSkipped`
  を追加。視錐台は `BoundingFrustum::CreateFromMatrix(proj)` を逆ビュー行列で変換。`RenderSystem.CollectAndBucket` / `RenderSystem.SubmitDraws` のスコープと `Render.*` カウンター 13 種を新設（後の計測の目印）。
- **(b) 旗の共有メッシュ**: `FlagCloth` シェーダーをインスタンス対象に追加（`supportsInstancing` に `flagClothHandle`）。`FlagVS`、`ProceduralFlag.cpp` を変更して 1 つの共有メッシュを全旗で使う。穴（リンク）の数だけ旗が立つので効く対象。詳細な頂点数は未確認。
- **(c) ミニマップ用の簡易メッシュ**: `MeshRenderer.minimapMesh`、`WikiTerrainSystem` +157 行で、ミニマップ専用の簡略化した地形メッシュを生成。
- **(d) 物理の空間キャッシュ**（`PhysicsSpatialCache.h`）:
  - 変更前（18df7da の状態）: 毎フレーム全穴と全静的/動的ボディをクエリし、2 つのグリッドを作り直していた。静的グリッドのクエリ半径は `max(12, radius + cellSize)`。
  - 変更後: グリッドをワールドのグローバル `PhysicsSpatialCache` に持ち、**`terrainData` ポインタ・`currentPage`・穴の数・最初/最後の穴のエンティティが変わったときだけ**再構築（`needsRebuild`、カウンター `Physics.SpatialCacheRebuilt`）。毎フレーム集めるのは動的ボディだけ。静的グリッドのクエリ半径は `radius + travelDistance*0.5 + 0.25`、中心はサブステップ中点（`pos - v*subDt*0.5`）。グリッドにはエンティティを保持し、使うときにコンポーネントを引き直す。
  - バグ修正: 静的グリッドのセル半サイズが `abs(size*scale)` で ×0.5 が抜けていた → `*0.5f`。
  - 風は球だけに適用（軌道予測器と同じ式 `windForce = windSpeed*0.1`）。
  - 新カウンター: `Physics.SubSteps / TerrainSamples / HoleCandidates / StaticCandidates / StaticChecks / SpatialCacheRebuilt`、スコープ `Physics.Update`。
- 数値: 記録なし（候補数の前後値も残っていない）。

### 3.4 2026-08-09 d023d5c: 文字・2D UI のバッチ化とキャッシュ
- ボトルネック（コードから）: 文字は毎フレーム、レイアウト生成 + D2D 直接描画。UI が文字だらけのため CPU が重い（数値は記録なし）。
- 変更後の 4 層キャッシュ（`TextRenderer`）:

| キャッシュ | キー | 上限 | 備考 |
|---|---|---|---|
| `m_layoutCache` | `TextLayoutKey`（テキスト、フォント、サイズ float ビット、揃え、幅/高さのビット） | 512 件、LRU（`lastUsedFrame`） | DirectWrite の TextLayout を再利用 |
| `m_rasterCache` | `RasterCacheKey`（テキスト、`TextStyle` の全項目、幅/高さのビット。**位置は含まない**） | 160 件かつ 24MiB（`kMaxRasterCacheBytes`） | プリマルチプライ B8G8R8A8 のオフスクリーンへ描いたものをビットマップとして貼る。余白は 8 + 縁取り（+アウトライン）（+影オフセット）。ClearType は使えないのでグレースケール AA |
| `m_srvBitmapCache` | `ID3D11Resource*` | — | D3D テクスチャ → D2D ビットマップ。ComPtr を保持してアドレスの使い回し事故を防ぐ |
| `FontManager` | サイズの float ビット | — | 以前は整数に丸めたサイズがキーだった |

- `UIRenderSystem.h` の `UpdateStability`: エンティティの text/style/width/height が `kStableFrameThreshold = 3` フレーム変わらなければ `RenderTextCached`（ラスターキャッシュ経由）、変わったら `RenderText`（直接）。カウンター `Text.RasterCacheDraws` / `Text.DirectDraws`。
- ビットマップが 24MiB 超、または `CreateBitmap` 失敗なら直接描画へフォールバック。
- `ScreenFade` を `BasicVS` + フレームごとの cbuffer から `FullscreenVS` へ変更。
- 数値: 記録なし。

### 3.5 2026-08-14 9f765b5: ミニマップ・オフスクリーン描画の最適化
- ボトルネック: ミニマップを毎フレーム 720x720 で、フル機能のシェーダー（ノイズ・ライティング）で描いていた。
- 変更前→後:

| 項目 | 変更前 | 変更後 |
|---|---|---|
| 解像度 | 720x720 | **256x256**（`MapSys::Initialize(device, 256, 256)`）。画素数は約 12.3% 【概算：256²/720²】 |
| 描画頻度 | 毎フレーム（要求と描画が同じ関数） | `UpdateMinimap` は要求だけ（`m_minimapRenderPending`）。`Scene::RenderOffscreen` フックの `RenderPendingMinimap` が、変化があったときだけ描画 |
| シェーダー | 通常メッシュのシェーダー | 専用 `MinimapVS` / `MinimapPS`（ノイズ・ライティング無し、alpha 0.02 未満クリップ） |
| ドロー | エンティティごと | インスタンス化（`MapInstanceData` 96B、キー `(minimapMesh, textureSRV, mode)`、バッファ初期 256 要素から倍々） |
| 対象 | 全メッシュ | 有効な `minimapMesh`（簡易メッシュ）を持つものだけ |

- 再描画の条件: 初回、`fieldWidth`/`fieldDepth` の変更、`GolfGameState::moveCount` の変化（ページが変わった）、ズーム変化 > 0.0001、スパン変化 > 0.01、中心移動 > max(0.05, span/256 × 1px)。マップ表示中は再描画しない。非表示・マップ表示を閉じたらフラグをリセット。
- 読み書きの同時使用を避けるため、描画前に SRV を外す。
- テスト: `test_map_view_utils.cpp`。
- 数値: 記録なし（画素数の比は上記の概算だけ）。
- 同コミットで計測基盤も導入（2.2 参照）。

### 3.6 2026-09-01 7971a91 / 2026-09-02 3956187: 画質設定・レンダースケール・VRAM 推定
- 7971a91（9/1）: 設定画面（解像度、ウィンドウモード、Render Scale、VSync、FPS 上限、FXAA、MSAA、FPS 表示）を追加し `settings.ini` へ保存。`GraphicsDevice` が 3D を**内部解像度のオフスクリーン**へ描き、MSAA 解決 → FXAA → バックバッファへアップスケールする構成にした。TAA は枠だけ。UI は等倍スケール（レターボックス）。
- 3956187（9/2、19 ファイル）: 画質プリセットと VRAM からの自動選択。ポストプロセス定数を `GraphicsDevice` へ集約、`GetAdapterName` / `EnumerateAdapters`（次回起動で GPU を選べる）。Medium 以下は低ポリの草パッチ（`grass_patch_low_*`）、Low は草を出さない（当時）。
- 後者の数値: 記録なし。

プリセット表（`GraphicsPreset.h` / `GrassFieldRules.h` / `SkyGlobeLayout.h` の現行コード）:

| プリセット | レンダースケール | MSAA | FXAA | 芝 ラフ（密度/m²、r0、最大） | 芝 短い芝（密度/m²、r0、最大） | 空の地球儀 |
|---|---|---|---|---|---|---|
| Low | 0.60 | 1 | ON | 無効 | 無効 | 非表示 |
| Medium | 0.80 | 1 | ON | 900、6、35 | 4000、3、19 | 表示・距離 LOD・minLod 1 |
| High | 1.00 | 1 | OFF | 1800、8、40 | 10000、4、21 | 表示・距離 LOD・minLod 0 |
| ExHigh | 1.00 | 4 | OFF | 2600、10、44 | 16000、5.5、21 | 距離 LOD なし |
| Ultra | 1.00 | 8 | OFF | 4000、12、52 | 20000、7、21 | 距離 LOD なし |

- 自動選択（`InferGraphicsPresetFromVideoMemory`）: VRAM ≤1GiB → Low、≤2GiB → Medium、≤4GiB → High、≥15.5GiB（15×1024+512 MiB）→ Ultra、それ以外 → ExHigh。
- カスタム時の芝プリセット推定（`InferCustomVegetationPreset`）: スケール ≤0.70 → Low、≤0.85 → Medium、MSAA ≥8 → Ultra、≥4 → ExHigh、それ以外 High。
- `ApplySelectedGraphicsPreset`: Custom 以外は TAA/DLSS を OFF。Ultra は vsync ON・FPS 上限なしを強制。`SetRenderScale` は 0.5〜1.0 にクランプして Custom 扱い。レンダースケールの選択肢は 0.5/0.6/0.7/0.8/0.9/1.0。
- LOW のときだけ軽量ポスト（`lightPostProcess`、20b39f0）: ブルーム OFF、シャープ 0。
- 芝のしきい値: 層ごと「全密度を保つ距離 r0」「消えきる距離」「最大 blade 高さ」。ラフ層タイル 2.0m / 高さ 0.32、短い芝層タイル 1.0m / 高さ 0.06。負荷追従は目標 14.0ms（`GrassGpuLoadController`）。詳細は芝の章。

### 3.7 2026-09-01 a3e911a: 草バッチ走査と警告ログ（旧方式）
RenderSystem の草バッチ走査と警告ログを軽くした（8 ファイル +155/-8、`test_logger_warning_output.cpp` 追加）。旧方式の話で、新方式（GPU 駆動）への置き換え後は廃止。数値は記録なし。

### 3.8 2026-09-09 4b9bc68 / 2026-11-12 be6b7cc: 着地後の物理の倍速（待ち時間の短縮）
- 目的: 描画負荷ではなく**体感の待ち時間**の短縮。ただし性能の設計判断として物理を速く進める。
- 4b9bc68（9/9）: `BallFastForwardTimer` / `BallFastForwardIndicator` / `BallFastForwardState`。着地後 10 秒で 1.5 倍、15 秒で 2.0 倍（UI 画像 `ui_speedup_1_5x` / `ui_speedup_2_0x`）。
- be6b7cc（11/12）: 4 段へ拡張。現行 `BallFastForwardState.h`:

| 段階 | 着地後の経過秒 | 倍率 |
|---|---|---|
| Normal | < 10.0 | 1.0 |
| Speed1_5x | 10.0〜 | 1.5 |
| Speed2_0x | 12.5〜 | 2.0 |
| Speed4_0x | 15.0〜 | 4.0 |
| Speed8_0x | 17.5〜 | 8.0 |

- 実装: `WikiGolfScene::StepPhysics` が `MoveBalls` へ `dt * 倍率` を渡す。ゲームジュースのスロー（`ConsumeTimeScale`）が <1 のときはそちらを優先。
- **疑わしい点（未確認）**: `MoveBalls` の先頭で `clampedDt = min(dt, kMaxSimulationDeltaTime = 0.033)` を掛けているので、1 フレームで進む物理時間は最大 33ms。60 FPS（dt ≒ 16.7ms）では 8 倍 × 16.7 = 133ms が 33ms に切られ、実効は約 2 倍になる計算。8 倍が実効するのは dt ≤ 約 4.1ms（約 240 FPS 以上）のとき。実機で倍率が効いているかは未確認。
- 倍速でもサブステップ数は球の速さで決まる（1 / 2 / 4）。
- テスト: `test_ball_fast_forward_state.cpp`（be6b7cc で +46 行）。
- 数値（所要時間の短縮量など）: 記録なし。

### 3.9 2026-09-12 58ac89d: HTML タイル描画の部分木カリング（litehtml パッチ）
- 対象: 記事 HTML を litehtml でレイアウトし、Direct2D でタイル（高さ 512px）ごとにテクスチャへ描く処理（コース地形のテクスチャ生成）。
- 変更前→後: 変更前は各タイルの描画で、画面外の子要素まで `draw_children` が全走査。変更後は、`render_item::cache_redraw_box()` が各要素の「再描画ボックス」（自分 + padding + border、`overflow: visible` なら子の箱も包含、`position: fixed` は除外）を木に事前計算し、`draw_children` が**クリップ矩形と交差しない部分木を丸ごとスキップ**する（`does_intersect(clip, true)`）。`cmake/patches/litehtml-render-subtree-culling.patch`（67 行）を `cmake/ApplyGitPatch.cmake`（32 行）で適用。`document.cpp` のレイアウト後に `m_root_render->cache_redraw_box()` を呼ぶ。
- 同時に計測用スコープを追加: `HTMLTile.WaitForLayout / FinalizeLayout / Total / CreateRenderTarget / DrawTree / EndDraw / CreateTexture / CopyAndGenerateMips / Finalize`、カウンター `HTMLTile.TextDraws / ImageDraws / ShapeDraws`（draw_text / draw_image / draw_solid_fill / draw_borders / draw_list_marker のカウント）。
- テスト: `test_course_html_d3d.cpp` に「各タイルが描画内容を保持している」判定を追加（カリングで描き漏らしていないことの確認）。
- 数値: 記録なし。`docs/html-course-rendering.md` に「Windows/Direct2D/WARP テストとゲーム実機の見た目・性能測定は未実行」とある。

### 3.10 2026-09-12 26c6f52 / 2026-09-14 aa0624b: シャドウの導入と最適化
- 26c6f52（9/12）: 影の導入。カスター選別は距離 `kShadowCoverage*0.72 + radius`（= 64.8m + 半径）だけ。受け側は `ShadowSampling.hlsli` の 3x3 PCF（9 サンプル）、バイアスは `lerp(0.0018, 0.00045, normalLight)`、可視度を `lerp(0.38, 1.0, visibility/9)` で影の濃さに変換。
- aa0624b（9/14）: シャドウカリング・視錐台判定・ミニマップテクスチャ描画の最適化。
  - 新 `ShadowCulling.h`: `kCasterDistance = 50`、`kScreenMargin = 8`、`ShouldRenderFrame(isMapView) = !isMapView`（マップ表示中は影パスを丸ごとスキップ）、`IsNearFocus`（XZ 距離 ≤ 50 + 半径）。さらにカメラ視錐台（半径 + 8）と交差するものだけ。
  - ミニマップの描画条件整理（`IsMinimapRenderable()`）、`MapSys` のサンプラーを ANISOTROPIC(8) へ。
  - 同コミットは草の風の渦の見た目調整も含む（性能目的ではない）。
  - テスト: `test_map_view_utils.cpp`（「map view skips the shadow pass」「shadow casters are limited to the nearby 50 meter area」）。
- 数値: 記録なし。影の描画は現在もインスタンス化されていない（1 キャスター 1 ドロー）。LOW で影は約 1ms、ドロー 600〜1100 本のうち 2/3 が地形【記載】（docs 2.3）。
- 20b39f0（11/8）で影を `GPU.ShadowMap.Terrain` / `.Other` に分割、カウンター `Shadow.TerrainDrawCalls` / `Shadow.DrawCalls` を追加。

### 3.11 2026-09-15 5ea137c: TAA / TAAU / DLSS
- 規模: 38 ファイル +2562/-238。新規 `TAAPS.hlsl`、`TemporalVelocity.hlsli`、`VelocityResolvePS.hlsl`、`GraphicsDeviceTemporal.cpp`（419 行）、`DlssUpscaler.cpp/h`（NVIDIA NGX）、`AntiAliasingMode.h`、`test_anti_aliasing_mode.cpp`。
- 性能の意味: 低い描画解像度（レンダースケール）で描いても、数フレーム分の情報を蓄積して出力解像度の品質に近づける（TAAU）。DLSS 対応 GPU では DLSS、使えなければ TAA で代替。
- 仕組み（コードから）:
  - ジッター: Halton(2,3) 列で描画解像度ピクセル単位の ±0.5 を投影行列に加える（`ApplyProjectionJitter`）。カリングにはジッター無しの行列を使う（`SetTemporalCameraViewProjection`）。
  - 速度: 不透明メッシュの描画時に RT1（`R16G16B16A16_FLOAT`）へ物体の動きを書く（半透明はブレンドで RT1 の書き込みマスクを 0）。`InstanceData.prevWorld`（前フレームのワールド行列）が必要になったので 96 → 160 バイト。`VelocityResolvePS` が深度と合わせてカメラの動きを足し、解決済み速度（`R16G16_FLOAT`、DLSS の入力形式）にする。
  - TAA（`TAAPS.hlsl`）: YCoCg で近傍の分散クリップ（`kClipGamma = 1.25`）、履歴は 5 タップの Catmull-Rom 再サンプリング、静止時のブレンド 0.1（`kBaseBlend`）、大きく動くと 0.25（`kMotionBlend`、6px で到達）、下限 0.02。描画解像度が出力より低いときは出力画素に近いジッターのサンプルを重く混ぜる。
  - MSAA とは併用しない（速度・深度をシェーダーが読むため）。
  - ミップバイアス: `log2(描画幅/出力幅)`。
  - シャープ: 通常 `clamp(downscale*1.5, 0, 0.6)`、TAA `clamp(downscale, 0.2, 0.45)`、DLSS 0、LOW 0。
  - DLSS 画質モード: 描画スケール 0.5 / 0.58 / 0.67 / 1.0（`kDlssRenderScalePresets`）、0.835 以上は DLAA。
  - 排他選択: Off / FXAA / TAA / DLSS / MSAA2 / MSAA4 / MSAA8（`ResolveAntiAliasingMode`、旧設定で複数が ON の場合は MSAA > FXAA > DLSS > TAA の優先）。
- 数値: 記録なし。

### 3.12 2026-11-04 3da41a1: FPS 上限をフレームペーサーに置き換え
- 変更前: `sleep_for(目標 - 経過)` で待つ方式。ヘッダコメントに「上限 60 で実測 56 FPS 程度」【記載】。誤差が積もる（スリープの分解能が粗い）ため。
- 変更後（`core/FramePacer.h`）: 絶対時刻の締め切り方式。`NextDeadline(previous, now, period)` は `previous + period`、ただし `next + period < now`（1 周期以上遅れた）なら now にリセット。締め切りの 2ms 手前（`kSpinMargin`）までスリープし、残りは `yield` でスピン。上限を変えたらリセット。`fpsLimit <= 0` は待たない。
- テスト `test_frame_pacer.cpp`: 定時どおり進む、1 周期以内の遅れは取り戻す、長いヒッチ（500ms）はリセット、上限なしでは `Wait(0)` を 1000 回で 100ms 未満。
- 効果: 「56 FPS 程度」→ 上限値に近づく。変更後の実測値は記録なし。

### 3.13 2026-11-07 9b30a9b: 文字の縁取りの形を使い回す
- ボトルネック: 縁取り（アウトライン）付き文字は、毎フレーム文字のアウトライン形状（`ID2D1Geometry`）を作り直していた。
- 変更: `TextLayoutEntry` に `outline`（ジオメトリ）、`outlineXBits/YBits`、`hasOutline` を追加。グリフアウトラインを集めるコレクタ（`layout->Draw(... GlyphOutlineCollector)` → `BuildGroup()`）の結果を、描画位置（left, top）のビットが変わらない限り再利用。
- 効果: タイトル画面のボタン描画が 1 フレーム約 1.7ms → 約 0.7ms 【記載】（コミットメッセージ）。
- 関連: 1bd126e（11/12）で「クラブ切替時に折り返し行の縁取りだけが残る」不具合を修正（キャッシュの副作用の修正）。

### 3.14 2026-11-07 dc01d31: 610M の MEDIUM で重い箇所を軽くし、計測を自動化
キャンペーンの起点。変更は 7 つ（詳細は 4 章の表）。要点だけ:
1. AMD GPU タイマーのバグ修正（2.3）。
2. `CreateMippedTexture2D`: 読み込んだ 3D テクスチャすべてに CPU のボックスフィルタで完全なミップチェーンを生成（スレッドセーフ、`GenerateMips` 不使用）。地形テクスチャ配列は `MipLevels = 0` + `GENERATE_MIPS` + `GenerateMips`。
3. TerrainPS: `kDetailWeightEpsilon = 0.001` 以下の重みの面（バンカー砂の粒・さざ波・きらめき、フェアウェイ/ラフ/グリーンの繊維）は `[branch]` で計算を飛ばす。
4. 文字ラスターキャッシュを実際に描いた範囲に縮小（`GetOverhangMetrics` から `coverLeft/Top/Right/Bottom`、背景余白 8）。幅指定のない UI 文字が画面全体の透明ビットマップになっていた不具合（コメント「内蔵 GPU では UI だけで十数 ms」）の修正。
5. 空の地球儀の画質別設定（`GetSkyGlobeQuality`、3.6 の表）。
6. `GetOrCreateTintedBitmap`: 色変換済みビットマップを（元ビットマップ, RGBA8 色）ごとにキャッシュ（≤128px、最大 256 件、輝度行列 0.2126/0.7152/0.0722 × 色、HIGH_QUALITY_CUBIC）。**ミニマップのリンク穴アイコンの UI 描画 71ms → 0.9ms** 【記載】。
7. デバッグ自動起動（`DebugAutoStart.h`: `WIKIGOLF_DEBUG_START=golf|game|settings|result`、`WIKIGOLF_DEBUG_EXIT_AFTER=秒`、`WIKIGOLF_DEBUG_GRASS_FULL=1`、コース自動開始）。テスト `test_terrain_generation.cpp` +19 行（地球儀の画質）。

### 3.15 並列化によるロード短縮（関連・簡易）
- 1a18dff（11/7）地形テクスチャ配列の各層の PNG 展開を並列化、5bc3fed（11/7）背景の山並み生成を並列化し法線用の近傍は標高だけ求める、39df441（11/13）記事ローディング短縮。ロード時間の章（別担当）に詳細。ここでは数値なし（記録なし）。

---

## 4. 610M 最適化キャンペーン（2026-11-07〜08）の詳細

### 4.1 コミット順の進行（コミットメッセージの数値は全て【記載】）

| コミット | 日付 | 主な変更 | 前 → 後 | 条件 |
|---|---|---|---|---|
| 9ba2271 | 11/7 | 記事オーバーレイを地形 PS に統合 | GPU **28.8 → 24.1 ms** | 610M・MEDIUM・「日本」 |
| 01ec12a | 11/7 | 地形の深度プリパス | GPU **24.1 → 19.8 ms**。地形 **14.8 → 9.2 ms** + 深度プリパス 1.0 ms | 同上 |
| 20b39f0 | 11/8 | 空を残り画素だけに、地形の繊維計算省略、オーバーレイ fbm 削減、LOW の軽量ポスト | MEDIUM ≒ **0.9 ms/フレーム短縮**（空 0.79 → 0.13 ms、地形の画素あたり 6〜10% 減）。LOW 平均 **11.05 ms（約 90 FPS）**、ポスト 1.0 → 0.45 ms、アップスケール 1.15 → 0.5 ms | 610M・「日本」・ショットあり、変更前後を交互に計測 |
| dc01d31 | 11/7 | ミニマップ穴アイコンのキャッシュ ほか | UI **71 → 0.9 ms**（穴アイコン） | 同上 |

合計（MEDIUM）: 28.8 → 19.8 ms（9ba2271 と 01ec12a の合計）。ここから 20b39f0 で約 0.9ms 減（19.8 から引くと約 18.9 ms、ただしこの 18.9 は引き算の概算で、コミットメッセージにはその数値は書かれていない）。docs の最終まとめ（2.1 / 2.2）では **MEDIUM 約 20 ms（約 50 FPS）**、**LOW 約 11 ms（約 90 FPS）** 【記載】。

### 4.2 各施策の中身（差分から）

**(1) 9ba2271 記事オーバーレイの統合**
- 変更前: 地表の記事（Wikipedia ページ）の見た目を、地形の上に**もう 1 枚のメッシュ**（乗算ブレンド、BasicPS）として重ね塗り。画面全体で 2 回塗る。
- 変更後: TerrainPS 内でオーバーレイテクスチャ（t2 / s2）を読んで合成。新 cbuffer `ArticleOverlayUv`（`u = x*X + 0.5`、`v = z*Y + Z`、`X == 0` ならオーバーレイ無し）。ノイズは `OverlayHash21 / OverlayNoise2d / OverlayFbm`（最初は 4 オクターブ）、クリップ alpha ≥ 0.02、`overlayShade = (fbm - 0.5) * 0.07`、ライティングは地形で計算済みの影を再利用 `saturate(diffuse*shadow + 0.3)`。
- 旧オーバーレイメッシュはミニマップ専用に残す（`MeshRenderer.drawInMainPass = false`、`articleOverlaySRV`、`articleOverlayUv`）。
- テスト: `ComputeArticleOverlayUv` が旧オーバーレイ頂点の UV と一致すること（最大誤差 < 1e-4、空タイルは X == 0）。`test_terrain_generation.cpp`。
- 効果: 28.8 → 24.1 ms【記載】。

**(2) 01ec12a 地形の深度プリパス**
- 背景: AMD では `discard` を含む PS は early-Z が効かない（調査メモの前提。Intel 内蔵も同様かは未確認）ため、重い地形 PS が重なった画素ごとに実行される恐れがある。
- 変更後: 先に深度だけを書く 2 種のプリパス。`TerrainDepthPS.hlsl`（`ClipGolfCupOpening` を呼ぶ、カップの穴がある場合）と `TerrainDepthFastPS.hlsl`（空の `main`）。VS は本描画と同じ `TerrainVS`（深度が完全一致するため）。タイルごとに `MeshRenderer.terrainBoundsXZ`（minX, minZ, maxX, maxZ）とアクティブなカップ（`cup.w + 0.5` の余白）の重なりを調べ（`key.terrainCupClip`）、重なるタイルだけ discard 版。本描画の TerrainPS から `discard` を除き、深度比較を `D3D11_COMPARISON_EQUAL`（書き込み OFF、`depthEqualState`）にして、**最前面の画素だけを 1 回塗る**。
- 効果: 24.1 → 19.8 ms、地形 14.8 → 9.2 ms + プリパス 1.0 ms【記載】。

**(3) 20b39f0 空・繊維・fbm・LOW ポスト**
- 空: DX_GAME.cpp にあった空の描画を `RenderSystem` へ移し、不透明の後、深度テスト LESS_EQUAL・書き込み OFF・深度 1.0 で描く（地形が塗った画素は走らない）。0.79 → 0.13 ms【記載】。
- 地形の繊維: `ProceduralDetailFade(pixelFootprint, 11.0f) > 0` でなければ（最も粗い 11/m の繊維が既に消えている距離）繊維の計算を丸ごと省略。画素あたり 8% 減【記載】。
- オーバーレイ fbm: 4 → 2 オクターブ、明るさ補正 `+0.09375`（コメント「3・4 段目は明るさを ±0.4% しか動かさない」）。LOW で画素あたり 9% 減【記載】（コミットメッセージでは 4 → 2 オクターブが LOW で 9% と記載）。
- LOW の軽量ポスト（`QualitySettings.lightPostProcess`、`graphicsPreset != Custom` かつ有効プリセットが Low）: ブルーム OFF（`params.timeParams.y = 0`、コメント「9 点を読むブルームを省く（610M で約 0.6ms）」）、シャープ 0（コメント「4 点を読む分を省く（610M で約 0.7ms）」）。LOW のポスト 1.0 → 0.45 ms、アップスケール 1.15 → 0.5 ms【記載】。
- 計測基盤: パイプライン統計を GPU スコープごとに（2.1）、`GPU.ResolveScene.*`、`GPU.Meshes.Transparent.*`、`GPU.Meshes.Terrain.Field/Backdrop`、`GPU.ShadowMap.Terrain/Other` を新設、ベンチに階層表。

**(4) dc01d31 のその他**: 3.14 の 2〜6。

### 4.3 効いたもの / 効かなかったもの（全表）

出典はコミットメッセージと `docs/gpu-profiling-and-bench-recording.md` 2.1〜2.3、`docs/grass-gpu-driven-design.md` 12 章。条件は上記の 610M（芝のみ RTX 4070 Laptop）。

効いたもの【記載】:

| 施策 | 効果 | 備考 |
|---|---|---|
| 記事オーバーレイを地形 PS に統合（9ba2271） | MEDIUM 28.8 → 24.1 ms | 2 回塗りをやめた |
| 地形の深度プリパス + EQUAL 本描画（01ec12a） | 24.1 → 19.8 ms（地形 14.8 → 9.2 ms、プリパス 1.0 ms） | 重なり塗り排除 |
| 空を残り画素だけ（20b39f0） | 0.79 → 0.13 ms | |
| 繊維の計算省略（20b39f0） | 地形の画素あたり −8% | 距離で消えた層を飛ばす |
| fbm 4 → 2 オクターブ（20b39f0） | LOW の画素あたり −9% | 見た目の差は ±0.4% 未満とコメント |
| LOW ポスト軽量化（20b39f0） | ポスト 1.0 → 0.45 ms | ブルームとシャープを切る |
| LOW のアップスケール軽量化（20b39f0） | 1.15 → 0.5 ms | シャープ 0 でタップ削減 |
| 穴アイコンの色変換キャッシュ（dc01d31） | UI 71 → 0.9 ms | 色変換済みビットマップを毎回作り直していた（コードからの推測） |
| 縁取り形状キャッシュ（9b30a9b） | 1.7 → 0.7 ms | タイトルのボタン |
| 文字ラスターを実範囲に縮小（dc01d31） | 内蔵 GPU で UI 十数 ms の原因を除去 | 数値は「十数 ms」という記述のみ、前後値は記録なし |
| MEDIUM の芝の自動間引き | GPU > 14 ms で間引く（芝は全密度で約 1.4 ms） | 負荷追従 |

効かなかった / 効果が逆だったもの【記載】:

| 試したこと | 結果 |
|---|---|
| `[branch]` → `[flatten]` への変更 | **約 +6 ms（悪化）** |
| 画素ごとの `SampleGrad` + 分岐 | 悪化 |
| `SampleBias` への置き換え | 変化なし |
| 法線マップ・影の除去（アブレーション） | ほぼ 0（その箇所は主因ではない） |
| 芝の ExpandCS（近距離の葉を CS で先に展開） | タイトル 4.93 → 4.96 ms（変化なし）、バッファ最大 98MB。採用せず |

LOW に残る重さ【記載】: 地形 5〜7 ms、影 約 1 ms（ドロー 600〜1100 本、うち 2/3 が地形）、半透明 約 1 ms（境界の壁が画面の 40〜100% を覆う）。

### 4.4 キャンペーンで確立した原則（語れる点）
- 内蔵 GPU では**画素あたりの PS コストが支配的**。ドロー数やポリゴン数を減らすより、重い PS を画素に走らせる回数を減らす（プリパス、EQUAL、空の後描き）ほうが効いた。
- 「分岐を `flatten` にすれば速い」という通念が、この PS（約 800 命令）では逆に 6 ms 遅くなった。**測ってから採用する**。
- 計測は交互 A/B、外れ値取り直し、画素あたりで比較、アブレーションで主因を切り分け。

---

## 5. 芝（参考値のみ、詳細は別章）

`docs/grass-gpu-driven-design.md` 12 章【記載】。RTX 4070 Laptop 8GB、AUTO → EXHIGH、MSAA 4x、手動操作のチュートリアル（場面の割合が揃っていないので目安）:

| 項目 | 旧方式 `GPU.Meshes.Grass` | 新方式 `GPU.Meshes.Grass` | 新方式 `GPU.Grass.Compute` |
|---|---|---|---|
| タイトル画面（放置 50 秒） | 平均 2.59 ms | 記録なし（r0 変更前の版で 0.07 ms、参考外） | 0.03 ms |
| 実プレイ | 平均 1.39 ms / p95 2.47 ms | 平均 1.16 ms / p95 2.70 ms | 平均 0.18 ms / p95 0.57 ms |

- 実プレイの p95 は新方式のほうが悪い（2.47 → 2.70 ms）。平均は良くなった。
- 影は 9 点 PCF から 2x2 補間 1 回に（芝の影のみ）【記載】。

---

## 6. 数値総括表

| 項目 | 前 | 後 | 出典 | 条件 |
|---|---|---|---|---|
| 記事オーバーレイ統合 | GPU 28.8 ms | 24.1 ms | 【記載】9ba2271 | 610M・MEDIUM・日本 |
| 地形深度プリパス | GPU 24.1 ms | 19.8 ms | 【記載】01ec12a | 同上 |
| 　うち地形 | 14.8 ms | 9.2 ms（+プリパス 1.0 ms） | 【記載】01ec12a | 同上 |
| 空を残り画素だけに | 0.79 ms | 0.13 ms | 【記載】20b39f0 | 同上・ショットあり |
| 地形の繊維省略 | — | 画素あたり −8% | 【記載】20b39f0 | 同上 |
| fbm 4→2 オクターブ | — | LOW で画素あたり −9% | 【記載】20b39f0 | LOW |
| LOW ポスト | 1.0 ms | 0.45 ms | 【記載】20b39f0 | LOW |
| LOW アップスケール | 1.15 ms | 0.5 ms | 【記載】20b39f0 | LOW |
| LOW 全体 | 記録なし | 平均 11.05 ms（約 90 FPS） | 【記載】20b39f0 | 同上 |
| MEDIUM 全体（最終） | 28.8 ms | 約 20 ms（約 50 FPS） | 【記載】docs | 同上 |
| 穴アイコン UI | 71 ms | 0.9 ms | 【記載】dc01d31 | 同上 |
| 縁取りキャッシュ（タイトルのボタン） | 約 1.7 ms | 約 0.7 ms | 【記載】9b30a9b | 記録なし（機種） |
| FPS 上限 60 | 実測 56 FPS 程度 | 記録なし | 【記載】FramePacer.h コメント | 記録なし |
| ミニマップ解像度 | 720x720 | 256x256（画素数比 約 12.3%） | 【概算】9f765b5 のコード | — |
| 影キャスター範囲 | 64.8m + 半径 | 50m + 半径 + 視錐台 | 【概算】aa0624b のコード | — |
| InstanceData | 96 B（6ee5f1a） | 160 B（5ea137c 以降） | 【概算】構造体フィールド合計 | — |
| 芝 実プレイ平均 | 1.39 ms | 1.16 ms | 【記載】docs 12 章 | RTX 4070 Laptop |
| 6ee5f1a インスタンス化 | 記録なし | 記録なし | — | — |
| 1ad6107 カリング・物理キャッシュ | 記録なし | 記録なし | — | — |
| d023d5c 文字キャッシュ | 記録なし | 記録なし | — | — |
| aa0624b / 26c6f52 影 | 記録なし | 記録なし | — | — |
| 58ac89d HTML カリング | 記録なし | 記録なし（性能測定は未実行と docs に明記） | — | — |
| 5ea137c TAA/DLSS | 記録なし | 記録なし | — | — |

---

## 7. 関連テスト

| テスト | 確認していること |
|---|---|
| `test_frame_pacer.cpp` | 締め切り方式の前進、遅れの取り戻し、ヒッチでのリセット、無制限時に待たない |
| `test_graphics_preset.cpp` | プリセットの設定値と VRAM からの推定（内容は未読） |
| `test_anti_aliasing_mode.cpp` | AA 方式の排他選択（5ea137c で追加。内容の詳細は未読） |
| `test_map_view_utils.cpp` | マップ表示中は影パスをスキップ、影キャスターは近傍 50m に限定、ミニマップの再描画条件 |
| `test_terrain_generation.cpp` | 記事オーバーレイ UV が旧頂点 UV と一致（誤差 < 1e-4）、空の地球儀の画質設定 |
| `test_profiler_output.cpp` / `test_profiler_statistics.cpp` / `test_debug_profiler_history.cpp` | プロファイラー出力、パーセンタイル統計、履歴グラフ（内容は未読） |
| `test_ball_fast_forward_state.cpp` | 倍速段階の判定（段階の境界値） |
| `test_course_html_d3d.cpp` | HTML タイルが描画内容を保持（58ac89d で追加） |
| `test_logger_warning_output.cpp` | a3e911a で追加した警告ログの抑制 |
| `test_text_renderer_lifecycle.cpp` | 文字描画のライフサイクル（名前のみ確認） |
| `test_physics_system_rules.cpp` | 物理ルール（名前のみ確認、内容は未読） |

---

## 8. 語れる要点（ポートフォリオ用）

1. **ボトルネックを測って特定してから直した**。11 月、自作のプロファイラー（CPU スコープ + GPU タイムスタンプ + パイプライン統計）と自動ベンチ（自動ショット + プリセット切替 + 交互 A/B）を整え、内蔵 GPU で MEDIUM 28.8 ms → 約 20 ms（約 50 FPS）、LOW 約 11 ms（約 90 FPS）まで落とした【記載】。
2. **画素あたりのコストで考える**。PS 呼び出し数 ≒ 画面画素数、地形は約 5.6 ns/pixel・約 800 命令。ここから「重い PS を走らせる回数を減らす」（記事の 2 回塗りをやめる、深度プリパス + EQUAL、空は残り画素だけ）という方針が導かれた。
3. **直感が外れた記録も残している**。`[branch]` を `[flatten]` にしたら約 6 ms 悪化。ExpandCS は変化なしで 98MB 使ったので不採用。
4. **GPU ベンダー差を踏んだ**。AMD ではタイムスタンプが Disjoint より遅れて揃うため GPU 時間が取れなかった（修正済み）。`discard` を含む PS は early-Z が効かないので深度専用プリパスに分離した。
5. **CPU 側の積み上げ**: インスタンシング（1 エンティティ 1 ドロー → バケット 1 ドロー）、距離・視錐台カリング、影キャスターの限定（50m + 視錐台、マップ表示では影パスごとスキップ）、物理の空間グリッドと再構築条件の限定、文字の 4 層キャッシュ。
6. **変化があったときだけ描く**: ミニマップは 720x720 毎フレーム → 256x256 + 変化時のみ。
7. **体感の改善**: FPS 上限のスリープを絶対時刻方式へ（「60 で実測 56」→ 上限に近づく）、着地後の物理の倍速。

### 語るときの注意（数値の扱い）
- 7〜9 月の改善（インスタンシング、カリング、文字キャッシュ、ミニマップ、影）は前後の数値が残っていないので、「何をどう変えたか」を主に語り、ms は書かない。数値付きで語れるのは 11 月以降。
- 「610M」は Intel 内蔵 GPU の記載を踏襲した表記。製品名を書くときは実機で確認する。

---

## 9. 未確認・疑わしい点

| 項目 | 内容 |
|---|---|
| 計測値の再現性 | 本調査では古いコミットをビルドしておらず、全ての性能値が【記載】（コミットメッセージ・docs の転記） |
| 倍速の実効倍率 | `MoveBalls` の `kMaxSimulationDeltaTime = 0.033` クランプにより、60 FPS では 8 倍が実効しない可能性（3.8）。実機未確認 |
| `subSteps = 0`（静止時スキップ） | 18df7da では存在したが現行コードに見当たらない。消えた時期・理由は未確認 |
| 20b39f0 のオクターブ削減の割合 | 「LOW で 9%」と書かれているが、対象条件の細部（MEDIUM との差）は未確認 |
| 4.1 の 18.9 ms | 19.8 から 0.9 を引いた単純な引き算で、記録された値ではない |
| 1ad6107 の旗共有メッシュ・簡易ミニマップメッシュ | 頂点数・削減率は未確認（差分の要点のみ確認） |
| 58ac89d | 性能効果は未計測（docs にも「未実行」） |
| 影の PCF | 9 サンプルはコードで確認。「芝の影を 2x2 補間 1 回に」は docs 12 章の記述で、シェーダー側は未再確認 |
| 3956187 の詳細 | 低ポリ草パッチ・Low は草なしなどは当時の記述。その後の芝の作り替えで現状は別（芝の章参照） |
| 一部テストの中身 | `test_graphics_preset` `test_anti_aliasing_mode` `test_physics_system_rules` `test_text_renderer_lifecycle` 等は名前のみ確認 |
