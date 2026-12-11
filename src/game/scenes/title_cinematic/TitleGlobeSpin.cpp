/**
 * @file TitleGlobeSpin.cpp
 * @brief タイトルのメニュー中に、マウスで地球儀を回す操作
 */
#include "TitleGlobeSpin.h"
#include <algorithm>
#include <cmath>

namespace game::scenes::title_cinematic {

using namespace DirectX;

namespace {

constexpr float kBaseSpin = 0.25f;        // 何もしていないときの回転[rad/s]（世界の上向き軸まわり）
constexpr float kHitScale = 1.15f;        // 輪郭の何倍まで「地球儀の上」とみなすか
constexpr float kSphereLimit = 0.90f;     // 半径のこの倍までは光線と球の交点、外は双曲面
constexpr float kMaxOmega = 12.0f;        // 角速度の上限[rad/s]
constexpr float kInertiaHalfLife = 0.75f; // 慣性が半分になるまで[秒]
constexpr float kOmegaSmoothTime = 0.05f; // なでた角速度をならす時定数[秒]
constexpr float kMoveOmega = 0.3f;        // ホバー中、これより速く動かしたフレームだけ慣性を測った値へ寄せる[rad/s]
constexpr float kMaxMeasureDt = 0.05f;    // これより長いフレームは角速度の測定に使わない

float Length(const XMFLOAT3 &v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

XMFLOAT3 ClampLength(XMFLOAT3 v, float maxLen) {
  const float len = Length(v);
  if (len > maxLen && len > 1.0e-6f) {
    const float s = maxLen / len;
    v = {v.x * s, v.y * s, v.z * s};
  }
  return v;
}

/** @brief ワールドの角速度 w を dt 秒ぶん続けたときの回転 */
XMVECTOR RotationFromOmega(const XMFLOAT3 &w, float dt) {
  const float len = Length(w);
  if (len < 1.0e-6f) return XMQuaternionIdentity();
  return XMQuaternionRotationAxis(XMVectorSet(w.x / len, w.y / len, w.z / len, 0.0f), len * dt);
}

} // namespace

void TitleGlobeSpin::Reset() {
  m_initialized = false;
  m_omega = {0.0f, 0.0f, 0.0f};
  m_omegaFilt = {0.0f, 0.0f, 0.0f};
  m_hasPrev = false;
  m_grabbed = false;
  m_touching = false;
}

void TitleGlobeSpin::ReleaseGrab() {
  m_grabbed = false;
  m_hasPrev = false;
  m_touching = false;
}

void TitleGlobeSpin::FreeRun(float dt) {
  // 慣性は指数的に減り、基本のゆっくりした回転へなめらかに戻る
  const float decay = std::exp(-0.69314718f * dt / kInertiaHalfLife);
  m_omega = {m_omega.x * decay, m_omega.y * decay, m_omega.z * decay};
  if (Length(m_omega) < 0.01f) m_omega = {0.0f, 0.0f, 0.0f};
  const XMFLOAT3 total = {m_omega.x, m_omega.y + kBaseSpin, m_omega.z};
  const XMVECTOR r = RotationFromOmega(total, dt);
  XMStoreFloat4(&m_q, XMQuaternionNormalize(XMQuaternionMultiply(XMLoadFloat4(&m_q), r)));
}

void TitleGlobeSpin::Update(float dt, const Pointer &p, const XMFLOAT3 &center, float radius,
                            XMFLOAT4 &rotation) {
  // 測定には切り詰める前の dt を使う（引っかかったフレームで角速度が過大にならないように）
  const float rawDt = dt;
  const bool measureOk = rawDt > 0.0f && rawDt <= kMaxMeasureDt;
  dt = std::clamp(dt, 0.0f, kMaxMeasureDt);
  if (!m_initialized) {
    // 導入の終わりの向きをそのまま引き継ぐ（跳ばない）
    m_q = rotation;
    XMStoreFloat4(&m_q, XMQuaternionNormalize(XMLoadFloat4(&m_q)));
    m_initialized = true;
  }
  if (dt <= 0.0f) {
    rotation = m_q;
    return;
  }

  // --- カーソルの下の表面の向き（光線と球。外れた光線は双曲面へつなぐ） ---
  bool onRay = false;
  bool hit = false;
  XMVECTOR n = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
  if (p.hasRay && radius > 1.0e-4f) {
    const XMVECTOR o = XMLoadFloat3(&p.origin);
    const XMVECTOR d = XMLoadFloat3(&p.dir);
    const XMVECTOR c = XMLoadFloat3(&center);
    const float t = XMVectorGetX(XMVector3Dot(XMVectorSubtract(c, o), d));
    if (t > 0.0f) {
      // 光線の最近点の、中心からのずれ（光線に垂直）
      const XMVECTOR perp = XMVectorSubtract(XMVectorAdd(o, XMVectorScale(d, t)), c);
      const float dist = XMVectorGetX(XMVector3Length(perp));
      onRay = true;
      hit = dist <= radius * kHitScale;
      const float d0 = radius * kSphereLimit;
      if (dist <= d0) {
        const float z = std::sqrt(std::max(0.0f, radius * radius - dist * dist));
        n = XMVectorScale(XMVectorSubtract(perp, XMVectorScale(d, z)), 1.0f / radius);
      } else {
        // d0 で球と同じ位置になる双曲面 z = k / d（連続。縁の外ほど視線軸まわりのひねりになる）
        const float k = d0 * std::sqrt(radius * radius - d0 * d0);
        const float z = k / dist;
        n = XMVector3Normalize(XMVectorSubtract(perp, XMVectorScale(d, z)));
      }
    }
  }

  // --- つかむ・離す ---
  if (m_grabbed && !(p.buttonHeld && p.grabAllowed && onRay)) {
    // 離した: ならした角速度を慣性として残す
    m_grabbed = false;
    m_omega = m_omegaFilt;
  }
  if (!m_grabbed && p.hoverAllowed && hit && p.buttonDown) {
    // つかんだ: 持っている間は慣性を使わない（ここで必ず止める）
    m_grabbed = true;
    m_omega = {0.0f, 0.0f, 0.0f};
    m_omegaFilt = {0.0f, 0.0f, 0.0f};
  }
  const bool active = m_grabbed || (p.hoverAllowed && hit);
  m_touching = active;

  if (!active) {
    m_hasPrev = false;
    FreeRun(dt);
  } else {
    XMFLOAT3 nNow;
    XMStoreFloat3(&nNow, n);
    // カーソルの動きから測った回転（前のフレームの点が、いまのカーソルの下へ来る回転）
    bool moved = false;
    XMFLOAT3 measured = {0.0f, 0.0f, 0.0f};
    XMVECTOR delta = XMQuaternionIdentity();
    if (m_hasPrev) {
      const XMVECTOR prev = XMLoadFloat3(&m_prevDir);
      const XMVECTOR axis = XMVector3Cross(prev, n);
      const float s = XMVectorGetX(XMVector3Length(axis));
      if (s > 1.0e-7f) {
        const float angle = std::atan2(s, XMVectorGetX(XMVector3Dot(prev, n)));
        const XMVECTOR a = XMVectorScale(axis, 1.0f / s);
        delta = XMQuaternionRotationAxis(a, angle);
        XMStoreFloat3(&measured, XMVectorScale(a, angle / rawDt));
        moved = true;
      }
    }

    if (m_grabbed) {
      // つかんでいる間は、測った回転だけで回す（ゆっくり回転も慣性も使わない）
      XMStoreFloat4(&m_q, XMQuaternionNormalize(XMQuaternionMultiply(XMLoadFloat4(&m_q), delta)));
      if (m_hasPrev && measureOk) {
        const float a = 1.0f - std::exp(-dt / kOmegaSmoothTime);
        m_omegaFilt = ClampLength({m_omegaFilt.x + (measured.x - m_omegaFilt.x) * a,
                                   m_omegaFilt.y + (measured.y - m_omegaFilt.y) * a,
                                   m_omegaFilt.z + (measured.z - m_omegaFilt.z) * a},
                                  kMaxOmega);
      }
    } else {
      const bool fast = moved && measureOk && Length(measured) > kMoveOmega;
      if (fast) {
        // はっきり動かしたフレーム: 指の下の点を追い、慣性は測った角速度へ寄せる
        // （慣性は同じフレームでは積分しない。二重に回らないように）
        XMStoreFloat4(&m_q, XMQuaternionNormalize(XMQuaternionMultiply(XMLoadFloat4(&m_q), delta)));
        const XMVECTOR base = RotationFromOmega({0.0f, kBaseSpin, 0.0f}, dt);
        XMStoreFloat4(&m_q, XMQuaternionNormalize(XMQuaternionMultiply(XMLoadFloat4(&m_q), base)));
        const float a = 1.0f - std::exp(-dt / kOmegaSmoothTime);
        m_omega = ClampLength({m_omega.x + (measured.x - m_omega.x) * a,
                               m_omega.y + (measured.y - m_omega.y) * a,
                               m_omega.z + (measured.z - m_omega.z) * a},
                              kMaxOmega);
      } else {
        // 止まっている・動きが小さい・入った最初のフレーム: 慣性は減衰しながら続く
        if (moved) {
          XMStoreFloat4(&m_q, XMQuaternionNormalize(XMQuaternionMultiply(XMLoadFloat4(&m_q), delta)));
        }
        FreeRun(dt);
      }
      m_omegaFilt = m_omega;
    }
    m_prevDir = nNow;
    m_hasPrev = true;
  }
  rotation = m_q;
}

} // namespace game::scenes::title_cinematic
