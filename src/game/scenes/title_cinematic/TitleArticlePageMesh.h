#pragma once
/**
 * @file TitleArticlePageMesh.h
 * @brief 布物理・ページめくり・球面モーフィングを行う動的3D記事ページメッシュ
 */

#include "../../../graphics/Mesh.h"
#include "../../../resources/ResourceManager.h"
#include <DirectXMath.h>
#include <vector>

namespace core {
struct GameContext;
}

namespace game::scenes::title_cinematic {

/** @brief 動的3D記事ページメッシュの生成と毎フレーム頂点変形 */
class TitleArticlePageMesh {
public:
  static constexpr int kCols = 24;
  static constexpr int kRows = 32;

  /**
   * @brief 動的メッシュを生成してリソースへ登録します。
   * @param ctx ゲームコンテキスト
   * @param width 平面時の幅（m）
   * @param height 平面時の高さ（m）
   * @param sphereRadius 球面モーフィング時の半径（m）
   * @param flipDirection ページめくり方向 (+1.0 または -1.0)
   * @return 作成したメッシュハンドル
   */
  resources::MeshHandle Initialize(core::GameContext &ctx, float width,
                                   float height, float sphereRadius,
                                   float flipDirection);

  /**
   * @brief 風波・貫通波紋・ページめくり・球面モーフィングを評価して頂点を更新します。
   */
  void Update(core::GameContext &ctx, float time, float windStrength,
              float impactAge, const DirectX::XMFLOAT2 &impactUv,
              float morphAlpha, float curlAmount);

  /** @brief リンクUV位置が指定ワールド座標に一致するページ中心座標を算出します。 */
  static DirectX::XMFLOAT3 ComputeCenterForLinkPoint(
      const DirectX::XMFLOAT3 &linkWorldPos, float yawRad,
      const DirectX::XMFLOAT2 &linkUv, float width, float height);

  resources::MeshHandle GetMeshHandle() const { return m_meshHandle; }
  float GetWidth() const { return m_width; }
  float GetHeight() const { return m_height; }

private:
  resources::MeshHandle m_meshHandle;
  std::vector<graphics::Vertex> m_vertices;
  std::vector<DirectX::XMFLOAT3> m_morphNormals;
  float m_width = 4.6f;
  float m_height = 5.75f;
  float m_sphereRadius = 1.71f;
  float m_flipDirection = 1.0f;
};

} // namespace game::scenes::title_cinematic
