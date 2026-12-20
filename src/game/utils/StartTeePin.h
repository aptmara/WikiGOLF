#pragma once
/**
 * @file StartTeePin.h
 * @brief スタートティー用ピン生成ユーティリティ
*/

#include "../../ecs/Entity.h"
#include <DirectXMath.h>

namespace ecs {
class World;
}

namespace resources {
class ResourceManager;
}

namespace game::utils {

/** @brief スタートティーピンの地面からの高さ(ワールド単位)。ボールをこの高さの上へ乗せて固定する。*/
constexpr float kStartTeePinHeight = 0.3f;

/**
 * @brief 生成したスタートティーピンのEntityです。
*/
struct StartTeePinResult {
  ecs::Entity entity = UINT32_MAX;
};

/**
 * @brief タイトル画面でパズル地球儀を支えるティーと同じ意匠
 * （白い球体を縦に伸ばして棒状に見立てたもの）のピンを、指定した地面位置に立てます。
 * @param world エンティティを作るワールド
 * @param resource メッシュとシェーダーの取得先
 * @param groundPosition ピンの根元（地面）位置
 * @return 生成したピンのEntity
*/
StartTeePinResult CreateStartTeePin(ecs::World &world,
                                    resources::ResourceManager &resource,
                                    const DirectX::XMFLOAT3 &groundPosition);

} // namespace game::utils
