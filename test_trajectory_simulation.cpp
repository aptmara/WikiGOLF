#include "src/game/utils/TrajectorySimulation.h"
#include <cmath>
#include <iostream>

// 本番の物理と予測線が共有する定数。値を変えるときは両者の挙動が変わるので、
// 意図した変更かどうかをここで気づけるようにしておく。
static_assert(game::physics::kGravity == 9.8f, "gravity");
static_assert(game::physics::kAirDragCoefficient == 0.000876f, "drag K");
static_assert(game::physics::kWindForceScale == 0.1f, "wind scale");
static_assert(game::physics::kMinBodyMass == 0.001f, "min mass");
static_assert(game::physics::kRestSpeed == 0.008f &&
                  game::physics::kRestFlatness == 0.98f,
              "rest thresholds");
static_assert(game::physics::kSettleSpeed == 0.03f &&
                  game::physics::kSettleFlatness == 0.90f &&
                  game::physics::kCreepStopSpeed == 0.02f,
              "settle thresholds");


// このテストは terrainSystem=nullptr(平坦地面)の経路しか通らないが、
// WikiTerrainSystem::GetHeight の呼び出し自体はコンパイル時に生成されるため
// リンクが必要になる。WikiTerrainSystem.cppは重いグラフィック/リソース依存
// を引きずるため、テスト用にこの1関数だけスタブ実装を提供する。
namespace game::systems {
float WikiTerrainSystem::GetHeight(float, float) const { return 0.0f; }
} // namespace game::systems

#define CHECK(condition, message)                                            \
  do {                                                                       \
    if (!(condition)) {                                                     \
      std::cerr << "[FAIL] " << message << "\n";                           \
      std::exit(1);                                                        \
    } else {                                                                \
      std::cout << "[PASS] " << message << "\n";                           \
    }                                                                       \
  } while (0)

#define CHECK_CLOSE(actual, expected, eps, message)                          \
  CHECK(std::fabs((actual) - (expected)) <= (eps), message)

int main() {
  using namespace game::physics;
  using game::utils::LookupSpeedForDistance;

  const DirectX::XMFLOAT3 dir = {0.0f, 0.0f, 1.0f};
  const DirectX::XMFLOAT3 startPos = {0.0f, 0.0f, 0.0f};

  FlatGroundParams flat;
  flat.enabled = true;
  flat.groundY = 0.0f;
  flat.material = game::components::TerrainMaterial::Fairway;
  WindParams noWind;
  BallPhysicsParams ballParams;

  // 1) 初速0なら飛距離もほぼ0
  {
    auto result = SimulateCarryDistance(0.0f, 12.0f, dir, startPos, nullptr,
                                        flat, ballParams, noWind);
    CHECK(result.horizontalDistance < 0.05f,
          "Zero initial speed yields near-zero carry distance");
  }

  // 2) 初速が大きいほど飛距離も大きい(単調性)
  {
    auto low = SimulateCarryDistance(20.0f, 12.0f, dir, startPos, nullptr,
                                     flat, ballParams, noWind);
    auto high = SimulateCarryDistance(40.0f, 12.0f, dir, startPos, nullptr,
                                      flat, ballParams, noWind);
    CHECK(high.horizontalDistance > low.horizontalDistance,
          "Higher initial speed yields greater carry distance");
  }

  // 3) キャリー距離テーブルの往復精度: 目標飛距離->初速->飛距離が目標に近い
  {
    const float maxSpeed = 130.0f;
    const float launchAngle = 12.0f;
    auto table = BuildCarryDistanceTable(maxSpeed, launchAngle, ballParams);

    CHECK(table.speeds.size() == table.distances.size(),
          "Carry distance table has matching speed/distance sample counts");
    CHECK(table.distances.back() > 0.0f,
          "Full-power sample yields a positive base carry distance");

    const float targetDistance = table.distances.back() * 0.5f;
    const float solvedSpeed = LookupSpeedForDistance(table, targetDistance);
    auto verify = SimulateCarryDistance(solvedSpeed, launchAngle, dir,
                                        startPos, nullptr, flat, ballParams,
                                        noWind);

    // テーブルは12分割の線形補間のため、往復誤差は基準飛距離の5%以内に収まる。
    const float tolerance = table.distances.back() * 0.05f;
    CHECK_CLOSE(verify.horizontalDistance, targetDistance, tolerance,
                "Distance->speed->distance round trip stays within tolerance");
  }

  // 4) 目標飛距離0以下では初速0を返す
  {
    game::utils::CarryDistanceTable table;
    table.speeds = {0.0f, 50.0f, 100.0f};
    table.distances = {0.0f, 100.0f, 200.0f};
    CHECK(LookupSpeedForDistance(table, 0.0f) == 0.0f,
          "Zero target distance resolves to zero speed");
    CHECK(LookupSpeedForDistance(table, -10.0f) == 0.0f,
          "Negative target distance clamps to zero speed");
  }

  // 5) テーブル範囲を超える目標飛距離は最大速度にクランプされる
  {
    game::utils::CarryDistanceTable table;
    table.speeds = {0.0f, 50.0f, 100.0f};
    table.distances = {0.0f, 100.0f, 200.0f};
    CHECK(LookupSpeedForDistance(table, 500.0f) == 100.0f,
          "Out-of-range target distance clamps to the table's max speed");
  }

  std::cout << "All trajectory simulation tests passed.\n";

  // 参考: 実際のクラブ設定での基準飛距離を出力(ClubController.cppの値と同じ)
  struct ClubSpec { const char* name; float maxPower; float angle; float frictionScale; };
  ClubSpec clubs[] = {
      {"Driver", 119.0f, 10.5f, 1.0f}, {"Wood", 79.0f, 18.0f, 1.0f},
      {"Iron", 55.0f, 31.0f, 1.0f},      {"PW", 28.0f, 45.0f, 1.0f},
      {"SW", 21.0f, 56.0f, 1.0f},      {"Putter", 10.0f, 0.0f, 1.0f},
  };
  std::cout << "\n[Reference] baseCarryDistance per club:\n";
  for (const auto& c : clubs) {
    BallPhysicsParams p;
    p.rollingFrictionScale = c.frictionScale;
    auto t = BuildCarryDistanceTable(c.maxPower, c.angle, p);
    std::cout << "  " << c.name << ": " << t.distances.back() << "\n";
  }

  return 0;
}
