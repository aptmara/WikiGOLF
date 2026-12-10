#include "src/game/scenes/title_cinematic/TitleCinematicMath.h"
#include <cmath>
#include <iostream>

namespace {

int failures = 0;

void Check(bool condition, const char *message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << '\n';
    ++failures;
  }
}

bool NearlyEqual(float a, float b, float tolerance = 0.001f) {
  return std::abs(a - b) <= tolerance;
}

float Length(const DirectX::XMFLOAT3 &v) {
  return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

} // namespace

int main() {
  using namespace game::scenes::title_cinematic;
  using DirectX::XMFLOAT3;

  {
    TimedSpline3D spline;
    spline.AddKey(0.0f, {0.0f, 1.0f, -10.0f});
    spline.AddKey(2.0f, {3.0f, 4.0f, 0.0f});
    spline.AddKey(5.0f, {-2.0f, 2.0f, 12.0f});

    const auto start = spline.Evaluate(0.0f);
    const auto mid = spline.Evaluate(2.0f);
    const auto end = spline.Evaluate(5.0f);
    Check(NearlyEqual(start.position.x, 0.0f) && NearlyEqual(start.position.z, -10.0f),
          "spline matches start key");
    Check(NearlyEqual(mid.position.x, 3.0f) && NearlyEqual(mid.position.y, 4.0f),
          "spline passes through middle key");
    Check(NearlyEqual(end.position.x, -2.0f) && NearlyEqual(end.position.z, 12.0f),
          "spline matches end key");
    Check(Length(mid.tangent) > 0.1f, "spline tangent is non-zero");

    const auto a = spline.Evaluate(2.999f);
    const auto b = spline.Evaluate(3.001f);
    Check(std::abs(a.position.x - b.position.x) < 0.05f &&
              std::abs(a.position.y - b.position.y) < 0.05f &&
              std::abs(a.position.z - b.position.z) < 0.05f,
          "spline is continuous across segments");
    const auto cameraLeft = spline.EvaluateSmooth(1.9999f);
    const auto cameraRight = spline.EvaluateSmooth(2.0001f);
    Check(NearlyEqual(cameraLeft.tangent.x, cameraRight.tangent.x, 0.002f) &&
              NearlyEqual(cameraLeft.tangent.y, cameraRight.tangent.y, 0.002f) &&
              NearlyEqual(cameraLeft.tangent.z, cameraRight.tangent.z, 0.002f),
          "camera velocity remains continuous across uneven key intervals");

    const auto cStart = spline.EvaluateCamera(0.0f);
    const auto cMid = spline.EvaluateCamera(2.0f);
    const auto cEnd = spline.EvaluateCamera(5.0f);
    Check(NearlyEqual(cStart.position.x, 0.0f) &&
              NearlyEqual(cMid.position.x, 3.0f) &&
              NearlyEqual(cEnd.position.z, 12.0f),
          "EvaluateCamera passes through start, middle, and end keys");
    const auto cLeft = spline.EvaluateCamera(1.9999f);
    const auto cRight = spline.EvaluateCamera(2.0001f);
    Check(NearlyEqual(cLeft.tangent.x, cRight.tangent.x, 0.002f) &&
              NearlyEqual(cLeft.tangent.y, cRight.tangent.y, 0.002f) &&
              NearlyEqual(cLeft.tangent.z, cRight.tangent.z, 0.002f),
          "EvaluateCamera velocity is continuous at interior knot");
    Check(NearlyEqual(cLeft.acceleration.x, cRight.acceleration.x, 0.01f) &&
              NearlyEqual(cLeft.acceleration.y, cRight.acceleration.y, 0.01f) &&
              NearlyEqual(cLeft.acceleration.z, cRight.acceleration.z, 0.01f) &&
              Length(cMid.acceleration) > 0.1f,
          "EvaluateCamera acceleration is C2 continuous and non-zero");
    Check(Length(cEnd.tangent) < 0.002f,
          "EvaluateCamera comes smoothly to rest at end key");
  }

  {
    const XMFLOAT3 posA{0.0f, 0.0f, 0.0f};
    const XMFLOAT3 posB{1.0f, 0.5f, 0.25f};
    const XMFLOAT3 velA{10.0f, 2.0f, -1.0f};
    const XMFLOAT3 velB{-3.0f, 1.0f, 2.0f};
    const float massA = 1.5f;
    const float massB = 0.75f;

    XMFLOAT3 outVelA{}, outVelB{};
    SolveMomentumCollision(posA, velA, massA, posB, velB, massB, 1.0f, outVelA, outVelB);

    const float pInX = massA * velA.x + massB * velB.x;
    const float pInY = massA * velA.y + massB * velB.y;
    const float pInZ = massA * velA.z + massB * velB.z;
    const float pOutX = massA * outVelA.x + massB * outVelB.x;
    const float pOutY = massA * outVelA.y + massB * outVelB.y;
    const float pOutZ = massA * outVelA.z + massB * outVelB.z;
    Check(NearlyEqual(pInX, pOutX) && NearlyEqual(pInY, pOutY) && NearlyEqual(pInZ, pOutZ),
          "elastic collision conserves total linear momentum");

    const float keIn = 0.5f * massA * (velA.x * velA.x + velA.y * velA.y + velA.z * velA.z) +
                       0.5f * massB * (velB.x * velB.x + velB.y * velB.y + velB.z * velB.z);
    const float keOut =
        0.5f * massA * (outVelA.x * outVelA.x + outVelA.y * outVelA.y + outVelA.z * outVelA.z) +
        0.5f * massB * (outVelB.x * outVelB.x + outVelB.y * outVelB.y + outVelB.z * outVelB.z);
    Check(NearlyEqual(keIn, keOut, 0.01f),
          "perfectly elastic collision conserves kinetic energy");

    XMFLOAT3 inelVelA{}, inelVelB{};
    SolveMomentumCollision(posA, velA, massA, posB, velB, massB, 0.4f, inelVelA, inelVelB);
    const float pInelX = massA * inelVelA.x + massB * inelVelB.x;
    const float pInelY = massA * inelVelA.y + massB * inelVelB.y;
    const float pInelZ = massA * inelVelA.z + massB * inelVelB.z;
    Check(NearlyEqual(pInX, pInelX) && NearlyEqual(pInY, pInelY) && NearlyEqual(pInZ, pInelZ),
          "inelastic collision still conserves momentum");
  }

  {
    const XMFLOAT3 incoming{12.0f, -6.0f, 18.0f};
    XMFLOAT3 nextVel{};
    float impactEnergy = 0.0f;
    SolveWaterSkipImpulse(incoming, 0.72f, 0.12f, nextVel, impactEnergy);
    Check(nextVel.y > 0.0f && NearlyEqual(nextVel.y, 6.0f * 0.72f),
          "water skip reflects downward velocity upward");
    Check(nextVel.x < incoming.x && nextVel.z < incoming.z,
          "water skip applies horizontal drag");
    Check(impactEnergy > 0.0f, "water skip yields positive impact energy");

    XMFLOAT3 risingNext{};
    float risingEnergy = 1.0f;
    SolveWaterSkipImpulse({5.0f, 3.0f, 5.0f}, 0.7f, 0.1f, risingNext, risingEnergy);
    Check(NearlyEqual(risingEnergy, 0.0f), "upward motion does not trigger skip energy");
  }

  {
    constexpr float kWidth = 4.0f;
    constexpr float kHeight = 5.0f;
    constexpr float kRadius = 1.71f;
    XMFLOAT3 pos{}, norm{};

    EvaluatePageToSphereMorph(0.5f, 0.5f, kWidth, kHeight, kRadius, 0.0f, 1.5f, pos, norm);
    Check(NearlyEqual(pos.x, 0.0f) && NearlyEqual(pos.y, 0.0f) && NearlyEqual(pos.z, 0.0f),
          "plane center stays at origin when morphAlpha=0");
    Check(NearlyEqual(norm.x, 0.0f) && NearlyEqual(norm.y, 0.0f) && NearlyEqual(norm.z, -1.0f),
          "plane normal faces -Z when morphAlpha=0");

    EvaluatePageToSphereMorph(0.0f, 0.0f, kWidth, kHeight, kRadius, 0.0f, 1.5f, pos, norm);
    Check(NearlyEqual(pos.x, -2.0f) && NearlyEqual(pos.y, 2.5f) && NearlyEqual(pos.z, 0.0f),
          "top-left corner matches plane dimensions");

    for (int iu = 0; iu <= 4; ++iu) {
      for (int iv = 0; iv <= 4; ++iv) {
        const float u = static_cast<float>(iu) * 0.25f;
        const float v = static_cast<float>(iv) * 0.25f;
        EvaluatePageToSphereMorph(u, v, kWidth, kHeight, kRadius, 1.0f, 1.5f, pos, norm);
        Check(NearlyEqual(Length(pos), kRadius, 0.01f),
              "sphere morph puts every vertex on target radius");
        Check(NearlyEqual(Length(norm), 1.0f, 0.01f),
              "sphere morph produces unit normals");
      }
    }

    EvaluatePageToSphereMorph(0.5f, 0.5f, kWidth, kHeight, kRadius, 1.0f, 1.5f, pos, norm);
    Check(NearlyEqual(pos.z, -kRadius) && NearlyEqual(norm.z, -1.0f),
          "sphere front center faces camera (-Z)");

    constexpr float kTwoPiThirds = 2.0943951f;
    XMFLOAT3 secPos{}, secNorm{};
    EvaluatePageToSphereSectorMorph(0.5f, 0.5f, kWidth, kHeight, kRadius, 1.0f,
                                    2.32f, 0.0f, 0.24f, secPos, secNorm);
    Check(NearlyEqual(secPos.z, -kRadius) && NearlyEqual(secNorm.z, -1.0f),
          "front sector center faces camera (-Z)");

    XMFLOAT3 leftPos{}, rightPos{};
    EvaluatePageToSphereSectorMorph(0.5f, 0.5f, kWidth, kHeight, kRadius, 1.0f,
                                    2.32f, -kTwoPiThirds, 0.24f, leftPos, secNorm);
    EvaluatePageToSphereSectorMorph(0.5f, 0.5f, kWidth, kHeight, kRadius, 1.0f,
                                    2.32f, kTwoPiThirds, 0.24f, rightPos, secNorm);
    Check(leftPos.x < -0.5f && rightPos.x > 0.5f && leftPos.z > 0.0f &&
              rightPos.z > 0.0f,
          "left and right 120-degree sectors cover back hemispheres");
    Check(NearlyEqual(Length(leftPos), kRadius, 0.01f) &&
              NearlyEqual(Length(rightPos), kRadius, 0.01f),
          "sector morph places centers on target radius");
  }

  {
    ClothWaveGrid2D cloth;
    cloth.Initialize(24, 32);
    cloth.ApplyImpactImpulse(0.5f, 0.5f, 5.0f, 0.16f);

    for (int i = 0; i < 6; ++i) {
      cloth.Step(1.0f / 60.0f, static_cast<float>(i) / 60.0f, 0.0f);
    }
    const float centerEarly = cloth.GetDisplacement(12, 16);
    const float ringEarly = cloth.GetDisplacement(16, 16);
    Check(centerEarly > 0.05f, "cloth center bulges forward after impact");

    float peakNeighbor = ringEarly;
    for (int i = 6; i < 18; ++i) {
      cloth.Step(1.0f / 60.0f, static_cast<float>(i) / 60.0f, 0.0f);
      peakNeighbor = std::max(peakNeighbor, cloth.GetDisplacement(16, 16));
    }
    Check(peakNeighbor > ringEarly, "cloth wave propagates to neighboring nodes");

    for (int i = 18; i < 140; ++i) {
      cloth.Step(1.0f / 60.0f, static_cast<float>(i) / 60.0f, 0.0f);
    }
    float maxAbsDisp = 0.0f;
    bool allFinite = true;
    for (int r = 0; r <= 32; ++r) {
      for (int c = 0; c <= 24; ++c) {
        const float d = cloth.GetDisplacement(c, r);
        allFinite = allFinite && std::isfinite(d);
        maxAbsDisp = std::max(maxAbsDisp, std::abs(d));
      }
    }
    Check(allFinite && maxAbsDisp <= 0.361f,
          "cloth simulation remains finite and within soft clamp bounds");
    Check(std::abs(cloth.GetDisplacement(12, 16)) < centerEarly,
          "cloth energy damps down over time without wind");
  }

  if (failures == 0) {
    std::cout << "title cinematic math: all tests passed\n";
  }
  return failures == 0 ? 0 : 1;
}
