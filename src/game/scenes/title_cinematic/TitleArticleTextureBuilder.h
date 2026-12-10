#pragma once
/**
 * @file TitleArticleTextureBuilder.h
 * @brief 3D記事ページ用の高精細Wikipedia紙面テクスチャ生成
 */

#include <DirectXMath.h>
#include <d3d11.h>
#include <vector>
#include <wrl/client.h>

namespace core {
struct GameContext;
}

namespace game::scenes::title_cinematic {

/** @brief 1枚の3D記事ページテクスチャとリンク目標位置 */
struct TitleArticleTexture {
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
  DirectX::XMFLOAT2 linkCenterUv{0.50f, 0.71875f};
};

/** @brief 3D検索バーテクスチャと入力文字範囲メタデータ */
struct TitleSearchBarTexture {
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
  float queryStartU = 0.17f;
  float queryEndU = 0.55f;
  float charCount = 3.0f;
};

/**
 * @brief 3D記事演出用のミップ付きテクスチャを生成します。
 * @param ctx ゲームコンテキスト（メインスレッド上で呼び出すこと）
 * @return 生成した記事テクスチャ一覧
 */
std::vector<TitleArticleTexture> BuildTitleArticleTextures(core::GameContext &ctx);

/**
 * @brief 3D Wikipedia検索バー用のミップ付きテクスチャを生成します。
 * @param ctx ゲームコンテキスト（メインスレッド上で呼び出すこと）
 * @return 生成した検索バーテクスチャ一覧
 */
std::vector<TitleSearchBarTexture> BuildTitleSearchBarTextures(core::GameContext &ctx);

} // namespace game::scenes::title_cinematic
