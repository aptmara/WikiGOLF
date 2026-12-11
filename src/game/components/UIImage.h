#pragma once
/**
 * @file UIImage.h
 * @brief UI画像コンポーネント
*/

#include <DirectXMath.h>
#include <d3d11.h>
#include <string>

namespace game::components {

/** @brief UI画像コンポーネント*/
struct UIImage {
  std::string texturePath; ///< 画像パス（resourcesフォルダからの相対パス）
  ID3D11ShaderResourceView *textureSRV =
      nullptr; ///< テクスチャ用 (Raw Pointer)

  float x = 0.0f;      ///< X座標
  float y = 0.0f;      ///< Y座標
  float width = 0.0f;  ///< 幅（0 = 自動サイズ）
  float height = 0.0f; ///< 高さ（0 = 自動サイズ）

  float rotation = 0.0f; ///< 回転角（ラジアン）
  float alpha = 1.0f;    ///< 画像固有の透明度（0.0-1.0）
  float opacity = 1.0f;  ///< 親UI演出から乗算する透明度（0.0-1.0）
  bool grayscaleTint = false; ///< グレースケール化してからtintColorで染色するか
  DirectX::XMFLOAT4 tintColor = {1.0f, 1.0f, 1.0f, 1.0f};

  bool visible = true; ///< 表示可否
  int layer = 0;       ///< レイヤー（大きいほど前面）
  /** @brief 傾けて描くまとまりの番号（0 = 傾けない。TextRenderer::SetPerspectiveGroup） */
  int perspectiveGroup = 0;

  /** @brief テクスチャを持っているか*/
  bool HasTexture() const { return textureSRV != nullptr || !texturePath.empty(); }

  /** @brief 簡易コンストラクタ*/
  static UIImage Create(const std::string &path, float x, float y) {
    UIImage ui;
    ui.texturePath = path;
    ui.x = x;
    ui.y = y;
    return ui;
  }
};

} // namespace game::components
