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

/**
 * @brief 3D記事演出用の3ページ分のミップ付きテクスチャを生成します。
 * @param ctx ゲームコンテキスト（メインスレッド上で呼び出すこと）
 * @return 生成した3ページ分のテクスチャ一覧
 */
std::vector<TitleArticleTexture> BuildTitleArticleTextures(core::GameContext &ctx);

} // namespace game::scenes::title_cinematic
