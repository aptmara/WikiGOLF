#pragma once
/**
 * @file ShotController.h
 * @brief ショット入力の管理およびショット実行処理を行うコントローラー
 * @details 入力を読んでゲージを進めることと、球へ初速を与えることだけを行う。
 *          効果音・HUD・実績・草・時刻の進行は ShotFeedback が戻り値を見て行う。
*/

#include "ClubController.h"
#include <DirectXMath.h>

namespace core {
class Input;
}

namespace game::components {
struct GolfGameState;
struct ShotState;
struct RigidBody;
struct Transform;
}

namespace game::controllers {

/** @brief ProcessShot で起きたこと*/
struct ShotInputResult {
    bool chargeStarted = false; ///< パワーゲージが動き出した
    bool powerDecided = false;  ///< パワーが決まり、インパクトの段階へ進んだ
    bool cancelled = false;     ///< 右クリックで取り消した
    bool shotFired = false;     ///< インパクトが決まった（判定は ShotState::judgement に入る）
};

/** @brief ExecuteShot で球に与えたもの*/
struct StruckBall {
    float speed = 0.0f;                     ///< 与えた初速
    bool hasPosition = false;               ///< 球の Transform があったか
    DirectX::XMFLOAT3 position{};           ///< 打った位置
    DirectX::XMFLOAT3 direction{};          ///< 横ぶれを反映した打ち出し方向
};

/**
 * @brief ショット処理コントローラー
*/
class ShotController {
public:
    ShotController() = default;
    ~ShotController() = default;

    /**
     * @brief ショット入力の受付とゲージ処理
     * @param dt 経過時間(秒)
     * @param canAim 狙いをつけることが可能な状態か
     * @param ballPosition 球の位置（インパクト確定時に lastShotPosition へ記録する）
     * @return 起きたこと
*/
    ShotInputResult ProcessShot(float dt, bool canAim, const core::Input& input,
                                game::components::GolfGameState& state,
                                game::components::ShotState& shot,
                                const DirectX::XMFLOAT3& ballPosition);

    /**
     * @brief 球に初速を与え、打数を増やす
     * @param ballBody 球の剛体。なければ速度は与えない
     * @param ballTransform 球の位置。なければ StruckBall::hasPosition が false になる
     * @param shotDir ショットの方向
     * @param club 選択中クラブ(基準飛距離・キャリー距離テーブルを含む)
*/
    static StruckBall ExecuteShot(game::components::GolfGameState& state,
                                  game::components::ShotState& shot,
                                  game::components::RigidBody* ballBody,
                                  const game::components::Transform* ballTransform,
                                  const DirectX::XMFLOAT3& shotDir,
                                  const ClubController::Club& club);

#ifdef WIKIGOLF_DEBUG_TOOLS
private:
    /**
     * @brief 計測用の自動ショット。クリックすべき瞬間なら true を返します。
     * @details WIKIGOLF_DEBUG_AUTO_SHOT=秒 のとき、構えられる状態でその秒数待ってから、
     *          パワー 7 割・インパクトはパーフェクト付近で打つ。未指定なら何もしない。
     */
    bool UpdateDebugAutoShot(const game::components::ShotState& shot, float dt, bool canAim);

    bool m_debugAutoShotRead = false;
    float m_debugAutoShotWait = 0.0f;   ///< 0 以下なら自動ショットしない
    float m_debugAutoShotTimer = 0.0f;  ///< 今の段階に入ってからの秒数
    int m_debugAutoShotPhase = -1;      ///< 前フレームの段階（変わったらタイマーを戻す）
#endif
};

} // namespace game::controllers
