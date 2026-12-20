#pragma once
/**
 * @file CameraController.h
 * @brief TPSオービットカメラ・マップ俯瞰カメラの制御を担当するコントローラー
 *
 * 入力: 入力デバイス・dt、カメラ/ボールの Transform などの部品（引数で渡される）、m_terrainSystem
 * 変更: カメラTransform/FOV更新、m_cameraYaw/Pitch/Distance 管理、衝突補正
 * 出力: 正規化済みショット方向ベクトル（m_shotDirection）
*/

#include "../../ecs/EntitiesWith.h"
#include "../../ecs/Entity.h"
#include "../components/Camera.h"
#include "../components/PhysicsComponents.h"
#include "../components/Transform.h"
#include "../components/WikiComponents.h"
#include <DirectXMath.h>
#include <memory>

namespace core {
class Input;
}

namespace game::systems {
class WikiTerrainSystem;
class GameJuiceSystem;
} // namespace game::systems

namespace game::controllers {

/** @brief カメラとボールの Transform（カメラの位置・向きを書き換える） */
using CameraTransforms = ecs::EntitiesWith<game::components::Transform>;
/** @brief カメラとボールの Transform（読むだけ） */
using CameraReadTransforms =
    ecs::EntitiesWith<const game::components::Transform>;
/** @brief カメラの視野角（読むだけ） */
using CameraLenses = ecs::EntitiesWith<const game::components::Camera>;
/** @brief 視線を遮る物体の位置・剛体・形状と、ボールの剛体（読むだけ） */
using CameraColliders = ecs::EntitiesWith<const game::components::Transform,
                                          const game::components::RigidBody,
                                          const game::components::Collider>;
/** @brief ステージ外周壁（視線を遮らない物体の見分け用。読むだけ） */
using CameraWalls = ecs::EntitiesWith<const game::components::Wall>;

/**
 * @brief TPSオービットカメラ・マップ俯瞰カメラを管理するコントローラー
*/
class CameraController {
public:
  struct Config {
    ecs::Entity cameraEntity;    ///< 制御対象カメラEntityID
    ecs::Entity ballEntity;      ///< ボールEntityID（追従用）
    ecs::Entity floorEntity;     ///< 床EntityID（衝突除外用）
    float fieldScale = 4.0f;     ///< kFieldScale
    game::systems::WikiTerrainSystem *terrain = nullptr;   ///< 地形高さ参照
    game::systems::GameJuiceSystem   *gameJuice = nullptr; ///< FOV演出用
  };

  /** @brief 初期化（エンティティIDと依存システムを受け取る）*/
  void Initialize(Config cfg);
  void SetBallEntity(ecs::Entity ballEntity) { m_cfg.ballEntity = ballEntity; }

  // ------------------------------------------------------------------
  // 毎フレーム呼び出し
  // ------------------------------------------------------------------

  /**
   * @brief 非マップビュー時のカメラ更新（UpdateCamera 相当）
   * @param dt 経過時間[秒]
   * @param shot ショットの進行状態（なくてもよい）
   * @param transforms カメラとボールの Transform
   * @param colliders 視線を遮る物体と、ボールの剛体
   * @param walls ステージ外周壁
  */
  void Update(float dt, const game::components::ShotState *shot,
              CameraTransforms transforms, CameraColliders colliders,
              CameraWalls walls);

  /**
   * @brief マウス・キーボード入力からYaw/Pitch/距離を更新（非マップビュー専用）
   * @param input 入力デバイス
   * @param mouseX 現フレームのマウスX
   * @param mouseY 現フレームのマウスY
   * @param shot ショットの進行状態（なくてもよい）
   * @param transforms カメラとボールの Transform
*/
  void ProcessInput(const core::Input &input, int mouseX, int mouseY,
                    const game::components::ShotState *shot,
                    CameraReadTransforms transforms);

  // ------------------------------------------------------------------
  // イベント通知
  // ------------------------------------------------------------------

  /**
   * @brief ゴルファー(ロボット)の立ち位置と身長を渡す（OnShotStart前に呼ぶ）
   * @details ショット直後にロボットの三人称視点へ寄るカメラ位置の基準にする。
  */
  void SetGolferAnchor(const DirectX::XMFLOAT3 &position, float height);

  /**
   * @brief インパクト確定(スイング開始)時に呼ぶ
   * @details 現在のカメラ位置から約1秒かけてロボット背後の三人称視点へ寄り、
   *          そこから見上げる形でボールを追う。ボールが落下を始めたら追尾へ移る。
  */
  void OnShotStart(CameraReadTransforms transforms, CameraColliders colliders,
                   CameraWalls walls);

  /**
   * @brief カップイン演出用カメラを開始する（ポールとロボットを正面から収める）
  */
  void BeginCelebrationView(const DirectX::XMFLOAT3 &holePos,
                            const DirectX::XMFLOAT3 &golferSpot,
                            float golferHeight,
                            CameraReadTransforms transforms,
                            CameraColliders colliders, CameraWalls walls);

  /** @brief カップイン演出用カメラの更新（開始位置からイージングで寄る）*/
  void UpdateCelebrationView(float dt, CameraTransforms transforms);

  /** @brief RestoringCamera フェーズでフェードアウト完了後に呼ぶ（カメラ即座再配置）*/
  void RestoreAfterFade(CameraTransforms transforms, CameraColliders colliders,
                        CameraWalls walls);

  /** @brief ページ遷移時（TransitionToPage / OnEnter）のカメラリセット*/
  void ResetForTransition(float fieldScale);

  /** @brief コース紹介の現在位置から通常のオービット位置へ戻す*/
  void BeginReturnFromTransition(CameraReadTransforms transforms);

  /**
   * @brief 通常のボール中心オービット範囲で距離と目標方向を調整する。
   * @details 距離・Yaw・Pitchを同じ時間で補間し、ボールと地面上の目標を
   *          画面中心軸付近へ収める。
   */
  void BeginTargetFraming(const DirectX::XMFLOAT3 &groundTarget,
                          float recommendedDistance,
                          CameraReadTransforms transforms, CameraLenses lenses);

  /**
   * @brief 視線(ショット)の水平方向を、fromPosからtoPosへの向きに合わせます。
   * @details エイムピン設置時など、狙った方向へ自動で向き直したい場合に呼ぶ。
   *          現在のYawから目標Yawまで最短方向へ滑らかに旋回する。
*/
  void AimYawTowards(const DirectX::XMFLOAT3 &fromPos,
                     const DirectX::XMFLOAT3 &toPos);

  // ------------------------------------------------------------------
  // アクセサ（他コントローラ・WikiGolfScene から参照）
  // ------------------------------------------------------------------

  /** @brief 現在のショット方向（水平正規化済み）*/
  const DirectX::XMFLOAT3 &GetShotDirection() const { return m_shotDirection; }

  /** @brief ショット中かどうか（カメラ追尾中か）*/
  bool IsCameraChasing() const { return m_isCameraChasing; }
  /** @brief ショット中にマウス操作で自動カメラを解除しているか*/
  bool IsFreeCamera() const { return m_isFreeCamera; }

  /** @brief 現在のカメラYaw*/
  float GetYaw()      const { return m_cameraYaw; }
  /** @brief 現在のカメラPitch*/
  float GetPitch()    const { return m_cameraPitch; }
  /** @brief 現在のカメラ距離*/
  float GetDistance() const { return m_cameraDistance; }

private:
  // ------------------------------------------------------------------
  // 内部処理
  // ------------------------------------------------------------------

  /** @brief ショット中の追従ロジック（固定注視→追尾）*/
  void UpdateChaseCamera(const DirectX::XMFLOAT3 &ballPos,
                         DirectX::XMFLOAT3 &camPos,
                         DirectX::XMFLOAT4 &camRot);

  /** @brief TPSオービット基準位置の計算*/
  void CalcOrbitPosition(const DirectX::XMFLOAT3 &ballPos,
                         DirectX::XMVECTOR &outPos,
                         DirectX::XMVECTOR &outRot) const;

  /**
   * @brief カメラと地形/壁の衝突補正
   * @return 補正が行われた場合 true
*/
  bool CheckCameraCollision(CameraColliders colliders, CameraWalls walls,
                            const DirectX::XMVECTOR &targetPos,
                            const DirectX::XMVECTOR &lookAtPos,
                            DirectX::XMVECTOR &outPos);

  // ------------------------------------------------------------------
  // 設定
  // ------------------------------------------------------------------
  Config m_cfg;

  // ------------------------------------------------------------------
  // カメラ状態
  // ------------------------------------------------------------------
  float m_cameraYaw      = 0.0f;
  float m_cameraPitch    = 0.5f;
  float m_cameraDistance = 60.0f;
  float m_yawEaseFrom = 0.0f;
  float m_yawEaseDelta = 0.0f;
  float m_pitchEaseFrom = 0.5f;
  float m_pitchEaseDelta = 0.0f;
  float m_yawEaseTimer = 0.0f;
  bool m_isYawEasing = false;
  float m_targetCameraDistance = 60.0f;
  float m_distanceEaseFrom = 60.0f;
  float m_distanceEaseTimer = 0.0f;
  bool m_isDistanceEasing = false;

  /** @brief ショット開始時のカメラ位置（ここからロボット三人称視点へ寄る）*/
  DirectX::XMFLOAT3 m_shotStartCamPos = {0, 0, 0};
  /** @brief ロボット背後の三人称(見上げ)カメラ位置（OnShotStartで算出）*/
  DirectX::XMFLOAT3 m_shotTpsCamPos = {0, 0, 0};
  /** @brief スイング開始からの経過秒（イージング用）*/
  float m_shotCamTimer = 0.0f;
  /** @brief 追尾モードに入ったか*/
  bool m_isCameraChasing = false;
  /** @brief 前フレームがショット用カメラ（三人称見上げ）だったか*/
  bool m_wasShotCamera = false;
  /** @brief ショット中にマウス操作され、自動カメラを解除したか（フリーカメラ）*/
  bool m_isFreeCamera = false;

  /** @brief 現在のカメラ位置を保ったままフリーカメラ（オービット）へ切り替える*/
  void EnterFreeCamera(CameraReadTransforms transforms);

  /** @brief ゴルファーの立ち位置と身長（SetGolferAnchorで設定）*/
  DirectX::XMFLOAT3 m_golferAnchorPos = {0, 0, 0};
  float m_golferAnchorHeight = 2.0f;
  bool m_hasGolferAnchor = false;

  /** @brief 三人称視点からオービットへ滑らかに戻すための補間（1で完了）*/
  float m_orbitBlend = 1.0f;
  DirectX::XMFLOAT3 m_orbitBlendFrom = {0, 0, 0};

  /** @brief カップイン演出カメラの補間状態*/
  DirectX::XMFLOAT3 m_celebrationFromPos = {0, 0, 0};
  DirectX::XMFLOAT3 m_celebrationToPos = {0, 0, 0};
  DirectX::XMFLOAT3 m_celebrationFocus = {0, 0, 0};
  float m_celebrationTimer = 0.0f;

  /** @brief 現在位置からオービット位置への補間を開始する*/
  void BeginOrbitBlend(const DirectX::XMFLOAT3 &from);

  /** @brief カメラ前方から算出したショット方向（水平正規化済み）*/
  DirectX::XMFLOAT3 m_shotDirection = {0.0f, 0.0f, 1.0f};

  /** @brief ProcessInput 用前フレームのマウス座標*/
  int m_prevMouseX = 0;
  int m_prevMouseY = 0;
};

/** @brief CameraController::Update を ecs::RunSystem から呼ぶための関数 */
void UpdateCamera(CameraController &camera, float dt,
                  const game::components::ShotState *shot,
                  CameraTransforms transforms, CameraColliders colliders,
                  CameraWalls walls);

/** @brief CameraController::OnShotStart を ecs::RunSystem から呼ぶための関数 */
void StartShotCamera(CameraController &camera,
                     CameraReadTransforms transforms,
                     CameraColliders colliders, CameraWalls walls);

/** @brief CameraController::BeginCelebrationView を ecs::RunSystem から呼ぶための関数 */
void StartCelebrationCamera(CameraController &camera,
                            const DirectX::XMFLOAT3 &holePos,
                            const DirectX::XMFLOAT3 &golferSpot,
                            float golferHeight,
                            CameraReadTransforms transforms,
                            CameraColliders colliders, CameraWalls walls);

/** @brief CameraController::RestoreAfterFade を ecs::RunSystem から呼ぶための関数 */
void RestoreCameraAfterFade(CameraController &camera,
                            CameraTransforms transforms,
                            CameraColliders colliders, CameraWalls walls);

} // namespace game::controllers
