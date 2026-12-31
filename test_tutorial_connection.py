"""Run with Python 3 and g++ on Linux. Exercise the real post-probe scene dispatch
without DirectX or a network. Replace scene construction with recording doubles.
"""
from pathlib import Path
import subprocess
import tempfile

scenes = Path(__file__).resolve().parent / "src/game/scenes"
update = (scenes / "WikiGolfSceneUpdate.cpp").read_text(encoding="utf-8-sig")
method = update.split("void WikiGolfScene::UpdateTutorialConnectionCheck(", 1)[1]
start = method.index("const bool connectionCompleted")
dispatch = method[start:method.index("\n}", start)]
support = (scenes / "TitleSceneSupport.h").read_text(encoding="utf-8-sig")
start = support.index("inline constexpr float kStartConnectionTimeoutSeconds")
constants = support[start:support.index(";", support.index("kConnectionFailedMessage", start)) + 1]

source = r"""
#include <atomic>
#include <iostream>
#include <memory>
#include <string>
#include <type_traits>
#define LOG_INFO(...)
#define LOG_WARN(...)
struct WikiGolfScene { bool tutorial; explicit WikiGolfScene(bool t) : tutorial(t) {} };
struct LoadingScene {
  bool tutorial = true;
  template<class Factory> explicit LoadingScene(Factory f) {
    if constexpr (std::is_same_v<decltype(f()), std::unique_ptr<WikiGolfScene>>)
      tutorial = f()->tutorial;
  }
};
struct TitleScene {
  std::wstring notice;
  explicit TitleScene(std::wstring s) : notice(s) {}
};
enum Route { Waiting, Menu, Gameplay, Unexpected };
struct Context {
  struct Switch {
    Route route = Waiting;
    void ChangeScene(std::unique_ptr<LoadingScene> s) {
      route = s->tutorial ? Unexpected : Gameplay;
    }
    void ChangeScene(std::unique_ptr<TitleScene> s);
  } sceneSwitch;
  bool reset = false;
};
namespace title_scene_detail {
""" + constants + r"""
void ResetStandardStartData(Context& c) { c.reset = true; }
}
void Context::Switch::ChangeScene(std::unique_ptr<TitleScene> s) {
  route = s->notice == title_scene_detail::kConnectionFailedMessage ? Menu : Unexpected;
}
struct Probe { std::atomic<bool> completed; std::string title; };
bool check(bool done, std::string title, float elapsed, Route expected) {
  Context ctx;
  auto m_tutorialConnectionState = std::make_shared<Probe>();
  m_tutorialConnectionState->completed = done;
  m_tutorialConnectionState->title = title;
  bool m_tutorialConnectionChecking = true;
  float m_tutorialConnectionElapsed = elapsed;
  [&]() {
""" + dispatch + r"""
  }();
  bool ok = ctx.sceneSwitch.route == expected && ctx.reset == (expected == Gameplay)
      && m_tutorialConnectionChecking == (expected == Waiting)
      && bool(m_tutorialConnectionState) == (expected == Waiting);
  std::cout << (ok ? "PASS " : "FAIL ") << done << " [" << title << "] " << elapsed << '\n';
  return ok;
}
int main() {
  constexpr auto limit = title_scene_detail::kStartConnectionTimeoutSeconds;
  bool ok = check(false, "", limit - 0.1f, Waiting);
  ok &= check(false, "", limit, Menu);
  ok &= check(true, "Error", 0.1f, Menu);
  ok &= check(true, "", 0.1f, Menu);
  ok &= check(true, "Golf", 0.1f, Gameplay);
  ok &= check(true, "Golf", limit, Gameplay);
  return !ok;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "test_connection"
    subprocess.run(["g++", "-std=c++20", "-x", "c++", "-", "-o", exe],
                   input=source, text=True, check=True)
    raise SystemExit(subprocess.run([exe]).returncode)
