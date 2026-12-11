/**
 * @file TitleSceneStartup.cpp
 * @brief TitleSceneStartup の実装
*/

#include "ResultScene.h"
#include "TitleScene.h"
#include "TitleMenuSheet.h"
#include "TitleSceneSupport.h"
#include "title_cinematic/TitleCinematicDirector.h"
#include "title_cinematic/TitleCinematicTerrain.h"
#include "title_cinematic/TitleCourseScenery.h"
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

  // スカイボックスの生成
  m_skyboxEntity = CreateEntity(ctx.world);
  auto &skybox = ctx.world.Add<components::Skybox>(m_skyboxEntity);
  {
    graphics::SkyboxTextureGenerator gen;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> cubemapSRV;
    bool ok = gen.LoadSeamlessSkyCubemapFromSideFile(
        ctx.graphics.GetDevice(),
        L"Assets/textures/skybox_default_px_1767953230432.png",
        cubemapSRV);
    if (ok) {
      skybox.cubemapSRV  = cubemapSRV;
      skybox.isVisible   = true;
      skybox.brightness  = 1.08f;
      skybox.saturation  = 1.12f;
      skybox.sunDirection = {0.42f, 0.56f, 0.71f};
      skybox.customShaderName = "TitleSkybox";
      skybox.customPixelShaderPath = L"Assets/shaders/TitleSkyboxPS.hlsl";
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
  floorMr.shader = ctx.resource.LoadShader(
      "TitleTerrain", L"Assets/shaders/TerrainVS.hlsl",
      L"Assets/shaders/TitleTerrainPS.hlsl");
  floorMr.isVisible = true;
  floorMr.textureSRV = ctx.resource.LoadTextureSRV(
      "Assets/textures/terrain_materials/terrain_01_rough_albedo.png");
  floorMr.normalMapSRV = ctx.resource.LoadTextureSRV(
      "Assets/textures/terrain_materials/terrain_01_rough_normal_dx.png");
  floorMr.hasTexture = true;
  floorMr.hasNormalMap = true;
  floorMr.color = {1.0f, 1.0f, 1.0f, 1.0f};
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
    const XMFLOAT2 flagPositions[] = {{-5.2f, -48.5f}, {-5.6f, -25.0f}, {8.5f, -15.5f}, {-7.2f, 21.0f}};
    const XMFLOAT4 flagColors[] = {{0.95f, 0.24f, 0.12f, 1.0f},
                                   {0.95f, 0.75f, 0.16f, 1.0f},
                                   {0.18f, 0.56f, 0.96f, 1.0f},
                                   {0.96f, 0.24f, 0.14f, 1.0f}};
    for (int i = 0; i < 4; ++i) {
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
  globeMr.shader = ctx.resource.LoadShader(
      "TitleReflective", L"Assets/shaders/TitleReflectiveVS.hlsl",
      L"Assets/shaders/TitleReflectivePS.hlsl");
  globeMr.color = {0.96f, 0.97f, 1.0f, 1.0f};
  globeMr.isVisible = true;

  m_teeLoEntity = CreateEntity(ctx.world);
  auto &teeLoTr = ctx.world.Add<components::Transform>(m_teeLoEntity);
  teeLoTr.position = {0.0f, 0.5f, 0.0f};
  teeLoTr.scale = {1.0f, 1.0f, 1.0f};
  auto &teeLoMr = ctx.world.Add<components::MeshRenderer>(m_teeLoEntity);
  teeLoMr.mesh = title_cinematic::GetOrCreateHeroTeeMesh(ctx);
  teeLoMr.shader = ctx.resource.LoadShader(
      "TitleScenery", L"Assets/shaders/TitleSceneryVS.hlsl",
      L"Assets/shaders/TitleSceneryPS.hlsl");
  teeLoMr.color = {1.0f, 1.0f, 1.0f, 1.0f};
  teeLoMr.customFlags = {0.0f, 1.0f, 0.0f, 0.0f};
  teeLoMr.castShadow = true;
  teeLoMr.keepsVisibleAtDistance = true;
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

  title_cinematic::TitleCinematicRefs refs;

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
    refs.titleOrnamentEntity = eL;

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
    refs.titleLogoEntity = e;
    // メニューに入ったら、ロゴは右上へ小さく退く（改善案 1。right:3% top:3% 5.4cqw）
    refs.logoMenuRight = core::kVirtualScreenWidth * 0.97f;
    refs.logoMenuTop = 720.0f * 0.03f;
    refs.logoMenuFontSize = 5.4f * 12.8f;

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

  // メニュー: 演出の記事ページと同じ紙 1 枚（改善案 1。中身は TitleMenuSheet）
  {
    const bool tutorialDone = std::filesystem::exists("save_tutorial_done.flag");
    m_menuSheet = std::make_unique<TitleMenuSheet>();
    m_menuSheet->Build(
        ctx, [&]() { return CreateEntity(ctx.world); }, refs,
        !tutorialDone || core::kTrialBuild);
  }

  // 記事本文のライセンス表記（下の帯はなくし、右下に小さく置く）
  {
    auto ec = CreateEntity(ctx.world);
    auto &tc = ctx.world.Add<components::UIText>(ec);
    tc.text = L"記事本文: Wikipedia (CC BY-SA 4.0)";
    tc.x = 860.0f; tc.y = 694.0f;
    tc.width = 400.0f;
    tc.style.fontFamily = "Yu Gothic UI";
    tc.style.fontSize = 12.0f;
    tc.style.color = {1.0f, 1.0f, 1.0f, 0.78f};
    tc.style.align = graphics::TextAlign::Right;
    tc.style.hasShadow = true;
    tc.style.shadowColor = {0.0f, 0.0f, 0.0f, 0.55f};
    tc.style.shadowOffsetX = 1.0f;
    tc.style.shadowOffsetY = 1.0f;
    tc.layer = 51;
    refs.uiTextItems.push_back({ec, 16.80f, 0.70f, 0.0f, 6.0f});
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

  refs.cameraEntity = m_cameraEntity;
  refs.skyboxEntity = m_skyboxEntity;
  refs.terrainEntity = m_floorEntity;
  refs.globeEntity = m_globeEntity;
  refs.teeLoEntity = m_teeLoEntity;
  refs.shadowFocusEntity = m_shadowFocusEntity;
  refs.terrainLayout = terrainLayout;

  ctx.world.Query<components::UIText>().Each([&](ecs::Entity e, components::UIText &ui) {
    if (OwnsEntity(e) && ui.visible) {
      refs.fadeTexts.push_back(e);
      ui.opacity = 0.0f;
    }
  });
  ctx.world.Query<components::UIImage>().Each([&](ecs::Entity e, components::UIImage &ui) {
    if (OwnsEntity(e) && ui.visible) {
      refs.fadeImages.push_back(e);
      ui.opacity = 0.0f;
    }
  });
  ctx.world.Query<components::UIButton>().Each([&](ecs::Entity e, components::UIButton &ui) {
    if (OwnsEntity(e) && ui.visible) {
      refs.menuButtons.push_back(e);
      ui.opacity = 0.0f;
    }
  });

  m_state = TitleState::Flyover;
  m_postFlyoverTime = 0.0f;
  m_cinematicDirector = std::make_unique<title_cinematic::TitleCinematicDirector>();
  m_cinematicDirector->Initialize(ctx, refs);
  m_firstFlyoverFrame = true;
}

} // namespace game::scenes
