#pragma once
/**
 * @file TitleMenuTouch.h
 * @brief タイトルのメニュー中に、マウスで芝と木に触れる遊び
 * @details
 *  - 芝: マウスが指す地面の周りを押し倒し、動かした跡は数秒で起き上がる
 *        （ボールの踏み跡と同じ GrassTrampleInput と、局所風の ballGust を使う）。
 *  - 木: 根元を支点にばねで傾ける。マウスが通り抜けると押されて揺れ、
 *        左ボタンでつかむと引っぱった向きにしなり、離すと揺れながら戻る。
 */

#include "../../../ecs/Entity.h"
#include <DirectXMath.h>
#include <vector>

namespace core {
struct GameContext;
}

namespace game::scenes::title_cinematic {

class TitleMenuTouch {
public:
  /**
   * @brief 触れる木を登録します（いまの姿勢を「まっすぐ」として覚える）。
   * @param cameraEntity メニューのカメラ
   * @param trees 木のエンティティ（根元が原点のメッシュ）
   */
  void Initialize(core::GameContext &ctx, ecs::Entity cameraEntity,
                  const std::vector<ecs::Entity> &trees);

  /**
   * @brief 1 フレーム進めます。
   * @param pointerActive マウスで地面や木に触れてよいとき true
   *        （紙やポップアップの上、別の画面を重ねているときは false）
   */
  void Update(core::GameContext &ctx, float dt, bool pointerActive);

  /** @brief 確認用の撮影で、マウスの代わりにこの画面座標（仮想解像度）を使います。 */
  void OverridePointer(float x, float y) {
    m_overridePointer = true;
    m_overrideX = x;
    m_overrideY = y;
  }

  /** @brief いまのマウス（撮影用に差し替えていればその位置）の下を通る、カメラからの光線 */
  bool PointerRay(core::GameContext &ctx, DirectX::XMFLOAT3 &origin,
                  DirectX::XMFLOAT3 &dir) const {
    return MouseRay(ctx, origin, dir);
  }

  /** @brief 木をつかんでいる */
  bool IsGrabbingTree() const { return m_grabbed >= 0; }

  /** @brief 木をまっすぐに戻し、芝への入力を止めます。 */
  void Reset(core::GameContext &ctx);

private:
  struct Tree {
    ecs::Entity entity = ecs::NULL_ENTITY;
    DirectX::XMFLOAT3 base = {0.0f, 0.0f, 0.0f};
    DirectX::XMFLOAT4 baseRotation = {0.0f, 0.0f, 0.0f, 1.0f};
    float scale = 1.0f;
    DirectX::XMFLOAT2 tilt = {0.0f, 0.0f};     ///< 傾き（xz、ラジアン。上端が向かう方向）
    DirectX::XMFLOAT2 tiltVel = {0.0f, 0.0f};
    float brushCooldown = 0.0f;                ///< 通り抜けで押した直後は続けて押さない
  };

  bool MouseRay(core::GameContext &ctx, DirectX::XMFLOAT3 &origin,
                DirectX::XMFLOAT3 &dir) const;
  int PickTree(const DirectX::XMFLOAT3 &origin, const DirectX::XMFLOAT3 &dir,
               float &hitDistance) const;
  bool RayGround(core::GameContext &ctx, const DirectX::XMFLOAT3 &origin,
                 const DirectX::XMFLOAT3 &dir, DirectX::XMFLOAT3 &hit) const;
  /** @brief カメラに向いた、木の根元を通る縦の面とマウスの光線の交点 */
  bool RayTreePlane(const Tree &tree, const DirectX::XMFLOAT3 &origin,
                    const DirectX::XMFLOAT3 &dir, DirectX::XMFLOAT3 &hit) const;
  void ApplyTreePose(core::GameContext &ctx, const Tree &tree) const;
  void UpdateGrass(core::GameContext &ctx, float dt, bool hasGround,
                   const DirectX::XMFLOAT3 &ground);

  ecs::Entity m_camera = ecs::NULL_ENTITY;
  bool m_overridePointer = false;
  float m_overrideX = 0.0f, m_overrideY = 0.0f;
  std::vector<Tree> m_trees;

  // つかんでいる木
  int m_grabbed = -1;
  float m_grabHeight = 1.0f;             ///< つかんだ点の根元からの高さ（傾きの換算に使う）
  DirectX::XMFLOAT3 m_grabStart = {0.0f, 0.0f, 0.0f};
  DirectX::XMFLOAT2 m_grabStartTilt = {0.0f, 0.0f};
  DirectX::XMFLOAT2 m_grabPrevTilt = {0.0f, 0.0f};

  // マウスが前のフレームに指していた所
  bool m_hadPointer = false;
  DirectX::XMFLOAT3 m_prevRayOrigin = {0.0f, 0.0f, 0.0f};
  DirectX::XMFLOAT3 m_prevRayDir = {0.0f, 0.0f, 1.0f};

  // 芝
  bool m_hadGround = false;
  DirectX::XMFLOAT3 m_prevGround = {0.0f, 0.0f, 0.0f};
  float m_grassStir = 0.0f;              ///< 局所風の強さ（動かすと上がり、止めると下がる）
  DirectX::XMFLOAT3 m_stirPoint = {0.0f, 0.0f, 0.0f};
};

} // namespace game::scenes::title_cinematic
