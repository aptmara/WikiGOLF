/**
 * @file DebugTitleInspector.cpp
 * @brief カメラ軌道の補間と、メニューの描画・当たり判定に使う座標を更新する。
 */
#include "DebugTitleInspector.h"
#include "../components/MeshRenderer.h"
#include "../components/Camera.h"
#include "../components/Transform.h"
#include "../../ecs/World.h"
#include "../scenes/TitleScene.h"
#include "../scenes/TitleMenuLayout.h"
#include "../scenes/TitleMenuSheet.h"
#include "../scenes/title_cinematic/TitleCinematicDirector.h"
#include "../../core/GameContext.h"
#include "../../core/SceneManager.h"
#include "../../graphics/TextRenderer.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>

namespace game::debug {
using namespace scenes::title_menu;

void DebugTitleInspector::DrawTab(core::GameContext &ctx) {
  if (!ctx.sceneManager) {
    return;
  }
  auto *scene = dynamic_cast<scenes::TitleScene *>(ctx.sceneManager->Current());
  if (!scene || !ImGui::BeginTabItem("タイトル")) {
    return;
  }
  auto &editor = scene->m_titleInspector;
  auto *director = scene->m_cinematicDirector.get();
  if (!director || !scene->m_menuSheet) {
    ImGui::TextUnformatted("タイトルの読み込み中");
  } else if (scene->m_state == scenes::TitleScene::TitleState::CourseSelect ||
             director->IsMenuLaunchActive()) {
    ImGui::TextUnformatted("メインメニューで調整できます");
  } else if (ImGui::BeginTabBar("TitleEditor")) {
    if (ImGui::BeginTabItem("カメラ")) {
      editor.DrawCamera(*director);
      editor.m_requested = editor.m_preview;
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("メニューとロゴ")) {
      editor.m_preview = false;
      editor.m_playing = false;
      if (scene->m_state == scenes::TitleScene::TitleState::MainMenu) {
        editor.DrawLayout(ctx, *director);
      } else if (ImGui::Button("メニューまで進める")) {
        editor.m_requested = false;
        editor.UpdatePreview(ctx, *scene);
        director->SkipToEnd(ctx);
        scene->m_menuSheet->SkipIntro(ctx);
      }
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
  ImGui::EndTabItem();
}

void DebugTitleInspector::SelectKey(int index) {
  m_selected = std::clamp(index, 0, static_cast<int>(m_keys.size()) - 1);
  m_cursor = m_keys[m_selected].time + Director::kLeadIn;
  m_playing = false;
  m_preview = true;
}

void DebugTitleInspector::DrawTimeline() {
  const auto origin = ImGui::GetCursorScreenPos();
  const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
  const float centerY = origin.y + 14.0f;
  ImGui::InvisibleButton("##keyStrip", {width, 28.0f});
  auto *draw = ImGui::GetWindowDrawList();
  draw->AddLine({origin.x, centerY}, {origin.x + width, centerY},
                IM_COL32(120, 140, 155, 255), 2.0f);
  if (ImGui::IsItemClicked()) {
    const float time =
        (ImGui::GetMousePos().x - origin.x) * Director::kDuration / width - Director::kLeadIn;
    int nearest = 0;
    for (int i = 1; i < static_cast<int>(m_keys.size()); ++i) {
      if (std::abs(time - m_keys[i].time) < std::abs(time - m_keys[nearest].time)) {
        nearest = i;
      }
    }
    SelectKey(nearest);
  }
  for (int i = 0; i < static_cast<int>(m_keys.size()); ++i) {
    float x = origin.x + width * (m_keys[i].time + Director::kLeadIn) / Director::kDuration;
    ImU32 color = IM_COL32(128, 190, 219, 255);
    if (i == m_selected) {
      color = IM_COL32(255, 200, 65, 255);
    }
    draw->AddCircleFilled({x, centerY}, 4.5f, color);
  }
  const float x = origin.x + width * m_cursor / Director::kDuration;
  draw->AddLine({x, origin.y}, {x, origin.y + 28.0f}, IM_COL32_WHITE, 2.0f);
}

void DebugTitleInspector::ApplyKeys(Director &director) {
  auto &motion = director.m_motion;
  motion.m_camPosSpline.Clear();
  motion.m_camLookSpline.Clear();
  for (const auto &key : m_keys) {
    motion.m_camPosSpline.AddKey(key.time, key.eye);
    motion.m_camLookSpline.AddKey(key.time, key.target);
  }
}

void DebugTitleInspector::DrawCamera(Director &director) {
  if (m_keys.empty()) {
    auto &motion = director.m_motion;
    const auto &eye = motion.m_camPosSpline.m_keys;
    const auto &look = motion.m_camLookSpline.m_keys;
    if (eye.empty() || eye.size() != look.size()) {
      return;
    }
    for (size_t i = 0; i < eye.size(); ++i) {
      m_keys.push_back({eye[i].time, eye[i].position, look[i].position});
    }
    m_defaults = m_keys;
    motion.m_originalEyePath = motion.m_camPosSpline;
  }
  if (!m_preview) {
    m_cursor = director.GetElapsedTime();
  }
  if (ImGui::Checkbox("プレビュー", &m_preview)) {
    m_playing = false;
  }
  ImGui::SameLine();
  const char *playLabel = "再生";
  if (m_playing) {
    playLabel = "一時停止";
  }
  if (ImGui::Button(playLabel)) {
    m_playing = !m_playing;
    m_preview = true;
    if (m_cursor >= Director::kDuration) {
      m_cursor = 0.0f;
    }
  }
  if (m_playing) {
    m_cursor = std::min(m_cursor + ImGui::GetIO().DeltaTime, Director::kDuration);
    if (m_cursor >= Director::kDuration) {
      m_playing = false;
    }
  }
  DrawTimeline();
  if (ImGui::SliderFloat("再生位置", &m_cursor, 0.0f, Director::kDuration, "%.2f 秒",
                         ImGuiSliderFlags_AlwaysClamp)) {
    m_preview = true;
    m_playing = false;
  }
  if (ImGui::Button("前のキー")) {
    SelectKey(m_selected - 1);
  }
  ImGui::SameLine();
  if (ImGui::Button("次のキー")) {
    SelectKey(m_selected + 1);
  }
  ImGui::SameLine();
  if (ImGui::Button("選択キーへ移動")) {
    SelectKey(m_selected);
  }
  ImGui::SameLine();
  ImGui::Text("%d / %d", m_selected + 1, static_cast<int>(m_keys.size()));

  auto &key = m_keys[m_selected];
  bool changed = false;
  float elapsed = key.time + Director::kLeadIn;
  if (m_selected > 0 && m_selected + 1 < static_cast<int>(m_keys.size())) {
    const float lower = m_keys[m_selected - 1].time + Director::kLeadIn + 0.01f;
    const float upper = m_keys[m_selected + 1].time + Director::kLeadIn - 0.01f;
    ImGui::BeginDisabled(lower >= upper);
    changed = ImGui::DragFloat("時刻", &elapsed, 0.01f, lower, upper, "%.2f 秒",
                               ImGuiSliderFlags_AlwaysClamp);
    ImGui::EndDisabled();
    if (changed) {
      key.time = elapsed - Director::kLeadIn;
    }
  } else {
    ImGui::Text("端点  %.2f 秒", elapsed);
  }
  changed |= ImGui::DragFloat3("視点 XYZ", &key.eye.x, 0.025f, 0, 0, "%.3f");
  changed |= ImGui::DragFloat3("注視点 XYZ", &key.target.x, 0.025f, 0, 0, "%.3f");
  if (ImGui::Button("全キーを初期値に戻す")) {
    m_keys = m_defaults;
    changed = true;
  }
  if (changed) {
    ApplyKeys(director);
    SelectKey(m_selected);
  }
}

void DebugTitleInspector::DrawLayout(core::GameContext &ctx, Director &director) {
  if (!ctx.textRenderer || m_active) {
    return;
  }
  const auto *current = ctx.textRenderer->FindPerspectiveGroup(kSheetPerspectiveGroup);
  if (!current) {
    return;
  }
  auto sheet = *current;
  float left = kSheetLeft + sheet.debugOffsetX;
  float top = kSheetTop + sheet.debugOffsetY;
  bool changed = ImGui::DragFloat("紙面 X", &left, 1.0f);
  changed |= ImGui::DragFloat("紙面 Y", &top, 1.0f);
  changed |= ImGui::SliderFloat("紙面の倍率", &sheet.debugScale, 0.5f, 1.5f, "%.2f",
                                ImGuiSliderFlags_AlwaysClamp);
  changed |= ImGui::SliderFloat("紙面の傾き", &sheet.rotateYDeg, -55.0f, 55.0f, "%.1f 度",
                                ImGuiSliderFlags_AlwaysClamp);
  ImGui::Separator();
  auto &refs = director.m_refs;
  bool logo = ImGui::DragFloat("ロゴ右端", &refs.logoMenuRight, 1.0f);
  logo |= ImGui::DragFloat("ロゴ上端", &refs.logoMenuTop, 1.0f);
  logo |= ImGui::SliderFloat("文字サイズ", &refs.logoMenuFontSize, 16.0f, 150.0f, "%.1f",
                             ImGuiSliderFlags_AlwaysClamp);
  if (ImGui::Button("配置を初期値に戻す")) {
    left = kSheetLeft;
    top = kSheetTop;
    sheet.debugScale = 1.0f;
    sheet.rotateYDeg = kSheetTiltDeg;
    refs.logoMenuRight = kLogoRight;
    refs.logoMenuTop = kLogoTop;
    refs.logoMenuFontSize = kLogoFontSize;
    changed = true;
    logo = true;
  }
  if (changed) {
    sheet.debugOffsetX = left - kSheetLeft;
    sheet.debugOffsetY = top - kSheetTop;
    ctx.textRenderer->SetPerspectiveGroup(kSheetPerspectiveGroup, sheet);
  }
  if (logo) {
    director.MeasureMenuLogo(ctx);
    director.UpdateMenuLayoutAndOpacity(ctx, Director::kTimelineEnd, true);
  }
}

bool DebugTitleInspector::UpdatePreview(core::GameContext &ctx, scenes::TitleScene &scene) {
  if (!m_requested && !m_active) {
    return false;
  }
  auto &director = *scene.m_cinematicDirector;
  if (m_requested) {
    m_requested = false;
    if (!m_active) {
      if (const auto *camera = ctx.world.Get<components::Camera>(scene.m_cameraEntity)) {
        m_savedFov = camera->fov;
      }
      if (const auto *globe = ctx.world.Get<components::Transform>(scene.m_globeEntity)) {
        m_savedGlobeRotation = globe->rotation;
      }
      m_savedTime = director.m_time;
      m_savedClock = director.m_sceneClock;
      m_active = true;
      director.m_finished = false;
      scene.m_menuSheet->SetVisible(ctx, false);
    }
    if (m_cursor < director.m_time || m_cursor - director.m_time > 0.10f) {
      director.m_clubTrailSamples.clear();
      director.m_approachLightSamples.clear();
    }
    director.m_time = m_cursor;
    director.m_sceneClock = m_cursor;
    director.ApplyFrame(ctx, m_cursor - Director::kLeadIn, 0.0f);
    return true;
  }

  m_active = false;
  m_preview = false;
  m_playing = false;
  director.m_time = m_savedTime;
  director.m_sceneClock = m_savedClock;
  director.m_clubTrailSamples.clear();
  director.m_approachLightSamples.clear();
  director.ApplyFrame(ctx, m_savedTime - Director::kLeadIn, 0.0f);
  if (scene.m_state == scenes::TitleScene::TitleState::MainMenu) {
    if (auto *camera = ctx.world.Get<components::Camera>(scene.m_cameraEntity)) {
      camera->fov = m_savedFov;
    }
    if (auto *globe = ctx.world.Get<components::Transform>(scene.m_globeEntity)) {
      globe->rotation = m_savedGlobeRotation;
    }
    if (auto *renderer = ctx.world.Get<components::MeshRenderer>(scene.m_globeEntity)) {
      renderer->articleOverlayUv = {};
    }
    director.HideIntroEffects(ctx);
    director.m_finished = true;
    director.m_biomes.Reset(ctx);
    director.ResetTitlePostProcess(ctx);
    director.UpdateMenuLayoutAndOpacity(ctx, Director::kTimelineEnd, true);
  }
  scene.m_menuSheet->SetVisible(ctx, true);
  return false;
}
} // namespace game::debug
