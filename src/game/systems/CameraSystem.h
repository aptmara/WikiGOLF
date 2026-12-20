#pragma once
/**
 * @file CameraSystem.h
 * @brief CameraSystem クラスおよび関連システム
*/

#include "../../ecs/EntitiesWith.h"
#include "../components/Camera.h"
#include "../components/PhysicsComponents.h"
#include "../components/Transform.h"

namespace core {
class Input;
}

namespace game::systems {

/**
 * @brief 入力に基づいてカメラのTransformを更新するシステム
 * @param input 入力（読むだけ）
 * @param dt デルタタイム（秒）
 * @param balls 追従先を探すための、動くボール（読むだけ）
 * @param cameras 位置と回転を書き込むメインカメラ
*/
void CameraSystem(const core::Input &input, float dt,
                  ecs::EntitiesWith<const components::Transform,
                                    const components::RigidBody>
                      balls,
                  ecs::EntitiesWith<components::Transform,
                                    const components::Camera>
                      cameras);

} // namespace game::systems
