#pragma once
/**
 * @file ResourceManager.h
 * @brief 統合リソース管理クラス
*/

#include "../audio/AudioClip.h"
#include "../graphics/Mesh.h"
#include "../graphics/Shader.h"
#include "ResourcePool.h"
#include <string>
#include <unordered_map>
#include <wrl/client.h>


namespace graphics {
class GraphicsDevice;
}

namespace resources {

using MeshHandle = core::ResourceHandle<graphics::Mesh>;
using ShaderHandle = core::ResourceHandle<graphics::Shader>;
using AudioHandle = core::ResourceHandle<audio::AudioClip>;

class ResourceManager {
public:
  ResourceManager(graphics::GraphicsDevice &device);
  ~ResourceManager() = default;

  /**
   * @brief メッシュをロード（キャッシュ時は既存ハンドルを返す）
   * @param path ファイルパス または "builtin/cube" などの特殊コマンド
   */
  MeshHandle LoadMesh(const std::string &path);

  /** @brief 動的にメッシュを作成して登録 */
  MeshHandle CreateDynamicMesh(const std::string &name,
                               const std::vector<graphics::Vertex> &vertices,
                               const std::vector<uint32_t> &indices);

  /**
   * @brief CPUスキニング結果を毎フレーム書き込める動的メッシュを作成する
   * @details 名前キャッシュは行わない（呼び出し側がハンドルを保持する
   *          エンティティ専属メッシュ、例: スケルタルアニメーション用モデル）
  */
  MeshHandle
  CreateDynamicSkinnedMesh(const std::vector<graphics::Vertex> &initialVertices,
                          const std::vector<uint32_t> &indices);

  /** @brief シーン専用の動的メッシュを名前検索とリソースプールから取り除く。 */
  void ReleaseDynamicMesh(MeshHandle handle);

  /** @brief キャッシュ済みメッシュを取得（存在しない場合は無効ハンドル） */
  MeshHandle FindMesh(const std::string &name) const;

  /** @brief メッシュを取得（レンダリングループ用） */
  graphics::Mesh *GetMesh(MeshHandle handle);

  /** @brief シェーダーをロード */
  ShaderHandle LoadShader(const std::string &name, const std::wstring &vsPath,
                          const std::wstring &psPath);

  /** @brief キャッシュされているシェーダーを取得（存在しない場合は無効ハンドルを返す） */
  ShaderHandle FindShader(const std::string &name) const;

  /** @brief シェーダーを取得 */
  graphics::Shader *GetShader(ShaderHandle handle);

  /** @brief 音声をロード（WAVのみ対応） */
  AudioHandle LoadAudio(const std::string &path);

  /** @brief 音声を取得 */
  audio::AudioClip *GetAudio(AudioHandle handle);

  /** @brief テクスチャをSRVとしてロード（キャッシュ付き） */
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>
  LoadTextureSRV(const std::string &path);

  /** @brief 複数のテクスチャを1つのTexture2DArrayとしてロード */
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>
  LoadTextureArraySRV(const std::string &name,
                      const std::vector<std::string> &paths);

  /**
   * @brief メモリ上の画像バイト列(png/jpg等)からテクスチャをSRVとしてロード（キャッシュ付き）
   * @details GLB等に埋め込まれたテクスチャをファイルに書き出さずそのまま読み込む用途。
   *          縮小時のちらつきを防ぐため、全段のミップマップを持たせる。
   * @param cacheKey キャッシュキー（同じキーなら再デコードしない）
  */
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>
  LoadTextureSRVFromMemory(const std::string &cacheKey, const void *data,
                          size_t sizeBytes);

  /** @brief モデルに埋め込まれたテクスチャ（モデルが持たないものは null）。 */
  struct ModelTextures {
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> baseColor;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> normal;
  };

  /** @brief GLB 等に埋め込まれたベースカラーと法線マップをロード（キャッシュ付き） */
  ModelTextures LoadModelTextures(const std::string &path);

  /** @brief 全リソースを解放（シーン遷移用） */
  void Clear();

  /** @brief リソース統計情報をログ出力 */
  void DumpStatistics() const;

private:
  graphics::GraphicsDevice &m_device;

  ResourcePool<graphics::Mesh> m_meshPool;
  std::unordered_map<std::string, MeshHandle> m_meshCache;

  ResourcePool<graphics::Shader> m_shaderPool;
  /** @brief シェーダーキャッシュの 1 件（登録時のパスを覚えて名前の取り違えを検出する） */
  struct ShaderCacheEntry {
    ShaderHandle handle;
    std::wstring vsPath;
    std::wstring psPath;
    bool warnedPathMismatch = false;
  };
  std::unordered_map<std::string, ShaderCacheEntry> m_shaderCache;

  ResourcePool<audio::AudioClip> m_audioPool;
  std::unordered_map<std::string, AudioHandle> m_audioCache;

  std::unordered_map<std::string,
                     Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>>
      m_textureCache;
};

} // namespace resources
