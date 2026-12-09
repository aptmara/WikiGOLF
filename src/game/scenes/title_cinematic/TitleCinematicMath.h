#pragma once
/**
 * @file TitleCinematicMath.h
 * @brief タイトルシネマティック演出用の曲線・衝突・モーフィング演算
 */

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace game::scenes::title_cinematic {

/** @brief 3Dパラメトリック曲線のサンプル結果 */
struct SplineSample {
  DirectX::XMFLOAT3 position{0.0f, 0.0f, 0.0f};     /**< 位置 */
  DirectX::XMFLOAT3 tangent{0.0f, 0.0f, 1.0f};      /**< 1階微分（速度ベクトル） */
  DirectX::XMFLOAT3 acceleration{0.0f, 0.0f, 0.0f}; /**< 2階微分（加速度ベクトル） */
};

/** @brief 時刻付き3D制御点 */
struct TimedControlPoint {
  float time = 0.0f;
  DirectX::XMFLOAT3 position{0.0f, 0.0f, 0.0f};
};

/**
 * @brief Uniform Catmull-Rom スプラインの位置・1階微分・2階微分を評価します。
 * @param p0 制御点0
 * @param p1 開始点
 * @param p2 終了点
 * @param p3 制御点3
 * @param t 区間パラメータ [0, 1]
 */
inline SplineSample EvaluateCatmullRom(const DirectX::XMFLOAT3 &p0,
                                       const DirectX::XMFLOAT3 &p1,
                                       const DirectX::XMFLOAT3 &p2,
                                       const DirectX::XMFLOAT3 &p3, float t) {
  using namespace DirectX;
  const float u = std::clamp(t, 0.0f, 1.0f);
  const float u2 = u * u;
  const float u3 = u2 * u;

  const XMVECTOR v0 = XMLoadFloat3(&p0);
  const XMVECTOR v1 = XMLoadFloat3(&p1);
  const XMVECTOR v2 = XMLoadFloat3(&p2);
  const XMVECTOR v3 = XMLoadFloat3(&p3);

  const XMVECTOR a = XMVectorScale(v1, 2.0f);
  const XMVECTOR b = XMVectorSubtract(v2, v0);
  const XMVECTOR c = XMVectorAdd(
      XMVectorSubtract(XMVectorScale(v0, 2.0f), XMVectorScale(v1, 5.0f)),
      XMVectorSubtract(XMVectorScale(v2, 4.0f), v3));
  const XMVECTOR d = XMVectorAdd(
      XMVectorSubtract(XMVectorNegate(v0), XMVectorScale(v2, 3.0f)),
      XMVectorAdd(XMVectorScale(v1, 3.0f), v3));

  const XMVECTOR pos = XMVectorScale(
      XMVectorAdd(a, XMVectorAdd(XMVectorScale(b, u),
                                 XMVectorAdd(XMVectorScale(c, u2),
                                             XMVectorScale(d, u3)))),
      0.5f);
  const XMVECTOR vel = XMVectorScale(
      XMVectorAdd(b, XMVectorAdd(XMVectorScale(c, 2.0f * u),
                                 XMVectorScale(d, 3.0f * u2))),
      0.5f);
  const XMVECTOR acc = XMVectorScale(
      XMVectorAdd(XMVectorScale(c, 2.0f), XMVectorScale(d, 6.0f * u)), 0.5f);

  SplineSample result;
  XMStoreFloat3(&result.position, pos);
  XMStoreFloat3(&result.tangent, vel);
  XMStoreFloat3(&result.acceleration, acc);
  return result;
}

/** @brief 時刻付き制御点列を補間する3Dスプライン */
class TimedSpline3D {
public:
  /** @brief 制御点を追加します（時刻昇順を想定）。 */
  void AddKey(float time, const DirectX::XMFLOAT3 &position) {
    m_keys.push_back({time, position});
  }

  /** @brief 全制御点を消去します。 */
  void Clear() { m_keys.clear(); }

  /** @brief 登録済み制御点数を返します。 */
  size_t Size() const { return m_keys.size(); }

  /**
   * @brief 指定時刻の位置・速度・加速度を評価します。
   * @param time 評価時刻（秒）
   */
  SplineSample Evaluate(float time) const {
    if (m_keys.empty()) {
      return {};
    }
    if (m_keys.size() == 1) {
      SplineSample sample;
      sample.position = m_keys[0].position;
      return sample;
    }
    if (time <= m_keys.front().time) {
      const float dt = std::max(m_keys[1].time - m_keys[0].time, 1.0e-4f);
      SplineSample sample = EvaluateCatmullRom(
          ExtrapolatedPrev(0), m_keys[0].position, m_keys[1].position,
          m_keys.size() > 2 ? m_keys[2].position : ExtrapolatedNext(1), 0.0f);
      sample.position = m_keys.front().position;
      sample.tangent.x /= dt;
      sample.tangent.y /= dt;
      sample.tangent.z /= dt;
      sample.acceleration.x /= (dt * dt);
      sample.acceleration.y /= (dt * dt);
      sample.acceleration.z /= (dt * dt);
      return sample;
    }
    if (time >= m_keys.back().time) {
      const size_t last = m_keys.size() - 1;
      const float dt = std::max(m_keys[last].time - m_keys[last - 1].time, 1.0e-4f);
      SplineSample sample = EvaluateCatmullRom(
          last >= 2 ? m_keys[last - 2].position : ExtrapolatedPrev(last - 1),
          m_keys[last - 1].position, m_keys[last].position,
          ExtrapolatedNext(last), 1.0f);
      sample.position = m_keys.back().position;
      sample.tangent.x /= dt;
      sample.tangent.y /= dt;
      sample.tangent.z /= dt;
      sample.acceleration.x /= (dt * dt);
      sample.acceleration.y /= (dt * dt);
      sample.acceleration.z /= (dt * dt);
      return sample;
    }

    size_t seg = 0;
    while (seg + 1 < m_keys.size() && time > m_keys[seg + 1].time) {
      ++seg;
    }
    const float dt = std::max(m_keys[seg + 1].time - m_keys[seg].time, 1.0e-4f);
    const float u = std::clamp((time - m_keys[seg].time) / dt, 0.0f, 1.0f);
    const DirectX::XMFLOAT3 p0 =
        seg > 0 ? m_keys[seg - 1].position : ExtrapolatedPrev(0);
    const DirectX::XMFLOAT3 p3 = (seg + 2 < m_keys.size())
                                     ? m_keys[seg + 2].position
                                     : ExtrapolatedNext(seg + 1);
    SplineSample sample =
        EvaluateCatmullRom(p0, m_keys[seg].position, m_keys[seg + 1].position, p3, u);
    sample.tangent.x /= dt;
    sample.tangent.y /= dt;
    sample.tangent.z /= dt;
    sample.acceleration.x /= (dt * dt);
    sample.acceleration.y /= (dt * dt);
    sample.acceleration.z /= (dt * dt);
    return sample;
  }

private:
  DirectX::XMFLOAT3 ExtrapolatedPrev(size_t index) const {
    const auto &a = m_keys[index].position;
    const auto &b = m_keys[index + 1].position;
    return {2.0f * a.x - b.x, 2.0f * a.y - b.y, 2.0f * a.z - b.z};
  }

  DirectX::XMFLOAT3 ExtrapolatedNext(size_t index) const {
    const auto &a = m_keys[index - 1].position;
    const auto &b = m_keys[index].position;
    return {2.0f * b.x - a.x, 2.0f * b.y - a.y, 2.0f * b.z - a.z};
  }

  std::vector<TimedControlPoint> m_keys;
};

/**
 * @brief 運動量保存則と反発係数に基づく2体弾性衝突後の速度を計算します。
 * @param posA 物体Aの位置
 * @param velA 物体Aの速度
 * @param massA 物体Aの質量
 * @param posB 物体Bの位置
 * @param velB 物体Bの速度
 * @param massB 物体Bの質量
 * @param restitution 反発係数 [0, 1]
 * @param outVelA 衝突後の物体Aの速度
 * @param outVelB 衝突後の物体Bの速度
 */
inline void SolveMomentumCollision(const DirectX::XMFLOAT3 &posA,
                                   const DirectX::XMFLOAT3 &velA, float massA,
                                   const DirectX::XMFLOAT3 &posB,
                                   const DirectX::XMFLOAT3 &velB, float massB,
                                   float restitution,
                                   DirectX::XMFLOAT3 &outVelA,
                                   DirectX::XMFLOAT3 &outVelB) {
  using namespace DirectX;
  outVelA = velA;
  outVelB = velB;
  if (massA <= 0.0f || massB <= 0.0f) {
    return;
  }

  XMVECTOR n = XMVectorSubtract(XMLoadFloat3(&posB), XMLoadFloat3(&posA));
  if (XMVectorGetX(XMVector3LengthSq(n)) < 1.0e-8f) {
    n = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
  } else {
    n = XMVector3Normalize(n);
  }

  const XMVECTOR va = XMLoadFloat3(&velA);
  const XMVECTOR vb = XMLoadFloat3(&velB);
  const float approachSpeed = XMVectorGetX(XMVector3Dot(XMVectorSubtract(va, vb), n));
  if (approachSpeed <= 0.0f) {
    return;
  }

  const float e = std::clamp(restitution, 0.0f, 1.0f);
  const float invMassSum = (1.0f / massA) + (1.0f / massB);
  const float impulse = ((1.0f + e) * approachSpeed) / invMassSum;
  const XMVECTOR j = XMVectorScale(n, impulse);

  XMStoreFloat3(&outVelA, XMVectorSubtract(va, XMVectorScale(j, 1.0f / massA)));
  XMStoreFloat3(&outVelB, XMVectorAdd(vb, XMVectorScale(j, 1.0f / massB)));
}

/**
 * @brief 水面スキップ時の反射速度と水面衝撃エネルギーを算出します。
 * @param velocity 入射速度
 * @param restitution 垂直方向の跳ね返り係数 [0, 1]
 * @param horizontalDrag 水平方向の減衰率 [0, 1]
 * @param outNextVelocity スキップ後の速度
 * @param outImpactEnergy 水面衝撃エネルギー（スプラッシュ強度算出用）
 */
inline void SolveWaterSkipImpulse(const DirectX::XMFLOAT3 &velocity,
                                  float restitution, float horizontalDrag,
                                  DirectX::XMFLOAT3 &outNextVelocity,
                                  float &outImpactEnergy) {
  const float e = std::clamp(restitution, 0.0f, 1.0f);
  const float drag = std::clamp(horizontalDrag, 0.0f, 1.0f);
  outNextVelocity.x = velocity.x * (1.0f - drag);
  outNextVelocity.z = velocity.z * (1.0f - drag);
  if (velocity.y < 0.0f) {
    outNextVelocity.y = -velocity.y * e;
    const float vyLoss = 0.5f * velocity.y * velocity.y * (1.0f - e * e);
    const float hSpeedSq = velocity.x * velocity.x + velocity.z * velocity.z;
    const float hScale = 1.0f - drag;
    const float hLoss = 0.5f * hSpeedSq * (1.0f - hScale * hScale);
    outImpactEnergy = std::max(0.0f, vyLoss + hLoss);
  } else {
    outNextVelocity.y = velocity.y;
    outImpactEnergy = 0.0f;
  }
}

namespace detail {

inline DirectX::XMFLOAT3 EvaluateMorphPoint(float u, float v, float width,
                                            float height, float radius,
                                            float morphAlpha, float swirlTurns,
                                            float sectorSpanRad = 6.28318530718f,
                                            float centerThetaRad = 0.0f,
                                            float latScale = 1.0f) {
  constexpr float kPi = 3.14159265358979323846f;
  const float a = std::clamp(morphAlpha, 0.0f, 1.0f);
  const float s = a * a * (3.0f - 2.0f * a);

  const float x0 = (u - 0.5f) * width;
  const float y0 = (0.5f - v) * height;
  const float z0 = 0.0f;

  const float swirl = swirlTurns * 2.0f * kPi * std::sin(a * kPi) *
                      (0.5f + 0.5f * std::sin(v * kPi));
  const float theta = centerThetaRad + (u - 0.5f) * sectorSpanRad + swirl;
  const float phi = (0.5f - v) * (latScale * kPi);
  const float cosPhi = std::cos(phi);
  const float x1 = radius * cosPhi * std::sin(theta);
  const float y1 = radius * std::sin(phi);
  const float z1 = -radius * cosPhi * std::cos(theta);

  return {x0 + (x1 - x0) * s, y0 + (y1 - y0) * s, z0 + (z1 - z0) * s};
}

inline void EvaluateMorphWithNormal(float u, float v, float width, float height,
                                    float radius, float morphAlpha,
                                    float swirlTurns, float sectorSpanRad,
                                    float centerThetaRad, float latScale,
                                    DirectX::XMFLOAT3 &outPos,
                                    DirectX::XMFLOAT3 &outNormal) {
  using namespace DirectX;
  outPos = EvaluateMorphPoint(u, v, width, height, radius, morphAlpha,
                              swirlTurns, sectorSpanRad, centerThetaRad,
                              latScale);

  constexpr float kEps = 1.0e-3f;
  const float u0 = std::max(0.0f, u - kEps);
  const float u1 = std::min(1.0f, u + kEps);
  const float v0 = std::max(0.0f, v - kEps);
  const float v1 = std::min(1.0f, v + kEps);

  const XMFLOAT3 pu0 = EvaluateMorphPoint(u0, v, width, height, radius,
                                          morphAlpha, swirlTurns, sectorSpanRad,
                                          centerThetaRad, latScale);
  const XMFLOAT3 pu1 = EvaluateMorphPoint(u1, v, width, height, radius,
                                          morphAlpha, swirlTurns, sectorSpanRad,
                                          centerThetaRad, latScale);
  const XMFLOAT3 pv0 = EvaluateMorphPoint(u, v0, width, height, radius,
                                          morphAlpha, swirlTurns, sectorSpanRad,
                                          centerThetaRad, latScale);
  const XMFLOAT3 pv1 = EvaluateMorphPoint(u, v1, width, height, radius,
                                          morphAlpha, swirlTurns, sectorSpanRad,
                                          centerThetaRad, latScale);

  const XMVECTOR dPdu = XMVectorSubtract(XMLoadFloat3(&pu1), XMLoadFloat3(&pu0));
  const XMVECTOR dPdv = XMVectorSubtract(XMLoadFloat3(&pv1), XMLoadFloat3(&pv0));
  XMVECTOR n = XMVector3Cross(dPdu, dPdv);
  if (XMVectorGetX(XMVector3LengthSq(n)) < 1.0e-10f) {
    const float len = std::sqrt(outPos.x * outPos.x + outPos.y * outPos.y +
                                outPos.z * outPos.z);
    if (len > 1.0e-5f) {
      outNormal = {outPos.x / len, outPos.y / len, outPos.z / len};
    } else {
      outNormal = {0.0f, 0.0f, -1.0f};
    }
    return;
  }
  n = XMVector3Normalize(n);
  XMStoreFloat3(&outNormal, n);
}

} // namespace detail

/**
 * @brief 平面ページ座標から球面座標へのモーフィング位置と単位法線を算出します。
 * @param u テクスチャU座標 [0, 1]
 * @param v テクスチャV座標 [0, 1]
 * @param width 平面状態でのページ幅
 * @param height 平面状態でのページ高さ
 * @param radius 球面状態での半径
 * @param morphAlpha 変形率 (0: 平面, 1: 球面)
 * @param swirlTurns 変形途中の螺旋ひねり回数
 * @param outPos 算出されたローカル座標
 * @param outNormal 算出された単位法線ベクトル
 */
inline void EvaluatePageToSphereMorph(float u, float v, float width,
                                      float height, float radius,
                                      float morphAlpha, float swirlTurns,
                                      DirectX::XMFLOAT3 &outPos,
                                      DirectX::XMFLOAT3 &outNormal) {
  detail::EvaluateMorphWithNormal(u, v, width, height, radius, morphAlpha,
                                  swirlTurns, 6.28318530718f, 0.0f, 1.0f,
                                  outPos, outNormal);
}

/**
 * @brief 指定経度セクター角の球帯へモーフィング位置と単位法線を算出します。
 * @param u テクスチャU座標 [0, 1]
 * @param v テクスチャV座標 [0, 1]
 * @param width 平面状態でのページ幅
 * @param height 平面状態でのページ高さ
 * @param radius 球面状態での半径
 * @param morphAlpha 変形率 (0: 平面, 1: 球面)
 * @param sectorSpanRad 球面収束時の経度幅（ラジアン）
 * @param centerThetaRad 球面収束時の中心経度角（ラジアン）
 * @param swirlTurns 変形途中の螺旋ひねり回数
 * @param outPos 算出されたローカル座標
 * @param outNormal 算出された単位法線ベクトル
 */
inline void EvaluatePageToSphereSectorMorph(
    float u, float v, float width, float height, float radius, float morphAlpha,
    float sectorSpanRad, float centerThetaRad, float swirlTurns,
    DirectX::XMFLOAT3 &outPos, DirectX::XMFLOAT3 &outNormal) {
  detail::EvaluateMorphWithNormal(u, v, width, height, radius, morphAlpha,
                                  swirlTurns, sectorSpanRad, centerThetaRad,
                                  0.95f, outPos, outNormal);
}

/** @brief 2Dばね格子による離散波動布シミュレーション */
class ClothWaveGrid2D {
public:
  /**
   * @brief 格子解像度を指定して状態を初期化します。
   * @param cols 横方向の分割数
   * @param rows 縦方向の分割数
   */
  void Initialize(int cols, int rows) {
    m_cols = std::max(cols, 2);
    m_rows = std::max(rows, 2);
    const size_t count =
        static_cast<size_t>(m_cols + 1) * static_cast<size_t>(m_rows + 1);
    m_disp.assign(count, 0.0f);
    m_vel.assign(count, 0.0f);
    m_nextDisp.assign(count, 0.0f);
  }

  /** @brief 全頂点の変位と速度を静止状態へ戻します。 */
  void Reset() {
    std::fill(m_disp.begin(), m_disp.end(), 0.0f);
    std::fill(m_vel.begin(), m_vel.end(), 0.0f);
  }

  /**
   * @brief 指定UV座標の周囲にガウス分布の速度インパルスを与えます。
   * @param uvX 中心U座標 [0, 1]
   * @param uvY 中心V座標 [0, 1]
   * @param strength インパルス強度
   * @param radius 影響半径（UV空間）
   */
  void ApplyImpactImpulse(float uvX, float uvY, float strength, float radius) {
    if (m_disp.empty()) {
      return;
    }
    const float invTwoSigSq =
        1.0f / std::max(2.0f * radius * radius, 1.0e-5f);
    const int stride = m_cols + 1;
    for (int r = 0; r <= m_rows; ++r) {
      const float v = static_cast<float>(r) / static_cast<float>(m_rows);
      const float dv = v - uvY;
      for (int c = 0; c <= m_cols; ++c) {
        const float u = static_cast<float>(c) / static_cast<float>(m_cols);
        const float du = u - uvX;
        const float distSq = du * du + dv * dv;
        const size_t idx = static_cast<size_t>(r) * stride + c;
        m_vel[idx] = std::clamp(
            m_vel[idx] + strength * std::exp(-distSq * invTwoSigSq),
            -8.0f, 8.0f);
      }
    }
  }

  /**
   * @brief 半陰的オイラー積分と最大1/120秒サブステップで布の波動を進めます。
   * @param dt 経過時間（秒）
   * @param time 経過時刻（風外力の位相用）
   * @param windStrength 風外力の強さ
   */
  void Step(float dt, float time, float windStrength) {
    if (m_disp.empty() || dt <= 0.0f) {
      return;
    }
    constexpr float kPi = 3.14159265358979323846f;
    constexpr float kWave = 46.0f;
    constexpr float kDamp = 2.65f;
    constexpr float kMaxStep = 1.0f / 120.0f;

    const float clampedDt = std::min(dt, 0.1f);
    const int subSteps =
        std::max(1, static_cast<int>(std::ceil(clampedDt / kMaxStep)));
    const float subDt = clampedDt / static_cast<float>(subSteps);
    const int stride = m_cols + 1;

    for (int step = 0; step < subSteps; ++step) {
      const float stepTime = time + static_cast<float>(step) * subDt;
      for (int r = 0; r <= m_rows; ++r) {
        const float v = static_cast<float>(r) / static_cast<float>(m_rows);
        const float sinV = std::sin(v * kPi);
        const int rU = std::max(0, r - 1);
        const int rD = std::min(m_rows, r + 1);
        for (int c = 0; c <= m_cols; ++c) {
          const float u = static_cast<float>(c) / static_cast<float>(m_cols);
          const float sinU = std::sin(u * kPi);
          const int cL = std::max(0, c - 1);
          const int cR = std::min(m_cols, c + 1);
          const size_t idx = static_cast<size_t>(r) * stride + c;

          const float uC = m_disp[idx];
          const float lap =
              m_disp[static_cast<size_t>(r) * stride + cL] +
              m_disp[static_cast<size_t>(r) * stride + cR] +
              m_disp[static_cast<size_t>(rU) * stride + c] +
              m_disp[static_cast<size_t>(rD) * stride + c] - 4.0f * uC;
          const float edgeWeight = 1.0f - sinU * sinV;
          const float anchorK = 6.0f + 52.0f * edgeWeight * edgeWeight;
          const float windForce =
              (std::sin(u * 4.2f + stepTime * 2.7f) * 0.65f +
               std::cos(v * 3.6f - stepTime * 2.1f) * 0.35f) *
              windStrength * 1.15f * (1.0f - edgeWeight * 0.7f);

          const float acc = kWave * lap - anchorK * uC - kDamp * m_vel[idx] +
                            windForce;
          const float vNext =
              std::clamp(m_vel[idx] + acc * subDt, -8.0f, 8.0f);
          m_vel[idx] = vNext;
          m_nextDisp[idx] = std::clamp(uC + vNext * subDt, -0.36f, 0.36f);
        }
      }
      m_disp.swap(m_nextDisp);
    }
  }

  /** @brief 指定格子点の現在のZ変位（m）を返します。 */
  float GetDisplacement(int col, int row) const {
    if (m_disp.empty()) {
      return 0.0f;
    }
    const int c = std::clamp(col, 0, m_cols);
    const int r = std::clamp(row, 0, m_rows);
    return m_disp[static_cast<size_t>(r) * (m_cols + 1) + c];
  }

private:
  int m_cols = 0;
  int m_rows = 0;
  std::vector<float> m_disp;
  std::vector<float> m_vel;
  std::vector<float> m_nextDisp;
};

} // namespace game::scenes::title_cinematic
