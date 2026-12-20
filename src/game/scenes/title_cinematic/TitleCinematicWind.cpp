/**
 * @file TitleCinematicWind.cpp
 * @brief 芝や樹木に伝わる風と衝撃。
 */
#include "TitleCinematicDirector.h"
#include "TitleCinematicCommon.h"
#include "../../components/MeshRenderer.h"
#include "../../../graphics/GraphicsDevice.h"
#include "../../systems/GrassFieldRenderer.h"

namespace game::scenes::title_cinematic {
using namespace DirectX;
using namespace detail;

void TitleCinematicDirector::UpdateSceneryShockwave(core::GameContext &ctx,
                                                    float t, bool isMenuIdle) {
  XMFLOAT4 params{0.0f, 0.0f, 0.0f, 0.0f};
  if (!isMenuIdle && t >= kGlobeAppearTime && t < kGlobeAppearTime + 3.80f) {
    const float shockAge = t - kGlobeAppearTime;
    const float shockRadius = 4.0f + shockAge * 15.0f;
    const float shockStrength = Smooth(0.0f, 0.12f, shockAge) *
                                (1.0f - Smooth(1.80f, 3.65f, shockAge)) * 1.45f;
    params = {0.0f, 0.0f, shockRadius, shockStrength};
  }
  for (const auto e : m_sceneryFoliageEntities) {
    if (auto *renderer = ctx.world.Get<components::MeshRenderer>(e)) {
      renderer->articleOverlayUv = params;
    }
  }
}

void TitleCinematicDirector::UpdateGrassWindAndImpulses(
    core::GameContext &ctx, float previousTime, float t, float dt,
    const XMFLOAT3 &cameraEye, const XMFLOAT3 &cameraForward,
    const XMFLOAT3 &ballPos, bool ballActive) {
  components::TitleGrassGust gust;
  gust.active = true;
  if (const auto *last = ctx.world.GetGlobal<components::TitleGrassGust>()) {
    gust.previous = last->current;
    gust.previousDirection = last->direction;
    gust.previousBallGust = last->ballGust;
  }

  const float cameraClearance =
      cameraEye.y - SampleGroundY(ctx, cameraEye.x, cameraEye.z);
  const float groundProximity = 1.0f - Smooth(0.35f, 5.0f, cameraClearance);
  const auto cameraMotion = m_motion.CameraPath(t);
  const float groundSpeed =
      std::sqrt(cameraMotion.tangent.x * cameraMotion.tangent.x +
                cameraMotion.tangent.z * cameraMotion.tangent.z);
  const float speedResponse = 0.72f + 0.28f * Smooth(1.5f, 7.0f, groundSpeed);
  const float camWindStrength =
      1.65f * groundProximity * speedResponse * Smooth(-2.80f, -1.80f, t) *
          (1.0f - Smooth(2.6f, 3.8f, t)) +
      0.85f * Smooth(4.4f, 5.1f, t) * (1.0f - Smooth(11.6f, 12.8f, t));
  const float windLeadFactor = 1.0f - Smooth(2.4f, 3.6f, t);
  const float gustX = cameraEye.x + cameraForward.x * (2.35f * windLeadFactor);
  const float gustZ = cameraEye.z + cameraForward.z * (2.35f * windLeadFactor);
  gust.current = {gustX, gustZ, camWindStrength, 2.45f};
  gust.direction = {cameraForward.x, cameraForward.z, 1.35f, 2.05f};

  float ballGustStrength = 0.0f;
  const float leadWind =
      Smooth(-2.80f, -1.80f, t) * (1.0f - Smooth(2.35f, 2.80f, t));
  if (ballActive || leadWind > 0.0f) {
    const float groundBelow = SampleGroundY(ctx, ballPos.x, ballPos.z);
    const float clearance = ballPos.y - groundBelow;
    if (clearance < 3.0f) {
      ballGustStrength = std::clamp(1.0f - clearance / 3.0f, 0.0f, 1.0f);
      if (!ballActive) {
        ballGustStrength *= 0.75f * leadWind;
      }
    }
  }
  gust.ballGust = {ballPos.x, ballPos.z, ballGustStrength, 2.2f};
  if (t >= kGlobeAppearTime && t < kGlobeAppearTime + 3.40f) {
    const float shockAge = t - kGlobeAppearTime;
    const float shockRadius = 4.0f + shockAge * 15.0f;
    const float shockStrength = Smooth(0.0f, 0.14f, shockAge) *
                                (1.0f - Smooth(1.10f, 3.30f, shockAge)) * 1.25f;
    gust.ballGust = {0.0f, 0.0f, shockStrength, -shockRadius};
  }

  if (dt == 0.0f) {
    gust.previous = gust.current;
    gust.previousDirection = gust.direction;
    gust.previousBallGust = gust.ballGust;
  }
  ctx.world.SetGlobal(gust);

  if (previousTime < kShotImpactTime && t >= kShotImpactTime) {
    components::GrassImpulse imp;
    imp.kind = components::GrassImpulseKind::Swing;
    const float teeX = m_refs.terrainLayout.teePositionXZ.x;
    const float teeZ = m_refs.terrainLayout.teePositionXZ.y;
    imp.position = {teeX, SampleGroundY(ctx, teeX, teeZ), teeZ};
    imp.direction = {0.20f, 0.98f};
    imp.strength = 1.0f;
    game::systems::AddGrassImpulse(game::systems::GetOrCreateGrassImpulseEvents(ctx.world), ctx.frame.time, imp);
  }
  if (previousTime < kGlobeAppearTime && t >= kGlobeAppearTime) {
    components::GrassImpulse imp;
    imp.kind = components::GrassImpulseKind::CupIn;
    imp.position = {0.0f, SampleGroundY(ctx, 0.0f, 0.0f), 0.0f};
    imp.direction = {0.0f, 1.0f};
    imp.strength = 1.0f;
    game::systems::AddGrassImpulse(game::systems::GetOrCreateGrassImpulseEvents(ctx.world), ctx.frame.time, imp);
  }
}

} // namespace game::scenes::title_cinematic
