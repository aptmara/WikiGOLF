#pragma once
/**
 * @file UIBarGaugeRenderSystem.h
 * @brief UIBarGaugeコンポーネントを描画するシステム
*/

#include "../../ecs/EntitiesWith.h"
#include "../components/WikiComponents.h"

namespace graphics {
class TextRenderer;
}

namespace game::systems {

/** @brief UIBarGaugeコンポーネントを描画するシステム */
class UIBarGaugeRenderSystem {
public:
  /**
   * @brief バーゲージ描画を実行します。
   * @param textRenderer 描画先（なければ何も描かない）
   * @param gauges 描画するバーゲージ（読むだけ）
   */
  void operator()(graphics::TextRenderer *textRenderer,
                  ecs::EntitiesWith<const components::UIBarGauge> gauges);
};

} // namespace game::systems
