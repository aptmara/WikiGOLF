#pragma once
/**
 * @file ArticleTransitionController.h
 * @brief ArticleTransitionController クラスおよび関連定義
*/

#include "../../ecs/EntitiesWith.h"
#include "../../ecs/Entity.h"
#include "../../ecs/EntityOwner.h"
#include "../../graphics/TextStyle.h"
#include "ArticlePaperEffect.h"
#include "GoalNoticePanel.h"
#include "GoalRouteEffect.h"
#include "WikiGolfHUD.h" // HUDなどへのアクセス用
#include "../scenes/WikiPageLoader.h"
#include "../components/Camera.h"
#include "../components/MeshRenderer.h"
#include "../components/Transform.h"
#include "../components/UIText.h"
#include "../utils/GoalNoticeRules.h"
#include <DirectXMath.h>
#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace core {
class Input;
}
namespace graphics {
class GraphicsDevice;
class TextRenderer;
}
namespace resources {
class ResourceManager;
}
namespace ecs {
class World;
}

namespace game::controllers {

class ArticleTransitionController {
public:
    /**
     * @brief ページ構築を進める窓口
     * @details ページの構築はシーン側のページ読み込みが行い、シーンの共有コンテキストを
     *          必要とするため、シーンが呼び出しを包んで渡す。
    */
    struct PageBuild {
        std::function<void(scenes::PageDataAsyncResult&&, ecs::Entity ball,
                           ecs::Entity cam, ecs::Entity sky,
                           game::controllers::MinimapController* minimap)> begin;
        std::function<bool(std::chrono::milliseconds budget)> step;
    };

    /** @brief Update の結果*/
    struct UpdateResult {
        bool finished = false;   ///< トランジションが完了した
        bool returnToTitle = false; ///< 遷移元も取得できず、プレイに戻れない
        bool freeCursor = false; ///< trueならマウスカーソルを表示して固定を解除する
    };

    ArticleTransitionController();
    ~ArticleTransitionController();

    void Initialize();
    void Cleanup(ecs::World& world);

    /** @brief トランジションを開始する*/
    void StartTransition(ecs::World& world, resources::ResourceManager& resource, const std::string& targetPage, scenes::WikiPageLoader* pageLoader, ecs::Entity ball, ecs::Entity cam, ecs::Entity sky, game::controllers::MinimapController* minimap);

    /**
     * @brief 遷移演出を始める前から次ページのデータ取得を裏で開始する
     * @details 同じページでStartTransitionされた場合はこの取得結果を引き継ぐ。
     *          地形構築はワールドを書き換えるため、裏で行うのは取得のみ。
    */
    void PrefetchPage(const std::string& targetPage, scenes::WikiPageLoader* pageLoader);

    /**
     * @brief トランジション中の更新。ロード完了とフェードアウトが終われば finished を返す
     * @details 遷移中は演出の生成・破棄も行うため World を受ける。
    */
    UpdateResult Update(const core::Input& input,
                        const graphics::GraphicsDevice& graphics,
                        resources::ResourceManager& resource,
                        graphics::TextRenderer* textRenderer, ecs::World& world,
                        float dt, const PageBuild& build);

    /** @brief 現在トランジション中かどうか*/
    bool IsActive() const { return m_isActive; }

    /**
     * @brief 次のトランジション完了時に、ゴールの案内とコース巡回を再生する
     * @details ラウンド開始時の1回だけ呼ぶ想定。呼ばなければ紙が倒れるだけの短縮版になる。
    */
    void RequestGoalNotice(const std::string& goalPage);

    /** @brief 次のトランジション完了時に、演出なしでティーへ直行する（チュートリアル用）*/
    void RequestDirectArrival();

    /** @brief コース上での紹介演出（紙とゴール案内・コース巡回）の再生中かどうか*/
    bool IsCourseIntroductionActive() const;

private:
    /** @brief 遷移中に毎フレーム触る部品（呼び出しの間だけ使い、持ち続けないこと）*/
    struct Parts {
        explicit Parts(ecs::World& world)
            : texts(world), meshes(world), transforms(world), cameras(world) {}
        ecs::EntitiesWith<components::UIText> texts;
        ecs::EntitiesWith<components::MeshRenderer> meshes;
        ecs::EntitiesWith<components::Transform> transforms;
        ecs::EntitiesWith<components::Camera> cameras;
    };

    void SpawnEntities(ecs::World& world, resources::ResourceManager& resource);
    void DestroyEntities(ecs::World& world);
    /** @brief 遷移演出前のメインカメラ状態を退避する*/
    void CaptureMainCamera(ecs::EntitiesWith<components::Camera> cameras);
    /** @brief 遷移演出後に元のメインカメラを復元する*/
    void RestoreMainCamera(ecs::EntitiesWith<components::Camera> cameras);
    void UpdateAnimation(const Parts& parts, float dt);
    void UpdateUI(const Parts& parts, float dt);
    void BeginCourseIntroduction(const graphics::GraphicsDevice& graphics,
                                 resources::ResourceManager& resource,
                                 graphics::TextRenderer* textRenderer,
                                 ecs::World& world);
    void UpdateCourseIntroduction(const core::Input& input, ecs::World& world, float dt);
    void ApplyCourseIntroductionShot(const Parts& parts);
    void FinishCourseIntroduction(ecs::World& world);
    /** @brief 記事の紙を立て、ラウンド開始時ならゴール案内も出す*/
    void BeginArticleArrival(const graphics::GraphicsDevice& graphics,
                             resources::ResourceManager& resource,
                             graphics::TextRenderer* textRenderer,
                             ecs::World& world,
                             const scenes::CourseIntroductionData& data,
                             const DirectX::XMFLOAT3& cameraPosition,
                             const DirectX::XMFLOAT3& focusPosition);
    void UpdateArticleArrival(const core::Input& input, ecs::World& world, float dt);
    /** @brief 紙が明るくなる間、ロード画面の文字を消していきます。*/
    void UpdateArrivalFadeIn(const Parts& parts);
    /** @brief スキップボタンを紹介演出用の見た目にする*/
    void ShowIntroductionSkipButton(const Parts& parts);
    /** @brief スキップボタンのホバー表示を更新し、クリックされたら true を返す*/
    bool UpdateIntroductionSkipButton(const core::Input& input, const Parts& parts);
    void ResetLoadState();

    bool m_isActive = false;
    bool m_wantsFreeCursor = false; ///< 紹介演出に入ったのでカーソルを解放したい（Update の結果で返す）
    float m_stateTimer = 0.0f;

    // トランジションのフェーズ
    enum class Phase {
        FadeIn,
        Loading,
        ErrorWait,
        Building,
        BuildComplete, ///< 100% を見せてから紹介へ移るまでの待ち
        ArticleArrival,
        CourseIntroduction,
        FadeOut
    };
    Phase m_phase = Phase::FadeIn;
    float m_fadeAlpha = 0.0f;
    const float FADE_SPEED = 2.0f;

    // 非同期ロード関連
    std::future<scenes::PageDataAsyncResult> m_loadTask;
    std::future<scenes::PageDataAsyncResult> m_prefetchTask; ///< PrefetchPageで先行開始した取得
    std::string m_prefetchPage;                              ///< 先行取得中のページ名
    scenes::PageFetchProgress m_prefetchProgress;            ///< 先行取得の進み具合
    scenes::PageFetchProgress m_loadProgress;                ///< 表示中の取得の進み具合
    std::optional<scenes::PageDataAsyncResult> m_pendingPageData;
    scenes::WikiPageLoader* m_pageLoader = nullptr;
    std::string m_targetPage;
    std::string m_previousPage; // 遷移元のページ名
    ecs::Entity m_targetBall;
    ecs::Entity m_targetCam;
    ecs::Entity m_targetSky;
    game::controllers::MinimapController* m_minimap;
    bool m_loadCompleted = false;
    bool m_buildSucceeded = false;
    bool m_buildFailed = false;
    bool m_buildDelayStarted = false;
    float m_buildDelayTimer = 0.0f;
    float m_displayProgress = 0.0f;
    std::chrono::steady_clock::time_point m_transitionStartedAt =
        std::chrono::steady_clock::time_point::min();
    std::chrono::steady_clock::time_point m_fetchStartedAt =
        std::chrono::steady_clock::time_point::min();
    std::chrono::steady_clock::time_point m_buildStartedAt =
        std::chrono::steady_clock::time_point::min();

    // アニメーション用変数
    float m_globeRotation = 0.0f;

    enum class IntroductionShotKind {
        Overview,
        Goal,
        GoalGroup,
        OneHop,
        ReturnToTee
    };

    struct IntroductionShot {
        IntroductionShotKind kind = IntroductionShotKind::Overview;
        DirectX::XMFLOAT3 cameraPosition{};
        DirectX::XMFLOAT3 focusPosition{};
        std::wstring label;
        std::wstring title;
        std::wstring detail;
        float duration = 1.0f;
        float cameraControlHeight = 0.0f;
    };

    std::vector<IntroductionShot> m_introductionShots;
    size_t m_introductionShotIndex = 0;
    float m_introductionShotTimer = 0.0f;
    DirectX::XMFLOAT3 m_introductionCameraStart{};
    DirectX::XMFLOAT3 m_introductionFocusStart{};

    // 記事到着時の紙とゴール案内
    bool m_goalNoticeRequested = false;
    bool m_directArrivalRequested = false;
    std::string m_goalNoticePage;
    bool m_arrivalIsRoundStart = false;
    float m_arrivalElapsed = 0.0f;
    game::utils::ArticleArrivalTiming m_arrivalTiming{};
    GoalNoticePanel m_goalNoticePanel;
    GoalRouteEffect m_goalRoute;
    ArticlePaperEffect m_articlePaper;

    // エンティティ
    ecs::Entity m_globeEntity = UINT32_MAX;
    ecs::Entity m_bgEntity = UINT32_MAX;
    ecs::Entity m_cameraEntity = UINT32_MAX; // トランジション専用カメラ
    ecs::Entity m_previousMainCameraEntity = UINT32_MAX;

    // UI エンティティ
    ecs::Entity m_textEntity = UINT32_MAX;
    ecs::Entity m_progressTextEntity = UINT32_MAX;
    ecs::Entity m_captionTextEntity = UINT32_MAX;
    ecs::Entity m_introductionPanelEntity = UINT32_MAX;
    ecs::Entity m_introductionDetailEntity = UINT32_MAX;
    ecs::Entity m_introductionSkipEntity = UINT32_MAX;
    ecs::EntityOwner m_entityOwner;

    graphics::TextStyle m_primaryStyle{};
    graphics::TextStyle m_progressStyle{};
    graphics::TextStyle m_captionStyle{};

    float m_tipTimer = 0.0f;
    size_t m_tipIndex = 0;

    bool m_hasError = false;
    float m_errorTimer = 0.0f;
    float m_buildCompleteTimer = 0.0f; ///< 100% を表示してからの経過時間
    bool m_completeHoldStarted = false; ///< 構築の終わりを見越して 100% の表示を始めたか
    std::wstring m_errorMsg;
};

} // namespace game::controllers
