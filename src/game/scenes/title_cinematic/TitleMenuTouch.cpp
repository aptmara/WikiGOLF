/**
 * @file TitleMenuTouch.cpp
 * @brief ポインターの光線と木・地面の交点を求め、木の傾きと芝の変形を更新する。
 */
#include "TitleCourseModels.h"
#include "TitleMenuTouch.h"
#include "../../../core/GameContext.h"
#include "../../../core/Input.h"
#include "../../../core/ScreenConstants.h"
#include "../../../ecs/World.h"
#include "../../components/Camera.h"
#include "../../components/GrassField.h"
#include "../../components/MeshRenderer.h"
#include "../../components/Transform.h"
#include "../../systems/GrassFieldBuilder.h"
#include <algorithm>
#include <cmath>

namespace game::scenes::title_cinematic {

using namespace DirectX;

namespace {

// 木の当たり（根元から上の太い円柱で近づける。松・糸杉・広葉樹とも高さ 6m 前後）
constexpr float kTreeHitBottom = 1.2f;
constexpr float kTreeHitTop = 6.0f;
constexpr float kTreeHitRadius = 1.6f;

// 木の傾きに適用するばね係数と減衰係数
constexpr float kTreeStiffness = 26.0f;
constexpr float kTreeDamping = 2.4f;
constexpr float kTreeMaxTilt = 0.50f;      // つかんで傾けられる上限[rad]
constexpr float kTreeMaxTiltVel = 3.0f;
constexpr float kBrushGain = 0.10f;        // 通り抜けたときの押し（面上の速さ[m/s]→角速度）
constexpr float kBrushCooldown = 0.30f;

constexpr float kGrassTrampleRadius = 1.6f;   // 押し倒す半径[m]
constexpr float kGrassTrampleStrength = 2.4f; // 倒す強さ（遠くから見るので、ボールより強く）
constexpr float kGrassTouchSpeed = 0.35f;     // これより速く動かしたときだけ跡を付ける[m/s]
constexpr float kGrassGustRadius = 1.6f;

float Length2(float x, float y) { return std::sqrt(x * x + y * y); }

XMFLOAT2 ClampLength(XMFLOAT2 v, float maxLen) {
  const float len = Length2(v.x, v.y);
  if (len > maxLen && len > 1.0e-6f) {
    v.x *= maxLen / len;
    v.y *= maxLen / len;
  }
  return v;
}

/** @brief 光線 o+t*d（t∈[0,tMax]）と線分 a-b の最短距離。tRay に光線側の位置を返す */
float RaySegmentDistance(const XMVECTOR o, const XMVECTOR d, float tMax, const XMVECTOR a,
                         const XMVECTOR b, float &tRay) {
  // Ericson「Real-Time Collision Detection」の線分どうしの最近点
  const XMVECTOR p2 = XMVectorAdd(o, XMVectorScale(d, tMax));
  const XMVECTOR d1 = XMVectorSubtract(p2, o);
  const XMVECTOR d2 = XMVectorSubtract(b, a);
  const XMVECTOR r = XMVectorSubtract(o, a);
  const float aa = XMVectorGetX(XMVector3Dot(d1, d1));
  const float ee = XMVectorGetX(XMVector3Dot(d2, d2));
  const float ff = XMVectorGetX(XMVector3Dot(d2, r));
  const float cc = XMVectorGetX(XMVector3Dot(d1, r));
  const float bb = XMVectorGetX(XMVector3Dot(d1, d2));
  const float denom = aa * ee - bb * bb;
  float s;
  if (denom > 1.0e-8f) {
    s = std::clamp((bb * ff - cc * ee) / denom, 0.0f, 1.0f);
  } else {
    s = 0.0f;
  }
  float t = (bb * s + ff) / ee;
  if (t < 0.0f) {
    t = 0.0f;
    s = std::clamp(-cc / aa, 0.0f, 1.0f);
  } else if (t > 1.0f) {
    t = 1.0f;
    s = std::clamp((bb - cc) / aa, 0.0f, 1.0f);
  }
  const XMVECTOR c1 = XMVectorAdd(o, XMVectorScale(d1, s));
  const XMVECTOR c2 = XMVectorAdd(a, XMVectorScale(d2, t));
  tRay = s * tMax;
  return XMVectorGetX(XMVector3Length(XMVectorSubtract(c1, c2)));
}

/** @brief 傾き（上端の向かう xz とその角度）を表す回転 */
XMVECTOR TiltQuaternion(const XMFLOAT2 &tilt) {
  const float angle = Length2(tilt.x, tilt.y);
  if (angle < 1.0e-5f) return XMQuaternionIdentity();
  // 軸 = up × 向き。この軸まわりに正の角だけ回すと、上向きが「向き」へ倒れる
  const XMVECTOR dir = XMVectorSet(tilt.x / angle, 0.0f, tilt.y / angle, 0.0f);
  const XMVECTOR axis = XMVector3Cross(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), dir);
  return XMQuaternionRotationAxis(axis, angle);
}

/** @brief 傾いた木の幹の向き（単位ベクトル） */
XMVECTOR TiltedUp(const XMFLOAT2 &tilt) {
  return XMVector3Rotate(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), TiltQuaternion(tilt));
}

} // namespace

void TitleMenuTouch::Initialize(core::GameContext &ctx, ecs::Entity cameraEntity,
                                const std::vector<ecs::Entity> &trees) {
  m_camera = cameraEntity;
  m_trees.clear();
  // 渡された一覧には低木や花も混ざるので、木のメッシュのものだけを触れる対象にする
  const auto pine = ctx.resource.FindMesh(models::kPine);
  const auto cypress = ctx.resource.FindMesh(models::kCypress);
  const auto oak = ctx.resource.FindMesh(models::kOak);
  for (const ecs::Entity e : trees) {
    const auto *tr = ctx.world.Get<components::Transform>(e);
    const auto *mr = ctx.world.Get<components::MeshRenderer>(e);
    if (!tr || !mr) continue;
    if (!(mr->mesh == pine || mr->mesh == cypress || mr->mesh == oak)) continue;
    Tree tree;
    tree.entity = e;
    tree.base = tr->position;
    tree.baseRotation = tr->rotation;
    tree.scale = tr->scale.y;
    m_trees.push_back(tree);
  }
  m_grabbed = -1;
  m_hadPointer = false;
  m_hadGround = false;
  m_grassStir = 0.0f;
}

bool TitleMenuTouch::MouseRay(core::GameContext &ctx, XMFLOAT3 &origin,
                              XMFLOAT3 &dir) const {
  const auto *camTr = ctx.world.Get<components::Transform>(m_camera);
  if (!camTr) return false;
  float fovY = XM_PIDIV4;
  if (const auto *cam = ctx.world.Get<components::Camera>(m_camera)) fovY = cam->fov;
  const float ty = std::tan(fovY * 0.5f);
  const float tx = ty * (core::kVirtualScreenWidth / core::kVirtualScreenHeight);
  const auto mouse = ctx.input.GetMousePosition();
  float px = static_cast<float>(mouse.x), py = static_cast<float>(mouse.y);
  if (m_overridePointer) {
    px = m_overrideX;
    py = m_overrideY;
  }

  const float ndcX = px / (core::kVirtualScreenWidth * 0.5f) - 1.0f;
  const float ndcY = 1.0f - py / (core::kVirtualScreenHeight * 0.5f);
  // 行ベクトルの約束では回転行列の r[0]/r[1]/r[2] が右・上・前
  const XMMATRIX m = XMMatrixRotationQuaternion(XMLoadFloat4(&camTr->rotation));
  const XMVECTOR d = XMVector3Normalize(XMVectorAdd(
      m.r[2], XMVectorAdd(XMVectorScale(m.r[0], ndcX * tx), XMVectorScale(m.r[1], ndcY * ty))));
  origin = camTr->position;
  XMStoreFloat3(&dir, d);
  return true;
}

int TitleMenuTouch::PickTree(const XMFLOAT3 &origin, const XMFLOAT3 &dir,
                             float &hitDistance) const {
  const XMVECTOR o = XMLoadFloat3(&origin);
  const XMVECTOR d = XMLoadFloat3(&dir);
  int best = -1;
  hitDistance = 1.0e9f;
  for (size_t i = 0; i < m_trees.size(); ++i) {
    const Tree &tree = m_trees[i];
    const XMVECTOR base = XMLoadFloat3(&tree.base);
    const XMVECTOR up = TiltedUp(tree.tilt);
    const XMVECTOR a = XMVectorAdd(base, XMVectorScale(up, kTreeHitBottom * tree.scale));
    const XMVECTOR b = XMVectorAdd(base, XMVectorScale(up, kTreeHitTop * tree.scale));
    float tRay = 0.0f;
    const float dist = RaySegmentDistance(o, d, 160.0f, a, b, tRay);
    if (dist < kTreeHitRadius * tree.scale && tRay > 0.5f && tRay < hitDistance) {
      hitDistance = tRay;
      best = static_cast<int>(i);
    }
  }
  return best;
}

bool TitleMenuTouch::RayGround(core::GameContext &ctx, const XMFLOAT3 &origin,
                               const XMFLOAT3 &dir, XMFLOAT3 &hit) const {
  const auto *source = ctx.world.GetGlobal<components::GrassFieldSource>();
  auto heightAt = [&](float x, float z) {
    if (!source || !source->data) {
      return 0.0f;
    }
    return systems::SampleGrassFieldHeight(*source->data, x, z);
  };
  // 下を向いていない光線は地面に届かない
  if (dir.y > -0.005f) return false;
  constexpr float kStep = 0.5f;
  constexpr float kMax = 140.0f;
  float prevT = 0.0f;
  for (float t = kStep; t <= kMax; t += kStep) {
    const float x = origin.x + dir.x * t;
    const float y = origin.y + dir.y * t;
    const float z = origin.z + dir.z * t;
    if (y <= heightAt(x, z)) {
      // 前の点との間を二分して詰める
      float lo = prevT, hi = t;
      for (int i = 0; i < 12; ++i) {
        const float mid = 0.5f * (lo + hi);
        const float mx = origin.x + dir.x * mid;
        const float mz = origin.z + dir.z * mid;
        if (origin.y + dir.y * mid <= heightAt(mx, mz)) {
          hi = mid;
        } else {
          lo = mid;
        }
      }
      hit = {origin.x + dir.x * hi, origin.y + dir.y * hi, origin.z + dir.z * hi};
      return true;
    }
    prevT = t;
  }
  return false;
}

bool TitleMenuTouch::RayTreePlane(const Tree &tree, const XMFLOAT3 &origin,
                                  const XMFLOAT3 &dir, XMFLOAT3 &hit) const {
  // 面の向き = カメラから木への水平な向き
  float nx = tree.base.x - origin.x;
  float nz = tree.base.z - origin.z;
  const float len = Length2(nx, nz);
  if (len < 1.0e-4f) return false;
  nx /= len;
  nz /= len;
  const float denom = dir.x * nx + dir.z * nz;
  if (std::fabs(denom) < 1.0e-4f) return false;
  const float t = ((tree.base.x - origin.x) * nx + (tree.base.z - origin.z) * nz) / denom;
  if (t <= 0.0f) return false;
  hit = {origin.x + dir.x * t, origin.y + dir.y * t, origin.z + dir.z * t};
  return true;
}

void TitleMenuTouch::ApplyTreePose(core::GameContext &ctx, const Tree &tree) const {
  auto *tr = ctx.world.Get<components::Transform>(tree.entity);
  if (!tr) return;
  // 木自身の向き（ヨー）のあとに、ワールドの傾きをかける。根元が原点なので根元を支点に倒れる
  const XMVECTOR q =
      XMQuaternionMultiply(XMLoadFloat4(&tree.baseRotation), TiltQuaternion(tree.tilt));
  XMStoreFloat4(&tr->rotation, XMQuaternionNormalize(q));
}

void TitleMenuTouch::Update(core::GameContext &ctx, float dt, bool pointerActive) {
  dt = std::clamp(dt, 0.0f, 0.05f);
  if (dt <= 0.0f) return;

  XMFLOAT3 rayO{}, rayD{};
  const bool hasRay = pointerActive && MouseRay(ctx, rayO, rayD);

  const bool mouseHeld = ctx.input.GetMouseButton(0);
  if (m_grabbed >= 0 && (!mouseHeld || !hasRay)) {
    // ドラッグ終了時の角速度をばねの初速として使う。
    m_grabbed = -1;
  }
  if (m_grabbed < 0 && hasRay && ctx.input.GetMouseButtonDown(0)) {
    float dist = 0.0f;
    const int picked = PickTree(rayO, rayD, dist);
    XMFLOAT3 planeHit{};
    if (picked >= 0 && RayTreePlane(m_trees[static_cast<size_t>(picked)], rayO, rayD, planeHit)) {
      const Tree &tree = m_trees[static_cast<size_t>(picked)];
      m_grabbed = picked;
      m_grabStart = planeHit;
      m_grabHeight = std::max(1.5f * tree.scale, planeHit.y - tree.base.y);
      m_grabStartTilt = tree.tilt;
      m_grabPrevTilt = tree.tilt;
    }
  }

  if (hasRay && m_hadPointer && m_grabbed < 0 && !mouseHeld) {
    float dist = 0.0f;
    const int picked = PickTree(rayO, rayD, dist);
    if (picked >= 0) {
      Tree &tree = m_trees[static_cast<size_t>(picked)];
      XMFLOAT3 now{}, before{};
      if (tree.brushCooldown <= 0.0f && RayTreePlane(tree, rayO, rayD, now) &&
          RayTreePlane(tree, m_prevRayOrigin, m_prevRayDir, before)) {
        const float vx = (now.x - before.x) / dt;
        const float vz = (now.z - before.z) / dt;
        if (Length2(vx, vz) > 1.0f) {
          tree.tiltVel.x += vx * kBrushGain / tree.scale;
          tree.tiltVel.y += vz * kBrushGain / tree.scale;
          tree.tiltVel = ClampLength(tree.tiltVel, kTreeMaxTiltVel);
          tree.brushCooldown = kBrushCooldown;
        }
      }
    }
  }

  for (size_t i = 0; i < m_trees.size(); ++i) {
    Tree &tree = m_trees[i];
    tree.brushCooldown = std::max(0.0f, tree.brushCooldown - dt);
    if (static_cast<int>(i) == m_grabbed) {
      XMFLOAT3 planeHit{};
      if (RayTreePlane(tree, rayO, rayD, planeHit)) {
        XMFLOAT2 target = {m_grabStartTilt.x + (planeHit.x - m_grabStart.x) / m_grabHeight,
                           m_grabStartTilt.y + (planeHit.z - m_grabStart.z) / m_grabHeight};
        target = ClampLength(target, kTreeMaxTilt);
        // ドラッグ量から求めた傾きに補間する
        const float follow = std::min(1.0f, dt * 18.0f);
        tree.tilt.x += (target.x - tree.tilt.x) * follow;
        tree.tilt.y += (target.y - tree.tilt.y) * follow;
      }
      // 前フレームとの傾きの差から角速度を求める
      tree.tiltVel = ClampLength({(tree.tilt.x - m_grabPrevTilt.x) / dt,
                                  (tree.tilt.y - m_grabPrevTilt.y) / dt},
                                 kTreeMaxTiltVel);
      m_grabPrevTilt = tree.tilt;
    } else {
      if (tree.tilt.x == 0.0f && tree.tilt.y == 0.0f && tree.tiltVel.x == 0.0f &&
          tree.tiltVel.y == 0.0f) {
        continue;
      }
      // 大きな木ほどゆっくり揺れる
      const float k = kTreeStiffness / std::max(0.6f, tree.scale);
      tree.tiltVel.x += (-k * tree.tilt.x - kTreeDamping * tree.tiltVel.x) * dt;
      tree.tiltVel.y += (-k * tree.tilt.y - kTreeDamping * tree.tiltVel.y) * dt;
      tree.tilt.x += tree.tiltVel.x * dt;
      tree.tilt.y += tree.tiltVel.y * dt;
      tree.tilt = ClampLength(tree.tilt, kTreeMaxTilt);
      if (Length2(tree.tilt.x, tree.tilt.y) < 1.0e-4f &&
          Length2(tree.tiltVel.x, tree.tiltVel.y) < 1.0e-3f) {
        tree.tilt = {0.0f, 0.0f};
        tree.tiltVel = {0.0f, 0.0f};
      }
    }
    ApplyTreePose(ctx, tree);
  }

  XMFLOAT3 ground{};
  const bool hasGround = hasRay && m_grabbed < 0 && RayGround(ctx, rayO, rayD, ground);
  UpdateGrass(ctx, dt, hasGround, ground);

  m_hadPointer = hasRay;
  if (hasRay) {
    m_prevRayOrigin = rayO;
    m_prevRayDir = rayD;
  }
}

void TitleMenuTouch::UpdateGrass(core::GameContext &ctx, float dt, bool hasGround,
                                 const XMFLOAT3 &ground) {
  if (!ctx.world.GetGlobal<components::GrassTrampleInput>()) {
    ctx.world.SetGlobal(components::GrassTrampleInput{});
  }
  auto *trample = ctx.world.GetGlobal<components::GrassTrampleInput>();

  float speed = 0.0f;
  XMFLOAT2 velocity = {0.0f, 0.0f};
  if (hasGround && m_hadGround) {
    velocity = {(ground.x - m_prevGround.x) / dt, (ground.z - m_prevGround.z) / dt};
    speed = Length2(velocity.x, velocity.y);
  }

  // 踏み跡: 動かしている間だけ押し倒し、止めると数秒で起き上がる
  trample->radius = kGrassTrampleRadius;
  trample->strength = kGrassTrampleStrength;
  trample->airborne = false;
  if (hasGround) {
    trample->position = ground;
    trample->velocity = velocity;
    trample->touching = speed > kGrassTouchSpeed;
  } else {
    trample->touching = false; // 位置はそのまま（跡の窓を動かさない）
    trample->velocity = {0.0f, 0.0f};
  }

  // 局所風: マウスの下の芝を外へなびかせる（速く動かすほど強く、止めると収まる）
  float target;
  if (hasGround) {
    target = std::clamp(speed / 8.0f, 0.0f, 1.0f);
  } else {
    target = 0.0f;
  }
  float rate;
  if (target > m_grassStir) {
    rate = 10.0f;
  } else {
    rate = 1.8f;
  }
  m_grassStir += (target - m_grassStir) * std::min(1.0f, dt * rate);
  if (hasGround) m_stirPoint = ground;
  if (auto *gust = ctx.world.GetGlobal<components::TitleGrassGust>()) {
    gust->ballGust = {m_stirPoint.x, m_stirPoint.z, 0.95f * m_grassStir, kGrassGustRadius};
  }

  m_hadGround = hasGround;
  if (hasGround) m_prevGround = ground;
}

void TitleMenuTouch::Reset(core::GameContext &ctx) {
  m_grabbed = -1;
  for (auto &tree : m_trees) {
    tree.tilt = {0.0f, 0.0f};
    tree.tiltVel = {0.0f, 0.0f};
    ApplyTreePose(ctx, tree);
  }
  if (auto *trample = ctx.world.GetGlobal<components::GrassTrampleInput>()) {
    trample->touching = false;
    trample->velocity = {0.0f, 0.0f};
    trample->radius = 0.45f;
    trample->strength = 1.0f;
  }
  m_grassStir = 0.0f;
  if (auto *gust = ctx.world.GetGlobal<components::TitleGrassGust>()) {
    gust->ballGust = {0.0f, 0.0f, 0.0f, 1.0f};
  }
  m_hadPointer = false;
  m_hadGround = false;
}

} // namespace game::scenes::title_cinematic
