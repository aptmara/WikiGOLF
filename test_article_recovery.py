"""Linux/g++ regression for article fetch and course build failures, without DirectX or HTTP.
Run python3 test_article_recovery.py. Drive the actual controller switch cases
and the scene's response with failed futures and a recording scene switch.
"""
from pathlib import Path
import subprocess
import tempfile

game = Path(__file__).resolve().parent / "src/game"
controller = game / "controllers/ArticleTransitionController"


def extract(path, start, end):
    text = path.read_text(encoding="utf-8-sig")
    i = text.index(start)
    return text[i:text.index(end, i)]


result = extract(controller.with_suffix(".h"), "struct UpdateResult", "ArticleTransitionController();")
cases = extract(controller.with_suffix(".cpp"), "case Phase::Loading:", "case Phase::BuildComplete:")
response = extract(game / "scenes/WikiGolfSceneUpdate.cpp", "const auto transition = m_transitionController->Update(",
                   "if (transition.freeCursor)").split("build);", 1)[1]

loader = game / "scenes/WikiPageLoader.h"
step = game / "scenes/WikiPageLoaderBuildStep.cpp"
page_result = extract(loader, "struct PageLoadResult {", "};") + "};"
build_status = extract(loader, "bool DidBuildSucceed()", "\n")
finish = extract(step, "case BuildStep::Finish:", "default:")
texture_error = extract(step, "if (textureDone && m_textureState.failed)", "if (textureDone) {")

source = r"""
#include <atomic>
#include <cstdlib>
#include <future>
#include <iostream>
#include <memory>
#include <string>
#define LOG_ERROR(...)
#define LOG_INFO(...)
#define LOG_WARN(...)
namespace core { std::wstring ToWString(std::string s) {return {s.begin(),s.end()};} }
namespace components { struct UIText { std::wstring text; }; }
struct Data {
  bool hasData = true;
  std::string allLinks, articleText;
  bool restoringPreviousPage = false;
};
""" + page_result + r"""
struct Loader {
  Data failure;
  int requests = 0;
  PageLoadResult m_buildResult;
  """ + build_status + r"""
  bool step(bool failed, bool html) {
    enum class BuildStep { None, Finish, BeginTexture };
    auto m_buildStep = BuildStep::Finish;
    float m_buildProgress = 0;
    const bool textureDone = true;
    struct { bool failed; } m_textureState{failed};
    struct { std::string articleHtml, pageName; } m_buildData{html ? "html" : "", "A"};
    int value = 0;
    auto* state = &value;
    auto CaptureCourseIntroductionData = [](auto&, int) {};
    auto LogBuildStepTransition = [] {};
    """ + texture_error + r"""
    switch (m_buildStep) {
      """ + finish + r"""
      default: std::abort();
    }
  }
  float GetBuildProgress() const { return 0.25f; }
  Data FetchPageDataAsync(std::string, std::shared_ptr<std::atomic<float>>) {
    ++requests;
    return failure;
  }
};
struct TitleScene { std::wstring notice; explicit TitleScene(std::wstring s):notice(s){} };
struct Texts { template<class T> T* Get(int) {return nullptr;} };
struct Context {
  struct {
    int notices = 0;
    void ChangeScene(std::unique_ptr<TitleScene> scene) { notices += !scene->notice.empty(); }
  } sceneSwitch;
};
""" + result + r"""
bool tick(Context& ctx, UpdateResult transition) {
""" + response + r"""
  return false;
}
enum class Scenario { FetchFailed, Building, BuildFailed, Built };
int replay(Data failure, Scenario scenario = Scenario::FetchFailed) {
  Context ctx;
  Loader loader{failure};
  auto* m_pageLoader = &loader;
  constexpr float kSpeculativeCompleteProgress = 0.68f;
  std::shared_ptr<std::atomic<float>> m_loadProgress;
  auto m_loadTask = std::async(std::launch::async, [] {return Data{};});
  enum class Phase {Loading, ErrorWait, Building, BuildComplete, FadeOut};
  Phase m_phase = Phase::Loading;
  if (scenario != Scenario::FetchFailed) {
    m_loadTask.get();
    m_phase = Phase::Building;
  }
  bool m_loadCompleted=false, m_hasError=false, m_completeHoldStarted=false;
  float m_errorTimer=0, m_buildCompleteTimer=0, dt=1;
  std::string m_targetPage="B", m_previousPage="A";
  std::wstring m_errorMsg;
  std::chrono::steady_clock::time_point m_fetchStartedAt, m_buildStartedAt;
  int m_targetBall=0, m_targetCam=0, m_targetSky=0, m_minimap=0, m_textEntity=0;
  struct { Texts texts; } parts;
  struct {
    Scenario scenario;
    Loader& loader;
    void begin(Data,int,int,int,int) {std::abort();}
    bool step(std::chrono::milliseconds) {
      // HTML failure retries with plain text. Only a terminal failure exits.
      return loader.step(scenario != Scenario::Built, scenario == Scenario::Building);
    }
  } build{scenario, loader};
  auto update = [&]() -> UpdateResult {
    switch(m_phase) {
""" + cases + r"""
      default: std::abort();
    }
    return {};
  };
  for(int frame=0;frame<16;++frame) {
    if(m_loadTask.valid()) m_loadTask.wait();
    if(tick(ctx,update()) || scenario != Scenario::FetchFailed) break;
  }
  if(m_loadTask.valid()) m_loadTask.wait();
  std::cout << "scenario=" << int(scenario) << " fallback requests=" << loader.requests << " notices=" << ctx.sceneSwitch.notices << '\n';
  if (scenario == Scenario::Building)
    return ctx.sceneSwitch.notices || m_phase != Phase::Building;
  if (scenario == Scenario::Built)
    return ctx.sceneSwitch.notices || m_phase != Phase::BuildComplete;
  if (scenario == Scenario::BuildFailed)
    return ctx.sceneSwitch.notices != 1 || m_phase == Phase::BuildComplete;
  return loader.requests!=1 || ctx.sceneSwitch.notices!=1 || m_loadTask.valid();
}
int main() {
  int failures = 0;
  failures += replay({true, "", ""});
  failures += replay({true, "", "text"});
  failures += replay({true, "link", ""});
  failures += replay({false, "link", "text"});
  failures += replay({}, Scenario::Building);
  failures += replay({}, Scenario::BuildFailed);
  failures += replay({}, Scenario::Built);
  return failures;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "recovery"
    for flags in (["-O0"], ["-O2", "-DNDEBUG"]):
        subprocess.run(["g++", "-std=c++20", "-pthread", *flags, "-x", "c++", "-", "-o", exe],
                       input=source, text=True, check=True)
        subprocess.run([exe], timeout=10, check=True)
