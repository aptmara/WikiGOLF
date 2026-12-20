#pragma once
/**
 * @file TutorialGuidePanel.h
 * @brief チュートリアルの案内パネル（画面左の「目次」とHUD部品の枠）
*/

#include "../../ui/UiParts.h"
#include "../../utils/RectRules.h"
#include "../../utils/TutorialGuideRules.h"
#include <array>
#include <cstdint>
#include <vector>

namespace core {
class Input;
}

namespace graphics {
class TextRenderer;
}

namespace game::controllers::hud {

/**
 * @brief チュートリアルの案内を、Wikipedia の目次ボックスの形で表示します。
 * @details 章を番号つきで並べ、済んだ章は訪問済みリンクの紫、これからの章は
 *          リンクの青で書きます。いまの章だけを開き、その下に「いますること」
 *          「補足」「使うキー」「見る場所」を出します。題の行の［隠す］を
 *          クリックすると、いますることの1行だけに縮めます。
*/
class TutorialGuidePanel {
public:
  /** @brief 段階を終えた合図を出しておく秒数。進行側の待ち時間と共有します。*/
  static constexpr float kStepClearSeconds = 0.55f;

  /**
   * @brief 受け取った入れ物に案内パネルの部品を作ります。
   * @param textRenderer 文字の高さを測る描画器です。nullptrなら文字数から見積もります。
*/
  void Initialize(game::ui::UiParts parts, graphics::TextRenderer *textRenderer);
  void Shutdown();

  /** @brief 表示内容を差し替えます。同じ内容なら何もしません。*/
  void SetContent(const game::utils::TutorialGuideContent &content);

  /** @brief 枠で示すHUD部品を切り替えます。*/
  void SetSpotlight(game::utils::TutorialSpotlight spotlight);

  /** @brief 段階を終えた合図（節番号を緑の ✓ に替える）を出します。*/
  void PlayStepClear();

  /** @brief クリックの受け付けと、表示の切り替わりの動きを進めます。*/
  void Update(const core::Input &input, float dt);

  void SetVisible(bool visible);

  /**
   * @brief このフレームのマウス操作をパネルが使ったかを返します。
   * @details パネルの上で押したボタンは、離すまでパネルのものとして扱います。
   *          そのあいだはカメラ・ショット・ピン置き・マップの移動へ渡しません。
  */
  bool IsCapturingPointer() const { return m_capturingPointer; }

  /** @brief いま縮めた表示か*/
  bool IsCollapsed() const { return m_collapsed; }

private:
  static constexpr std::size_t kMaxKeyRows = 3;

  struct KeyRowParts {
    game::ui::TextPart joiner;  ///< 直前とのつなぎ（→ など）
    game::ui::TextPart key;     ///< キーの名前（リンクの青）
    game::ui::TextPart caption; ///< その操作で起きること
  };

  struct ChapterRowParts {
    game::ui::TextPart number; ///< 章番号
    game::ui::TextPart title;  ///< 章の名前
  };

  struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    bool Contains(float px, float py) const {
      return game::utils::ContainsHalfOpen(x, y, width, height, px, py);
    }
  };

  game::ui::TextPart CreateText(int layerOffset,
                                const graphics::TextStyle &style);
  void HideAll();
  void Layout();
  /** @brief 開いた目次を並べ、下端のy座標を返します。*/
  float LayoutExpanded(bool compact);
  /** @brief 縮めた表示を並べ、下端のy座標を返します。*/
  float LayoutCollapsed();
  void Place(game::ui::TextPart &part, float x, float y, float width,
             float height);
  void ApplyOpacity();
  void ApplyColors();
  void UpdateSpotlight();
  void UpdatePointer(const core::Input &input);

  game::ui::UiParts m_parts;
  graphics::TextRenderer *m_textRenderer = nullptr;
  std::vector<game::ui::TextPart> m_texts; ///< このパネルが持つ全テキスト部品
  game::ui::TextPart m_background;
  game::ui::TextPart m_title;
  game::ui::TextPart m_toggle;
  std::array<ChapterRowParts, game::utils::kTutorialChapterCount> m_chapters{};
  game::ui::TextPart m_moreAbove; ///< 縮めた目次で、上に章があることを示す「…」
  game::ui::TextPart m_moreBelow; ///< 縮めた目次で、下に章があることを示す「…」
  game::ui::TextPart m_sectionRule; ///< 開いた節の左の細い線
  game::ui::TextPart m_sectionNumber;
  game::ui::TextPart m_headline;
  game::ui::TextPart m_detail;
  std::array<KeyRowParts, kMaxKeyRows> m_keyRows{};
  game::ui::TextPart m_lookAt; ///< 「見る場所：ミニマップ [1]」
  game::ui::TextPart m_hint;
  game::ui::TextPart m_collapsedLine; ///< 縮めたときの、いますること
  game::ui::TextPart m_spotlight;
  game::ui::TextPart m_spotlightTag; ///< 枠の角に付ける「[1]」

  game::utils::TutorialGuideContent m_content;
  game::utils::TutorialSpotlight m_spotlightTarget =
      game::utils::TutorialSpotlight::None;
  std::vector<game::ui::TextPart> m_placed; ///< いまの内容で表示している部品
  Rect m_panelRect;  ///< パネル全体（クリックを受ける範囲）
  Rect m_toggleRect; ///< 押すと開閉する範囲
  float m_enterTimer = 0.0f; ///< 内容が替わってからの秒数
  bool m_stepCleared = false;
  bool m_collapsed = false;
  bool m_toggleHovered = false;
  bool m_pressOnPanel = false;  ///< パネルの上でボタンを押し、まだ離していない
  bool m_pressOnToggle = false; ///< その押下が開閉の範囲で始まった
  bool m_capturingPointer = false;
  bool m_visible = true;
  bool m_initialized = false;
};

} // namespace game::controllers::hud
