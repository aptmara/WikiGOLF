/**
 * @file UiParts.cpp
 * @brief HUD用の文字・画像・ゲージ部品の実装
*/

#include "UiParts.h"
#include "../../ecs/World.h"
#include <algorithm>

namespace game::ui {

game::components::UIText *TextPart::Find() const {
  if (!m_world) return nullptr;
  return m_world->Get<game::components::UIText>(m_entity);
}

void TextPart::SetText(std::wstring text) {
  if (auto *ui = Find()) ui->text = std::move(text);
}

void TextPart::SetY(float y) {
  if (auto *ui = Find()) ui->y = y;
}

void TextPart::SetBounds(float x, float y, float width, float height) {
  if (auto *ui = Find()) {
    ui->x = x;
    ui->y = y;
    ui->width = width;
    ui->height = height;
  }
}

void TextPart::SetColor(const DirectX::XMFLOAT4 &color) {
  if (auto *ui = Find()) ui->style.color = color;
}

void TextPart::SetBackgroundColor(const DirectX::XMFLOAT4 &color) {
  if (auto *ui = Find()) ui->style.bgColor = color;
}

void TextPart::SetVisible(bool visible) {
  if (auto *ui = Find()) ui->visible = visible;
}

void TextPart::SetOpacity(float opacity) {
  if (auto *ui = Find()) ui->opacity = opacity;
}

bool TextPart::IsValid() const { return Find() != nullptr; }

game::components::UIImage *ImagePart::Find() const {
  if (!m_world) return nullptr;
  return m_world->Get<game::components::UIImage>(m_entity);
}

void ImagePart::SetTexture(std::string path) {
  if (auto *ui = Find()) ui->texturePath = std::move(path);
}

void ImagePart::SetVisible(bool visible) {
  if (auto *ui = Find()) ui->visible = visible;
}

void ImagePart::SetOpacity(float opacity) {
  if (auto *ui = Find()) ui->opacity = opacity;
}

bool ImagePart::IsValid() const { return Find() != nullptr; }

game::components::UIBarGauge *BarGaugePart::Find() const {
  if (!m_world) return nullptr;
  return m_world->Get<game::components::UIBarGauge>(m_entity);
}

void BarGaugePart::SetVisible(bool visible) {
  if (auto *ui = Find()) ui->isVisible = visible;
}

void BarGaugePart::SetOpacity(float opacity) {
  if (auto *ui = Find()) ui->opacity = opacity;
}

bool BarGaugePart::IsValid() const { return Find() != nullptr; }

TextPart UiParts::AddText(const game::components::UIText &initial) {
  if (!m_world) return {};
  const ecs::Entity entity = m_world->CreateEntity();
  m_world->Add<game::components::UIText>(entity) = initial;
  m_texts.emplace_back(m_world, entity);
  return m_texts.back();
}

ImagePart UiParts::AddImage(const game::components::UIImage &initial) {
  if (!m_world) return {};
  const ecs::Entity entity = m_world->CreateEntity();
  m_world->Add<game::components::UIImage>(entity) = initial;
  m_images.emplace_back(m_world, entity);
  return m_images.back();
}

BarGaugePart UiParts::AddBarGauge(const game::components::UIBarGauge &initial) {
  if (!m_world) return {};
  const ecs::Entity entity = m_world->CreateEntity();
  m_world->Add<game::components::UIBarGauge>(entity) = initial;
  m_gauges.emplace_back(m_world, entity);
  return m_gauges.back();
}

template <typename Part>
void UiParts::RemoveFrom(std::vector<Part> &parts, Part &part) {
  const auto found = std::find(parts.begin(), parts.end(), part);
  if (found == parts.end()) return;
  m_world->DestroyEntity(found->m_entity);
  parts.erase(found);
  part = Part{};
}

void UiParts::Remove(TextPart &part) { RemoveFrom(m_texts, part); }
void UiParts::Remove(ImagePart &part) { RemoveFrom(m_images, part); }
void UiParts::Remove(BarGaugePart &part) { RemoveFrom(m_gauges, part); }

void UiParts::SetVisible(bool visible) {
  for (TextPart &part : m_texts) part.SetVisible(visible);
  for (ImagePart &part : m_images) part.SetVisible(visible);
  for (BarGaugePart &part : m_gauges) part.SetVisible(visible);
}

void UiParts::SetOpacity(float opacity) {
  for (TextPart &part : m_texts) part.SetOpacity(opacity);
  for (ImagePart &part : m_images) part.SetOpacity(opacity);
  for (BarGaugePart &part : m_gauges) part.SetOpacity(opacity);
}

void UiParts::DestroyAll() {
  if (m_world) {
    for (const TextPart &part : m_texts) m_world->DestroyEntity(part.m_entity);
    for (const ImagePart &part : m_images) m_world->DestroyEntity(part.m_entity);
    for (const BarGaugePart &part : m_gauges) m_world->DestroyEntity(part.m_entity);
  }
  m_texts.clear();
  m_images.clear();
  m_gauges.clear();
}

} // namespace game::ui
