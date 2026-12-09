/**
 * @file TitleSceneStartup.cpp
 * @brief TitleSceneStartup の実装
*/

#include "ResultScene.h"
#include "TitleScene.h"
#include "TitleSceneSupport.h"
#include "title_cinematic/TitleCinematicTerrain.h"
#include "title_cinematic/TitleFrameCapture.h"
#include "../../core/BuildEdition.h"
#include "../../audio/AudioSystem.h"
#include "../../core/GameContext.h"
#include "../../core/Input.h"
#include "../../core/SceneManager.h"
#include "../../core/StringUtils.h"
#include "../../graphics/GraphicsDevice.h"
#include "../../graphics/Mesh.h"
#include "../../graphics/VideoPlayer.h"
#include "../../graphics/TextRenderer.h"
#include "../../graphics/SkyboxTextureGenerator.h"
#include "../components/Camera.h"
#include "../components/GrassField.h"
#include "../components/MeshRenderer.h"
#include "../components/PhysicsComponents.h"
#include "../components/Skybox.h"
#include "../components/Transform.h"
#include "../components/UIButton.h"
#include "../components/UIImage.h"
#include "../components/UIText.h"
#include "../components/UIText.h"
#include "../components/WikiComponents.h"
#include "../systems/GlobeModel.h"
#include "../systems/GrassFieldBuilder.h"
#include "../systems/ParticleShapes.h"
#include "../systems/SkyboxRenderSystem.h"
#include "../systems/TerrainGenerator.h"
#include "../systems/WikiClient.h"
#include "../utils/ProceduralFlag.h"
#include "../../core/StringUtils.h"
#include "LoadingScene.h"
#include "SettingsScene.h"
#include "WikiGolfScene.h"
#include "../../core/ScreenConstants.h"
#include <filesystem>
#include <fstream>
#include <string_view>
#include <thread>
#include <vector>
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <windows.h>
#include <shellapi.h> // ShellExecuteA用


namespace game::scenes {

using namespace DirectX;

/**
 * @brief スタートアップロード完了後の初期化処理を行います。
*/
void TitleScene::FinalizeStartupLoad(core::GameContext &ctx) {
  StopIntroAudio(ctx);

// BGM 再生
  if (ctx.audio) {
    ctx.audio->PlayBGM(ctx, "bgm_title.mp3", 0.5f);
  }

  // リソースのロード
  auto basicShader = ctx.resource.LoadShader(
      "Basic", L"Assets/shaders/BasicVS.hlsl", L"Assets/shaders/BasicPS.hlsl");
  auto sphereMesh = ctx.resource.LoadMesh("builtin/sphere");

  // スカイボックスの生成
  m_skyboxEntity = CreateEntity(ctx.world);
  auto &skybox = ctx.world.Add<components::Skybox>(m_skyboxEntity);
  {
    graphics::SkyboxTextureGenerator gen;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> cubemapSRV;
    bool ok = gen.LoadCubemapFromSingleFile(
        ctx.graphics.GetDevice(),
        L"Assets/textures/skybox_default_px_1767953230432.png",
        cubemapSRV);
    if (ok) {
      skybox.cubemapSRV  = cubemapSRV;
      skybox.isVisible   = true;
      skybox.brightness  = 1.25f;
      skybox.saturation  = 1.18f;
    }
  }

  // 地面の生成
  m_floorEntity = CreateEntity(ctx.world);
  auto &floorTr = ctx.world.Add<components::Transform>(m_floorEntity);
  title_cinematic::TitleTerrainLayout terrainLayout;
  floorTr.position = {0.0f, terrainLayout.terrainOffsetY, 0.0f};

  auto &floorMr  = ctx.world.Add<components::MeshRenderer>(m_floorEntity);
  auto tdata = title_cinematic::BuildTitleCinematicTerrain(terrainLayout);
  floorMr.mesh = ctx.resource.CreateDynamicMesh("TitleTerrain", tdata.vertices, tdata.indices);
  floorMr.shader = basicShader;
  floorMr.isVisible = true;
  floorMr.textureSRV = ctx.resource.LoadTextureSRV("Assets/textures/GRASS_BASE.png");
  floorMr.hasTexture = true;
  floorMr.color = {1.35f, 1.45f, 1.22f, 1.0f};
  floorMr.customFlags.x = 30.0f; // UV Scale

  // タイトルの芝（池・砂縁には生やさず、陸地とティーの質感を作り分ける）
  {
    game::systems::GrassFieldTerrainView view;
    view.heights = tdata.heightMap.data();
    view.materials = tdata.materialMap.data();
    view.resolutionX = tdata.config.resolutionX;
    view.resolutionZ = tdata.config.resolutionZ;
    view.width = tdata.config.worldWidth;
    view.depth = tdata.config.worldDepth;
    game::systems::GrassFieldBuildOptions options;
    options.heightOffset = floorTr.position.y;
    options.everythingIsRough = false;
    components::GrassFieldSource grass;
    grass.version = 1;
    grass.data = game::systems::BuildGrassField(view, options);
    ctx.world.SetGlobal(std::move(grass));
  }

  m_shadowFocusEntity = CreateEntity(ctx.world);
  auto &shadowFocusTr = ctx.world.Add<components::Transform>(m_shadowFocusEntity);
  shadowFocusTr.position = {0.0f, 2.7f, 0.0f};

  components::GolfGameState titleWind;
  titleWind.ballEntity = static_cast<uint32_t>(m_shadowFocusEntity);
  titleWind.windDirection = {0.93f, 0.37f};
  titleWind.windSpeed = 2.4f;
  ctx.world.SetGlobal(titleWind);

  if (const auto *grass = ctx.world.GetGlobal<components::GrassFieldSource>();
      grass && grass->data) {
    const XMFLOAT2 flagPositions[] = {{-2.8f, -34.0f}, {3.0f, -22.0f}};
    const XMFLOAT4 flagColors[] = {{0.95f, 0.24f, 0.12f, 1.0f},
                                   {0.95f, 0.75f, 0.16f, 1.0f}};
    for (int i = 0; i < 2; ++i) {
      const auto p = flagPositions[i];
      const float y = game::systems::SampleGrassFieldHeight(*grass->data, p.x, p.y);
      game::utils::ProceduralFlagOptions options;
      options.animationWeight = 1.0f;
      const auto flag = game::utils::CreateProceduralFlag(
          ctx, {p.x, y, p.y}, flagColors[i], options);
      for (const auto e : flag.allEntities) m_entityOwner.Track(e);
    }
  }

  // 地球儀とティー台の生成
  m_globeEntity = CreateEntity(ctx.world);
  auto &globeTr = ctx.world.Add<components::Transform>(m_globeEntity);
  globeTr.position = {0.0f, 2.7f, 0.0f};
  globeTr.scale    = {3.42f, 3.42f, 3.42f}; // 大きく
  XMVECTOR gq = XMQuaternionRotationRollPitchYaw(XMConvertToRadians(15.0f), 0.0f, 0.0f);
  XMStoreFloat4(&globeTr.rotation, gq);

  auto &globeMr = ctx.world.Add<components::MeshRenderer>(m_globeEntity);
  game::systems::ApplyGlobeModel(globeMr, ctx.resource);
  globeMr.shader = basicShader;
  globeMr.color = {0.95f, 0.95f, 0.98f, 1.0f}; // 少し白く
  globeMr.isVisible = true;

  // 白いティー（球体を縦に伸ばしてティーに見立てる）
  m_teeLoEntity = CreateEntity(ctx.world);
  auto &teeLoTr = ctx.world.Add<components::Transform>(m_teeLoEntity);
  teeLoTr.position = {0.0f, 0.5f, 0.0f};
  teeLoTr.scale    = {0.1f, 1.5f, 0.1f};
  auto &teeLoMr = ctx.world.Add<components::MeshRenderer>(m_teeLoEntity);
  teeLoMr.mesh = sphereMesh;
  teeLoMr.shader = basicShader;
  teeLoMr.color = {0.9f, 0.9f, 0.9f, 1.0f};
  teeLoMr.isVisible = true;

  // カメラの生成
  m_cameraEntity = CreateEntity(ctx.world);
  auto &camTr = ctx.world.Add<components::Transform>(m_cameraEntity);
  camTr.position = {0.0f, 4.2f, -12.0f}; // やや引き
  XMMATRIX view = XMMatrixLookAtLH(XMLoadFloat3(&camTr.position), XMVectorSet(0, 2.5f, 0, 0), XMVectorSet(0, 1, 0, 0));
  XMStoreFloat4(&camTr.rotation, XMQuaternionRotationMatrix(XMMatrixInverse(nullptr, view)));

  auto &cam = ctx.world.Add<components::Camera>(m_cameraEntity);
  cam.fov = XMConvertToRadians(45.0f);
  cam.isMainCamera = true;

  // UIレイヤーの生成

  // 背景の透かし文字の生成
  {
    auto e = CreateEntity(ctx.world);
    auto &t = ctx.world.Add<components::UIText>(e);
    t.text = L"W";
    t.x = -150.0f; t.y = -200.0f;
    t.style.fontFamily = "Times New Roman";
    t.style.fontSize = 700.0f;
    t.style.color = {1.0f, 1.0f, 1.0f, 0.05f}; // 非常に薄く
    t.layer = 1;
  }

  // メインタイトルロゴの生成
  {
    // 上部装飾線とボールアイコン
    auto eL = CreateEntity(ctx.world);
    auto &tL = ctx.world.Add<components::UIText>(eL);
    tL.text = L"────────────  ⚽  ────────────"; // 単色絵文字として描画される
    tL.x = 0.0f; tL.y = 40.0f;
    tL.style.fontSize = 18.0f;
    tL.style.color = {0.9f, 0.8f, 0.3f, 1.0f};
    tL.style.align = graphics::TextAlign::Center;
    tL.style.hasShadow = true;
    tL.style.shadowColor = {0, 0, 0, 0.6f};
    tL.width = core::kVirtualScreenWidth;
    tL.layer = 50;

    auto e = CreateEntity(ctx.world);
    auto &t = ctx.world.Add<components::UIText>(e);
    t.text = L"WIKI GOLF";
    t.x = 0.0f; t.y = 60.0f;
    t.style.fontFamily = "Times New Roman";
    t.style.fontSize = 120.0f;
    t.style.color = {1.0f, 0.95f, 0.7f, 1.0f}; // ゴールド
    t.style.useGradient = true;
    t.style.bgGradientEnd = {0.8f, 0.7f, 0.2f, 1.0f}; // テキストカラーには効かないが予備
    t.style.align = graphics::TextAlign::Center;
    t.style.hasShadow = true;
    t.style.shadowColor = {0, 0, 0, 0.8f};
    t.style.shadowOffsetX = 4.0f;
    t.style.shadowOffsetY = 4.0f;
    t.style.hasOutline = true;
    t.style.outlineColor = {0.3f, 0.2f, 0.05f, 0.9f}; // 金枠エッジ風
    t.style.outlineWidth = 2.0f;
    t.width = core::kVirtualScreenWidth;
    t.layer = 50;

    auto eS = CreateEntity(ctx.world);
    auto &tS = ctx.world.Add<components::UIText>(eS);
    tS.text = L"";
    tS.x = 0.0f; tS.y = 195.0f;
    tS.style.fontSize = 20.0f;
    tS.style.color = {1.0f, 1.0f, 1.0f, 1.0f};
    tS.style.align = graphics::TextAlign::Center;
    tS.style.hasShadow = true;
    tS.style.shadowColor = {0, 0, 0, 0.8f};
    tS.width = core::kVirtualScreenWidth;
    tS.layer = 50;
  }

  // 左パネルの生成
  {
    // 背景カード (白・角丸)
    auto ep = CreateEntity(ctx.world);
    auto &tp = ctx.world.Add<components::UIText>(ep);
    tp.text = L"";
    tp.x = 40.0f; tp.y = 260.0f;
    tp.width = 340.0f; tp.height = 410.0f; // 下パネル(y=680)と被らないように430->410へ短縮
    tp.style.bgColor = {0.98f, 0.98f, 0.98f, 0.95f};
    tp.style.cornerRadius = 16.0f;
    tp.style.hasShadow = true;
    tp.style.shadowColor = {0.0f, 0.0f, 0.0f, 0.4f};
    tp.style.shadowOffsetX = 4.0f;
    tp.style.shadowOffsetY = 4.0f;
    tp.layer = 10;

    // 「W」背景透かし (カード内)
    auto ew = CreateEntity(ctx.world);
    auto &tw = ctx.world.Add<components::UIText>(ew);
    tw.text = L"W";
    tw.x = 240.0f; tw.y = 260.0f;
    tw.style.fontFamily = "Times New Roman";
    tw.style.fontSize = 180.0f;
    tw.style.color = {0.9f, 0.9f, 0.9f, 0.8f};
    tw.layer = 11;

    // 見出し「ゴルフ」
    auto et = CreateEntity(ctx.world);
    auto &tt = ctx.world.Add<components::UIText>(et);
    tt.text = L"ゴルフ";
    tt.x = 65.0f; tt.y = 280.0f;
    tt.style.fontSize = 32.0f;
    tt.style.color = {0.1f, 0.1f, 0.1f, 1.0f};
    tt.style.fontFamily = "Times New Roman";
    tt.layer = 12;

    // 出典
    auto ec = CreateEntity(ctx.world);
    auto &tc = ctx.world.Add<components::UIText>(ec);
    tc.text = L"出典: フリー百科事典『ウィキペディア（Wikipedia）』";
    tc.x = 65.0f; tc.y = 325.0f;
    tc.style.fontSize = 11.0f;
    tc.style.color = {0.4f, 0.4f, 0.4f, 1.0f};
    tc.layer = 12;

    // サムネイル画像
    auto ei = CreateEntity(ctx.world);
    auto &ui = ctx.world.Add<components::UIImage>(ei);
    ui.texturePath = "Golfer_swing.jpg";
    ui.x = 65.0f; ui.y = 350.0f;
    ui.width = 120.0f; ui.height = 80.0f; // 左半分に配置
    ui.layer = 12;

    // 記事説明文
    auto ed = CreateEntity(ctx.world);
    auto &td = ctx.world.Add<components::UIText>(ed);
    td.text = L"";
    td.x = 195.0f; td.y = 350.0f;
    td.style.fontSize = 12.0f;
    td.style.color = {0.2f, 0.2f, 0.2f, 1.0f};
    td.layer = 12;

    // ミッション情報 (Start / Goal / Par)
    const wchar_t* missionLabels[] = { L"⚑   Start Page:", L"   Goal Page:", L"   Par:" };
    const wchar_t* missionValues[] = { L"ゴルフ", L"Wikipedia", L"5 Links" };
    for(int i=0; i<3; ++i) {
        auto el = CreateEntity(ctx.world);
        auto &tl = ctx.world.Add<components::UIText>(el);
        tl.text = missionLabels[i];
        tl.x = 65.0f; tl.y = 450.0f + i * 35.0f;
        tl.style.fontSize = 16.0f;
        tl.style.color = {0.3f, 0.3f, 0.3f, 1.0f};
        tl.layer = 12;

        auto ev = CreateEntity(ctx.world);
        auto &tv = ctx.world.Add<components::UIText>(ev);
        tv.text = missionValues[i];
        tv.x = 220.0f; tv.y = 450.0f + i * 35.0f;
        tv.style.fontSize = 18.0f;
        tv.style.color = {0.06f, 0.24f, 0.58f, 1.0f}; // リンク青
        tv.style.fontFamily = "Times New Roman";
        tv.layer = 12;
    }

    // 関連項目見出し
    auto rl = CreateEntity(ctx.world);
    auto &trl = ctx.world.Add<components::UIText>(rl);
    trl.text = L"関連項目";
    trl.x = 65.0f; trl.y = 575.0f;
    trl.style.fontSize = 14.0f;
    trl.style.color = {0.2f, 0.2f, 0.2f, 1.0f};
    trl.layer = 12;

    // 関連項目タグ
    const wchar_t* tags[] = { L"スポーツ", L"球技", L"レジャー", L"オリンピック" };
    float tagX = 65.0f;
    for (int i = 0; i < 4; ++i) {
        auto etag = CreateEntity(ctx.world);
        auto &ttag = ctx.world.Add<components::UIText>(etag);
        ttag.text = tags[i];
        ttag.x = tagX; ttag.y = 605.0f;
        ttag.style.fontSize = 12.0f;
        ttag.style.color = {0.06f, 0.24f, 0.58f, 1.0f};
        ttag.style.bgColor = {0.95f, 0.95f, 0.98f, 1.0f};
        ttag.style.borderColor = {0.7f, 0.8f, 0.9f, 1.0f};
        ttag.style.borderWidth = 1.0f;
        ttag.style.cornerRadius = 4.0f;
        ttag.layer = 12;
        // タグの幅を概算してXをずらす
        tagX += wcslen(tags[i]) * 13.0f + 30.0f;
    }
  }

  // 右パネルの生成
  {
    // メニュー背景 (濃紺・半透明・金枠)
    auto ep = CreateEntity(ctx.world);
    auto &tp = ctx.world.Add<components::UIText>(ep);
    tp.text = L"";
    tp.x = 880.0f;
    tp.y = core::kTrialBuild ? 260.0f : 200.0f;
    tp.width = 360.0f;
    tp.height = core::kTrialBuild ? 410.0f : 470.0f;
    tp.style.bgColor = {0.04f, 0.10f, 0.18f, 0.85f};
    tp.style.cornerRadius = 16.0f;
    tp.style.borderWidth = 2.0f;
    tp.style.borderColor = {0.8f, 0.7f, 0.3f, 1.0f};
    tp.style.hasShadow = true;
    tp.layer = 10;

    // 各メニュー項目を UIButton コンポーネントで定義
    bool tutorialDone = std::filesystem::exists("save_tutorial_done.flag");
    const wchar_t* tutorialLabel = L"  チュートリアル (NEW!)";
    if (tutorialDone) {
      tutorialLabel = L"  チュートリアル";
    }
    struct MenuItem { const wchar_t* label; const char* action; };
    std::vector<MenuItem> menuItems;
    if constexpr (core::kTrialBuild) {
      // 体験版: チュートリアル (完了後に1プレイへ進む) のみ開始できる。
      menuItems = {
          {L"▶  チュートリアルから遊ぶ", "tutorial"},
          {L"⚙  オプション",     "option"},
          {L"  終了",         "exit"},
      };
    } else {
      menuItems = {
          {L"▶  はじめから",   "new_game"},
          {tutorialLabel, "tutorial"},
          {L"↺  デイリーチャレンジ", "daily"},
          {L"⚑  コース選択",   "course"},
          {L"⚙  オプション",     "option"},
          {L"  終了",         "exit"},
      };
    }
    const int menuCount = static_cast<int>(menuItems.size());

    if constexpr (!core::kTrialBuild) {
      auto oniEntity = CreateEntity(ctx.world);
      auto &oniButton = ctx.world.Add<components::UIButton>(oniEntity);
      oniButton.label = L"ノーヒント";
      oniButton.noHintToggle = true;
      oniButton.action = "oni_mode";
      oniButton.x = 890.0f;
      oniButton.y = 212.0f;
      oniButton.width = 340.0f;
      oniButton.height = 48.0f;
      oniButton.visible = true;
      oniButton.normalColor = {0.04f, 0.07f, 0.10f, 1.0f};
      oniButton.hoverColor = {0.12f, 0.14f, 0.16f, 1.0f};
      oniButton.pressedColor = {0.07f, 0.08f, 0.10f, 1.0f};
      oniButton.textStyle.fontSize = 22.0f;
      oniButton.textStyle.color = {0.95f, 0.95f, 0.95f, 1.0f};
      oniButton.textStyle.align = graphics::TextAlign::Center;
    }

    for (int i = 0; i < menuCount; ++i) {
      auto eb = CreateEntity(ctx.world);
      auto &btn = ctx.world.Add<components::UIButton>(eb);
      btn.label = menuItems[i].label;
      btn.action = menuItems[i].action;
      btn.x = 890.0f;
      btn.y = 272.0f + i * 60.0f;
      btn.width = 340.0f;
      btn.height = 48.0f;
      btn.visible = true;
      // 通常時: 透明
      btn.normalColor  = {0.0f,  0.0f,  0.0f,  0.0f};
      // ホバー時: ゴールド
      btn.hoverColor   = {1.0f,  0.85f, 0.3f,  0.9f};
      // プレス時: 濃い金色
      btn.pressedColor = {0.8f,  0.6f,  0.1f,  1.0f};
      btn.textStyle.fontSize = 26.0f;
      btn.textStyle.color = {0.95f, 0.95f, 0.95f, 1.0f};
      btn.textStyle.align = graphics::TextAlign::Left;

      const bool isTutorialItem =
          std::string_view(menuItems[i].action) == "tutorial";
      if (isTutorialItem && (!tutorialDone || core::kTrialBuild)) {
          btn.normalColor  = {0.8f,  0.6f,  0.1f,  0.2f};
          btn.textStyle.color = {1.0f, 0.9f, 0.3f, 1.0f};
      }

      // セパレータ（最後以外）
      if (i < menuCount - 1) {
        auto es = CreateEntity(ctx.world);
        auto &ts = ctx.world.Add<components::UIText>(es);
        ts.text = L"────────────────────────";
        ts.x = 905.0f; ts.y = 272.0f + i * 60.0f + 44.0f;
        ts.style.fontSize = 12.0f;
        ts.style.color = {0.3f, 0.4f, 0.5f, 0.5f};
        ts.layer = 11;
      }

      m_menuEntries.push_back({eb, 0, menuItems[i].label, btn.y, false});
    }

    // Go to Wikipedia リンク
    auto eLink = CreateEntity(ctx.world);
    auto &btnLink = ctx.world.Add<components::UIButton>(eLink);
    btnLink.label  = L"Go to Wikipedia  ";
    btnLink.action = "wikipedia";
    btnLink.x = 890.0f;
    btnLink.y = 615.0f;
    btnLink.width  = 340.0f;
    btnLink.height = 36.0f;
    btnLink.visible = true;
    btnLink.normalColor  = {0.0f, 0.0f, 0.0f, 0.0f};
    btnLink.hoverColor   = {0.0f, 0.0f, 0.0f, 0.0f};
    btnLink.pressedColor = {0.0f, 0.0f, 0.0f, 0.0f};
    btnLink.textStyle.fontSize = 20.0f;
    btnLink.textStyle.color = {0.4f, 0.6f, 0.9f, 1.0f};
    btnLink.textStyle.align = graphics::TextAlign::Center;
    m_menuEntries.push_back({eLink, 0, L"Go to Wikipedia", btnLink.y, false});

    if constexpr (core::kTrialBuild) {
      // 体験版の案内文 (メニュー項目が少ないぶん空いた領域に表示する)
      auto eTrial = CreateEntity(ctx.world);
      auto &tt = ctx.world.Add<components::UIText>(eTrial);
      tt.text = L"体験版\nチュートリアルと、その後の\n1プレイを遊べます";
      tt.x = 890.0f; tt.y = 470.0f;
      tt.width = 340.0f;
      tt.style.fontSize = 20.0f;
      tt.style.color = {1.0f, 0.9f, 0.3f, 1.0f};
      tt.style.align = graphics::TextAlign::Center;
      tt.layer = 11;
    }
  }

  // 下部ナビゲーションの生成
  {
    // 半透明帯
    auto eb = CreateEntity(ctx.world);
    auto &tb = ctx.world.Add<components::UIText>(eb);
    tb.text = L"";
    tb.x = 0.0f; tb.y = 680.0f;
    tb.width = core::kVirtualScreenWidth; tb.height = 40.0f;
    tb.style.bgColor = {0.0f, 0.0f, 0.0f, 0.5f};
    tb.layer = 50;

    // オンラインランキング (体験版にはランキングがない)
    if constexpr (!core::kTrialBuild) {
      auto e1 = CreateEntity(ctx.world);
      auto &t1 = ctx.world.Add<components::UIButton>(e1);
      t1.label = L" オンラインランキング";
      t1.action = "ranking";
      t1.x = 450.0f; t1.y = 685.0f;
      t1.width = 180.0f; t1.height = 30.0f;
      t1.textStyle.fontSize = 16.0f;
      t1.textStyle.color = {0.9f, 0.9f, 0.9f, 1.0f};
      t1.textStyle.align = graphics::TextAlign::Center;
      t1.normalColor = {1.0f, 1.0f, 1.0f, 0.1f};
      t1.hoverColor = {1.0f, 1.0f, 1.0f, 0.3f};
      t1.pressedColor = {0.8f, 0.8f, 0.8f, 0.4f};
    }

    // 実績 (体験版には実績がない)
    if constexpr (!core::kTrialBuild) {
      auto e2 = CreateEntity(ctx.world);
      auto &t2 = ctx.world.Add<components::UIButton>(e2);
      t2.label = L" 実績";
      t2.action = "achievement";
      t2.x = 650.0f; t2.y = 685.0f;
      t2.width = 120.0f; t2.height = 30.0f;
      t2.textStyle.fontSize = 16.0f;
      t2.textStyle.color = {0.9f, 0.9f, 0.9f, 1.0f};
      t2.textStyle.align = graphics::TextAlign::Center;
      t2.normalColor = {1.0f, 1.0f, 1.0f, 0.1f};
      t2.hoverColor = {1.0f, 1.0f, 1.0f, 0.3f};
      t2.pressedColor = {0.8f, 0.8f, 0.8f, 0.4f};
    }

    // フィードバック (体験版・製品版共通。押すとフィードバックフォームを開く)
    {
      auto e3 = CreateEntity(ctx.world);
      auto &t3 = ctx.world.Add<components::UIButton>(e3);
      t3.label = L"感想・不具合を送る";
      t3.action = "feedback";
      t3.x = 20.0f; t3.y = 685.0f;
      t3.width = 180.0f; t3.height = 30.0f;
      t3.textStyle.fontSize = 16.0f;
      // 他の下部ボタンより目に留まるよう、右メニューと同じ金色で塗る。
      // ホバー時は逆に暗い地に金文字にする (文字色は TitleSceneUpdate で切り替え)
      t3.textStyle.color = {0.05f, 0.05f, 0.05f, 1.0f};
      t3.textStyle.align = graphics::TextAlign::Center;
      t3.normalColor = {1.0f, 0.85f, 0.3f, 0.9f};
      t3.hoverColor = {0.8f, 0.7f, 0.3f, 0.18f};
      t3.pressedColor = {0.8f, 0.6f, 0.1f, 1.0f};

      // 金の枠 (UIButton は枠を持たないので、同じ矩形に枠だけの UIText を重ねる)
      auto ef = CreateEntity(ctx.world);
      auto &tf = ctx.world.Add<components::UIText>(ef);
      tf.text = L"";
      tf.x = t3.x; tf.y = t3.y;
      tf.width = t3.width; tf.height = t3.height;
      // 背景の a が 0 だと枠も描かれないので、見えないほどの値を入れる
      tf.style.bgColor = {0.0f, 0.0f, 0.0f, 0.001f};
      tf.style.borderWidth = 1.5f;
      tf.style.borderColor = {0.8f, 0.7f, 0.3f, 1.0f};
      tf.layer = 52;
    }

    // コピーライト
    auto ec = CreateEntity(ctx.world);
    auto &tc = ctx.world.Add<components::UIText>(ec);
    tc.text = L"記事本文: Wikipedia (CC BY-SA 4.0)";
    tc.x = 860.0f; tc.y = 690.0f;
    tc.style.fontSize = 14.0f;
    tc.style.color = {0.6f, 0.6f, 0.6f, 1.0f};
    tc.style.align = graphics::TextAlign::Right;
    tc.width = 400.0f;
    tc.layer = 51;
  }

  // ポップアップUIの生成
  m_popupTimer = 0.0f;

  m_popupBgEntity = CreateEntity(ctx.world);
  auto &pbg = ctx.world.Add<components::UIText>(m_popupBgEntity);
  pbg.text = L"";
  pbg.x = 440.0f; pbg.y = 300.0f;
  pbg.width = 400.0f; pbg.height = 120.0f;
  pbg.style.bgColor = {0.15f, 0.2f, 0.3f, 0.0f}; // アルファ0
  pbg.style.cornerRadius = 16.0f;
  pbg.style.borderWidth = 2.0f;
  pbg.style.borderColor = {0.9f, 0.85f, 0.3f, 0.0f};
  pbg.style.hasShadow = true;
  pbg.layer = 100;
  pbg.visible = false;

  m_popupTextEntity = CreateEntity(ctx.world);
  auto &ptxt = ctx.world.Add<components::UIText>(m_popupTextEntity);
  ptxt.text = L"Coming Soon...\n\n現在開発中です";
  ptxt.x = 440.0f; ptxt.y = 330.0f;
  ptxt.width = 400.0f;
  ptxt.style.fontSize = 22.0f;
  ptxt.style.color = {1.0f, 1.0f, 1.0f, 0.0f}; // アルファ0
  ptxt.style.align = graphics::TextAlign::Center;
  ptxt.layer = 101;
  ptxt.visible = false;

  CreateCourseSelectUI(ctx);

  if (!m_startupNotice.empty()) {
    if (auto *notice = ctx.world.Get<components::UIText>(m_popupTextEntity)) {
      notice->text = m_startupNotice;
    }
    m_popupDuration = 6.0f;
    m_popupTimer = m_popupDuration;
    m_startupNotice.clear();
  }

  m_flyoverTexts.clear();
  m_flyoverImages.clear();
  m_flyoverButtons.clear();
  ctx.world.Query<components::UIText>().Each([&](ecs::Entity e, components::UIText &ui) {
    if (OwnsEntity(e) && ui.visible) {
      m_flyoverTexts.push_back(e);
      ui.opacity = 0.0f;
    }
  });
  ctx.world.Query<components::UIImage>().Each([&](ecs::Entity e, components::UIImage &ui) {
    if (OwnsEntity(e) && ui.visible) {
      m_flyoverImages.push_back(e);
      ui.opacity = 0.0f;
    }
  });
  ctx.world.Query<components::UIButton>().Each([&](ecs::Entity e, components::UIButton &ui) {
    if (OwnsEntity(e) && ui.visible) {
      m_flyoverButtons.push_back(e);
      ui.visible = false;
    }
  });

  m_flyoverBall = CreateEntity(ctx.world);
  ctx.world.Add<components::Transform>(m_flyoverBall);
  auto &shotBall = ctx.world.Add<components::MeshRenderer>(m_flyoverBall);
  shotBall.mesh = ctx.resource.LoadMesh("Assets/models/golfball.glb");
  shotBall.shader = basicShader;
  shotBall.normalMapSRV = ctx.resource.LoadTextureSRV("Assets/models/golfball_n.png");
  shotBall.hasNormalMap = static_cast<bool>(shotBall.normalMapSRV);
  shotBall.isVisible = false;
  shotBall.drawsInFront = true;
  if (const auto *mesh = ctx.resource.GetMesh(shotBall.mesh)) {
    m_flyoverBallScale = 0.20f / std::max(mesh->GetBounds().Radius, 0.0001f);
  }
  m_flyoverTrail.clear();
  for (int i = 0; i < 32; ++i) {
    const auto e = CreateEntity(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &trail = ctx.world.Add<components::MeshRenderer>(e);
    trail.mesh = ctx.resource.LoadMesh("builtin/quad");
    trail.shader = ctx.resource.LoadShader("Trail", L"Assets/shaders/TrailVS.hlsl", L"Assets/shaders/ParticlePS.hlsl");
    trail.customFlags = {game::particle::shape::kTrail, 0.0f, 0.0f, 0.0f};
    trail.color = {1.5f, 1.2f, 0.45f, 0.6f};
    trail.isTransparent = true;
    trail.blendMode = components::BlendMode::Add;
    trail.drawsInFront = true;
    trail.isVisible = false;
    m_flyoverTrail.push_back(e);
  }
  const auto pagePart = [&](float x, float y, float width, float height,
                            XMFLOAT4 color, int layer) {
    const auto e = CreateEntity(ctx.world);
    auto &part = ctx.world.Add<components::UIText>(e);
    part.x = x; part.y = y; part.width = width; part.height = height;
    part.style.bgColor = color;
    part.layer = layer; part.opacity = 0.0f;
    return e;
  };
  const wchar_t *pageNames[] = {L"ゴルフ", L"スポーツ", L"オリンピック"};
  for (int i = 0; i < 3; ++i) {
    m_flyoverPages[i].clear();
    const float x = 350.0f + i * 210.0f;
    auto &page = m_flyoverPages[i];
    page.push_back(pagePart(x, 110.0f, 144.0f, 112.0f, {0.97f, 0.98f, 1.0f, 0.9f}, 70));
    const auto title = CreateEntity(ctx.world);
    auto &label = ctx.world.Add<components::UIText>(title);
    label.text = pageNames[i]; label.x = x + 12.0f; label.y = 119.0f;
    label.width = 125.0f; label.style.fontSize = 17.0f;
    label.style.color = {0.12f, 0.18f, 0.25f, 1.0f};
    label.layer = 71; label.opacity = 0.0f;
    page.push_back(title);
    page.push_back(pagePart(x + 12.0f, 148.0f, 113.0f, 2.0f, {0.35f, 0.4f, 0.45f, 0.5f}, 71));
    page.push_back(pagePart(x + 12.0f, 157.0f, 98.0f, 2.0f, {0.35f, 0.4f, 0.45f, 0.5f}, 71));
    page.push_back(pagePart(x + 12.0f, 172.0f, 62.0f, 4.0f, {0.12f, 0.42f, 0.8f, 1.0f}, 71));
    page.push_back(pagePart(x + 12.0f, 188.0f, 110.0f, 2.0f, {0.35f, 0.4f, 0.45f, 0.5f}, 71));
    page.push_back(pagePart(x + 12.0f, 197.0f, 84.0f, 2.0f, {0.35f, 0.4f, 0.45f, 0.5f}, 71));
    if (i < 2) m_flyoverLinks[i] = pagePart(x + 144.0f, 165.0f, 66.0f, 3.0f,
                                             {0.5f, 0.8f, 1.0f, 0.9f}, 69);
    m_flyoverPageY[i].clear();
    for (const auto e : page) {
      m_flyoverPageY[i].push_back(ctx.world.Get<components::UIText>(e)->y);
    }
    const auto makeSpark = [&](float shape, float variant) {
      const auto e = CreateEntity(ctx.world);
      ctx.world.Add<components::Transform>(e);
      auto &mr = ctx.world.Add<components::MeshRenderer>(e);
      mr.mesh = ctx.resource.LoadMesh("builtin/quad");
      mr.shader = ctx.resource.LoadShader("Particle", L"Assets/shaders/ParticleVS.hlsl", L"Assets/shaders/ParticlePS.hlsl");
      mr.customFlags = {shape, variant, 0.0f, 0.0f};
      mr.color = {1.25f, 1.55f, 1.8f, 0.0f};
      mr.isTransparent = true;
      mr.blendMode = components::BlendMode::Add;
      mr.drawsInFront = true;
      mr.isVisible = false;
      return e;
    };
    m_flyoverHalos[i] = makeSpark(game::particle::shape::kImpactHalo, 0.0f);
    m_flyoverSparks[i].clear();
    for (int j = 0; j < 18; ++j) {
      m_flyoverSparks[i].push_back(makeSpark(game::particle::shape::kNone,
                                             game::particle::variant::kCrossStar));
    }
  }
  m_flyoverMotes.clear();
  for (int i = 0; i < 48; ++i) {
    const auto e = CreateEntity(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = ctx.resource.LoadMesh("builtin/quad");
    mr.shader = ctx.resource.LoadShader("Particle", L"Assets/shaders/ParticleVS.hlsl", L"Assets/shaders/ParticlePS.hlsl");
    mr.customFlags = {game::particle::shape::kNone, game::particle::variant::kCrossStar, 0.0f, 0.0f};
    mr.color = {1.0f, 0.87f, 0.50f, 0.0f};
    mr.isTransparent = true; mr.blendMode = components::BlendMode::Add;
    mr.drawsInFront = true; mr.isVisible = false;
    m_flyoverMotes.push_back(e);
  }
  m_globeFragments.clear();
  for (int i = 0; i < 72; ++i) {
    const auto e = CreateEntity(ctx.world);
    ctx.world.Add<components::Transform>(e);
    auto &mr = ctx.world.Add<components::MeshRenderer>(e);
    mr.mesh = ctx.resource.LoadMesh("builtin/quad");
    mr.shader = ctx.resource.LoadShader("Particle", L"Assets/shaders/ParticleVS.hlsl", L"Assets/shaders/ParticlePS.hlsl");
    mr.customFlags = {game::particle::shape::kNone, game::particle::variant::kCrossStar, 0.0f, 0.0f};
    mr.color = {0.8f, 1.35f, 1.8f, 0.0f};
    mr.isTransparent = true; mr.blendMode = components::BlendMode::Add;
    mr.drawsInFront = true; mr.isVisible = false;
    m_globeFragments.push_back(e);
  }
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_globeEntity)) mr->isVisible = false;
  if (auto *mr = ctx.world.Get<components::MeshRenderer>(m_teeLoEntity)) mr->isVisible = false;
  m_state = TitleState::Flyover;
  m_flyoverTime = 0.0f;
  m_postFlyoverTime = 0.0f;
  ctx.input.SetMouseCursorVisible(false);
  auto &capture = title_cinematic::TitleFrameCapture::Instance();
  capture.BeginFlyoverTimeline();
  capture.RecordAudioEvent(0.0f, "bgm_title.mp3", 0.5f);
  capture.RecordAudioEvent(0.0f, "Assets/sounds/title_flyover_wind.mp3", 0.65f);
  UpdateFlyover(ctx, 0.0f);
  if (ctx.audio) {
    ctx.audio->PlayOneShotFile(ctx, kFlyoverAudioLabel,
                               "Assets/sounds/title_flyover_wind.mp3", 0.65f);
  }
}

} // namespace game::scenes
