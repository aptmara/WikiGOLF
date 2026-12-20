#include "src/core/FrameTime.h"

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
  using core::ClampFrameDt;
  using core::kMaxFrameDt;
  bool ok = true;

  // 上限以下はそのまま通す
  ok &= Check(ClampFrameDt(0.016f) == 0.016f,
              "dt below the limit must pass through");
  ok &= Check(ClampFrameDt(kMaxFrameDt) ==
                  kMaxFrameDt,
              "dt at the limit must pass through");

  // 止まった直後の大きな dt は上限に丸める
  ok &= Check(ClampFrameDt(0.5f) == kMaxFrameDt,
              "long stall must be clamped to the limit");
  ok &= Check(ClampFrameDt(30.0f) == kMaxFrameDt,
              "very long stall must be clamped to the limit");

  if (!ok) {
    return 1;
  }
  std::cout << "All frame dt clamp tests passed!\n";
  return 0;
}
