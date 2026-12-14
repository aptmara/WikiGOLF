#pragma once
/**
 * @file TitleMenuTouch.h
 * @brief ポインターの光線と木・地面の交点を求め、木の傾きと芝の変形を更新する。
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
   * @brief 接触対象の木を登録し、現在の姿勢を復元時の基準として保存する。
   * @param cameraEntity メニューのカメラ
   * @param trees 木のエンティティ（根元が原点のメッシュ）
   */
  void Initialize(core::GameContext &ctx, ecs::Entity cameraEntity,
                  const std::vector<ecs::Entity> &trees);

  /**
   * @brief 木の傾きと角速度を更新し、地面との交点を芝の変形処理に渡す。
   * @param dt 前フレームからの経過秒数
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

  /** @brief ポインターの画面座標から光線の始点と方向を求める。撮影中は指定座標を優先する。 */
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
    float brushCooldown = 0.0f;                ///< 次の接触を受け付けるまでの秒数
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

  int m_grabbed = -1;
  float m_grabHeight = 1.0f;             ///< つかんだ点の根元からの高さ（傾きの換算に使う）
  DirectX::XMFLOAT3 m_grabStart = {0.0f, 0.0f, 0.0f};
  DirectX::XMFLOAT2 m_grabStartTilt = {0.0f, 0.0f};
  DirectX::XMFLOAT2 m_grabPrevTilt = {0.0f, 0.0f};

  bool m_hadPointer = false;
  DirectX::XMFLOAT3 m_prevRayOrigin = {0.0f, 0.0f, 0.0f};
  DirectX::XMFLOAT3 m_prevRayDir = {0.0f, 0.0f, 1.0f};

  bool m_hadGround = false;
  DirectX::XMFLOAT3 m_prevGround = {0.0f, 0.0f, 0.0f};
  float m_grassStir = 0.0f;              ///< 局所風の強さ（動かすと上がり、止めると下がる）
  DirectX::XMFLOAT3 m_stirPoint = {0.0f, 0.0f, 0.0f};
};

} // namespace game::scenes::title_cinematic
