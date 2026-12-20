#include "src/core/GameContext.h"
#include "src/audio/AudioSystem.h"
#include "src/core/DisplaySettings.h"
#include "src/core/Input.h"
#include "src/core/Scene.h"
#include "src/core/SceneManager.h"
#include "src/core/SceneSwitch.h"
#include "src/ecs/World.h"
#include "src/game/systems/PostProcessSystem.h"
#include "src/graphics/GraphicsDevice.h"
#include "src/graphics/TextRenderer.h"
#include "src/resources/ResourceManager.h"
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#define CHECK_TRUE(condition, message)                                         \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::cerr << "[FAIL] " << message << "\n";                             \
      std::exit(1);                                                            \
    }                                                                          \
    std::cout << "[PASS] " << message << "\n";                               \
  } while (0)

namespace resources {

// このテストではResourceManagerを利用しないため、GraphicsDevice参照だけを
// 初期化する最小構成にする。製品側のリソース読み込み処理はリンクしない。
ResourceManager::ResourceManager(graphics::GraphicsDevice &device)
    : m_device(device), m_meshPool(graphics::Mesh{}),
      m_shaderPool(graphics::Shader{}), m_audioPool(audio::AudioClip{}) {}

} // namespace resources

// GameContext が参照で持つ AudioSystem と TextRenderer は、このテストでは使わない。
// 後始末だけが製品コードのリンクを要るので、空の実装で置き換える。
namespace game::systems {
AudioSystem::~AudioSystem() {}
} // namespace game::systems

namespace graphics {
void TextRenderer::Shutdown() {}
} // namespace graphics

namespace {

// 各シーンの OnEnter / OnExit が呼ばれた順の記録
std::vector<std::string> g_log;

/** @brief 呼ばれたことを記録し、OnEnter で指定の遷移を要求できるシーン*/
class RecordScene final : public core::Scene {
public:
  explicit RecordScene(std::string name) : m_name(std::move(name)) {}

  const char *GetName() const override { return m_name.c_str(); }

  void OnEnter(core::GameContext &ctx) override {
    g_log.push_back(m_name + ":enter");
    if (m_pushOnEnter) {
      ctx.sceneSwitch.PushScene(std::move(m_pushOnEnter));
    }
  }

  void OnExit(core::GameContext &ctx) override {
    g_log.push_back(m_name + ":exit");
    Scene::OnExit(ctx);
  }

  void OnUpdate(core::GameContext &) override { g_log.push_back(m_name + ":update"); }

  std::unique_ptr<core::Scene> m_pushOnEnter;

private:
  std::string m_name;
};

std::unique_ptr<core::Scene> Make(const char *name) {
  return std::make_unique<RecordScene>(name);
}

bool LogIs(const std::vector<std::string> &expected) { return g_log == expected; }

struct Fixture {
  graphics::GraphicsDevice graphics;
  resources::ResourceManager resources{graphics};
  ecs::World world;
  core::Input input;
  const core::FrameTime frameTime;
  game::systems::AudioSystem audio;
  core::SceneManager sceneManager;
  graphics::TextRenderer textRenderer;
  game::systems::PostProcessSystem postProcess;
  core::DisplaySettings displaySettings;
  core::GameContext context{resources, world, graphics, input, frameTime, audio,
                            sceneManager.Switch(), textRenderer, postProcess,
                            displaySettings};
};

void TestSingleRequestAppliedAtNextUpdate() {
  g_log.clear();
  Fixture f;
  f.context.sceneSwitch.ChangeScene(Make("A"));
  CHECK_TRUE(f.sceneManager.Current() == nullptr,
             "遷移の要求は次の Update の先頭までは適用されない");
  f.sceneManager.Update(f.context);
  CHECK_TRUE(LogIs({"A:enter", "A:update"}),
             "1件の要求は Update の先頭で適用され、同じ Update で新しいシーンが更新される");
  CHECK_TRUE(std::string(f.sceneManager.Current()->GetName()) == "A",
             "要求したシーンが現在のシーンになる");
}

void TestSameFrameRequestsApplyInOrder() {
  g_log.clear();
  Fixture f;
  f.context.sceneSwitch.ChangeScene(Make("A"));
  f.context.sceneSwitch.PushScene(Make("B"));
  f.context.sceneSwitch.PushScene(Make("C"));
  f.context.sceneSwitch.PopScene();
  f.sceneManager.Update(f.context);
  CHECK_TRUE(LogIs({"A:enter", "B:enter", "C:enter", "C:exit", "B:update"}),
             "同じフレームの複数の要求は後のもので消えず、積んだ順に適用される");
  CHECK_TRUE(std::string(f.sceneManager.Current()->GetName()) == "B",
             "Push を2回して Pop すると下の B が現在のシーンになる");
}

void TestRequestFromOnEnterIsKept() {
  g_log.clear();
  Fixture f;
  auto first = std::make_unique<RecordScene>("A");
  first->m_pushOnEnter = Make("B");
  f.context.sceneSwitch.ChangeScene(std::move(first));

  f.sceneManager.Update(f.context);
  CHECK_TRUE(LogIs({"A:enter", "A:update"}),
             "OnEnter の中の要求は、その Update では適用されない");

  f.sceneManager.Update(f.context);
  CHECK_TRUE(LogIs({"A:enter", "A:update", "B:enter", "B:update"}),
             "OnEnter の中の要求は消えず、次の Update の先頭で適用される");
}

void TestRequestFromOnExitIsKept() {
  g_log.clear();
  Fixture f;
  f.context.sceneSwitch.ChangeScene(Make("A"));
  f.sceneManager.Update(f.context);
  g_log.clear();

  // OnExit の中から次の要求を積むシーン
  class ExitRequestScene final : public core::Scene {
  public:
    const char *GetName() const override { return "X"; }
    void OnEnter(core::GameContext &) override { g_log.push_back("X:enter"); }
    void OnExit(core::GameContext &ctx) override {
      g_log.push_back("X:exit");
      ctx.sceneSwitch.ChangeScene(Make("Y"));
      Scene::OnExit(ctx);
    }
  };
  f.context.sceneSwitch.ChangeScene(std::make_unique<ExitRequestScene>());
  f.sceneManager.Update(f.context);
  f.context.sceneSwitch.PopScene();
  f.sceneManager.Update(f.context);
  f.sceneManager.Update(f.context);
  CHECK_TRUE(LogIs({"A:exit", "X:enter", "X:exit", "Y:enter", "Y:update"}),
             "OnExit の中の要求は消えず、次の Update の先頭で適用される");
}

void TestResetClearsStack() {
  g_log.clear();
  Fixture f;
  f.context.sceneSwitch.ChangeScene(Make("A"));
  f.context.sceneSwitch.PushScene(Make("B"));
  f.sceneManager.Update(f.context);
  g_log.clear();
  f.context.sceneSwitch.ResetToScene(Make("C"));
  f.sceneManager.Update(f.context);
  CHECK_TRUE(LogIs({"B:exit", "A:exit", "C:enter", "C:update"}),
             "ResetToScene は上のシーンから順に抜けて新しいシーンだけにする");
}

} // namespace

int main() {
  TestSingleRequestAppliedAtNextUpdate();
  TestSameFrameRequestsApplyInOrder();
  TestRequestFromOnEnterIsKept();
  TestRequestFromOnExitIsKept();
  TestResetClearsStack();
  std::cout << "All scene switch tests passed!\n";
  return 0;
}
