/**
 * @file GhostBallView.cpp
 * @brief 道すじを走る光の玉の描画部品
*/

#include "ShotGuideViews.h"
#include "../../../ecs/World.h"
#include "../../components/MeshRenderer.h"
#include "../../components/Transform.h"

namespace game::guide {

void GhostBallView::Initialize(ecs::World &world, resources::ResourceManager &resource) {
  m_orb = CreateGuideQuad(world, resource, m_owner, shape::kOrb);
}

void GhostBallView::Update(GuideQuads quads,
                           const ShotGuideFrame &frame) {
  auto *transform = quads.Get<game::components::Transform>(m_orb);
  auto *renderer = quads.Get<game::components::MeshRenderer>(m_orb);
  if (!transform || !renderer) {
    return;
  }
  const float alpha = frame.ghostAlpha * frame.fade;
  if (alpha <= 0.01f) {
    renderer->isVisible = false;
    return;
  }
  const ShotGuideSample sample = SamplePathAtArc(*frame.path, frame.ghostArc);
  transform->position = sample.position;
  const float size = frame.style->ghostSize * (0.5f + 0.5f * frame.scale);
  transform->scale = {size, size, size};
  renderer->color = frame.palette.accent.WithAlpha(alpha).ToFloat4();
  renderer->isVisible = true;
}

void GhostBallView::Hide(GuideQuads quads) { HideGuideQuad(quads, m_orb); }

void GhostBallView::Shutdown(ecs::World &world) {
  m_owner.DestroyAll(world);
  m_orb = UINT32_MAX;
}

} // namespace game::guide
