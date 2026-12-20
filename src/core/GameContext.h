#pragma once
/**
 * @file GameContext.h
 * @brief シーンとメインループが共有するもの（リソース・ワールド・描画・入力など）の入れ物
*/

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

  // 時間管理
  // 最初のフレームが始まる前に使う仮のデルタタイム (秒)。実フレームでは毎フレーム上書きされる。
  static constexpr float kInitialFrameDt = 0.016f;
  // 1フレームの時間の上限 (秒)。ウィンドウのドラッグや読み込みで止まった直後に、
  // dt が大きくなりすぎてゲージやアニメーションが飛ぶのを防ぐ。
  static constexpr float kMaxFrameDt = 0.1f;
  static constexpr float ClampFrameDt(float frameDt) {
    return frameDt < kMaxFrameDt ? frameDt : kMaxFrameDt;
  }
  float dt = kInitialFrameDt; // デルタタイム (秒)。kMaxFrameDt で上限をかけた値
  float unclampedDt = kInitialFrameDt; // 上限をかける前のフレーム時間。実時間を数える用途だけが使う
  float time = 0.0f; // ゲーム開始からの経過時間 (秒)

  graphics::TextRenderer *textRenderer = nullptr; // テキスト・D2D描画
  game::systems::PostProcessSystem *postProcess = nullptr; // 霧/色調補正/ビネット/ブルームのパラメータ

  GameContext(resources::ResourceManager &r, ecs::World &w,
              graphics::GraphicsDevice &g, core::Input &i)
      : resource(r), world(w), graphics(g), input(i) {}
};

} // namespace core
