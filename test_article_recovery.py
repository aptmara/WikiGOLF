"""Linux/g++ regression for repeated article fetch failure, without DirectX or HTTP.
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
cases = extract(controller.with_suffix(".cpp"), "case Phase::Loading:", "case Phase::Building:")
response = extract(game / "scenes/WikiGolfSceneUpdate.cpp", "const auto transition = m_transitionController->Update(",
                   "if (transition.freeCursor)").split("build);", 1)[1]

source = r"""
#include <atomic>
#include <cstdlib>
#include <future>
#include <iostream>
#include <memory>
#include <string>
#define LOG_INFO(...)
#define LOG_WARN(...)
namespace core { std::wstring ToWString(std::string s) {return {s.begin(),s.end()};} }
namespace components { struct UIText { std::wstring text; }; }
struct Data {
  bool hasData = true;
  std::string allLinks, articleText;
  bool restoringPreviousPage = false;
};
struct Loader {
  Data failure;
  int requests = 0;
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
int replay(Data failure) {
  Context ctx;
  Loader loader{failure};
  auto* m_pageLoader = &loader;
  std::shared_ptr<std::atomic<float>> m_loadProgress;
  auto m_loadTask = std::async(std::launch::async, [] {return Data{};});
  enum class Phase {Loading, ErrorWait, Building, FadeOut};
  Phase m_phase = Phase::Loading;
  bool m_loadCompleted=false, m_hasError=false, m_completeHoldStarted=false;
  float m_errorTimer=0, m_buildCompleteTimer=0, dt=1;
  std::string m_targetPage="B", m_previousPage="A";
  std::wstring m_errorMsg;
  std::chrono::steady_clock::time_point m_fetchStartedAt, m_buildStartedAt;
  int m_targetBall=0, m_targetCam=0, m_targetSky=0, m_minimap=0, m_textEntity=0;
  struct { Texts texts; } parts;
  struct { void begin(Data,int,int,int,int) {std::abort();} } build;
  auto update = [&]() -> UpdateResult {
    switch(m_phase) {
""" + cases + r"""
      default: std::abort();
    }
    return {};
  };
  for(int frame=0;frame<16;++frame) {
    if(m_loadTask.valid()) m_loadTask.wait();
    if(tick(ctx,update())) break;
  }
  if(m_loadTask.valid()) m_loadTask.wait();
  std::cout << "fallback requests=" << loader.requests << " notices=" << ctx.sceneSwitch.notices << '\n';
  return loader.requests!=1 || ctx.sceneSwitch.notices!=1 || m_loadTask.valid();
}
int main() {
  int failures = 0;
  failures += replay({true, "", ""});
  failures += replay({true, "", "text"});
  failures += replay({true, "link", ""});
  failures += replay({false, "link", "text"});
  return failures;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "recovery"
    for flags in (["-O0"], ["-O2", "-DNDEBUG"]):
        subprocess.run(["g++", "-std=c++20", "-pthread", *flags, "-x", "c++", "-", "-o", exe],
                       input=source, text=True, check=True)
        subprocess.run([exe], timeout=10, check=True)
