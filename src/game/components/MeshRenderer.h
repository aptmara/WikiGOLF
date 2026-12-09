#pragma once
/**
 * @file MeshRenderer.h
 * @brief MeshRenderer Component
*/

#include "../../resources/ResourceManager.h"
#include <d3d11.h>
#include <wrl/client.h>

namespace game::components {

/** @brief 描画時のブレンドモード*/
enum class BlendMode {
    Opaque,     ///< 不透明
    Alpha,      ///< 標準的なアルファブレンド (SrcAlpha, InvSrcAlpha)
    Multiply,   ///< 乗算 (DestColor * SrcColor)
    Add         ///< 加算 (DestColor + SrcColor)
};

/**
 * @brief ミニマップ（俯瞰オフスクリーン）描画時の扱い
 * @details デフォルトは除外。ミニマップに映すオブジェクトは地形タイルと
 *          記事オーバーレイタイルのみに限定するための明示フラグ。
*/
enum class MinimapRenderMode {
    None,         ///< ミニマップには描画しない（デフォルト）
    VertexColor,  ///< 頂点カラーのみで描画（Texture2DArrayはサンプルしない。地形ベースメッシュ用）
    Textured,     ///< Texture2Dをサンプルして描画（記事オーバーレイタイル用）
};

constexpr bool IsMinimapRenderable(MinimapRenderMode mode) {
  return mode != MinimapRenderMode::None;
}

struct MeshRenderer {
  resources::MeshHandle mesh;
  // ミニマップ専用の簡略化メッシュ（既定は無効＝ミニマップ描画対象から除外）。
  // 本描画には一切使用しない。地形/オーバーレイタイル生成時にのみ設定される。
  resources::MeshHandle minimapMesh = resources::MeshHandle::Invalid();
  resources::ShaderHandle shader;
  bool isVisible = true;
  DirectX::XMFLOAT4 color = {1.0f, 1.0f, 1.0f, 1.0f}; // マテリアルカラー

  // テクスチャ（オプション）
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> textureSRV;
  bool hasTexture = false;
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> normalMapSRV;
  bool hasNormalMap = false;

  // 追加フラグ（シェーダー用）
  DirectX::XMFLOAT4 customFlags = {0, 0, 0, 0};
  // Basic シェーダーで color.w を描画率とするドット状フェードを有効にする。
  bool usesDitherFade = false;
  bool isTransparent = false;
  BlendMode blendMode = BlendMode::Opaque;
  // Basic シェーダーで、カップの開口部をくり抜いて描くか（地表の記事オーバーレイ用）
  bool clipsGolfCupOpening = false;

  // 0以下なら距離LODを無効化する。フラスタムカリングは常に適用される。
  float maxDrawDistance = 0.0f;
  float boundsScale = 1.0f;
  // 半透明は遠くで描画を打ち切るが、それを受けないか（遠くの着地点を示す予測表示など）。
  bool keepsVisibleAtDistance = false;

  // ミニマップ描画対象への登録（デフォルトは除外）
  MinimapRenderMode minimapMode = MinimapRenderMode::None;

  // 本描画で描くか。false ならミニマップだけに使う（地形に焼き込んだ記事オーバーレイなど）。
  bool drawInMainPass = true;

  /** @brief 両面描画を有効にするか */
  bool twoSided = false;

  /** @brief シャドウマップへ影を投影するか */
  bool castShadow = true;

  // 他の物より必ず手前に描くか。深度を手前の狭い範囲へ詰めて最後に描くので、
  // この指定の物どうしの前後関係は保ったまま、紙や地形に埋まらない（演出の旗など）。
  bool drawsInFront = false;

  // 地形シェーダー用: 地表に乗算で重ねる記事テクスチャ。
  // 以前は同じ形のメッシュをもう一枚、乗算ブレンドで重ね描きしていたのを、地形の描画で一緒に行う。
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> articleOverlaySRV;
  // ワールド座標→記事テクスチャ UV。u = x * X + 0.5、v = z * Y + Z。W は未使用。
  DirectX::XMFLOAT4 articleOverlayUv = {0, 0, 0, 0};

  // 地形タイルの XZ 範囲（minX, minZ, maxX, maxZ）。カップに掛かるタイルだけ
  // くり抜き付きで深度を書くために使う。未設定（max <= min）なら常にくり抜き付き。
  DirectX::XMFLOAT4 terrainBoundsXZ = {0, 0, 0, 0};
};

} // namespace game::components
