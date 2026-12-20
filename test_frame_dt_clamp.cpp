#include "src/core/GameContext.h"

#include <iostream>

namespace {

bool Check(bool condition, const char *message) {
  if (!condition) {
    std::cerr << message << '\n';
  }
  return condition;
}

} // namespace

int main() {
  using core::GameContext;
  bool ok = true;

  // 上限以下はそのまま通す
  ok &= Check(GameContext::ClampFrameDt(0.016f) == 0.016f,
              "dt below the limit must pass through");
  ok &= Check(GameContext::ClampFrameDt(GameContext::kMaxFrameDt) ==
                  GameContext::kMaxFrameDt,
              "dt at the limit must pass through");

  // 止まった直後の大きな dt は上限に丸める
  ok &= Check(GameContext::ClampFrameDt(0.5f) == GameContext::kMaxFrameDt,
              "long stall must be clamped to the limit");
  ok &= Check(GameContext::ClampFrameDt(30.0f) == GameContext::kMaxFrameDt,
              "very long stall must be clamped to the limit");

  if (!ok) {
    return 1;
  }
  std::cout << "All frame dt clamp tests passed!\n";
  return 0;
}
