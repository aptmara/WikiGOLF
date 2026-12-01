#pragma once
/**
 * @file GameContext.h
 * @brief ゲーム全体で共有されるコンテキスト（Bridge）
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
class SceneManager; // 前方宣言
class DisplaySettings; // 前方宣言
}

namespace core {

struct GameContext {
  resources::ResourceManager &resource;
  ecs::World &world;
  graphics::GraphicsDevice &graphics;
  core::Input &input;
  game::systems::AudioSystem *audio = nullptr; // オーディオシステムへの参照
  core::SceneManager *sceneManager = nullptr;  // シーンマネージャーへの参照
  core::DisplaySettings *displaySettings = nullptr; // ウィンドウ表示設定への参照
  game::systems::AchievementEventBus *achievementEvents = nullptr; // 実績イベントの発行口
  game::systems::AchievementManager *achievements = nullptr; // 実績の進捗参照用

  // シーン遷移や終了リクエスト
  bool shouldClose = false;

  // 時間管理
  // 最初のフレームが始まる前に使う仮のデルタタイム (秒)。実フレームでは毎フレーム上書きされる。
  static constexpr float kInitialFrameDt = 0.016f;
  float dt = kInitialFrameDt; // デルタタイム (秒)
  float time = 0.0f; // ゲーム開始からの経過時間 (秒)

  graphics::TextRenderer *textRenderer = nullptr; // テキスト・D2D描画
  game::systems::PostProcessSystem *postProcess = nullptr; // 霧/色調補正/ビネット/ブルームのパラメータ

  // コンストラクタ
  GameContext(resources::ResourceManager &r, ecs::World &w,
              graphics::GraphicsDevice &g, core::Input &i)
      : resource(r), world(w), graphics(g), input(i) {}
};

} // namespace core
