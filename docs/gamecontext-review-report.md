# GameContext のアクセス範囲・バグ・設計の点検レポート

対象: `master`（`1d72e52`）。2026-12-20 時点。コードは変更していない。

受けた指摘:

> 各システムが引数の GameContext 経由で、自分の役割ではない操作まで実行できてしまいます。
> 各システムにはその役割に必要なアクセスだけを渡す設計を意識してみてください。

## 1. 結論

1. **指摘は正しい。ただし「できてしまう」の話で、「やってしまっている」例は少ない。**
   `GameContext` は全メンバ public の構造体で、非 const 参照のまま 237 ファイルに渡っている。`const GameContext&` は 0 件。一方、HUD パネルや描画系が実際にシーン遷移や終了要求をしている箇所はなかった。
2. **バグは、落ちる類の致命的なものは見つからなかった。** 直したほうがよいものが 4 件ある（ロード画面の ESC で固まる、フォーカスを失うと入力が押しっぱなしになる、カーソル表示のカウントがずれる、dt に上限がない）。
3. **「人が書いた設計に見えない」原因は、コードの中身より周辺にある。** 使われていない仕組み（`Pipeline`、`ISystem`）が設計書に載ったまま残っていること、関数名を言い換えただけの `@brief` が 973 個あること、同じ問題の解き方が場所ごとに違うこと、の 3 つが大きい。物理、ショットガイド、エンティティ ID などの難所はきちんと考えて書かれている。

「確認済み」は自分で検索または該当行を読んで確かめたもの。「調査のみ」は調査担当の報告で、こちらでは裏を取っていないもの。

---

## 2. 指摘の検証

### 2.1 いまの構造（確認済み）

`src/core/GameContext.h` の中身:

| メンバ | 型 | 何ができるか |
|---|---|---|
| `resource` | `ResourceManager&` | アセットの読み込み・解放 |
| `world` | `ecs::World&` | 全エンティティの生成・破棄・書き換え |
| `graphics` | `GraphicsDevice&` | 描画デバイスの操作 |
| `input` | `Input&` | 入力の読み取りと、カーソル状態の書き換え |
| `audio` | `AudioSystem*` | 発音・BGM |
| `sceneManager` | `SceneManager*` | シーン遷移 |
| `displaySettings` | `DisplaySettings*` | 画面設定の変更 |
| `achievementEvents` / `achievements` | ポインタ | 実績イベントの発行・参照 |
| `postProcess` | `PostProcessSystem*` | 霧・色調などの変更 |
| `textRenderer` | `TextRenderer*` | 文字描画 |
| `shouldClose` | `bool` | ゲームの終了 |
| `dt` / `time` | `float` | 時間（誰でも書き換えられる） |

- `GameContext&` は `src` 全体で約 1245 回、237 ファイルに出てくる。
- `const GameContext&` は 0 件。読むだけの関数も、書き込める形で受けている。
- つまり型の上では、風向きを表示するだけのパネルが `ctx.shouldClose = true` と書いてもコンパイルが通る。レビューが言っているのはこの点。

### 2.2 実際の使われ方

**役割どおりだった所（確認済み）**

- HUD パネル（`controllers/hud/`）と `shotguide/` は、`sceneManager`・`shouldClose`・`displaySettings` を触っていない。ほぼ `ctx.world` しか使っていない。
- `dt` と `time` を書くのはメインループだけ（`DX_GAME.cpp:513-514, 527`）。
- `shouldClose` を立てるのは `DX_GAME.cpp:538`、`TitleSceneUpdate.cpp:455`（終了ボタン）、`TitleFrameCapture.cpp:219`（デバッグ撮影）の 3 か所。どれも役割として自然。
- `audio/` は `input`・`graphics`・`world` を触らない（調査のみ）。

**役割を越えている所**

| # | 場所 | 内容 | 確度 |
|---|---|---|---|
| 1 | `PhysicsSystem.cpp:225,227` | 物理がキー入力を直接読む（`ctx.input.GetKey('Z')`）。ピンボールのフリッパー用 | 確認済み |
| 2 | `PhysicsSystemSimulation.cpp:218-222, 376-377`、`PhysicsSystemAudio.cpp:24,49` | 物理が発音し、実績イベントを発行する | 調査のみ |
| 3 | `ShotController.cpp`（`ctx.audio->` など 10 か所） | 入力から打撃までを担うコントローラが、発音と実績イベント発行まで担う | 件数は確認済み |
| 4 | `ArticleTransitionController.cpp:856-857`、`MinimapControllerMapView.cpp:61-62` ほか | カーソルの表示・ロック状態を複数箇所が書き換える。3.3 のバグの原因になっている | 確認済み |
| 5 | `SlopeVisualizationSystem.cpp:98,100` | 描画系が world にコンポーネントを追加する（自分用のオーバーレイ） | 調査のみ |
| 6 | `UIButtonSystem.h:36-39` | ボタン処理が `sceneManager->Current()` を読む（読み取りのみ） | 調査のみ |

1 は、ピンボールのシーン自体がどこからも生成されていない（4.1）ので、消せば一緒になくなる見込み。フリッパーが本編で使われていないかは消す前に要確認。

**1〜2 メンバしか使わないのに全部受け取っている例（調査のみ）**

- `world` だけ: `WikiGameSystem`、`UIRenderSystem`、`UIImageRenderSystem`、`WikiTerrainSurface*`、`Debug*Inspector` の大半、HUD パネルの大半
- `world` ともう 1 つ: `UIBarGaugeRenderSystem`（`textRenderer`）、`UIButtonRenderSystem`（`time`）
- `dt` だけ: `AchievementManager.cpp`、`AudioSystem.cpp`

**すでに狭く受けている良い例（調査のみ）**

- `ShotGaugePanelInternals.h` の `SetText` / `SetColor` / `SetTextVisible` は `ecs::World&` とエンティティだけ。
- `PhysicsSystemInternals.h` の `Build(ecs::World&, ...)`、devtools の `Capture*` / `Apply*` 系も `World&` だけ。
- `UIButtonSystem` はクリックをコールバックで外に渡し、自分ではシーン遷移しない。

### 2.3 評価

指摘は妥当。ただし直す価値があるのは「権限の漏れで事故が起きているから」ではなく、次の 2 点。

- **関数の宣言を見ても、何に依存しているか分からない。** `Update(GameContext&)` だけでは、音を鳴らすのか、シーンを変えるのか、読んでみるまで分からない。
- **状態の持ち主が決まらない。** カーソル状態は 10 か所以上から書き換えられていて、実際にずれている（3.3）。

---

## 3. バグ

### 3.1 ロード画面を ESC で飛ばすと、読み込みが終わるまで固まる（中〜高・確認済み）

- 場所: `LoadingSceneLoop.cpp:143-149`、`LoadingScene.h:152`、`LoadingScene.cpp:131`
- ESC で `ChangeScene` を呼ぶと、次のフレームで `LoadingScene` が破棄される。`m_loadTask` は `std::async` の `std::future` なので、デストラクタが読み込みスレッドの完了を待つ。飛ばしたはずが、残りの読み込み時間だけ画面が止まる。
- さらに、読み込んだデータを world に入れる処理（`LoadingScenePresentation.cpp:56` の `SetGlobal`）を通らない。次のシーンは `WikiGlobalData` がないか、前回のものが残った状態で始まる。`WikiGolfSceneEntry.cpp:127-130` に取り直しらしき処理があるので、そこで救われている可能性はある（未確認）。
- 直し方の候補: ロード中の ESC はタイトルへ戻す動作にする。または読み込みが済むまで ESC を無視する。

### 3.2 フォーカスを失うと、キーやマウスボタンが押しっぱなしになる（中・確認済み）

- 場所: `Input.cpp:62-135`。`WM_KILLFOCUS`・`WM_ACTIVATE`・`SetCapture` はプロジェクト全体で 0 件。
- 入力はウィンドウメッセージで押下状態を覚える方式。Alt+Tab で離れた瞬間に押していたキーは、離したメッセージが届かないので押されたままになる。視点ドラッグ中にカーソルがウィンドウの外へ出てボタンを離した場合も同じ。
- 直し方: `WM_KILLFOCUS` で全フラグを消す。ドラッグ開始で `SetCapture`、終了で `ReleaseCapture`。

### 3.3 カーソルの表示・非表示がずれる（低〜中・コード上は確認済み、実機は未確認）

- 場所: `Input.cpp:176-179`、`Input.cpp:238,242`
- Win32 の `ShowCursor` は呼ぶたびにカウンタを増減し、0 以上なら表示する。`SetMouseCursorVisible` は状態が変わらなくても毎回 `ShowCursor` を呼ぶので、「表示」を 2 回呼んだあと「非表示」を 1 回呼んでも消えない。`SetMouseCursorLocked` も別に `ShowCursor` を呼んでいて、2 つの経路でカウンタを動かしている。
- 呼び出し元が 10 か所以上あり（タイトル、リザルト、設定、ロード、記事遷移、ミニマップなど）、シーンを行き来するほどずれやすい。
- 直し方: `Input` の中で「いま表示しているか」を覚え、変わるときだけ `ShowCursor` を呼ぶ。経路は 1 つにする。

### 3.4 dt に上限がなく、パワーゲージが飛ぶ（低〜中・確認済み）

- 場所: `DX_GAME.cpp:508-514`、`ShotController.cpp:33-42`
- メインループは計測した dt をそのまま `ctx.dt` に入れる。ウィンドウをドラッグしたり、読み込みで一瞬止まったりすると、dt が数百ミリ秒以上になる。
- `AdvanceGauge` は `value += direction * speed * dt` のあと端で切り詰めるので、大きな dt が来るとゲージが端に張り付く。タイミングを狙う操作なので体感に出る。
- 物理（`PhysicsSystem.cpp:41`）や音は各自で上限をかけている。かけていないのは `ShotController`、`CameraController`、`WikiGolfScene.cpp:404` など（調査のみ）。
- デイリーチャレンジの計測時間（`WikiGolfSceneUpdate.cpp:71-78`）にも、ドラッグ中の秒数がそのまま足される。ここを止めるかどうかは仕様の判断。
- 直し方: メインループで 0.1 秒程度の上限をかける。計測時間だけは生の値を使うかどうかを決める。

### 3.5 条件次第で起こりうるもの

| 内容 | 場所 | 状況 |
|---|---|---|
| シーン遷移の要求が 1 件しか持てない。同じフレームに 2 回要求すると後のものだけ残る。`OnEnter`/`OnExit` の中で要求すると消える | `SceneManager.h:21-39` | 構造は確認済み。いまの呼び出し元は踏んでいない（調査のみ） |
| タイトルの読み込みスレッドが、ロックのない `ResourceManager` を触る。いまはメインスレッドと別のコンテナを触っているので衝突しない | `TitleScene.cpp:56-81` | 調査のみ。読み込み中にメイン側で音やテクスチャを読む処理を足すと壊れる |
| 終了時に、通信中の `std::async` の完了を待ってプロセスが残る | `DX_GAME.cpp:786-806` | 調査のみ |
| 切り離したスレッド（119MB のリンクグラフ読み込みなど）が終了時に動いている | `WikiGolfScene.cpp:291-299` ほか | 調査のみ。リザルト画面を連続で開閉するとスレッドが重なる |
| `EntityOwner` が破棄済みのハンドルを持ち続け、長いシーンで増え続ける | `EntityOwner.cpp` | 調査のみ。実害は小さい |

### 3.6 調べて問題なかった点（調査のみ）

- シーン遷移は次のフレームの先頭で適用される。更新中に自分自身が破棄されることはない。
- エンティティの二重破棄は `IsAlive` で防がれている。ID には世代番号がある。
- world を回しながら破棄する箇所は、どこも先に集めてから破棄している。
- 読み込みスレッドから world や D3D の即時コンテキストを触る箇所はなかった。
- `GameContext` の生ポインタのうち、null になりうるのは体験版ビルドの `achievementEvents` / `achievements` だけ。使う側はすべて null を確かめている。ほかのポインタは最初のシーンより前に必ず代入される。
- 逆に言うと、`if (ctx.audio)` や `if (ctx.sceneManager)` は実際には必ず真。確かめている所と確かめていない所が混ざっている（`sceneManager` を無条件で使う所が約 17 か所、確かめる所が 5 か所）。null にならないものは参照にすれば、この不一致ごと消える。

---

## 4. 「人が書いた設計に見えない」原因

影響の大きい順。

### 4.1 使われていない仕組みが残っている（確認済み）

| もの | 状況 |
|---|---|
| `src/ecs/Pipeline.h`（`Pipeline`、`SystemBuilder`、`Phase`、`Reads<T>`、`Writes<T>`） | 自分のファイル以外から参照なし。`Reads`/`Writes` は記録するだけで、`// 将来的にここで競合チェックロジックを追加可能` というコメントが付いている |
| `src/ecs/System.h`（`ISystem`） | 継承しているクラスが 0 |
| `src/game/scenes/GameScene.h`（キューブのデモ） | 参照なし |
| `WikiPinballScene.h`、`WikiPinballLogic.cpp`、`WikiGameSystem` | どこからも生成されない。`SetupTable` は空の関数 |

`CMakeLists.txt:199` が `src/*.cpp` を再帰で集めているので、これらは使われないままコンパイルされている。

実際のシステム実行は、メインループ（`DX_GAME.cpp:580-720`）と各シーンが手で順番に呼んでいる。小さなゲームではそれで十分で、悪い選択ではない。問題は、**使っていない立派な仕組みが設計書に載っていること**。

- `docs/WikiGOLF_Architecture_and_Design_Document.html:464` と `.Agents/README.md:118` は、ECS の構成要素として `Pipeline` を挙げている。
- `.Agents/README.md:55` は「疎結合なモジュール設計」と書いているが、実態は全員が同じ構造体を受け取る形。

レビューする人は設計書とコードを見比べる。ここが食い違うと「自分で理解して書いたのか」を疑われる。

### 4.2 「システム」に決まった形がない（調査のみ）

`systems/` の `*System` は 4 通りある。

- ただの関数: `PhysicsSystem`、`RenderSystem`、`CameraSystem`
- `operator()` を持つクラス: `UIRenderSystem`、`UIButtonSystem`
- `Initialize` / `Update` / `Shutdown` を持つクラス: `GameJuiceSystem`、`WikiTerrainSystem`
- 名前だけ System で、実体は設定値の置き場: `PostProcessSystem`

さらに `systems/` には `WikiClient`（HTTP）、`PlayFabClient`、`ContentFilter`、`AchievementStore` など、ECS のシステムではないものも入っている。`MapSys` だけ略称になっている。

### 4.3 コメントが関数名の言い換えになっている（件数は調査のみ、`GameContext.h` は確認済み）

- `@brief` がヘッダに 973 個。`/** @brief 初期化*/`、`/** @brief 終了処理*/`、`/** @brief 描画 */`、`@brief コンストラクタ` のようなものが多い。
- `GameContext.h` には `// 前方宣言`、`// コンストラクタ`、`// オーディオシステムへの参照` が並び、`namespace core { class Input; }` が 2 回続けて書かれている。
- `DX_GAME.cpp` に `// 追加` が 3 か所。変更の記録がコードに残っている。
- `.Agents/README.md:301-304` は「コメントは最小限」と定めていて、実態と合っていない。

一方で、理由を書いた良いコメントもある（`RenderSystem.cpp:445-447`、`PhysicsSystemSimulation.cpp:488, 614`、`GraphicsPreset.h:59`、`ShotGuideView.h:3-10`）。数が少なく、定型のコメントに埋もれている。

### 4.4 同じことを場所ごとに違う方法でやっている

- `SetTextVisible` が HUD パネル 6 ファイルにコピーされている。`SetImageVisible` は 3 ファイル。null の確かめ方も版によって違う。共通の置き場（`HudStyles.h`）はすでにある（確認済み）。
- HUD パネルは公開関数の形が揃っていない。`Initialize` が private のもの、`Update` がないもの、`SetOpacity` があるものとないもの。共通の基底はない（調査のみ）。
- すぐ隣の `shotguide/` は `IShotGuideView` で 4 つの表示部品を揃えていて、狙いもヘッダに書いてある。落差が大きい（調査のみ）。
- 未設定のエンティティを表す値が、`controllers/` では `UINT32_MAX` の直書き、`systems/` では `NULL_ENTITY`（調査のみ）。
- 依存の渡し方が 4 通り: `GameContext` 経由、コンストラクタ、`Initialize` で受けて保持、シングルトン（`Logger`、`Profiler`、`ContentFilter`、`TitleFrameCapture`）（調査のみ）。
- インデントが 4 スペースの古いファイル（`Pipeline.h`、`System.h`、`GameScene.h`）と 2 スペースの大半で分かれている（調査のみ）。

### 4.5 クラスは大きいまま、ファイルだけ分けている（調査のみ）

| クラス | .cpp の数 | ヘッダ | メンバ変数 |
|---|---|---|---|
| `WikiGolfScene` | 9 | 440 行 | 約 50 |
| `MinimapController` | 5 | 308 行 | 約 70 |
| `GameJuiceSystem` | 7 | 356 行 | 約 37 |
| `TitleCinematicDirector` | 約 20 | 491 行 | 約 92 |

分けた .cpp はどれも同じクラスのメンバ関数で、全メンバ変数を共有している。読みやすくはなっているが、責務は分かれていない。

対照的に `PhysicsSystem*` は、処理の単位で関数に分け、必要な状態だけを `PhysicsUpdateContext` で渡している。ヘッダは 21 行。こちらが手本になる。

### 4.6 設計図が、構造の説明になっていない（調査のみ）

`docs/architecture/` の図は Doxygen から自動生成したもの（生成物にそう明記されている）。`class-full.mmd` には `GameContext` が 389 回出てくる。事実の一覧としては正しいが、「なぜこう分けたか」は読み取れない。使われていない `Pipeline` と `ISystem` もそのまま図に入っている。

### 4.7 残すべき所

- `shotguide/`: 1 フレーム分の表示内容を `ShotGuideFrame` に集め、表示部品同士は互いを知らない。
- `PhysicsSystem*` の分け方と `PhysicsUpdateContext`。
- `ecs/Entity.h`: 世代番号つきの ID。無効値と衝突しないことを `static_assert` で保証している。
- `RenderSystem.cpp` と `PhysicsSystemSimulation.cpp` の、理由を書いたコメント。
- 非同期処理でのキャンセル用フラグと、スレッド条件の明記（`AchievementEventBus.h`、`WikiShortestPath`）。

---

## 5. 直し方の提案

全ファイルを一度に書き換える必要はない。効果が大きくて安全なものから順に進める。

### 段階 1: 消すだけ（半日、リスク小）

1. `Pipeline.h` と `System.h` を消す。
2. `GameScene.h`、`WikiPinballScene.h`、`WikiPinballLogic.cpp`、`WikiGameSystem` を消す。物理のフリッパー処理（`PhysicsSystem.cpp:225` 付近）も、ほかで使っていなければ一緒に消す。これで「物理がキー入力を読む」もなくなる。
3. 設計書（HTML の 464 行目、`.Agents/README.md` の 55・118 行目）を実態に合わせる。「シーンが順番を決めてシステムを呼ぶ」と書く。図を作り直す。
4. `GameContext.h` の「Bridge」、重複した宣言、言い換えコメントを直す。

これだけで、4.1 と 4.6 の大半が片付く。

### 段階 2: バグ 4 件（1 日）

3.1〜3.4。3.2 と 3.3 は `Input` の中だけで済む。3.3 は「カーソル状態の持ち主を `Input` 1 か所にする」という、指摘への対応の実例にもなる。

### 段階 3: 末端から狭める（2〜3 日）

考え方: **シーンは配線する場所なので、全部を持っていてよい。末端のシステムやパネルは、使うものだけ受け取る。**

1. HUD パネル: `Update(core::GameContext&)` を `Update(ecs::World&, ...)` に変える。呼び出し元は `WikiGolfHUD` だけ。同時に `SetTextVisible` を `HudStyles.h` に集める。
2. 描画系: `RenderSystem(const ecs::World&, GraphicsDevice&, ResourceManager&, float time)` のように、読むだけのものは const で受ける。`World` が const のままクエリできるかは要確認。
3. 物理: 音と実績を自分で呼ぶのをやめ、「何が起きたか」（衝突、ハザード進入）を返す。シーンがそれを音と実績に振り分ける。`PhysicsUpdateContext` がすでにあるので、そこから `GameContext&` を外す形で進められる。
4. `ShotController`: 同じく、ショットの結果を返し、発音と実績はシーン側で行う。

### 段階 4: GameContext 自体を分ける（段階 3 のあと）

残った利用箇所を見て、次のように分ける。

- `FrameTime { dt, time }`: 読み取り専用
- シーン遷移: `Push` / `Pop` / `Change` / `Reset` だけを持つ窓口。シーンにだけ渡す。同時に 3.5 の「1 件しか持てない」を直す
- 終了要求: `shouldClose` を直接書かせず、`RequestQuit()` にする
- null にならないポインタ（`audio`、`sceneManager`、`textRenderer`、`postProcess`、`displaySettings`）は参照にする。意味のない null 確認が消える

### やらなくてよいこと

- すべての関数を細かい引数に分解すること。シーンは `GameContext`（またはその後継）を持ったままでよい。
- `Pipeline` を完成させること。いまの規模なら、手で呼ぶほうが順番が読みやすい。
- 973 個の `@brief` を一気に消すこと。触ったファイルから順に、言い換えだけのものを消していけば足りる。

---

## 6. 確かめていないこと

- 「調査のみ」と書いた項目は、調査担当の報告に基づく。行番号は実際に開いて確かめてから直すこと。
- 実機での再現は一切していない。3.1〜3.4 はコードを読んだうえでの判断。
- メンバ数・行数は概数。
- `DisplaySettings` の中身、`World` の const 対応、フリッパー処理が本編で使われているかは見ていない。
