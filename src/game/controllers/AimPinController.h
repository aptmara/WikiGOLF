#pragma once
/**
 * @file AimPinController.h
 * @brief 中クリックで狙い所（エイムピン）を設置する入力コントローラー
 * @details マウスから地形へのレイキャストでワールド座標を求め、AimPinState
 *          (グローバル)へ反映する。全体マップビュー中もメインカメラ自体が
 *          高所へ移動して見下ろしているだけ（実カメラによる透視投影）なので、
 *          三人称視点時と同じレイキャストがそのまま使える。
 *          ドラッグ操作（マップパン・視点回転等）と区別するため、押下から
 *          一定距離以上マウスが動いた場合はクリックとみなさずピンを設置しない。
*/

#include "../../ecs/Entity.h"
#include "../../ecs/EntityOwner.h"
#include "../../ecs/World.h"
#include "../utils/CameraProjection.h"
#include <DirectXMath.h>

namespace core {
class Input;
}

namespace graphics {
class GraphicsDevice;
}

namespace resources {
class ResourceManager;
}

namespace game::debug {
struct DebugRaycastState;
}

namespace game::systems {
class WikiTerrainSystem;
}

namespace game::controllers {

class AimPinController {
public:
  struct UpdateParams {
    int mouseX = 0;
    int mouseY = 0;
    /** @brief ショット待機中(Idle)かつ操作可能な間だけtrue*/
    bool allowInput = true;
    ecs::Entity ballEntity = UINT32_MAX;
    ecs::Entity cameraEntity = UINT32_MAX;
    game::systems::WikiTerrainSystem *terrainSystem = nullptr;
    bool hasMappedWorldPosition = false;
    DirectX::XMFLOAT3 mappedWorldPosition = {0.0f, 0.0f, 0.0f};
    /**
     * @brief レイキャストでピンを探索する最大距離(ワールド単位、レイの
     * 進行距離であって水平距離ではない)。
     * @details 浅い角度で遠くの地形を見ている(カメラが見下ろす角度が
     *          浅い)場合、水平方向にはさほど遠くなくても、レイが地形の
     *          高さまで降りてくるのに必要な進行距離は非常に長くなる。
     *          小さすぎると「地形が見えているのに置けない」原因になる。
*/
    float maxDistance = 3000.0f;
  };

  struct UpdateResult {
    bool pinRequested = false; ///< このフレームでピンを置く位置が決まったか（置くのは PlacePin）
    DirectX::XMFLOAT3 worldPosition = {0.0f, 0.0f, 0.0f}; ///< pinRequested のときの位置
  };

  /** @brief ボールの位置とカメラ（読むだけ）*/
  using Parts = game::utils::CameraParts;

  /**
   * @brief 中クリック入力を処理し、ピンを置く位置を決めます。
   * @details 決まった位置への設置は呼び出し側が PlacePin で行います。
   * @param parts ボールとカメラの位置・設定
   * @param debugRaycast レイキャストの結果を書き込む先（なくてもよい。デバッグ用）
  */
  UpdateResult Update(const core::Input &input, Parts parts,
                      const graphics::GraphicsDevice &graphics,
                      const UpdateParams &params,
                      game::debug::DebugRaycastState *debugRaycast = nullptr);

  /** @brief チュートリアル誘導などで指定ワールド位置へ照準ピンを設置します。*/
  float PlacePin(ecs::World &world, resources::ResourceManager &resource,
                 ecs::Entity ballEntity, const DirectX::XMFLOAT3 &worldPos);

  /** @brief エイムピンを無効化し、3D旗マーカーも破棄します（ショット実行時などに呼ぶ）。*/
  void ClearPin(ecs::World &world);

  /** @brief 生成した3D旗マーカーのEntityを破棄します（シーン終了時に呼ぶ）。*/
  void Shutdown(ecs::World &world);

private:
  /** @brief 3D旗マーカーを指定位置に建て直します（既存があれば先に破棄）。*/
  void RebuildWorldMarker(ecs::World &world, resources::ResourceManager &resource,
                          const DirectX::XMFLOAT3 &worldPos);

  bool m_middleButtonDown = false;
  int m_pressX = 0;
  int m_pressY = 0;
  ecs::EntityOwner m_markerOwner; ///< 三人称視点用の3D旗マーカーEntity群
};

} // namespace game::controllers
