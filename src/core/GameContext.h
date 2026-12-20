#pragma once
/**
 * @file GameContext.h
 * @brief シーンとメインループが共有するもの（リソース・ワールド・描画・入力など）の入れ物
 * @details シーンは配線する場所なので GameContext を受け取ってよいが、システムやコントローラは
 *          受け取らず、触るものだけを引数に書く。参照のメンバーはメインループが最初のシーンより前に
 *          用意するもので、null にならない。ポインタのメンバー（実績）は体験版ビルドでは null になる。
 *          時間は読み取り専用（実体はメインループが書く）、終了は RequestQuit で要求する。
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
class SceneSwitch;
class DisplaySettings;
}

namespace core {

struct GameContext {
  resources::ResourceManager &resource;
  ecs::World &world;
  graphics::GraphicsDevice &graphics;
  core::Input &input;
  const FrameTime &frame; // 時間（実体はメインループが持つ。シーンは読むだけ）
  game::systems::AudioSystem &audio;
  core::SceneSwitch &sceneSwitch; // シーン遷移の要求だけができる窓口
  graphics::TextRenderer &textRenderer; // テキスト・D2D描画
  game::systems::PostProcessSystem &postProcess; // 霧/色調補正/ビネット/ブルームのパラメータ
  core::DisplaySettings &displaySettings;
  game::systems::AchievementEventBus *achievementEvents = nullptr; // 実績イベントの発行口（体験版では null）
  game::systems::AchievementManager *achievements = nullptr; // 実績の進捗参照用（体験版では null）

  GameContext(resources::ResourceManager &r, ecs::World &w,
              graphics::GraphicsDevice &g, core::Input &i, const FrameTime &f,
              game::systems::AudioSystem &a, core::SceneSwitch &s,
              graphics::TextRenderer &t, game::systems::PostProcessSystem &p,
              core::DisplaySettings &d)
      : resource(r), world(w), graphics(g), input(i), frame(f), audio(a),
        sceneSwitch(s), textRenderer(t), postProcess(p), displaySettings(d) {}

  /** @brief ゲームの終了を要求する。メインループが次の周回の頭で QuitRequested() を見て抜ける。*/
  void RequestQuit() { m_quitRequested = true; }
  /** @brief 終了が要求されているか（メインループが読む）*/
  bool QuitRequested() const { return m_quitRequested; }

private:
  bool m_quitRequested = false;
};

} // namespace core
