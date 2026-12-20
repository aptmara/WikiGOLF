#pragma once
/**
 * @file UIButtonSystem.h
 * @brief UIボタンのマウスインタラクション処理
*/

#include "../../ecs/EntitiesWith.h"
#include "../../core/Input.h"
#include "../../core/Logger.h"
#include "../../core/Scene.h"
#include "../../ecs/World.h"
#include "../components/UIButton.h"
#include "../../graphics/TextRenderer.h"
#include <functional>

namespace game::systems {

/** @brief ボタンクリックコールバック型*/
using ButtonClickCallback = std::function<void(const std::string &action)>;

/** @brief UIボタンシステム*/
class UIButtonSystem {
public:
  /** @brief クリックコールバックを設定*/
  void SetClickCallback(ButtonClickCallback callback) {
    m_callback = std::move(callback);
  }

  /**
   * @brief システム実行
   * @param input マウスの状態（読むだけ）
   * @param textRenderer 傾けて描いたボタンの判定に使う（なければ傾きを無視する）
   * @param inputScene いまのシーン（読むだけ。なければ null）
   * @param buttons 判定してホバー状態などを書き込むボタン
   */
  void operator()(const core::Input &input,
                  const graphics::TextRenderer *textRenderer,
                  const core::Scene *inputScene,
                  ecs::EntitiesWith<components::UIButton> buttons) {
    auto mousePos = input.GetMousePosition();
    float mx = static_cast<float>(mousePos.x);
    float my = static_cast<float>(mousePos.y);
    bool lmbDown = input.GetMouseButton(0);
    bool lmbPressed = input.GetMouseButtonDown(0);
    const bool blocksUnderlyingInput =
        inputScene && inputScene->BlocksUnderlyingInput();

    buttons.Each(
        [&](ecs::Entity entity, components::UIButton &btn) {
          if (blocksUnderlyingInput && !inputScene->OwnsEntity(entity)) {
            if (btn.state != components::ButtonState::Disabled) {
              btn.state = components::ButtonState::Normal;
            }
            return;
          }
          if (!btn.visible || btn.state == components::ButtonState::Disabled) {
            if (btn.state != components::ButtonState::Disabled) {
              btn.state = components::ButtonState::Normal;
            }
            return;
          }

          // 傾けて描いたボタンは、マウスの位置を傾ける前の平面へ戻して判定する
          float px = mx, py = my;
          if (btn.perspectiveGroup != 0 && textRenderer) {
            if (const auto *group =
                    textRenderer->FindPerspectiveGroup(btn.perspectiveGroup)) {
              group->Unproject(mx, my, px, py);
            }
          }
          bool inside = (px >= btn.x && px <= btn.x + btn.width &&
                         py >= btn.y && py <= btn.y + btn.height);

          if (inside) {
            if (lmbDown) {
              btn.state = components::ButtonState::Pressed;
            } else {
              btn.state = components::ButtonState::Hovered;
            }

            // クリック検出
            if (lmbPressed && m_callback) {
              m_callback(btn.action);
            }
          } else {
            btn.state = components::ButtonState::Normal;
          }
        });
  }

private:
  ButtonClickCallback m_callback;
};

} // namespace game::systems
