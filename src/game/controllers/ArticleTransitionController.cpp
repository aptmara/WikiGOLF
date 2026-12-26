/**
 * @file ArticleTransitionController.cpp
 * @brief ArticleTransitionController の実装
*/

#include "ArticleTransitionController.h"
#include "../../ecs/World.h"
#include "../../core/StringUtils.h"

#include "../../core/Input.h"
#include "../../core/Logger.h"
#include "../../graphics/GraphicsDevice.h"
#include "../../graphics/TextRenderer.h"
#include "../components/Camera.h"
#include "../components/MeshRenderer.h"
#include "../components/Transform.h"
#include "../components/UIText.h"
#include "../components/WikiComponents.h"
#include "hud/HudStyles.h"
#include "../scenes/LoadingSceneUtils.h"
#include "../systems/GlobeModel.h"
#include "../utils/GoalNoticeRules.h"
#include "../utils/UIConstants.h"
#include "../../core/ScreenConstants.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace game::controllers {

namespace {

constexpr float kIntroductionGroundClearance = 2.0f;
constexpr std::size_t kIntroductionTerrainSamples = 32;
constexpr float kIntroductionSkipX = 990.0f;
constexpr float kIntroductionSkipY = 646.0f;
constexpr float kIntroductionSkipWidth = 240.0f;
constexpr float kIntroductionSkipHeight = 48.0f;

// 巡回中のホール名の枠（1280x720 の仮想解像度）
constexpr float kShotCaptionX = 48.0f;
constexpr float kShotCaptionY = 574.0f;
constexpr float kShotCaptionWidth = 560.0f;
constexpr float kShotCaptionHeight = 110.0f;
constexpr float kShotCaptionPadding = 20.0f;
constexpr std::size_t kMaximumFeaturedOneHopHoles = 3;
constexpr std::size_t kLongShotTitleCharacters = 18;

// 読み込みが 100% になってから、その表示を見せておく時間（秒）
constexpr float kBuildCompleteHold = 0.5f;

// 構築がここまで進んだら、残りはすぐ終わるものとして 100% の表示を先に始める。
// 記事の絵が出来上がり、地形の生成に入った時点に当たる。
constexpr float kSpeculativeCompleteProgress = 0.68f;

// ロード画面の背景色。記事の紙はこの色から明るくなるので、切り替わりが目立たない
constexpr DirectX::XMFLOAT3 kTransitionBackgroundColor = {0.08f, 0.14f, 0.28f};

/**
 * @brief 開始時刻からの経過時間をミリ秒で返します。
*/
long long ElapsedMs(const std::chrono::steady_clock::time_point& startedAt) {
    if (startedAt == std::chrono::steady_clock::time_point::min()) {
        return 0;
    }
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - startedAt)
        .count();
}

} // namespace

ArticleTransitionController::ArticleTransitionController() = default;
ArticleTransitionController::~ArticleTransitionController() = default;

bool ArticleTransitionController::IsCourseIntroductionActive() const {
    return m_phase == Phase::ArticleArrival ||
           m_phase == Phase::CourseIntroduction;
}

void ArticleTransitionController::RequestGoalNotice(
    const std::string& goalPage) {
    m_goalNoticeRequested = true;
    m_goalNoticePage = goalPage;
}

void ArticleTransitionController::RequestDirectArrival() {
    m_directArrivalRequested = true;
}

void ArticleTransitionController::Initialize() {
    // UIスタイルの構築
    m_primaryStyle = graphics::TextStyle::Title();
    m_primaryStyle.fontFamily = "Kiwi Maru Medium";
    m_primaryStyle.fontSize = 46.0f;
    m_primaryStyle.align = graphics::TextAlign::Center;
    m_primaryStyle.color = {0.96f, 0.98f, 1.0f, 0.0f}; // 最初は透明
    m_primaryStyle.outlineColor = {0.07f, 0.18f, 0.35f, 0.0f};
    m_primaryStyle.outlineWidth = 2.2f;
    m_primaryStyle.hasShadow = true;
    m_primaryStyle.shadowColor = {0.0f, 0.0f, 0.0f, 0.0f};
    m_primaryStyle.shadowOffsetX = 2.5f;
    m_primaryStyle.shadowOffsetY = 2.5f;

    m_progressStyle = graphics::TextStyle::ModernBlack();
    m_progressStyle.fontFamily = "Kiwi Maru Medium";
    m_progressStyle.fontSize = 28.0f;
    m_progressStyle.align = graphics::TextAlign::Center;
    m_progressStyle.color = {0.1f, 0.45f, 0.6f, 0.0f};
    m_progressStyle.hasShadow = true;
    m_progressStyle.shadowColor = {0.0f, 0.0f, 0.0f, 0.0f};

    m_captionStyle = graphics::TextStyle::ModernBlack();
    m_captionStyle.fontFamily = "Kiwi Maru Medium"; // Tips は日本語文なので丸ゴシックにする
    m_captionStyle.fontSize = 20.0f;
    m_captionStyle.align = graphics::TextAlign::Center;
    m_captionStyle.color = {0.2f, 0.2f, 0.25f, 0.0f};
    m_captionStyle.hasShadow = true;
    m_captionStyle.shadowColor = {0.0f, 0.0f, 0.0f, 0.0f};
}

void ArticleTransitionController::Cleanup(ecs::World& world) {
    LOG_INFO("Transition", "Cleanup started page='{}' total={}ms",
             m_targetPage, ElapsedMs(m_transitionStartedAt));
    DestroyEntities(world);
    m_isActive = false;
    LOG_INFO("Transition", "Cleanup finished page='{}' total={}ms",
             m_targetPage, ElapsedMs(m_transitionStartedAt));
}

void ArticleTransitionController::PrefetchPage(const std::string& targetPage, scenes::WikiPageLoader* pageLoader) {
    if (!pageLoader || m_prefetchTask.valid()) {
        return;
    }
    m_prefetchPage = targetPage;
    m_prefetchProgress = std::make_shared<std::atomic<float>>(0.0f);
    LOG_INFO("Transition", "Background prefetch started page='{}'", targetPage);
    m_prefetchTask = std::async(
        std::launch::async,
        [pageLoader, targetPage, progress = m_prefetchProgress]() {
            return pageLoader->FetchPageDataAsync(targetPage, progress);
        });
}

void ArticleTransitionController::StartTransition(ecs::World& world, resources::ResourceManager& resource, const std::string& targetPage, scenes::WikiPageLoader* pageLoader, ecs::Entity ball, ecs::Entity cam, ecs::Entity sky, game::controllers::MinimapController* minimap) {
    auto* state = world.GetGlobal<components::GolfGameState>();
    m_previousPage = state ? state->currentPage : "";
    m_hasError = false;
    m_errorTimer = 0.0f;
    m_errorMsg = L"";

    m_targetBall = ball;
    m_targetCam = cam;
    m_targetSky = sky;
    m_minimap = minimap;
    m_isActive = true;
    m_phase = Phase::FadeIn;
    m_fadeAlpha = 0.0f;
    m_stateTimer = 0.0f;
    m_targetPage = targetPage;
    m_pageLoader = pageLoader;
    m_loadCompleted = false;
    m_globeRotation = 0.0f;
    m_tipTimer = 0.0f;
    m_tipIndex = 0;
    m_transitionStartedAt = std::chrono::steady_clock::now();
    m_fetchStartedAt = std::chrono::steady_clock::time_point::min();
    m_buildStartedAt = std::chrono::steady_clock::time_point::min();
    m_displayProgress = 0.0f;
    m_buildCompleteTimer = 0.0f;
    m_completeHoldStarted = false;

    LOG_INFO("Transition", "StartTransition page='{}'", m_targetPage);

    const auto spawnStartedAt = std::chrono::steady_clock::now();
    SpawnEntities(world, resource);
    LOG_INFO("Transition", "Transition entities spawned page='{}' elapsed={}ms",
             m_targetPage, ElapsedMs(spawnStartedAt));

    if (m_pageLoader) {
        m_fetchStartedAt = std::chrono::steady_clock::now();
        if (m_prefetchTask.valid() && m_prefetchPage == targetPage) {
            // カップイン演出中などに裏で開始済みの取得を引き継ぐ
            LOG_INFO("Transition", "Using prefetched page data page='{}'", targetPage);
            m_loadTask = std::move(m_prefetchTask);
            m_loadProgress = m_prefetchProgress;
        } else {
            // 非同期ロード開始
            auto pageLoaderPtr = m_pageLoader;
            std::string page = targetPage;
            m_loadProgress = std::make_shared<std::atomic<float>>(0.0f);
            LOG_INFO("Transition", "Async fetch started page='{}'", page);
            m_loadTask = std::async(
                std::launch::async,
                [pageLoaderPtr, page, progress = m_loadProgress]() {
                    return pageLoaderPtr->FetchPageDataAsync(page, progress);
                });
        }
        m_prefetchPage.clear();
        m_prefetchProgress.reset();
    } else {
        LOG_ERROR("Transition", "WikiPageLoader is null!");
    }
}

void ArticleTransitionController::SpawnEntities(ecs::World& world, resources::ResourceManager& resource) {
    auto shaderHandle = resource.LoadShader("Basic", L"Assets/shaders/BasicVS.hlsl", L"Assets/shaders/BasicPS.hlsl");

    CaptureMainCamera(ecs::EntitiesWith<components::Camera>(world));

    // トランジション専用カメラ（既存フィールドと干渉しないよう遥か上空に配置）
    m_cameraEntity = m_entityOwner.Create(world);
    auto& camTr = world.Add<components::Transform>(m_cameraEntity);
    camTr.position = {0.0f, 5000.0f, -30.0f};
    camTr.rotation = {0.0f, 0.0f, 0.0f, 1.0f};

    auto& cam = world.Add<components::Camera>(m_cameraEntity);
    cam.fov = DirectX::XM_PIDIV4;
    cam.nearZ = 0.1f;
    cam.farZ = 1000.0f;
    cam.isMainCamera = true; // メインカメラをジャックする

    // 地球儀エンティティの生成
    m_globeEntity = m_entityOwner.Create(world);
    auto& globeTr = world.Add<components::Transform>(m_globeEntity);
    globeTr.position = {0.0f, 5000.0f, 0.0f};
    globeTr.scale = {2.28f, 2.28f, 2.28f};
    auto& globeMr = world.Add<components::MeshRenderer>(m_globeEntity);
    game::systems::ApplyGlobeModel(globeMr, resource);
    globeMr.shader = shaderHandle;
    globeMr.color = {0.9f, 0.9f, 0.95f, 0.0f}; // 初期アルファ0
    globeMr.isTransparent = true;
    globeMr.isVisible = true;

    // 背景エンティティの生成（暗転用）
    m_bgEntity = m_entityOwner.Create(world);
    auto& bgTr = world.Add<components::Transform>(m_bgEntity);
    bgTr.position = {0.0f, 5000.0f, 50.0f};
    bgTr.scale = {200.0f, 200.0f, 1.0f};
    auto& bgMr = world.Add<components::MeshRenderer>(m_bgEntity);
    bgMr.mesh = resource.LoadMesh("builtin/cube");
    bgMr.shader = shaderHandle;
    bgMr.color = {kTransitionBackgroundColor.x, kTransitionBackgroundColor.y,
                  kTransitionBackgroundColor.z, 1.0f};
    bgMr.isTransparent = false;
    bgMr.isVisible = true;

    // UIテキストエンティティの生成
    m_textEntity = m_entityOwner.Create(world);
    auto& titleText = world.Add<components::UIText>(m_textEntity);
    titleText.text = L"「" + core::ToWString(m_targetPage) + L"」へ移動中…";
    titleText.x = 0.0f;
    titleText.y = 100.0f;
    titleText.width = core::kVirtualScreenWidth;
    titleText.style = m_primaryStyle;
    titleText.visible = true;
    titleText.layer = 20;

    m_progressTextEntity = m_entityOwner.Create(world);
    auto& progText = world.Add<components::UIText>(m_progressTextEntity);
    progText.text = L"0%";
    progText.x = 0.0f;
    progText.y = 160.0f;
    progText.width = core::kVirtualScreenWidth;
    progText.style = m_progressStyle;
    progText.visible = true;
    progText.layer = 20;

    m_captionTextEntity = m_entityOwner.Create(world);
    auto& capText = world.Add<components::UIText>(m_captionTextEntity);
    capText.text = L"記事を読み込んでいます…";
    capText.x = 0.0f;
    capText.y = 600.0f;
    capText.width = core::kVirtualScreenWidth;
    capText.style = m_captionStyle;
    capText.visible = true;
    capText.layer = 20;

    m_introductionPanelEntity = m_entityOwner.Create(world);
    auto& introPanel = world.Add<components::UIText>(m_introductionPanelEntity);
    introPanel.x = kShotCaptionX;
    introPanel.y = kShotCaptionY;
    introPanel.width = kShotCaptionWidth;
    introPanel.height = kShotCaptionHeight;
    game::controllers::hud::ApplySurfaceStyle(introPanel.style);
    introPanel.visible = false;
    introPanel.layer = 30;

    m_introductionDetailEntity = m_entityOwner.Create(world);
    auto& introDetail = world.Add<components::UIText>(m_introductionDetailEntity);
    introDetail.x = kShotCaptionX + kShotCaptionPadding;
    introDetail.y = kShotCaptionY + 78.0f;
    introDetail.width = kShotCaptionWidth - kShotCaptionPadding * 2.0f;
    introDetail.height = 24.0f;
    introDetail.visible = false;
    introDetail.layer = 32;

    m_introductionSkipEntity = m_entityOwner.Create(world);
    auto& introSkip = world.Add<components::UIText>(m_introductionSkipEntity);
    introSkip.text = L"スキップしてスタート";
    introSkip.x = kIntroductionSkipX;
    introSkip.y = kIntroductionSkipY;
    introSkip.width = kIntroductionSkipWidth;
    introSkip.height = kIntroductionSkipHeight;
    introSkip.visible = false;
    introSkip.layer = 32;
}

void ArticleTransitionController::DestroyEntities(ecs::World& world) {
    RestoreMainCamera(ecs::EntitiesWith<components::Camera>(world));
    m_goalNoticePanel.Shutdown();
    m_goalRoute.Shutdown(world);
    m_articlePaper.Shutdown(world);

    m_entityOwner.DestroyAll(world);

    m_globeEntity = m_bgEntity = m_cameraEntity = UINT32_MAX;
    m_textEntity = m_progressTextEntity = m_captionTextEntity = UINT32_MAX;
    m_introductionPanelEntity = m_introductionDetailEntity =
        m_introductionSkipEntity = UINT32_MAX;
}

void ArticleTransitionController::CaptureMainCamera(ecs::EntitiesWith<components::Camera> cameras) {
    m_previousMainCameraEntity = UINT32_MAX;

    cameras.Each(
        [&](ecs::Entity entity, components::Camera& camera) {
            if (camera.isMainCamera && m_previousMainCameraEntity == UINT32_MAX) {
                m_previousMainCameraEntity = entity;
            }
            camera.isMainCamera = false;
        });
}

void ArticleTransitionController::RestoreMainCamera(ecs::EntitiesWith<components::Camera> cameras) {
    if (m_previousMainCameraEntity == UINT32_MAX) {
        return;
    }

    if (auto* camera = cameras.Get<components::Camera>(m_previousMainCameraEntity)) {
        camera->isMainCamera = true;
    }
    m_previousMainCameraEntity = UINT32_MAX;
}

ArticleTransitionController::UpdateResult ArticleTransitionController::Update(
    const core::Input& input, const graphics::GraphicsDevice& graphics,
    resources::ResourceManager& resource, graphics::TextRenderer* textRenderer,
    ecs::World& world, float dt, const PageBuild& build) {
    const auto makeResult = [this](bool finished) {
        UpdateResult result;
        result.finished = finished;
        result.freeCursor = m_wantsFreeCursor;
        m_wantsFreeCursor = false;
        return result;
    };
    if (!m_isActive) return makeResult(true);

    const Parts parts(world);
    m_stateTimer += dt;

    // アニメーション更新
    UpdateAnimation(parts, dt);

    // ロード状況確認とUI更新
    UpdateUI(parts, dt);

    // フェーズ制御
    switch (m_phase) {
        case Phase::FadeIn:
            m_fadeAlpha += FADE_SPEED * dt;
            if (m_fadeAlpha >= 1.0f) {
                m_fadeAlpha = 1.0f;
                m_phase = Phase::Loading;
            }
            break;

        case Phase::Loading:
            // ロードタスクのチェック
            if (!m_loadCompleted && m_loadTask.valid()) {
                auto status = m_loadTask.wait_for(std::chrono::milliseconds(0));
                if (status == std::future_status::ready) {
                    m_loadCompleted = true;
                    // 同期処理ではなく、インクリメンタル構築を開始する
                    auto asyncData = m_loadTask.get();
                    bool hasError = !asyncData.hasData || asyncData.allLinks.empty() || asyncData.articleText.empty();

                    if (hasError) {
                        // 復帰先も取得できないときは、同じ記事の再取得を繰り返さない。
                        if (asyncData.restoringPreviousPage) {
                            LOG_WARN("Transition", "Failed to restore '{}'. Returning to title.", m_previousPage);
                            return {.returnToTitle = true};
                        }
                        LOG_WARN("Transition", "Failed to transition to '{}': No links or load error. Returning to '{}'", m_targetPage, m_previousPage);
                        m_hasError = true;
                        m_errorTimer = 0.0f;
                        m_errorMsg = L"「" + core::ToWString(m_targetPage) + L"」にはリンクがないか、読込エラーです。\n前のページ「" + core::ToWString(m_previousPage) + L"」に戻ります...";

                        // 次にロードするターゲットを前のページに変更
                        m_targetPage = m_previousPage;

                        // 前のページのロードタスクを開始
                        if (m_pageLoader) {
                            auto pageLoaderPtr = m_pageLoader;
                            std::string page = m_targetPage;
                            m_fetchStartedAt = std::chrono::steady_clock::now();
                            m_loadProgress = std::make_shared<std::atomic<float>>(0.0f);
                            m_loadTask = std::async(
                                std::launch::async,
                                [pageLoaderPtr, page, progress = m_loadProgress]() {
                                    auto data = pageLoaderPtr->FetchPageDataAsync(page, progress);
                                    data.restoringPreviousPage = true;
                                    return data;
                                });
                            m_loadCompleted = false; // 再度ロード待ちにする
                        }

                        m_phase = Phase::ErrorWait;
                    } else {
                        LOG_INFO("Transition",
                                 "Async fetch complete page='{}' elapsed={}ms "
                                 "total={}ms links={} extractBytes={} categories={}",
                                 m_targetPage, ElapsedMs(m_fetchStartedAt),
                                 ElapsedMs(m_transitionStartedAt),
                                 asyncData.allLinks.size(),
                                 asyncData.articleText.size(),
                                 asyncData.pageCategories.size());
                        if (m_pageLoader) {
                            LOG_INFO("Transition", "Async fetch complete. Starting incremental build...");
                            m_buildStartedAt = std::chrono::steady_clock::now();
                            m_buildCompleteTimer = 0.0f;
                            m_completeHoldStarted = false;
                            build.begin(std::move(asyncData), m_targetBall, m_targetCam, m_targetSky, m_minimap);
                            m_phase = Phase::Building;
                        } else {
                            m_phase = Phase::FadeOut;
                        }
                    }
                }
            }
            break;

        case Phase::ErrorWait:
            m_errorTimer += dt;
            if (m_errorTimer >= 4.0f) { // 4秒間表示
                m_phase = Phase::Loading;
                m_hasError = false;
                if (auto* text = parts.texts.Get<components::UIText>(m_textEntity)) {
                    text->text = L"「" + core::ToWString(m_targetPage) + L"」へ移動中…";
                }
            }
            break;

        case Phase::Building:
            if (m_pageLoader) {
                constexpr auto kBuildBudget = std::chrono::milliseconds(24);
                const auto stepStart = std::chrono::steady_clock::now();
                bool done =
                    build.step(kBuildBudget);
                const auto stepElapsed =
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - stepStart);
                if (stepElapsed.count() > 33) {
                    LOG_WARN("Transition",
                             "Build step took {} ms at progress {:.2f}",
                             stepElapsed.count(), m_pageLoader->GetBuildProgress());
                }
                if (done) {
                    // 構築失敗も処理終了を返す。旧ホールは削除済みなのでプレイには戻せない。
                    if (!m_pageLoader->DidBuildSucceed()) {
                        LOG_WARN("Transition", "Course build failed for '{}'. Returning to title.", m_targetPage);
                        return {.returnToTitle = true};
                    }
                    LOG_INFO("Transition",
                             "Incremental build complete page='{}' elapsed={}ms "
                             "total={}ms",
                             m_targetPage, ElapsedMs(m_buildStartedAt),
                             ElapsedMs(m_transitionStartedAt));
                    // 100% を見せてから紹介へ移る。先に表示を始めていた分は待ち時間から引く
                    m_completeHoldStarted = true;
                    m_phase = Phase::BuildComplete;
                } else if (m_completeHoldStarted) {
                    m_buildCompleteTimer += dt;
                } else if (m_pageLoader->GetBuildProgress() >=
                           kSpeculativeCompleteProgress) {
                    // 残りは短いので、構築の終わりを待たずに 100% の表示を始める
                    m_completeHoldStarted = true;
                    LOG_INFO("Transition",
                             "Complete display started early page='{}' "
                             "buildElapsed={}ms",
                             m_targetPage, ElapsedMs(m_buildStartedAt));
                }
            } else {
                m_phase = Phase::FadeOut;
            }
            break;

        case Phase::BuildComplete:
            m_buildCompleteTimer += dt;
            if (m_buildCompleteTimer >= kBuildCompleteHold) {
                BeginCourseIntroduction(graphics, resource, textRenderer, world);
            }
            break;

        case Phase::ArticleArrival:
            UpdateArticleArrival(input, world, dt);
            break;

        case Phase::CourseIntroduction:
            UpdateCourseIntroduction(input, world, dt);
            break;

        case Phase::FadeOut:
            m_fadeAlpha -= FADE_SPEED * dt;
            if (m_fadeAlpha <= 0.0f) {
                m_fadeAlpha = 0.0f;
                Cleanup(world);
                return makeResult(true); // トランジション完了
            }
            break;
    }

    // アルファ適用
    if (auto* mr = parts.meshes.Get<components::MeshRenderer>(m_globeEntity)) mr->color.w = m_fadeAlpha;

    return makeResult(false);
}

void ArticleTransitionController::UpdateAnimation(const Parts& parts, float dt) {
    if (IsCourseIntroductionActive()) {
        return;
    }
    // 地球儀の自転
    m_globeRotation += dt * 0.5f;
    if (auto* tr = parts.transforms.Get<components::Transform>(m_globeEntity)) {
        auto rot = DirectX::XMQuaternionRotationRollPitchYaw(0.0f, m_globeRotation, 0.2f);
        DirectX::XMStoreFloat4(&tr->rotation, rot);
    }
}

void ArticleTransitionController::UpdateUI(const Parts& parts, float dt) {
    if (IsCourseIntroductionActive()) {
        return;
    }
    if (m_hasError) {
        if (auto* text = parts.texts.Get<components::UIText>(m_progressTextEntity)) {
            text->text = m_errorMsg;
            auto style = m_progressStyle;
            style.fontSize = 20.0f;
            style.color = {1.0f, 0.35f, 0.35f, m_fadeAlpha}; // 赤色で強調
            text->style = style;
        }
        if (auto* text = parts.texts.Get<components::UIText>(m_textEntity)) {
            text->text = L"エラーが発生しました";
            auto style = m_primaryStyle;
            style.color = {1.0f, 0.35f, 0.35f, m_fadeAlpha};
            text->style = style;
        }
    } else {
        // 取得は実際に済んだ段階（HTML・ライセンス確認・画像の枚数）で進める。
        // 待ち時間の大半は取得なので、表示の 0〜70% を取得に割り当てる。
        const bool building = m_phase == Phase::Building;
        const bool fetching = m_phase == Phase::FadeIn || m_phase == Phase::Loading;
        float fetchProgress = 1.0f;
        if (fetching) {
            fetchProgress = m_loadProgress
                ? m_loadProgress->load(std::memory_order_relaxed) : 0.0f;
        }
        const float buildProgress =
            building && m_pageLoader ? m_pageLoader->GetBuildProgress() : 0.0f;
        const bool complete = (!fetching && !building) || m_completeHoldStarted;
        m_displayProgress = scenes::loading_detail::CombineTransitionProgress(
            fetchProgress, buildProgress, complete, m_displayProgress);
        int percent = static_cast<int>(m_displayProgress * 100.0f);

        if (auto* text = parts.texts.Get<components::UIText>(m_progressTextEntity)) {
            text->text = L"読み込み中 " + std::to_wstring(percent) + L"%";
            auto style = m_progressStyle;
            style.color.w = m_fadeAlpha;
            text->style = style;
        }
        if (auto* text = parts.texts.Get<components::UIText>(m_textEntity)) {
            text->text = L"「" + core::ToWString(m_targetPage) + L"」へ移動中…";
            auto style = m_primaryStyle;
            style.color.w = m_fadeAlpha;
            text->style = style;
        }
    }

    const std::array<std::wstring, 60> tips = {
        L"バンカーの砂粒を数えています。現在1,048,576粒目です。",
        L"ジミー・ウェールズの写真に、季節に合った服を着せています。",
        L"キャディが「パー」の語源を調べています。現在、古代ラテン語の項目まで遡りました。",
        L"ゴルフクラブ6本を五十音順に並べ替えています。",
        L"カップを一度外に出して、拭いてから戻しています。",
        L"芝の一本一本に個別のURLを割り当てています。",
        L"ゴルフボールのディンプル数を手作業で数え直しています。",
        L"グリーンの芝をアルファベット順に並べています。ほぼ変わりません。",
        L"風を一時停止して、折り畳んでいます。",
        L"ボールに名前をつけています。現在「太郎」まで終わりました。",
        L"フェアウェイの緑色を16進数カラーコードで再定義しています。",
        L"キャディが「バーディ」の鳥の種類を調べています。現在、鳥類学の専門論文まで到達しました。",
        L"カップの円周率を小数点以下100桁まで確認しています。",
        L"ゴルフボールの影を手書きで描いています。",
        L"風速を手旗信号に変換しています。受信者はまだ見つかっていません。",
        L"ジミー・ウェールズに今日の天気を報告しています。",
        L"ボールの軌道を万葉仮名で記録しています。",
        L"旗の色について、ノートページで議論が白熱しています。現在234コメント目です。",
        L"前のプレイヤーが残した足跡を一つずつ消しゴムで消しています。",
        L"ホールの旗を、風向きに関係なく常に真北に向けるよう調整しています。",
        L"バンカーの砂を粒ごとにソートしています。比較関数の選定中です。",
        L"フェアウェイの長さをプランク長で計算しています。",
        L"木の葉の枚数を数えています。風で揺れるたびに最初からやり直しています。",
        L"キャディが昨日見た夢について、ノートページに記述しています。",
        L"旗の布地の素材について出典のある文献を探しています。現在、検索結果が0件です。",
        L"芝の一本一本に住民票を交付しています。",
        L"ジミー・ウェールズの眉毛の本数をデータベースに登録しています。",
        L"カップの深さを宇宙の膨張速度で割っています。 意味は不明です。",
        L"キャディが「芝」の記事を全言語版で読み比べています。現在フィンランド語版です。",
        L"ゴルフボールの白さが「白」のWikipedia記事の定義と一致するか照合しています。",
        L"ボールに「出典」を付与しています。信頼できる情報源が見つかり次第、発射できます。",
        L"クラブ6本の特筆性を審査中です。認められたものだけバッグに入ります。",
        L"キャディがWikipediaで「正しいスイングフォーム」を調べています。",
        L"ティーグラウンドの位置について、ノートページで合意形成中です。完了次第ロードします。",
        L"グリーンの傾斜データは匿名IPユーザーが入力しました。正確性は保証されません。",
        L"サーバーが「善意に基づいて」ロードしています。完了時刻は保証されません。",
        L"風向きの計算に使う記事が、現在編集合戦中のため、風が安定していません。",
        L"スコアカードをWikipediaの「表の書き方」ガイドラインに準拠した形式に変換しています。",
        L"カップの縁を「秀逸な記事」の基準に照らして磨いています。",
        L"このゲームのWikipedia記事の草稿を作成しています。現在、特筆性の確認で止まっています。",
        L"ゴルフボールを「曖昧さ回避」ページ経由で打ち込んでいます。転送先は3つあります。",
        L"カップの座標をWikidataのQ番号に変換しています。",
        L"クラブの振り方を14言語に翻訳した後、日本語に再翻訳しています。若干ずれる場合があります。",
        L"空の色がWikipediaの「青」の定義と一致するか照合しています。",
        L"このロード画面のアスペクト比が黄金比であるか確認しています。",
        L"Botがロード画面を誤ってロールバックしました。1つ前の状態から再ロード中です。",
        L"荒らし対策Botが、起動操作を「不審な編集」と判定しました。審査中です。",
        L"深夜0時、Botがカップの直径を0.1mmずつ削り続けています。 ロード中も止まりません。",
        L"キャディのユーザー名を決めています。現在「Golf_bot_4829」まで試しました。",
        L"空を「要出典」から「出典あり」に格上げするための文献を探しています。",
        L"このTipsには「要出典」タグが付いています。内容の正確性は確認されていません。",
        L"このTipsは現在、ノートページで「削除すべきかどうか」が議論されています。表示されていれば、まだ生き残っています。",
        L"ロード中にTipsを生成しています。 つまり、あなたは今、ロード待ちのロード待ちをしています。",
        L"このTipsを読み終わる頃にはロードが完了しているはずです。（出典なし）",
        L"このロード画面は「独自研究」の疑いで差し戻されました。再ロード中です。",
        L"このゲームは存在しますが、Wikipediaの記事がないため、公式には存在していません。",
        L"ゲームを起動したあなたの行動は、すでに「最近の更新」に記録されました。",
        L"「赤リンク」から生成された地形には、まだ何もありません。何があるかは誰も知りません。",
        L"ホールアウト後の記録は自動的に一覧へ追記されます。特筆性がなければ即時削除されます。",
        L"ホールの番号を素因数分解して確認しています。"
    };
    m_tipTimer += dt;
    if (m_tipTimer > 3.0f) {
        m_tipTimer = 0.0f;
        m_tipIndex = (m_tipIndex + 1) % tips.size();
    }
    if (auto* text = parts.texts.Get<components::UIText>(m_captionTextEntity)) {
        text->text = tips[m_tipIndex];
        auto style = m_captionStyle;
        style.color.w = m_fadeAlpha;
        text->style = style;
    }
}

void ArticleTransitionController::BeginCourseIntroduction(
    const graphics::GraphicsDevice& graphics, resources::ResourceManager& resource,
    graphics::TextRenderer* textRenderer, ecs::World& world) {
    const Parts parts(world);
    if (!m_pageLoader) {
        m_phase = Phase::FadeOut;
        return;
    }

    const scenes::CourseIntroductionData& data =
        m_pageLoader->GetCourseIntroductionData();
    float playerX = 0.0f;
    float playerZ = -data.fieldDepth * 0.4f;
    if (const auto* ball =
            parts.transforms.Get<components::Transform>(m_targetBall)) {
        playerX = ball->position.x;
        playerZ = ball->position.z;
    }
    const float cameraZ = playerZ - 22.0f;
    const float focusZ = playerZ + 12.0f;
    const float cameraGroundHeight =
        m_pageLoader->GetTerrainVisualHeight(playerX, cameraZ);
    const float focusGroundHeight =
        m_pageLoader->GetTerrainVisualHeight(playerX, focusZ);
    const DirectX::XMFLOAT3 teeCameraPosition = {
        playerX, cameraGroundHeight + 18.0f, cameraZ};
    const DirectX::XMFLOAT3 teeFocusPosition = {
        playerX, focusGroundHeight + 1.0f, focusZ};
    const auto featured = game::utils::SelectFeaturedCourseHoles(
        data.holes, playerX, playerZ, kMaximumFeaturedOneHopHoles);
    LOG_INFO("Transition",
             "Course introduction page='{}' holes={} goals={} oneHopFeatured={}",
             data.pageName, data.holes.size(), featured.goals.size(),
             featured.oneHop.size());

    m_introductionShots.clear();
    IntroductionShot overview;
    overview.kind = IntroductionShotKind::Overview;
    const float overviewHeight =
        std::clamp(std::max(data.fieldWidth, data.fieldDepth) * 0.45f,
                   55.0f, 900.0f);
    overview.cameraPosition = {0.0f, overviewHeight,
                               -data.fieldDepth * 0.15f};
    overview.focusPosition = {
        0.0f, m_pageLoader->GetTerrainVisualHeight(0.0f, 0.0f), 0.0f};
    overview.label = L"コース全体";
    overview.title = core::ToWString(data.pageName);
    std::wostringstream courseStats;
    if (data.par > 0) {
        courseStats << L"ラウンドパー" << data.par << L"   ";
    }
    courseStats << L"ホール" << data.holes.size()
                << L"   風 " << std::fixed << std::setprecision(1)
                << data.windSpeed << L" m/s";
    overview.detail = courseStats.str();
    overview.duration = 3.0f;
    m_introductionShots.push_back(std::move(overview));

    if (!data.isOniMode && featured.goals.size() <= 3) {
        for (std::size_t index = 0; index < featured.goals.size(); ++index) {
            const auto& hole = featured.goals[index];
            IntroductionShot goal;
            goal.kind = IntroductionShotKind::Goal;
            goal.cameraPosition = {hole.x + 12.0f, hole.y + 15.0f,
                                   hole.z - 18.0f};
            goal.focusPosition = {hole.x, hole.y + 1.5f, hole.z};
            goal.label = L"ゴールへ直接つながるホール";
            goal.title = core::ToWString(hole.linkTarget);
            if (featured.goals.size() > 1) {
                goal.detail = std::to_wstring(index + 1) + L" / " +
                              std::to_wstring(featured.goals.size());
            }
            goal.duration = 2.4f;
            m_introductionShots.push_back(std::move(goal));
        }
    } else if (!data.isOniMode) {
        float centerX = 0.0f;
        float centerY = 0.0f;
        float centerZ = 0.0f;
        for (const auto& hole : featured.goals) {
            centerX += hole.x;
            centerY += hole.y;
            centerZ += hole.z;
        }
        centerX /= static_cast<float>(featured.goals.size());
        centerY /= static_cast<float>(featured.goals.size());
        centerZ /= static_cast<float>(featured.goals.size());
        float radius = 0.0f;
        for (const auto& hole : featured.goals) {
            const float dx = hole.x - centerX;
            const float dz = hole.z - centerZ;
            radius = std::max(radius, std::sqrt(dx * dx + dz * dz));
        }

        IntroductionShot goals;
        goals.kind = IntroductionShotKind::GoalGroup;
        const float distance = std::max(24.0f, radius * 0.55f);
        goals.cameraPosition = {centerX,
                                centerY + std::max(35.0f, radius * 1.25f),
                                centerZ - distance};
        goals.focusPosition = {centerX, centerY + 1.5f, centerZ};
        goals.label = L"ゴールへ直接つながるホール";
        goals.title = std::to_wstring(featured.goals.size()) + L"カ所";
        goals.detail = L"赤い旗が目印です";
        goals.duration = 3.0f;
        m_introductionShots.push_back(std::move(goals));
    }

    if (!data.isOniMode && featured.goals.empty()) {
        for (std::size_t index = 0; index < featured.oneHop.size(); ++index) {
            const auto& hole = featured.oneHop[index];
            IntroductionShot oneHop;
            oneHop.kind = IntroductionShotKind::OneHop;
            oneHop.cameraPosition = {hole.x + 11.0f, hole.y + 14.0f,
                                     hole.z - 17.0f};
            oneHop.focusPosition = {hole.x, hole.y + 1.5f, hole.z};
            oneHop.label = L"あと1記事でゴール";
            oneHop.title = core::ToWString(hole.linkTarget);
            oneHop.detail = std::to_wstring(index + 1) + L" / " +
                            std::to_wstring(featured.oneHop.size());
            oneHop.duration = 2.2f;
            m_introductionShots.push_back(std::move(oneHop));
        }
    }

    IntroductionShot ready;
    ready.kind = IntroductionShotKind::ReturnToTee;
    ready.cameraPosition = teeCameraPosition;
    ready.focusPosition = teeFocusPosition;
    ready.duration = 1.8f;
    m_introductionShots.push_back(std::move(ready));

    const auto cameraWaypoint = [&](std::size_t waypointIndex) {
        if (waypointIndex == 0) {
            return teeCameraPosition;
        }
        return m_introductionShots[waypointIndex - 1].cameraPosition;
    };
    for (std::size_t shotIndex = 0;
         shotIndex < m_introductionShots.size(); ++shotIndex) {
        IntroductionShot& shot = m_introductionShots[shotIndex];
        const DirectX::XMFLOAT3 start = cameraWaypoint(shotIndex);
        const DirectX::XMFLOAT3 end = cameraWaypoint(shotIndex + 1);
        shot.duration = game::utils::CalculateCourseIntroductionDuration(
            start, end, shot.duration);

        const std::size_t previousWaypoint =
            shotIndex > 0 ? shotIndex - 1 : 0;
        const std::size_t nextWaypoint =
            std::min(shotIndex + 2, m_introductionShots.size());
        const DirectX::XMFLOAT3 p0 = cameraWaypoint(previousWaypoint);
        const DirectX::XMFLOAT3 p3 = cameraWaypoint(nextWaypoint);
        float controlHeight = std::max(start.y, end.y);
        for (std::size_t sample = 1;
             sample < kIntroductionTerrainSamples; ++sample) {
            const float t = static_cast<float>(sample) /
                static_cast<float>(kIntroductionTerrainSamples);
            const float easedT = t * t * (3.0f - 2.0f * t);
            DirectX::XMFLOAT3 position;
            DirectX::XMStoreFloat3(
                &position,
                DirectX::XMVectorCatmullRom(
                    DirectX::XMLoadFloat3(&p0), DirectX::XMLoadFloat3(&start),
                    DirectX::XMLoadFloat3(&end), DirectX::XMLoadFloat3(&p3),
                    easedT));
            const float requiredHeight =
                m_pageLoader->GetTerrainVisualHeight(position.x, position.z) +
                kIntroductionGroundClearance;
            const float endpointHeight =
                (1.0f - easedT) * (1.0f - easedT) * start.y +
                easedT * easedT * end.y;
            const float controlWeight =
                2.0f * (1.0f - easedT) * easedT;
            controlHeight = std::max(
                controlHeight,
                (requiredHeight - endpointHeight) / controlWeight);
        }
        shot.cameraControlHeight = controlHeight;
    }

    if (auto* globe = parts.meshes.Get<components::MeshRenderer>(m_globeEntity)) {
        globe->isVisible = false;
    }
    if (auto* background = parts.meshes.Get<components::MeshRenderer>(m_bgEntity)) {
        background->isVisible = false;
    }
    m_introductionShotIndex = 0;
    m_introductionShotTimer = 0.0f;
    m_introductionCameraStart = teeCameraPosition;
    m_introductionFocusStart = teeFocusPosition;
    if (auto* transform = parts.transforms.Get<components::Transform>(m_targetCam)) {
        transform->position = m_introductionCameraStart;
        const DirectX::XMVECTOR eye =
            DirectX::XMLoadFloat3(&m_introductionCameraStart);
        const DirectX::XMVECTOR focus =
            DirectX::XMLoadFloat3(&m_introductionFocusStart);
        const DirectX::XMMATRIX view = DirectX::XMMatrixLookAtLH(
            eye, focus, DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
        DirectX::XMStoreFloat4(
            &transform->rotation,
            DirectX::XMQuaternionRotationMatrix(
                DirectX::XMMatrixInverse(nullptr, view)));
    }

    if (auto* transitionCamera = parts.cameras.Get<components::Camera>(m_cameraEntity)) {
        transitionCamera->isMainCamera = false;
    }
    if (auto* courseCamera = parts.cameras.Get<components::Camera>(m_targetCam)) {
        courseCamera->isMainCamera = true;
    }

    m_wantsFreeCursor = true;

    if (m_directArrivalRequested) {
        // チュートリアルは案内なしでティーへ直行する
        m_directArrivalRequested = false;
        m_goalNoticeRequested = false;
        FinishCourseIntroduction(world);
        return;
    }

    BeginArticleArrival(graphics, resource, textRenderer, world, data, teeCameraPosition, teeFocusPosition);
}

void ArticleTransitionController::BeginArticleArrival(
    const graphics::GraphicsDevice& graphics, resources::ResourceManager& resource,
    graphics::TextRenderer* textRenderer, ecs::World& world,
    const scenes::CourseIntroductionData& data,
    const DirectX::XMFLOAT3& cameraPosition,
    const DirectX::XMFLOAT3& focusPosition) {
    // ロード画面の文字は、紙が明るくなるのに合わせて消す（UpdateArrivalFadeIn）

    // 旗の演出は毎記事で表示し、コース紹介の巡回だけ初回に限定する
    m_arrivalIsRoundStart = m_goalNoticeRequested;
    m_goalNoticeRequested = false;
    m_arrivalTiming = game::utils::kRoundStartArrival;
    // 紙は背景色から明るくなる。明るくなり切った時刻が 0
    m_arrivalElapsed = m_arrivalTiming.Begin();

    ArticlePaperEffect::Setup paper;
    if (const auto* tiles = m_pageLoader->GetArticleTiles()) {
        for (const auto& tile : *tiles) {
            if (!tile.srv) {
                break;
            }
            paper.tiles.push_back({tile.srv.Get(),
                                   static_cast<float>(tile.width),
                                   static_cast<float>(tile.height)});
        }
    }
    paper.cameraPosition = cameraPosition;
    paper.focusPosition = focusPosition;
    if (const auto* camera = Parts(world).cameras.Get<components::Camera>(m_targetCam)) {
        paper.cameraFov = camera->fov;
    }
    // カメラの値は生成時のままなので、描画と同じ実際の縦横比を使う
    paper.cameraAspect = graphics.GetAspectRatio();
    paper.dimColor = kTransitionBackgroundColor;
    paper.groundHeight = [loader = m_pageLoader](float x, float z) {
        return loader->GetTerrainVisualHeight(x, z);
    };
    const bool hasPaper = m_articlePaper.Spawn(world, resource, paper);

    if (!hasPaper && !m_arrivalIsRoundStart) {
        FinishCourseIntroduction(world);
        return;
    }

    GoalNoticePanel::Content content;
    content.useVeil = !hasPaper;
    content.currentTitle = core::ToWString(data.pageName);
    content.goalTitle = core::ToWString(m_goalNoticePage);
    if (const auto* state =
            world.GetGlobal<components::GolfGameState>();
        state && !state->targetPage.empty()) {
        content.goalTitle = core::ToWString(state->targetPage);
    }
    {
        // 現在の記事からゴールまでの道のりと、たどる順の旗を紙に描く
        GoalRouteEffect::Content route;
        route.startTitle = core::ToWString(data.pageName);
        route.goalTitle = content.goalTitle;
        route.par = data.par;
        std::vector<int> holeHops;
        if (data.isOniMode) {
            world.Query<components::GolfHole>().Each(
                [&](ecs::Entity, const components::GolfHole& hole) {
                    holeHops.push_back(hole.isTarget ? 0 : hole.hopsToTarget);
                });
        } else {
            holeHops.reserve(data.holes.size());
            for (const auto& hole : data.holes) {
                holeHops.push_back(hole.hopsToTarget);
            }
        }
        route.hops = game::utils::CalculateStartToGoalHops(holeHops);
        m_goalRoute.Spawn(world, resource, textRenderer, route,
                          m_articlePaper);
        ShowIntroductionSkipButton(Parts(world));
    }
    m_goalNoticePanel.Initialize(game::ui::UiParts(world),
                                  game::ui::UiParts(world), content);
    m_goalNoticePanel.Update(m_arrivalElapsed, m_arrivalTiming);
    m_goalRoute.Update(m_arrivalElapsed, m_arrivalTiming, m_articlePaper,
                       world.GetGlobal<components::GolfGameState>(),
                       GoalRouteEffect::Parts(world));
    m_articlePaper.Update(ArticlePaperEffect::Parts(world), 0.0f, 1.0f, 0.0f);
    UpdateArrivalFadeIn(Parts(world));

    LOG_INFO("Transition", "Article arrival page='{}' roundStart={} paper={}",
             data.pageName, m_arrivalIsRoundStart, hasPaper);
    m_phase = Phase::ArticleArrival;
}

void ArticleTransitionController::UpdateArticleArrival(
    const core::Input& input, ecs::World& world, float dt) {
    const Parts parts(world);
    if (UpdateIntroductionSkipButton(input, parts)) {
        FinishCourseIntroduction(world);
        return;
    }

    m_arrivalElapsed += dt;
    if (input.GetMouseButtonDown(0) || input.GetKeyDown(VK_RETURN) ||
        input.GetKeyDown(VK_SPACE)) {
        m_arrivalElapsed = game::utils::ResolveGoalNoticeAdvance(
            m_arrivalElapsed, m_arrivalTiming);
    }

    m_goalRoute.Update(m_arrivalElapsed, m_arrivalTiming, m_articlePaper,
                       world.GetGlobal<components::GolfGameState>(),
                       GoalRouteEffect::Parts(world));
    m_articlePaper.Update(
        ArticlePaperEffect::Parts(world),
        game::utils::CalculatePaperFallProgress(m_arrivalElapsed,
                                                m_arrivalTiming),
        game::utils::CalculatePaperOpacity(m_arrivalElapsed, m_arrivalTiming),
        game::utils::CalculatePaperBrightness(m_arrivalElapsed,
                                              m_arrivalTiming));
    UpdateArrivalFadeIn(parts);
    m_goalNoticePanel.Update(m_arrivalElapsed, m_arrivalTiming);

    if (m_arrivalElapsed < m_arrivalTiming.End()) {
        return;
    }

    m_goalRoute.Shutdown(world);
    m_articlePaper.Shutdown(world);
    if (!m_arrivalIsRoundStart) {
        FinishCourseIntroduction(world);
        return;
    }
    // 右上のゴール表示と帰属表示は巡回の間も残す
    m_introductionShotIndex = 0;
    m_introductionShotTimer = 0.0f;
    m_phase = Phase::CourseIntroduction;
    ApplyCourseIntroductionShot(parts);
}

void ArticleTransitionController::UpdateArrivalFadeIn(const Parts& parts) {
    const float brightness =
        game::utils::CalculatePaperBrightness(m_arrivalElapsed, m_arrivalTiming);
    // ロード画面の文字は紙と入れ替わるように消し、巡回で再利用するまで隠す
    const std::array<ecs::Entity, 3> loadingUi = {
        m_textEntity, m_progressTextEntity, m_captionTextEntity};
    for (ecs::Entity entity : loadingUi) {
        if (auto* text = parts.texts.Get<components::UIText>(entity)) {
            if (brightness >= 1.0f) {
                text->visible = false;
                text->opacity = 1.0f;
            } else if (text->visible) {
                text->opacity = 1.0f - brightness;
            }
        }
    }
    if (auto* skip = parts.texts.Get<components::UIText>(m_introductionSkipEntity)) {
        skip->opacity = brightness;
    }
}

void ArticleTransitionController::ShowIntroductionSkipButton(
    const Parts& parts) {
    if (auto* skip = parts.texts.Get<components::UIText>(m_introductionSkipEntity)) {
        skip->style = graphics::TextStyle::BrowserURL();
        skip->style.fontSize = 17.0f;
        skip->style.align = graphics::TextAlign::Center;
        skip->style.valign = graphics::TextVAlign::Middle;
        skip->style.color = game::ui::kColorTextPrimary;
        skip->style.bgColor = game::ui::kColorShotBtn;
        skip->style.cornerRadius = game::ui::kRadiusChip;
        skip->style.borderWidth = game::ui::kBorderWidthThin;
        skip->style.borderColor = game::ui::kColorShotBtnBorder;
        skip->style.hasShadow = false;
        skip->visible = true;
    }
}

bool ArticleTransitionController::UpdateIntroductionSkipButton(
    const core::Input& input, const Parts& parts) {
    const auto mousePosition = input.GetMousePosition();
    const bool skipHovered =
        mousePosition.x >= kIntroductionSkipX &&
        mousePosition.x <= kIntroductionSkipX + kIntroductionSkipWidth &&
        mousePosition.y >= kIntroductionSkipY &&
        mousePosition.y <= kIntroductionSkipY + kIntroductionSkipHeight;
    if (auto* skip = parts.texts.Get<components::UIText>(m_introductionSkipEntity)) {
        skip->style.bgColor = skipHovered
            ? game::ui::kColorSurfaceRaised
            : game::ui::kColorShotBtn;
        skip->style.borderColor = skipHovered
            ? game::ui::kColorAccent
            : game::ui::kColorShotBtnBorder;
    }
    return skipHovered && input.GetMouseButtonDown(0);
}

void ArticleTransitionController::UpdateCourseIntroduction(
    const core::Input& input, ecs::World& world, float dt) {
    const Parts parts(world);
    if (m_introductionShots.empty() ||
        m_introductionShotIndex >= m_introductionShots.size()) {
        FinishCourseIntroduction(world);
        return;
    }

    if (UpdateIntroductionSkipButton(input, parts)) {
        FinishCourseIntroduction(world);
        return;
    }

    m_introductionShotTimer += dt;
    const IntroductionShot& shot = m_introductionShots[m_introductionShotIndex];
    const float normalizedT = std::clamp(
        m_introductionShotTimer / std::max(shot.duration, 0.001f), 0.0f, 1.0f);
    const float pathT =
        normalizedT * normalizedT * (3.0f - 2.0f * normalizedT);

    const auto cameraWaypoint = [&](std::size_t waypointIndex) {
        if (waypointIndex == 0) {
            return m_introductionCameraStart;
        }
        return m_introductionShots[waypointIndex - 1].cameraPosition;
    };
    const auto focusWaypoint = [&](std::size_t waypointIndex) {
        if (waypointIndex == 0) {
            return m_introductionFocusStart;
        }
        return m_introductionShots[waypointIndex - 1].focusPosition;
    };

    const std::size_t segmentStart = m_introductionShotIndex;
    const std::size_t lastWaypoint = m_introductionShots.size();
    const std::size_t previousWaypoint =
        segmentStart > 0 ? segmentStart - 1 : 0;
    const std::size_t nextWaypoint =
        std::min(segmentStart + 2, lastWaypoint);

    const DirectX::XMFLOAT3 cameraP0 = cameraWaypoint(previousWaypoint);
    const DirectX::XMFLOAT3 cameraP1 = cameraWaypoint(segmentStart);
    const DirectX::XMFLOAT3 cameraP2 = cameraWaypoint(segmentStart + 1);
    const DirectX::XMFLOAT3 cameraP3 = cameraWaypoint(nextWaypoint);
    const DirectX::XMVECTOR curvedCameraPosition = DirectX::XMVectorCatmullRom(
        DirectX::XMLoadFloat3(&cameraP0), DirectX::XMLoadFloat3(&cameraP1),
        DirectX::XMLoadFloat3(&cameraP2), DirectX::XMLoadFloat3(&cameraP3),
        pathT);

    const DirectX::XMFLOAT3 focusP0 = focusWaypoint(previousWaypoint);
    const DirectX::XMFLOAT3 focusP1 = focusWaypoint(segmentStart);
    const DirectX::XMFLOAT3 focusP2 = focusWaypoint(segmentStart + 1);
    const DirectX::XMFLOAT3 focusP3 = focusWaypoint(nextWaypoint);
    const DirectX::XMVECTOR curvedFocus = DirectX::XMVectorCatmullRom(
        DirectX::XMLoadFloat3(&focusP0), DirectX::XMLoadFloat3(&focusP1),
        DirectX::XMLoadFloat3(&focusP2), DirectX::XMLoadFloat3(&focusP3),
        pathT);

    DirectX::XMFLOAT3 safeCameraPosition;
    DirectX::XMStoreFloat3(&safeCameraPosition, curvedCameraPosition);
    const float inverseT = 1.0f - pathT;
    safeCameraPosition.y =
        inverseT * inverseT * cameraP1.y +
        2.0f * inverseT * pathT * shot.cameraControlHeight +
        pathT * pathT * cameraP2.y;

    DirectX::XMFLOAT3 safeFocusPosition;
    DirectX::XMStoreFloat3(&safeFocusPosition, curvedFocus);
    safeFocusPosition.y = focusP1.y +
        (focusP2.y - focusP1.y) * pathT;

    const DirectX::XMVECTOR cameraPosition =
        DirectX::XMLoadFloat3(&safeCameraPosition);
    const DirectX::XMVECTOR focus =
        DirectX::XMLoadFloat3(&safeFocusPosition);

    if (auto* transform = parts.transforms.Get<components::Transform>(m_targetCam)) {
        DirectX::XMStoreFloat3(&transform->position, cameraPosition);

        const DirectX::XMVECTOR eye = DirectX::XMLoadFloat3(&transform->position);
        const DirectX::XMVECTOR direction = DirectX::XMVectorSubtract(focus, eye);
        if (DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(direction)) > 0.001f) {
            const DirectX::XMMATRIX view = DirectX::XMMatrixLookAtLH(
                eye, focus, DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
            DirectX::XMStoreFloat4(
                &transform->rotation,
                DirectX::XMQuaternionRotationMatrix(
                    DirectX::XMMatrixInverse(nullptr, view)));
        }
    }

    if (m_introductionShotTimer < shot.duration) {
        return;
    }

    ++m_introductionShotIndex;
    if (m_introductionShotIndex >= m_introductionShots.size()) {
        FinishCourseIntroduction(world);
        return;
    }
    m_introductionShotTimer = 0.0f;
    ApplyCourseIntroductionShot(parts);
}

void ArticleTransitionController::ApplyCourseIntroductionShot(
    const Parts& parts) {
    const IntroductionShot& shot = m_introductionShots[m_introductionShotIndex];
    // ティーへ戻るショットは説明を出さず、景色だけを見せる
    const bool hasCaption = !shot.title.empty();
    const float textX = kShotCaptionX + kShotCaptionPadding;
    const float textWidth = kShotCaptionWidth - kShotCaptionPadding * 2.0f;

    if (auto* panel = parts.texts.Get<components::UIText>(m_introductionPanelEntity)) {
        panel->visible = hasCaption;
    }
    if (auto* label = parts.texts.Get<components::UIText>(m_progressTextEntity)) {
        label->text = shot.label;
        label->x = textX;
        label->y = kShotCaptionY + 10.0f;
        label->width = textWidth;
        label->height = 24.0f;
        label->style = graphics::TextStyle::BrowserSub();
        label->style.fontFamily = "Kiwi Maru Medium";
        label->style.fontSize = 15.0f;
        label->style.color = game::ui::kColorTextSub;
        label->style.align = graphics::TextAlign::Left;
        label->visible = hasCaption;
        label->layer = 32;
    }
    if (auto* title = parts.texts.Get<components::UIText>(m_textEntity)) {
        title->text = shot.title;
        title->x = textX;
        title->y = kShotCaptionY + 34.0f;
        title->width = textWidth;
        title->height = 42.0f;
        if (shot.kind == IntroductionShotKind::Goal ||
            shot.kind == IntroductionShotKind::GoalGroup) {
            title->style = graphics::TextStyle::GoalHighlight();
        } else {
            title->style = graphics::TextStyle::BrowserURL();
            title->style.color = game::ui::kColorTextPrimary;
        }
        title->style.fontSize =
            shot.title.size() > kLongShotTitleCharacters ? 20.0f : 28.0f;
        title->style.align = graphics::TextAlign::Left;
        title->visible = hasCaption;
        title->layer = 32;
    }
    if (auto* detail = parts.texts.Get<components::UIText>(m_introductionDetailEntity)) {
        detail->text = shot.detail;
        detail->style = graphics::TextStyle::BrowserSub();
        detail->style.fontFamily = "Kiwi Maru Medium";
        detail->style.fontSize = 14.0f;
        detail->style.color = game::ui::kColorTextSub;
        detail->style.align = graphics::TextAlign::Left;
        detail->visible = hasCaption && !shot.detail.empty();
    }
    ShowIntroductionSkipButton(parts);
}

void ArticleTransitionController::FinishCourseIntroduction(
    ecs::World& world) {
    const Parts parts(world);
    m_goalNoticePanel.Shutdown();
    m_goalRoute.Shutdown(world);
    m_articlePaper.Shutdown(world);
    const std::array<ecs::Entity, 6> introductionUi = {
        m_textEntity, m_progressTextEntity, m_captionTextEntity,
        m_introductionPanelEntity, m_introductionDetailEntity,
        m_introductionSkipEntity};
    for (ecs::Entity entity : introductionUi) {
        if (auto* text = parts.texts.Get<components::UIText>(entity)) {
            text->visible = false;
            text->opacity = 1.0f; // 紙が明るくなる途中で飛ばされた場合に戻す
        }
    }
    m_fadeAlpha = 0.0f;
    m_phase = Phase::FadeOut;
}

} // namespace game::controllers
