#pragma once
/**
 * @file UIImageRenderSystem.h
 * @brief UI画像描画システム
*/

#include "../../ecs/EntitiesWith.h"
#include "../../graphics/TextRenderer.h"
#include "../components/UIImage.h"
#include <algorithm>
#include <string>
#include <vector>

namespace game::systems {

/** @brief UI画像描画システム */
class UIImageRenderSystem {
public:
  explicit UIImageRenderSystem(graphics::TextRenderer &renderer)
      : m_renderer(renderer) {}

  /**
   * @brief UI画像描画を実行します。
   * @param imageEntities 描画する画像（読むだけ）
   */
  void operator()(ecs::EntitiesWith<const components::UIImage> imageEntities) {
    if (!m_renderer.IsValid())
      return;

    // 表示中のUI画像を収集
    std::vector<const components::UIImage *> images;
    imageEntities.Each(
        [&](ecs::Entity e, const components::UIImage &ui) {
          if (ui.visible) {
            images.push_back(&ui);
          }
        });

    // レイヤーごとにソート（背面から順に描画するため）
    std::sort(images.begin(), images.end(),
              [](const auto *a, const auto *b) { return a->layer < b->layer; });


    m_renderer.BeginDraw();

    for (const auto *ui : images) {
      if (!ui->HasTexture()) {
        continue;
      }

      // 描画領域の計算
      float w = 100.0f; // デフォルトサイズ
      if (ui->width > 0) {
        w = ui->width;
      }
      float h = 100.0f;
      if (ui->height > 0) {
        h = ui->height;
      }
      D2D1_RECT_F rect = D2D1::RectF(ui->x, ui->y, ui->x + w, ui->y + h);

      if (ui->textureSRV) {
        // 既存テクスチャで描画
        m_renderer.RenderImage(ui->textureSRV, rect, ui->alpha * ui->opacity,
                               ui->rotation, ui->grayscaleTint, ui->tintColor);
      } else {
        // ファイルテクスチャで描画
        std::string path;
        if (ui->texturePath.find("Assets/") == 0) {
          path = ui->texturePath;
        } else {
          path = "Assets/textures/" + ui->texturePath;
        }
        m_renderer.RenderImage(path, rect, ui->alpha * ui->opacity,
                               ui->rotation, ui->grayscaleTint, ui->tintColor);
      }
    }

    m_renderer.EndDraw();
  }

private:
  graphics::TextRenderer &m_renderer;
};

} // namespace game::systems
