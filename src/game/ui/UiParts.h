#pragma once
/**
 * @file UiParts.h
 * @brief HUDパネルが World を直接触らずに画面上の文字・画像・ゲージを扱うための部品
 * @details 部品は World へのポインタとエンティティを持つ。World は main の寿命で
 *          生きているためポインタ保持でよい。既定構築した部品や破棄後の部品への操作は何もしない。
 *          ただし World::Reset() は世代番号まで初期化するので、その後に古い部品を使うことは保証しない。
 *          名前のある関数で足りない書き換えは Edit（書き換え）と Read（読み取り）で行う。
*/

#include "../../ecs/Entity.h"
#include "../components/UIImage.h"
#include "../components/UIText.h"
#include "../components/WikiComponents.h"
#include <DirectXMath.h>
#include <string>
#include <vector>

namespace ecs {
class World;
}

namespace game::ui {

class UiParts;

/** @brief 画面上の文字1つ（UIText を持つエンティティ）*/
class TextPart {
public:
  TextPart() = default;
  TextPart(ecs::World *world, ecs::Entity entity)
      : m_world(world), m_entity(entity) {}

  void SetText(std::wstring text);
  void SetY(float y);
  void SetBounds(float x, float y, float width, float height);
  void SetColor(const DirectX::XMFLOAT4 &color);
  void SetBackgroundColor(const DirectX::XMFLOAT4 &color);
  void SetVisible(bool visible);
  void SetOpacity(float opacity);
  bool IsValid() const;

  /** @brief UIText を直接書き換える。部品が無効なら呼ばない*/
  template <typename F> void Edit(F &&change) {
    if (auto *ui = Find()) change(*ui);
  }
  /** @brief UIText を読む。部品が無効なら nullptr*/
  const game::components::UIText *Read() const { return Find(); }

  bool operator==(const TextPart &) const = default;

private:
  friend class UiParts;
  game::components::UIText *Find() const;

  ecs::World *m_world = nullptr;
  ecs::Entity m_entity = ecs::NULL_ENTITY;
};

/** @brief 画面上の画像1つ（UIImage を持つエンティティ）*/
class ImagePart {
public:
  ImagePart() = default;
  ImagePart(ecs::World *world, ecs::Entity entity)
      : m_world(world), m_entity(entity) {}

  void SetTexture(std::string path);
  void SetVisible(bool visible);
  void SetOpacity(float opacity);
  bool IsValid() const;

  template <typename F> void Edit(F &&change) {
    if (auto *ui = Find()) change(*ui);
  }
  const game::components::UIImage *Read() const { return Find(); }

  bool operator==(const ImagePart &) const = default;

private:
  friend class UiParts;
  game::components::UIImage *Find() const;

  ecs::World *m_world = nullptr;
  ecs::Entity m_entity = ecs::NULL_ENTITY;
};

/** @brief 画面上の棒ゲージ1つ（UIBarGauge を持つエンティティ）*/
class BarGaugePart {
public:
  BarGaugePart() = default;
  BarGaugePart(ecs::World *world, ecs::Entity entity)
      : m_world(world), m_entity(entity) {}

  void SetVisible(bool visible);
  void SetOpacity(float opacity);
  bool IsValid() const;

  template <typename F> void Edit(F &&change) {
    if (auto *ui = Find()) change(*ui);
  }
  const game::components::UIBarGauge *Read() const { return Find(); }

  bool operator==(const BarGaugePart &) const = default;

private:
  friend class UiParts;
  game::components::UIBarGauge *Find() const;

  ecs::World *m_world = nullptr;
  ecs::Entity m_entity = ecs::NULL_ENTITY;
};

/** @brief パネル1つ分の部品を作って持ち、まとめて消す*/
class UiParts {
public:
  UiParts() = default;
  explicit UiParts(ecs::World &world) : m_world(&world) {}

  UiParts(const UiParts &) = delete;
  UiParts &operator=(const UiParts &) = delete;
  UiParts(UiParts &&) = default;
  UiParts &operator=(UiParts &&) = default;

  TextPart AddText(const game::components::UIText &initial);
  ImagePart AddImage(const game::components::UIImage &initial);
  BarGaugePart AddBarGauge(const game::components::UIBarGauge &initial);

  /** @brief 部品1つを消し、渡した部品を無効にする。持っていない部品なら何もしない*/
  void Remove(TextPart &part);
  void Remove(ImagePart &part);
  void Remove(BarGaugePart &part);

  /** @brief 持っている部品すべての表示状態を変える*/
  void SetVisible(bool visible);
  /** @brief 持っている部品すべてへ透明度を適用する*/
  void SetOpacity(float opacity);
  void DestroyAll();

private:
  /** @brief 持っている部品の一覧から外し、エンティティを破棄する*/
  template <typename Part> void RemoveFrom(std::vector<Part> &parts, Part &part);

  ecs::World *m_world = nullptr;
  std::vector<TextPart> m_texts;
  std::vector<ImagePart> m_images;
  std::vector<BarGaugePart> m_gauges;
};

} // namespace game::ui
