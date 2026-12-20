#include "src/core/Input.h"
#include "src/game/components/PhysicsComponents.h"
#include "src/game/components/Transform.h"
#include "src/game/components/WikiComponents.h"
#include "src/game/controllers/ShotController.h"
#include "src/game/controllers/ShotFeedbackRules.h"
#include "src/game/utils/ShotGaugeRules.h"
#include "src/game/utils/SoundCues.h"
#include "src/game/utils/UIConstants.h"
#include <cmath>
#include <cstdlib>
#include <iostream>

#define CHECK_TRUE(condition, message)                                         \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::cerr << "[FAIL] " << message << "\n";                             \
      std::exit(1);                                                            \
    }                                                                          \
    std::cout << "[PASS] " << message << "\n";                               \
  } while (0)

#define CHECK_CLOSE(actual, expected, message)                                 \
  CHECK_TRUE(std::fabs((actual) - (expected)) <= 1e-4f, message)

namespace {

using namespace game::controllers;
using game::components::GolfGameState;
using game::components::RigidBody;
using game::components::ShotJudgement;
using game::components::ShotState;
using game::components::Transform;
using Phase = ShotState::Phase;

// 1 フレーム分のマウス入力を作る。フレームの頭で Update が押下フラグを消す。
struct Frame {
  core::Input input;
  Frame() { input.Initialize(); }
  void Next() { input.Update(); }
  void Move(int x, int y) {
    input.ProcessMessage(WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
  }
  void LDown() { input.ProcessMessage(WM_LBUTTONDOWN, 0, 0); }
  void LUp() { input.ProcessMessage(WM_LBUTTONUP, 0, 0); }
  void RDown() { input.ProcessMessage(WM_RBUTTONDOWN, 0, 0); }
};

const DirectX::XMFLOAT3 kBall{1.0f, 2.0f, 3.0f};

ShotInputResult Step(ShotController &c, Frame &f, bool canAim, GolfGameState &s,
                     ShotState &shot, float dt = 0.016f) {
  return c.ProcessShot(dt, canAim, f.input, s, shot, kBall);
}

// 動かさずにクリックして離し、パワーの段階へ入れる
void StartCharge(ShotController &c, Frame &f, GolfGameState &s, ShotState &shot) {
  f.Next();
  f.Move(100, 100);
  f.LDown();
  Step(c, f, true, s, shot);
  f.Next();
  f.LUp();
  Step(c, f, true, s, shot);
}

void TestChargeStart() {
  {
    ShotController c; Frame f; GolfGameState s; ShotState shot;
    f.Next(); f.Move(100, 100); f.LDown();
    auto r = Step(c, f, true, s, shot);
    CHECK_TRUE(!r.chargeStarted && shot.phase == Phase::Idle,
               "押しただけではチャージは始まらない");
    f.Next(); f.LUp();
    r = Step(c, f, true, s, shot);
    CHECK_TRUE(r.chargeStarted && shot.phase == Phase::PowerCharging,
               "動かさずに離すとパワーの段階に入る");
    CHECK_CLOSE(shot.powerGaugePos, 0.0f, "チャージ開始時のゲージは 0");
  }
  {
    ShotController c; Frame f; GolfGameState s; ShotState shot;
    f.Next(); f.Move(100, 100); f.LDown();
    Step(c, f, true, s, shot);
    f.Next(); f.Move(106, 100); f.LUp();
    auto r = Step(c, f, true, s, shot);
    CHECK_TRUE(r.chargeStarted && shot.phase == Phase::PowerCharging,
               "しきい値ちょうど(6px)の移動はクリック扱い");
  }
  {
    ShotController c; Frame f; GolfGameState s; ShotState shot;
    f.Next(); f.Move(100, 100); f.LDown();
    Step(c, f, true, s, shot);
    f.Next(); f.Move(107, 100); f.LUp();
    auto r = Step(c, f, true, s, shot);
    CHECK_TRUE(!r.chargeStarted && shot.phase == Phase::Idle,
               "しきい値を超えて動かして離すと入らない");
  }
  {
    ShotController c; Frame f; GolfGameState s; ShotState shot;
    f.Next(); f.Move(100, 100); f.LDown();
    Step(c, f, false, s, shot);
    f.Next(); f.LUp();
    auto r = Step(c, f, false, s, shot);
    CHECK_TRUE(!r.chargeStarted && !r.powerDecided && !r.cancelled && !r.shotFired &&
                   shot.phase == Phase::Idle && !shot.aimClickTracking,
               "canAim が false なら何も起きない");
  }
}

void TestPowerAndCancel() {
  {
    ShotController c; Frame f; GolfGameState s; ShotState shot;
    StartCharge(c, f, s, shot);
    f.Next();
    auto r = Step(c, f, true, s, shot, 0.25f);
    CHECK_TRUE(!r.powerDecided && shot.powerGaugePos > 0.0f, "パワーゲージが進む");
    const float pos = shot.powerGaugePos;
    f.Next(); f.LDown();
    r = Step(c, f, true, s, shot);
    CHECK_TRUE(r.powerDecided && shot.phase == Phase::ImpactTiming,
               "左クリックでパワーが決まりインパクトの段階へ進む");
    CHECK_CLOSE(shot.confirmedPower, pos, "確定パワーはゲージ位置");
    CHECK_CLOSE(shot.impactPerfectCenter,
                game::utils::ResolveImpactPerfectCenter(pos),
                "パーフェクト中心は確定パワーに連動");
  }
  {
    ShotController c; Frame f; GolfGameState s; ShotState shot;
    StartCharge(c, f, s, shot);
    f.Next(); f.RDown();
    auto r = Step(c, f, true, s, shot);
    CHECK_TRUE(r.cancelled && shot.phase == Phase::Idle, "パワー中の右クリックで取り消す");
  }
}

void TestImpact() {
  {
    ShotController c; Frame f; GolfGameState s; ShotState shot;
    StartCharge(c, f, s, shot);
    f.Next(); f.LDown(); Step(c, f, true, s, shot);
    f.Next();
    Step(c, f, true, s, shot, 0.2f);
    CHECK_TRUE(shot.impactGaugePos > 0.0f, "インパクトゲージが進む");
    f.Next(); f.LDown();
    auto r = Step(c, f, true, s, shot);
    CHECK_TRUE(r.shotFired && shot.swingCommitted, "インパクトで左クリックすると打つ");
    CHECK_TRUE(shot.judgement != ShotJudgement::None, "判定が入る");
    CHECK_TRUE(shot.judgement == game::utils::EvaluateImpactJudgement(
                                     shot.confirmedImpact, shot.impactPerfectCenter),
               "判定は判定関数の結果");
    CHECK_CLOSE(s.lastShotPosition.x, kBall.x, "lastShotPosition.x");
    CHECK_CLOSE(s.lastShotPosition.y, kBall.y, "lastShotPosition.y");
    CHECK_CLOSE(s.lastShotPosition.z, kBall.z, "lastShotPosition.z");
    f.Next(); f.LDown();
    r = Step(c, f, true, s, shot);
    CHECK_TRUE(!r.shotFired, "スイング中は入力を受け付けない");
  }
  {
    ShotController c; Frame f; GolfGameState s; ShotState shot;
    StartCharge(c, f, s, shot);
    f.Next(); f.LDown(); Step(c, f, true, s, shot);
    f.Next(); f.RDown();
    auto r = Step(c, f, true, s, shot);
    CHECK_TRUE(r.cancelled && shot.phase == Phase::Idle,
               "インパクト中の右クリックで取り消す");
  }
}

ClubController::Club MakeClub() {
  ClubController::Club club;
  club.launchAngle = 30.0f;
  club.baseCarryDistance = 100.0f;
  club.carryTable.speeds = {0.0f, 20.0f, 40.0f};
  club.carryTable.distances = {0.0f, 50.0f, 150.0f};
  return club;
}

void TestExecuteShot() {
  GolfGameState s;
  ShotState shot;
  shot.confirmedPower = 0.5f;
  shot.judgement = ShotJudgement::Special;
  shot.impactPerfectCenter = 0.5f;
  shot.confirmedImpact = 0.5f;
  RigidBody body;
  body.velocity = {9, 9, 9};
  Transform tf;
  tf.position = {4.0f, 5.0f, 6.0f};
  const auto club = MakeClub();

  const auto struck = ShotController::ExecuteShot(s, shot, &body, &tf, {0, 0, 1}, club);
  // 目標 100 * 0.5 * 1.0 = 50 → 初速 20
  CHECK_CLOSE(struck.speed, 20.0f, "初速は目標飛距離の逆引き");
  CHECK_TRUE(s.shotCount == 1 && s.totalShotCount == 1, "打数が増える");
  CHECK_TRUE(shot.phase == Phase::Executing, "段階が実行中になる");
  CHECK_CLOSE(s.currentBallSpeed, 20.0f, "currentBallSpeed");
  CHECK_TRUE(!s.isBallGrounded, "接地が外れる");
  const float rad = DirectX::XMConvertToRadians(30.0f);
  CHECK_CLOSE(body.velocity.y, 20.0f * std::sin(rad), "垂直成分");
  CHECK_CLOSE(body.velocity.z, 20.0f * std::cos(rad), "水平成分");
  CHECK_CLOSE(body.velocity.x, 0.0f, "横ぶれなし");
  CHECK_TRUE(struck.hasPosition, "位置あり");
  CHECK_CLOSE(struck.position.x, 4.0f, "打った位置 x");
  CHECK_CLOSE(struck.position.z, 6.0f, "打った位置 z");
  CHECK_CLOSE(struck.direction.z, 1.0f, "向き z");

  GolfGameState s2;
  ShotState shot2 = shot;
  shot2.phase = Phase::ImpactTiming;
  const auto struck2 = ShotController::ExecuteShot(s2, shot2, nullptr, nullptr, {0, 0, 1}, club);
  CHECK_TRUE(!struck2.hasPosition && s2.shotCount == 1, "球が無くても打数は増え、位置なしを返す");
}

void TestRules() {
  using game::sound_volume::kShotHardHit;
  using game::sound_volume::kShotNormalHit;
  using game::sound_volume::kShotSoftHit;
  struct Row { float speed; const char *name; float volume; };
  const Row rows[] = {
      {0.0f, "se_shot_soft.mp3", kShotSoftHit},
      {14.99f, "se_shot_soft.mp3", kShotSoftHit},
      {15.0f, "se_shot.mp3", kShotNormalHit},
      {27.0f, "se_shot.mp3", kShotNormalHit},
      {40.0f, "se_shot.mp3", kShotNormalHit},
      {40.01f, "se_shot_hard.mp3", kShotHardHit},
      {60.0f, "se_shot_hard.mp3", kShotHardHit},
  };
  for (const Row &r : rows) {
    const auto sound = DecideStrikeSound(r.speed);
    CHECK_TRUE(sound.name == r.name && sound.volume == r.volume,
               "初速 " << r.speed << " の打撃音");
  }

  struct ColorRow { ShotJudgement j; DirectX::XMFLOAT4 color; };
  const ColorRow colors[] = {
      {ShotJudgement::Special, game::ui::kColorSpecial},
      {ShotJudgement::Great, game::ui::kColorJudgeGreat},
      {ShotJudgement::Nice, game::ui::kColorAccent},
      {ShotJudgement::Miss, game::ui::kColorError},
      {ShotJudgement::None, game::ui::kColorError},
  };
  for (const ColorRow &r : colors) {
    const auto c = JudgeColor(r.j);
    CHECK_TRUE(c.x == r.color.x && c.y == r.color.y && c.z == r.color.z && c.w == r.color.w,
               "判定 " << static_cast<int>(r.j) << " の色");
  }
}

} // namespace

int main() {
  TestChargeStart();
  TestPowerAndCancel();
  TestImpact();
  TestExecuteShot();
  TestRules();
  std::cout << "All shot controller tests passed\n";
  return 0;
}
