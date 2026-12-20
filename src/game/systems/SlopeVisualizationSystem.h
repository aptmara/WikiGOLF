#pragma once
/**
 * @file SlopeVisualizationSystem.h
 * @brief パター保持時にグリーンの高低差（傾斜）を可視化するオーバーレイを
 *        管理します。
*/

#include "../../ecs/EntitiesWith.h"
#include "../../ecs/Entity.h"
#include "../../ecs/EntityOwner.h"
#include "../../resources/ResourceManager.h"
#include "../components/MeshRenderer.h"
#include "SlopeVisualizationMeshBuilder.h"
#include <DirectXMath.h>

namespace ecs {
class World;
}

namespace game::systems {

/** @brief 傾斜オーバーレイの描画設定だけを触る窓口*/
using SlopeOverlayRenderers = ecs::EntitiesWith<game::components::MeshRenderer>;

class WikiTerrainSystem;

/**
 * @brief 傾斜可視化オーバーレイのライフサイクルを管理するシステム。
 * @details メッシュ生成そのものはSlopeVisualizationMeshBuilderへ委譲し、
 *          本クラスはEntity生成/破棄と表示条件・再構築タイミングの管理のみを担う。
*/
class SlopeVisualizationSystem {
public:
  SlopeVisualizationSystem() = default;
  ~SlopeVisualizationSystem() = default;

  /** @brief シェーダーをロードします。*/
  void Initialize(resources::ResourceManager &resource);

  /** @brief 生成したEntityを破棄します。*/
  void Shutdown(ecs::World &world);

  /**
   * @brief 毎フレーム更新します。
   * @param dt 前フレームからの経過時間（フェードイン/アウトに使う）
   * @param visible 表示すべきか（パター保持中かつ待機中など、呼び出し側で判定済み）
   * @param center 表示範囲の中心（通常はボール位置）
   * @param terrain 高さサンプリングに使う地形システム（nullptrなら非表示扱い）
   * @return メッシュの作り直しが要るなら true。呼び出し側がその場で Rebuild を呼ぶ。
  */
  bool Update(SlopeOverlayRenderers renderers, float dt, bool visible,
              const DirectX::XMFLOAT3 &center,
              const WikiTerrainSystem *terrain);

  /**
   * @brief メッシュを作り直し、必要ならオーバーレイのEntityを作ります。
   * @details Update が true を返したフレームに、同じ引数の center と terrain で呼ぶ。
  */
  void Rebuild(ecs::World &world, resources::ResourceManager &resource,
               const DirectX::XMFLOAT3 &center,
               const WikiTerrainSystem &terrain);

  /**
   * @brief フェードを待たずに即座に非表示にします。
   * @details シーン遷移（記事ページ切り替え）開始時など、Update自体が
   *          呼ばれなくなる区間に入る直前に呼び、直前の表示状態が
   *          そのまま固定表示され続けてしまうのを防ぐために使う。
  */
  void ForceHide(SlopeOverlayRenderers renderers);

private:
  /** @brief 現在のフェード係数(m_fadeAlpha)をEntityへ反映します。*/
  void ApplyFade(game::components::MeshRenderer *renderer) const;
  void RebuildMesh(ecs::World &world, resources::ResourceManager &resource,
                   const DirectX::XMFLOAT3 &center,
                   const WikiTerrainSystem &terrain);

  /** @brief 前回構築時の中心からこの距離以上動いたら再構築する(m)*/
  static constexpr float kRebuildDistance = 0.75f;
  /** @brief 完全不透明⇔非表示のフェードにかかる時間(秒)*/
  static constexpr float kFadeDuration = 0.3f;

  ecs::Entity m_overlayEntity = UINT32_MAX;
  ecs::EntityOwner m_entityOwner;
  resources::ShaderHandle m_shader;
  float m_fadeAlpha = 0.0f; ///< 現在のフェード係数[0,1]。0で非表示。
  bool m_hasMesh = false;
  DirectX::XMFLOAT3 m_lastBuildCenter = {1.0e9f, 0.0f, 1.0e9f};
  SlopeOverlayConfig m_config;
};

} // namespace game::systems
