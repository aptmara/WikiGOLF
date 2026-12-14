#pragma once
/**
 * @file TitleMenuRobot.h
 * @brief メニュー内のゴルファーの移動、スイング、打球を更新する。
 */

#include "../../../ecs/Entity.h"
#include "../../../graphics/SkeletalModel.h"
#include "../../../resources/ResourceManager.h"
#include <DirectXMath.h>
#include <random>
#include <vector>

namespace core {
struct GameContext;
}
namespace ecs {
class EntityOwner;
}

namespace game::scenes::title_cinematic {

class TitleMenuRobot {
public:
  /** @brief 1 フレーム分の入力と場面の状態 */
  struct Input {
    bool menuReady = false;       ///< メニューの操作受付開始後は true
    bool hasRay = false;          ///< マウスの光線が有効
    DirectX::XMFLOAT3 rayOrigin = {0.0f, 0.0f, 0.0f};
    DirectX::XMFLOAT3 rayDir = {0.0f, 0.0f, 1.0f};
    bool clickAllowed = false;    ///< このフレームのクリックをロボットに使ってよい（紙の上・地球儀のつかみ中は false）
    bool launching = false;       ///< 決定の打ち出し中
    DirectX::XMFLOAT3 globePos = {0.0f, 2.7f, 0.0f};
  };

  TitleMenuRobot();
  /** @brief ロボットのモデルを読み込み、構えたクラブの先端座標を求める。 */
  void LoadModel();
  /** @brief 導入とメニューで共有するモデル。読み込み失敗時は nullptr。 */
  const graphics::SkeletalModel *Model() const;
  /** @brief メニュー用のスキニング頂点バッファを作成する。 */
  void CreateMesh(core::GameContext &ctx);
  /** @brief メニュー用のスキニング頂点バッファを解放する。 */
  void ReleaseMesh(core::GameContext &ctx);

  /**
   * @brief 移動、クリップの再生位置、クラブの接触時刻に応じた打球の状態を更新する。
   * @param dt 前フレームからの経過秒数
   * @param owner ゴルファーとボールのエンティティを所有するシーン
   * @return ゴルファーがクリックを受け取ったフレームでは true
   */
  bool Update(core::GameContext &ctx, ecs::EntityOwner &owner,
              ecs::Entity cameraEntity, float dt, const Input &in);

private:
  enum class Face { Keep, Fixed, ToCamera, ToGlobe };
  enum class Ev { None, PlaceBall, ImpactFull, ImpactPutt, HideBall };
  struct Step {
    bool walk = false;
    const char *clip = "Idle";
    float duration = 1.0f;   ///< クリップを流す秒数（歩きは使わない）
    bool loop = false;
    Face face = Face::Keep;
    float yaw = 0.0f;        ///< Face::Fixed の向き（向いている方向の角度。atan2(x, z)）
    float yawOffset = 0.0f;  ///< ToCamera の振り
    Ev ev = Ev::None;
    float impactAt = 0.0f;   ///< ImpactFull / ImpactPutt: ステップ内でこの時刻に球を打つ
    DirectX::XMFLOAT3 target = {0.0f, 0.0f, 0.0f}; ///< 歩きの行き先
  };
  enum class BallState { Hidden, Rest, Flying, Rolling, Sinking };

  bool Initialize(core::GameContext &ctx, ecs::EntityOwner &owner, ecs::Entity cameraEntity);
  float GroundY(core::GameContext &ctx, float x, float z) const;
  bool RayGround(core::GameContext &ctx, const DirectX::XMFLOAT3 &origin,
                 const DirectX::XMFLOAT3 &dir, DirectX::XMFLOAT3 &hit) const;
  DirectX::XMFLOAT3 StandAt(core::GameContext &ctx, int index, float screenXOverride = -1.0f) const;

  void PlanNext(core::GameContext &ctx);
  void PlanAct(char act);
  void StartStep(core::GameContext &ctx, const Step &step);
  void SetClip(const char *name, bool loop, float duration);
  void Interrupt(core::GameContext &ctx, const Step &first);
  void UpdateBall(core::GameContext &ctx, float dt);
  void PlaceBall(core::GameContext &ctx);
  void LaunchBall(bool putt);
  bool PickRobot(const Input &in) const;
  float YawToCamera() const;

  bool m_initialized = false;
  bool m_failed = true;
  bool m_spawned = false;
  ecs::Entity m_entity = ecs::NULL_ENTITY;
  ecs::Entity m_ballEntity = ecs::NULL_ENTITY;
  ecs::Entity m_camera = ecs::NULL_ENTITY;
  graphics::SkeletalModel m_model;
  std::vector<graphics::Vertex> m_scratch;
  resources::MeshHandle m_mesh = resources::MeshHandle::Invalid();
  DirectX::XMFLOAT3 m_addressTip{};

  DirectX::XMFLOAT3 m_camPos = {0.0f, 4.2f, -12.0f};
  float m_scale = 1.0f;     ///< モデルの倍率
  float m_height = 2.0f;    ///< ワールドでの身長
  float m_ballRadius = 0.05f;
  std::vector<DirectX::XMFLOAT2> m_standScreen;
  std::vector<DirectX::XMFLOAT3> m_stands;
  int m_standIndex = 0;
  DirectX::XMFLOAT3 m_entry = {0.0f, 0.0f, 0.0f};

  DirectX::XMFLOAT3 m_pos = {0.0f, 0.0f, 0.0f};
  float m_yaw = 0.0f;       ///< 向いている方向の角度（atan2(x, z)）
  float m_yawTarget = 0.0f;
  float m_shotDir = 0.0f;   ///< 打つ方向の角度

  const graphics::AnimationClip *m_clip = nullptr;
  const graphics::AnimationClip *m_prevClip = nullptr;
  float m_clipTime = 0.0f;
  float m_prevTime = 0.0f;
  bool m_clipLoop = false;
  bool m_prevLoop = false;
  float m_fade = 1.0f;      ///< 0 → 1 でクロスフェード
  float m_fadeLen = 0.25f;

  std::vector<Step> m_queue; ///< 先頭が現在のステップ
  float m_stepTime = 0.0f;
  bool m_impactDone = false;
  int m_actsSinceMove = 0;
  int m_movesAfter = 3;
  char m_lastAct = 0;
  bool m_launchHandled = false;
  DirectX::XMFLOAT3 m_globePos = {0.0f, 2.7f, 0.0f};

  BallState m_ballState = BallState::Hidden;
  DirectX::XMFLOAT3 m_ballPos = {0.0f, 0.0f, 0.0f};
  DirectX::XMFLOAT3 m_ballVel = {0.0f, 0.0f, 0.0f};
  float m_ballTime = 0.0f;
  float m_ballScale = 1.0f; ///< builtin/sphere の半径を 1 にそろえる倍率の逆数

  // 撮影用: WIKIGOLF_TITLE_DEBUG_ROBOT=a|b|c|walk
  char m_debugMode = 0;
  float m_clock = 0.0f; ///< 撮影用のログに使う経過秒数
  std::mt19937 m_rng;
  float Rand(float a, float b);
};

} // namespace game::scenes::title_cinematic
