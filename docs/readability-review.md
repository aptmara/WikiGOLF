# 可読性の調査：三項演算子・マジックナンバーなど

調査日：2026-11-20　基準コミット：`7708347`

## 0. 調査の範囲と方法

- 対象：自前のコード（`src/`、`Assets/shaders/`、`DX_GAME.cpp`、`tools/`）、約 8.8 万行。
- 対象外：`libs/`、`src/thirdparty/`（stb）、`test_*.cpp`、`tool_shader_precompile.cpp`。
- 方法：正規表現で数えたあと、該当の多い箇所は実際のコードを読んで確かめた。件数は近似値で、多少の誤差がある。行番号を挙げた箇所は、直接読んで確かめたもの。
- リポジトリには clang-format などの書き方の決まりがない。

### 結論

1. **実害が出ているものが 1 件**ある：シェーダー名 `"Basic"` の衝突により、UnlitPS が使われていない（[3-1](#3-1-シェーダー名-basic-が-2-通りの中身で登録されている実害あり)）。
2. **ずれると不具合になるものが 3 系統**ある：物理と打球予測の定数の二重管理、地面の材質番号の二重定義、biome の番号（[3-2](#3-2-本番の物理と打球予測で同じ定数を別々に書いている)〜[3-4](#3-4-biome地形の種類が名前のない-int)）。
3. 三項演算子は約 470 か所あるが、ほとんどは短く問題ない。直す価値があるのは 20 か所前後。
4. 読みやすさへの影響がいちばん大きいのは**長い関数**（100 行超が 106 個、500 行超が 9 個）と、**同じ条件の分岐を繰り返す粒子の設定**（`GameJuiceSystemEnvironment.cpp`）。

---

## 1. 三項演算子

### 1-1. 入れ子（優先度：高）

| 場所 | 内容 | 直し方 |
|---|---|---|
| `src/game/systems/WikiRequestPolicy.h:82` | `5 << (attempt < 0 ? 0 : (attempt > 4 ? 4 : attempt))` | `std::clamp(attempt, 0, 4)` |
| `src/game/systems/UIBarGaugeRenderSystem.cpp:385` | `gold ? kHalo : (result ? tier : kColorTextPrimary)` | if 文にするか、名前の付いた関数にする |
| `src/game/systems/UIBarGaugeRenderSystem.cpp:381` | 1 つの引数式に `gold ? … : …` が 2 回 | `gold` の分岐を先に変数へ入れる |
| `src/game/systems/TerrainGeneratorPlatforms.cpp:66-68` | `biome == 2 ? uint8_t{4} : biome == 3 ? uint8_t{7} : uint8_t{1}` | 番号を名前に変えたうえで関数にする（[3-3](#3-3-地面の材質番号enum-があるのに別に定義し直されている)） |
| `Assets/shaders/GrassFieldVS.hlsl:334` | `isTip ? 0 : ((v & 1u) == 0u ? -1 : 1)` | HLSL なので式のままでよい。`sideSign` を別の変数にする |
| `tools/linkgraph/linkgraph_order.cpp:543` | 5 段の連鎖（varint のバイト数） | `VarintSize(gap)` という関数にする |

### 1-2. 複数行の連鎖（優先度：中）

- `DX_GAME.cpp:244-248`：`dlss ? "DLSS" : taa ? "TAA" : fxaa ? … : "off"` の 4 段。`AntiAliasingName(data)` という関数にする。
- `DX_GAME.cpp:257-260`：`&&` を 4 つ並べた条件をそのまま三項演算子の条件にしている。条件は先に `bool` の変数へ入れる。

### 1-3. 同じ条件で何度も分岐する（優先度：高・効果最大）

- `src/game/systems/GameJuiceSystemEnvironment.cpp:303-420`、`:715` 以降：材質ごとの `case` の中で、`mist ?`・`dust ?`・`smoke ?` を 1 つの case につき 8〜10 回繰り返している。このファイルだけで 82 か所あり、全体の約 2 割。
- 問題は三項演算子そのものではない。「霧の粒子の設定」と「欠片の粒子の設定」が 1 行ずつ交互に混ざっていて、片方の設定だけを通して読めないことが問題。
- 直し方：`ParticleVariant { kind, blend, shape, color, scale, lifetime, … }` のような表を作り、`const auto& v = mist ? kIceMist : kIceShard;` で 1 回だけ分岐させる。値を調整するときも、表で並べて見比べられる。三項演算子が約 80 個、直書きの数値が数百個減る（[5 章](#5-調整値の直書き)と同時に解決する）。

### 1-4. 算術の中の三項演算子（優先度：低〜中）

- `src/game/systems/RenderSystem.cpp:704-705`：`(a ? 1.0f : 0.0f) + (b ? 2.0f : 0.0f)` でビットフラグを float の足し算で表している。コメントはあるが、定数に名前を付ける（[4 章](#4-c-とシェーダーの間の番号の取り決め)）。
- `src/game/systems/AchievementRules.h:140-143`：暦の計算のアルゴリズム。決まった式なので、出典をコメントに書けば十分。
- `src/game/systems/UIBarGaugeRenderSystem.cpp:168, 367`：`1.0f + (result ? X : 0.12f) * pop`。`0.12f` に名前がないことのほうが問題。

### 1-5. 直さなくてよいもの

- `RenderSystem.cpp:503-507` の `h * 31 + (b ? 1 : 0)`、`ProfilerReports.cpp` の CSV 出力の `? 1 : 0`（計 16 か所）。慣用的な書き方。
- `SettingsScene.cpp`・`PhysicsFriction.h` の 2〜3 行に折り返した 1 段の `cond ? A : B`。

---

## 2. 構造的な読みにくさ

### 2-1. 長い関数・ラムダ（優先度：高）

関数は 2,052 個あり、そのうち 60 行超が 211 個、100 行超が 106 個。

| 行数 | 場所 |
|---|---|
| 689 | `src/game/scenes/WikiGolfSceneUpdate.cpp:56` `WikiGolfScene::OnUpdate` |
| 596 | `DX_GAME.cpp:180` `WinMain` |
| 547 | `src/game/scenes/TitleSceneStartup.cpp:58` `TitleScene::FinalizeStartupLoad` |
| 520 | `src/game/scenes/LoadingScene.cpp:60` `LoadingScene::OnEnter`（中に 354 行のラムダ。`:130`） |
| 517 | `src/game/controllers/MinimapControllerMap.cpp:111` `UpdateMinimap` |
| 514 | `src/game/scenes/WikiGolfSceneEntry.cpp:68` `WikiGolfScene::OnEnter` |
| 505 | `src/game/scenes/WikiPageLoaderBuildStep.cpp:55` `StepBuildPage` |
| 472 | `src/game/systems/PhysicsSystemSimulation.cpp:100` `SimulatePhysicsSubsteps` |
| 429 | `src/game/systems/GameJuiceSystemEnvironment.cpp:33` `TriggerMaterialEffect` |
| 377 | `src/game/systems/GameJuiceSystemEnvironment.cpp:490` `EmitEnvironmentParticles` |
| 372 | `src/game/systems/WikiTerrainBuild.cpp:146` `StepBuildField` |
| 339 | `src/game/scenes/LoadingScenePhysics.cpp:31` `UpdatePhysics` |
| 338 | `src/game/controllers/MinimapControllerUI.cpp:35` `InitializeUI` |

- 30 行を超えるラムダは 27 個。大きいのは `LoadingScene.cpp:130`（354 行。キャプチャリストが 1 行に収まらない）、`RenderSystem.cpp:729`（182 行）、`RenderSystem.cpp:586`（138 行）、`TitleSceneUpdate.cpp:178`（112 行）、`AsyncPathEvaluator.cpp:65`（111 行）。
- インデントが 6 段以上の行は約 2,300 行。多いのは `GameJuiceSystemEnvironment.cpp`（94 行）、`ArticleTransitionController.cpp`（54 行）、`WikiGolfSceneResultEffects.cpp`（42 行）。

### 2-2. 論理式

- **同じ比較の羅列**：`src/game/scenes/TitleSceneCourseSelect.cpp:165, 185` は `action == "cs_check" || …` の 5 連で、165 行目はその否定形。集合を 1 つ用意して `IsCourseSelectAction()` にまとめると、2 か所の食い違いも防げる。
- **長い条件**（演算子 4 個以上が 26 か所）：`WikiGolfSceneUpdate.cpp:382`、`WikiGolfSceneEntry.cpp:369` など。意味のある名前の `bool` に分ける。
- **矩形の当たり判定を毎回手書き**：`TitleSceneCourseSelect.cpp:298`、`hud/TutorialGuidePanel.h:81`。共通の `Contains(rect, x, y)` にする。
- **同じ引数チェックの重複**：`resX < 2 || resZ < 2 || worldW <= 0 …` が `TerrainBackdrop.cpp:285`、`TerrainGeneratorLandforms.cpp:488`、`TerrainGeneratorPlatforms.cpp:34, 256` に同じ形で並んでいる。
- `&&` と `||` の混在（49 か所）には括弧が付いていて、誤解は起きない。行をまたぐもの（`ClubController.cpp:324`、`MinimapControllerMap.cpp:328`、`CameraController.cpp:446`）だけ、変数に分ければ十分。

### 2-3. 1 行への詰め込み

- **1 行に複数の文**（40 か所）：`TitleSceneCourseSelect.cpp:57-110` は UI の座標を `bg.x = …; bg.y = …; bg.width = …;` と 1 行に詰めている。指定付き初期化子かヘルパー関数を使う。
- **波括弧なしの 1 行 if**（430 か所）：早期 return は問題ない。目立つのは `src/graphics/html/CourseHtml.cpp` の 44 か所。`:179`、`:214` は `for` と `if` と 3 重の `static_cast` が 1 行にあり、`AsciiToLower(prefix)` にするべき。`:170-172` の `if / else if / else` も 1 行ずつ。
- **140 字を超える行**（22 か所）：`ArticleTransitionController.h:37` の `StartTransition`（引数 7 個。呼び出し側は `WikiGolfSceneEntry.cpp:577`）、`CourseHtml.cpp:123, 162, 215` の長い文字列リストなど。

### 2-4. 型・キャスト・名前空間

- C スタイルのキャスト `(float)`・`(int)` が C++ 側に約 70 か所（`GameJuiceSystemImpact.cpp` 14、`WikiTerrainBuild.cpp` 12 など）。HLSL 側のものは慣用なので除く。
- **ヘッダー**の 6 ファイルに `using namespace DirectX;` がある：`ResultScene.h`、`ParticleRenderSystem.h`、`ParticleSystem.h`、`PhysicsSystemInternals.h`（`game::components` も）、`PostProcessSystem.h`、`TimeOfDaySystem.h`。名前空間の中だが、include した側にも広がる。
- `.first` / `.second` が 113 か所（`ProfilerReports.cpp` 11、`RenderSystem.cpp` 9）。構造化束縛か、名前付きの構造体にすると意味が読める。

---

## 3. 不具合になっている／ずれると不具合になるもの（最優先）

### 3-1. シェーダー名 `"Basic"` が 2 通りの中身で登録されている（実害あり）

- `ResourceManager::LoadShader` は**名前だけでキャッシュ**する（`src/resources/ResourceManagerShaders.cpp:20`）。
- `src/game/scenes/ResultSceneVisuals.cpp:119, 163, 208, 269` の 4 か所は、`"Basic"` という名前で `UnlitPS.hlsl` を読もうとしている。しかし `"Basic"` は先に `BasicPS` で登録されている（30 か所）ため、**UnlitPS は一度も使われず、ライティングありの BasicPS で描かれている**。キャッシュを消す `ResourceManager::Clear()` は終了時にしか呼ばれない。
- パスの書き方も揃っていない。`"Particle"` は `L"shaders/…"` で 13 か所、`L"Assets/shaders/…"` で 1 か所。`"Basic"` にも `L"shaders/…"` が 1 か所ある。動いているのは、読めなかったときに `Assets/` を付けて読み直す処理（`ResourceManagerShaders.cpp:40` 以降）があるから。

| 名前 | VS / PS | 回数 |
|---|---|---|
| `"Basic"` | `Assets/shaders/BasicVS` / `BasicPS` | 30 |
| `"Basic"` | `Assets/shaders/BasicVS` / **`UnlitPS`** | 4 |
| `"Basic"` | `shaders/BasicVS` / `BasicPS` | 1 |
| `"Particle"` | `shaders/ParticleVS` / `ParticlePS` | 13 |
| `"Particle"` | `Assets/shaders/ParticleVS` / `ParticlePS` | 1 |

**直し方**
- すぐできる対処：4 か所を `"Unlit"` という別の名前にする。リザルト画面の見た目が変わるので、実機での確認が要る。
- 根本的な対処：名前とパスの組を 1 か所の表（`enum class ShaderId` と対応表）にまとめ、`LoadShader` を 77 か所で直接呼ぶのをやめる。あわせて、キャッシュに当たったときにパスが違っていれば警告を出す。

### 3-2. 本番の物理と打球予測で、同じ定数を別々に書いている

`src/game/systems/PhysicsSystemSimulation.cpp` と `src/game/utils/TrajectorySimulation.h` に、同じ式と同じ数値が二重にある。

| 値 | 意味 | 物理側 | 予測側 |
|---|---|---|---|
| `9.8f` | 重力 | `PhysicsSystem.cpp:41` | `TrajectorySimulation.h:103` |
| `0.000876f` | 空気抵抗の係数 K | `PhysicsSystemSimulation.cpp:477` | `TrajectorySimulation.h:227` |
| `windSpeed * 0.1f` | 風の強さの倍率 | `:490` | `:235` |
| `0.03f` / `0.90f` | 低速での止め判定（速さ／平らさ） | `:469` | `:220` |
| `0.02f` | 極低速の停止 | `:461` | 同等の箇所 |
| `0.008f` / `0.98f` | 停止判定（速さ／平らさ） | `:518` | `:246`、`:306`、`ShotGuidePath.h:264` |

- コメントには「予測線と同じ式に揃える」と書かれているが、揃っていることを保証する仕組みはない。
- **すでに食い違いが 1 つある**：空気抵抗の質量割りが、予測側は `std::max(mass, 0.001f)` で 0 除算を防いでいるのに、物理側は `/ rb.mass` のまま。
- 重力 `9.8f` はほかに `PhysicsFriction.h:29, 196`、`GameJuiceSystemEnvironmentUpdate.cpp:34`、`ResultSceneVisuals.cpp:90, 278` にもある（演出用のものは物理と別の値でもよいが、名前は分ける）。
- `src/game/utils/GameplayPhysicsConstants.h` という置き場所はあるのに、定数は 4 つ（`kBallRadius` など）しか入っていない。

**直し方**：上の値を `GameplayPhysicsConstants.h` に `kGravity`、`kAirDragK`、`kWindForceScale`、`kStopSpeed`、`kStopFlatness` などとして移し、両方から参照する。さらに進めるなら、1 サブステップ分の積分を共通の関数にまとめる。

### 3-3. 地面の材質番号：enum があるのに、別に定義し直されている

- 正式な定義は `enum class TerrainMaterial`（`src/game/components/WikiComponents.h:176`）。Fairway=0、Rough=1、Bunker=2、Green=3、Ice=4、Water=5、Lava=6、Stone=7。
- 同じ番号を `uint8_t` の定数として独自に定義しているファイルが 3 つあり、定義している材質の種類もばらばら。

| ファイル | 独自の定数 |
|---|---|
| `src/game/systems/GrassFieldBuilder.cpp:18-20` | `kMaterialFairway`、`kMaterialRough`、`kMaterialGreen` |
| `src/game/systems/TerrainBackdrop.cpp:18-23` | `kFairway`、`kRough`、`kSand`、`kGreen`、`kIce`、`kStone` |
| `src/game/systems/TerrainGeneratorLandforms.cpp:18-23` | `kFairway`、`kSand`、`kGreen`、`kWater`、`kLava`、`kStone` |

- 数字をそのまま書いている箇所もある。
  - `TerrainGeneratorLandforms.cpp:786`：`material = 4; // 山頂の氷`（このファイルには `kIce` が定義されていない）
  - `TerrainGeneratorLandforms.cpp:330`：`biome == 1 ? kSand : 1`（`1` は Rough）
  - `TerrainGeneratorPlatforms.cpp:66-68`：`uint8_t{4}`、`uint8_t{7}`、`uint8_t{1}`
  - `Assets/shaders/TerrainPS.hlsl:191-192`：`abs(materialLayerA - 2.0f)`（2 はバンカー）
- 材質の番号を並べ替えたり追加したりすると、黙って壊れる。

**直し方**：独自の定数を消し、`TerrainMaterial` を使う（`uint8_t` に入れる箇所では `static_cast<uint8_t>(TerrainMaterial::Ice)` のような補助関数を 1 つ用意する）。シェーダー側にも同じ番号を `static const` で定義し、C++ の定義場所をコメントで示す。

### 3-4. biome（地形の種類）が名前のない int

- 意味は `src/game/systems/TerrainGenerator.h:28` のコメント（草原・砂漠・氷原・岩場）にしか書かれていない。0=草原、1=砂漠、2=氷原、3=岩場。
- `biome == 1` や `switch (biome) case 1:` が **6 ファイル・15 か所以上**ある：`TerrainBackdrop.cpp`（`:105`、`:126`、`:136`、`:158`、`:257`）、`TerrainGeneratorLandforms.cpp`（`:207`、`:217`、`:225`、`:249`、`:330-332`、`:349`、`:785-795`）、`TerrainGeneratorNoise.cpp:110`、`TerrainGeneratorPlatforms.cpp:66-67, 127`、`WikiTerrainBuild.cpp:101`、`WikiTerrainDecorations.cpp`。
- 名前から想像できない対応が、コメントなしで書かれている：「氷原（2）の窪地は水」「岩場（3）の窪地は溶岩」（`TerrainGeneratorLandforms.cpp:790-791`）。
- 呼び出し側でも `tconf.biome = 0;` と数字を書いている（`TitleScene.cpp:106`、`TitleSceneStartup.cpp:102`）。

**直し方**：`enum class Biome { Grassland, Desert, Ice, Rock }` を作り、`TerrainLayoutRules::DetermineBiome` の戻り値と `TerrainConfig::biome` の型を変える。型を変えればコンパイラが修正の要る箇所をすべて教えてくれる。`TerrainGeneratorPlatforms.cpp:100` の `biome * 83492791u`（シード計算）は、変更後も同じ値になるよう `static_cast<uint32_t>` で残す。

---

## 4. C++ とシェーダーの間の番号の取り決め

| 取り決め | 現状 | 評価 |
|---|---|---|
| 粒子の形の番号 1〜8 | C++ 側は `customFlags = {mist ? 1.0f : 2.0f, …}` と数字のまま（`GameJuiceSystem*` に 39 か所）。シェーダー側も `shapeMode > 0.5 && shapeMode < 1.5` を 8 段並べている（`ParticlePS.hlsl:65-122`）。`ParticleVS.hlsl:71, 89` の `Flags.z` の 5 と 6 も同じ | **両側とも名前がない**。いちばん分かりにくい |
| ショットガイドの形の番号 | C++ 側は `game::guide::shape::kRibbonFlight` などに名前が付いている（`src/game/utils/ShotGuideStyle.h:18-27`）。シェーダー側は `mode < 7.5` などの数字のまま（`ShotGuidePS.hlsl:123-191`、`ShotGuideVS.hlsl:63-99`） | C++ 側は手本になる。シェーダー側に `static const` で同じ名前を付ければ解決する |
| Basic の `Flags.w`（1 = カップのくり抜き、2 = ディザー） | `RenderSystem.cpp:704` で float の足し算、`BasicVS.hlsl:99` で `>= 2.0f` と判定 | 意味はコメントにだけ書かれている |
| カップ数の上限 32 | `Assets/shaders/GolfCupClip.hlsli:12` と `RenderSystem.cpp:52` の両方に書かれ、コメントで対応を示している | 許容範囲。構造体のサイズを `static_assert` で確かめると、より安全 |

**直し方の方針**：番号は C++ 側の `namespace` に `constexpr` で定義し（ShotGuide と同じ形）、シェーダー側にも同じ名前の `static const` を hlsli に置き、互いの定義場所をコメントで示す。判定は `abs(mode - kShapeX) < 0.5` のような関数（`IsShape(mode, kShapeX)`）にまとめる。

---

## 5. 調整値の直書き

数値リテラル（0、1、2、0.5 などのありふれた値を除く）は約 8,000 個ある。値の数そのものより、「データの表に置いてあるか、処理の中に埋まっているか」で評価する。

### 5-1. 多いファイル

| 数値の数 | 100 行あたり | ファイル | 評価 |
|---|---|---|---|
| 559 | 64 | `src/game/systems/GameJuiceSystemEnvironment.cpp` | 粒子の設定が処理の中に埋まっている。表にする（[1-3](#1-3-同じ条件で何度も分岐する優先度高効果最大)） |
| 305 | 50 | `src/game/scenes/TitleSceneStartup.cpp` | 3D の配置と UI の座標がすべて直書き（`:131-166`、UI 座標だけで 49 か所） |
| 227 / 213 | 49 / 57 | `src/graphics/SkyboxTextureGeneratorProcedural.cpp` / `…Theme.cpp` | テーマのパラメータ。データの表として独立させる余地がある |
| 202 | 42 | `src/game/systems/GameJuiceSystemImpact.cpp` | `rand() % 100` の手書き 11 か所、C スタイルのキャスト 14 か所 |
| 168 | 45 | `Assets/shaders/GrassFieldVS.hlsl` | 芝の形と色の係数 |
| 161 | 36 | `Assets/shaders/TerrainPS.hlsl` | 地面の模様の係数 |
| 150 | 33 | `src/game/scenes/TitleSceneCourseSelect.cpp` | UI の座標・色の直書き |
| 144 | 32 | `src/game/systems/UIBarGaugeRenderSystem.cpp` | 描画の係数 |
| 101 | 72 | `Assets/shaders/ParticlePS.hlsl` | 形ごとの描き方の係数。[4 章](#4-c-とシェーダーの間の番号の取り決め)の番号判定と合わせて整理する |

### 5-2. データ表なので問題ないもの

`src/game/components/EnvironmentPresets.h`、`src/game/systems/ParticleSystem.h`（`GetParticleConfig`）、`src/game/utils/UIConstants.h`、`src/graphics/TextStyle.h`、`src/game/utils/ShotGuideStyle.h`。特に `ShotGuideStyle.h` は、単位とコメントが付いていて手本にしてよい書き方。

### 5-3. 処理の中に埋まっている判定のしきい値

`src/game/systems/PhysicsSystemSimulation.cpp` の例：

| 行 | 値 | 推測される意味 |
|---|---|---|
| `:260` | `impactSpeed > 2.0f` | 着地音を鳴らす最低の速さ |
| `:274` | `impactSpeed > 3.0f` | 波紋を出す最低の速さ |
| `:295` | `volume *= 0.8f` | 材質ごとの音量 |
| `:299` | `pitch = 1.1f` | グリーンの音の高さ |
| `:379` | `holeSlowMotionCooldown = 0.25f` | カップ付近のスロー演出の間隔 |
| `:414-415` | `slopeMag > 0.15f`、`breakaway = 0.05f` | 坂で動き出す条件 |

どれも調整するときに探すことになる値なので、関数の先頭か `GameplayPhysicsConstants.h` に `constexpr` で名前を付けて置く。

### 5-4. UI の決まりが使われていない画面

- `UIConstants.h`（定数約 100 個）と `kColor*`（142 回使用）という仕組みがあるのに、次の画面は座標・色を直書きしている：`TitleSceneStartup.cpp`（UI 座標 49 か所）、`RankingScene.cpp`（20）、`AchievementScene.cpp`（20）、`PauseScene.cpp`（16）、`TitleSceneCourseSelect.cpp`（13。ボタンの色も `:139-156` で直書き）。
- 文字サイズの直書きは 115 か所（`20.0f` が 19 回、`18.0f` が 12 回、`24.0f` が 11 回など）。`UIConstants.h` には `kBrowserFontSize` などの用途別の文字サイズがあるので、同じ形で増やす。

### 5-5. 手書きの乱数

`rand() % 100 / 100.0f - 0.5f` の形が 47 か所（`ResultSceneVisuals.cpp` 21、`GameJuiceSystemImpact.cpp` 11、`ResultSceneExit.cpp` 5 など）。同じ系統のファイルに `RandCentered()` / `Rand01()` があるので、それに置き換える。

---

## 6. 同じ意味の値があちこちに書かれている

| 値 | 現状 | 直し方 |
|---|---|---|
| **仮想解像度 1280×720** | 定数として 4 回定義：`src/core/Input.cpp:47`、`src/game/controllers/ArticlePaperEffect.cpp:27`、`GoalRouteEffect.cpp:29`、`MinimapControllerInternals.h:26`。数字の直書き：`ArticleTransitionController.cpp:256, 266, 276`、`LoadingScene.cpp:547, 558`、`MinimapControllerUI.cpp:277-278`、`hud/AchievementToastPanel.cpp:21-23`、`hud/LiePanel.cpp:114`、`Input.h:104-105` | `UIConstants.h` に 1 つだけ置く |
| **円周率** | `3.14159f`、`6.28318f`、`6.2831853f`、`XM_2PI` が混在（直書き 28 か所・14 ファイル）。例：`TerrainGeneratorNoise.cpp:152, 220`、`TerrainGeneratorLandforms.cpp:353`、`SkyGlobeLayout.h:166-203`、`DebugSlopeRules.h:22`（`* 180 / 3.14159…` を手で計算）。HLSL では `ShotGuidePS.hlsl:27` だけが `kTwoPi` を定義 | C++ は `XM_PI` / `XM_2PI` / `XMConvertToDegrees` にそろえる。HLSL は共通の hlsli に `kPi` / `kTwoPi` を置く |
| **輝度の係数** | Rec.601（`0.299, 0.587, 0.114`）：`FXAAPS.hlsl:33`、`PostProcessPS.hlsl:47`、`SkyboxPS.hlsl:68`、`SkyboxTextureGeneratorFace.cpp:210`。Rec.709（`0.2126…`）：`TextRendererImage.cpp:207-297` | 意図して使い分けているのでなければ、hlsli に `Luminance()` として 1 つにまとめる |
| **小さな値（イプシロン）** | `0.01f` 57 回、`0.001f` 42 回、`0.0001f` 24 回、`1e-4f`〜`1e-8f` 計 23 回。共通の定数はない | 1 つにまとめるのではなく、用途ごとに名前を付ける（0 除算を防ぐ値、止まったとみなす速さ、など） |
| **フレーム時間** | `GameContext.h:52` の `dt = 0.016f` と `DebugTimeController.h:9` の `1.0f / 60.0f` | 1 つの定数にする |
| **ディザーの表** | まったく同じ表が `BasicPS.hlsl:24` と `FlagPS.hlsl:14` にある（`TexturedPS.hlsl:24` は別の 4×4 表） | hlsli に 1 つにまとめる |

---

## 7. 文字列のマジック値

| 文字列 | 回数 | 問題点と直し方 |
|---|---|---|
| シェーダーの名前とパス | `LoadShader` の呼び出しが 77 か所 | [3-1](#3-1-シェーダー名-basic-が-2-通りの中身で登録されている実害あり) を参照 |
| `"builtin/quad"` / `"builtin/cube"` / `"builtin/sphere"` / `"builtin/cylinder"` | 28 / 18 / 11 / 6 回（10 ファイル） | 打ち間違えても実行するまで気づけない。定数にする |
| 効果音の `"se_*.mp3"` | 計 48 回、音量も数字のまま | **同じ音の音量が場所ごとに違う**（`se_cancel` は 0.45 / 0.5 / 0.6、`se_shot_soft` は 0.3〜0.7、7 ファイル）。音・ファイル名・標準の音量を 1 つの表にまとめる |
| 材質の表示名（`L"フェアウェイ"` など） | `hud/LiePanel.cpp:33`、`hud/WindPanel.cpp:35, 59`、`devtools/DebugGameplaySnapshot.cpp:16` で別々に対応付け | `MaterialDisplayName(TerrainMaterial)` を 1 つ作る |
| チュートリアル用ページの判定 | `TutorialCourseLayout::IsPresetPage`（`TutorialCourseLayout.cpp:30`）があるのに、`WikiTerrainBuild.cpp:124` と `WikiTerrainSystem.cpp:176` が `== "チュートリアル" \|\| == "フェアウェイ"` を書き直している | 既存の関数を使う |
| `"ja.wikipedia.org"` | 15 回（3 ファイル） | 定数 1 つで足りる |
| コース選択の操作名 `"cs_check"` など | `TitleSceneCourseSelect.cpp:165, 185` | [2-2](#2-2-論理式) を参照 |

---

## 8. 問題がない、またはほぼないもの

- `goto`、`#if 0`、TODO/FIXME：0 件。
- 条件式の中の代入：2 件（`find` のループの定型。`WikiClientJson.cpp:19`、`WikiClientLinks.cpp:119`）。
- `arr[n++]`：12 件（固定長バッファへ追加する定型）。
- 関数形式のマクロ：ログ（`Logger.h`）とプロファイラ（`Profiler.h`）だけ。
- 名前を付けても読みやすくならない数値：ハッシュの係数（`83492791u` など）、暦のアルゴリズムの係数（`AchievementRules.h:140-143`）、varint の境目（`1u << 7`）、ディザーの表の中身、チュートリアルの配置表（`WikiGolfSceneUpdate.cpp:142-144`）、D3D の API に渡す `0xFFFFFFFF` や `nullptr`。

---

## 9. 手を付ける順番（提案）

| 順 | 内容 | 規模 | 確認方法 |
|---|---|---|---|
| 1 | `"Basic"` / UnlitPS の衝突を直す（[3-1](#3-1-シェーダー名-basic-が-2-通りの中身で登録されている実害あり)） | 4 行 | リザルト画面の見た目を実機で確認する（見た目が変わる） |
| 2 | 物理の定数を `GameplayPhysicsConstants.h` に集める（[3-2](#3-2-本番の物理と打球予測で同じ定数を別々に書いている)） | 小〜中 | 値は変えないので、打球と予測線が変わらないことを確認する |
| 3 | 材質番号を `TerrainMaterial` にそろえ、`Biome` を enum にする（[3-3](#3-3-地面の材質番号enum-があるのに別に定義し直されている)、[3-4](#3-4-biome地形の種類が名前のない-int)） | 中 | コンパイラが全箇所を指摘する。地形生成のテスト（`test_terrain_generation.cpp`）で、同じシードから同じ地形ができることを確認する |
| 4 | 粒子の形の番号に両側で名前を付け、GameJuice の設定を表にする（[4 章](#4-c-とシェーダーの間の番号の取り決め)、[1-3](#1-3-同じ条件で何度も分岐する優先度高効果最大)） | 中〜大 | 材質ごとの着地・転がりの演出を実機で確認する |
| 5 | 入れ子の三項演算子、`DX_GAME.cpp` の連鎖（[1 章](#1-三項演算子)） | 小 | ビルドと既存のテスト |
| 6 | 1280×720、効果音の表、`builtin/*` の定数化、円周率の統一（[6 章](#6-同じ意味の値があちこちに書かれている)、[7 章](#7-文字列のマジック値)） | 小〜中 | ビルド。効果音は音量を揃えるかどうかを決めてから |
| 7 | UI の決まりの徹底（[5-4](#5-4-ui-の決まりが使われていない画面)）、`TitleSceneCourseSelect.cpp`・`CourseHtml.cpp` の整理（[2 章](#2-構造的な読みにくさ)） | 中 | 画面ごとに見た目を確認する |
| 8 | 500 行を超える関数を段階ごとに分ける（[2-1](#2-1-長い関数ラムダ優先度高)） | 大 | 1 本ずつ行い、そのつど実機で確認する |
