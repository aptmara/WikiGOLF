#pragma once
/**
 * @file GameContext.h
 * @brief シーンとメインループが共有するもの（リソース・ワールド・描画・入力など）の入れ物
*/

#include "FrameTime.h"

namespace resources {
class ResourceManager;
}
namespace ecs {
class World;
}
namespace graphics {
class GraphicsDevice;
class TextRenderer;
} // namespace graphics
namespace core {
class Input;
}
namespace game::systems {
class AudioSystem;
class PostProcessSystem;
class AchievementEventBus;
class AchievementManager;
}

namespace core {
class SceneManager;
class DisplaySettings;
}

namespace core {

struct GameContext {
  resources::ResourceManager &resource;
  ecs::World &world;
  graphics::GraphicsDevice &graphics;
  core::Input &input;
  game::systems::AudioSystem *audio = nullptr;
  core::SceneManager *sceneManager = nullptr;
  core::DisplaySettings *displaySettings = nullptr;
  game::systems::AchievementEventBus *achievementEvents = nullptr; // 実績イベントの発行口
  game::systems::AchievementManager *achievements = nullptr; // 実績の進捗参照用

  // シーン遷移や終了リクエスト
  bool shouldClose = false;

  // 時間（実体はメインループが持つ。シーンは読むだけ）
  const FrameTime &frame;

  graphics::TextRenderer *textRenderer = nullptr; // テキスト・D2D描画
  game::systems::PostProcessSystem *postProcess = nullptr; // 霧/色調補正/ビネット/ブルームのパラメータ

  GameContext(resources::ResourceManager &r, ecs::World &w,
              graphics::GraphicsDevice &g, core::Input &i, const FrameTime &f)
      : resource(r), world(w), graphics(g), input(i), frame(f) {}
};

} // namespace core
