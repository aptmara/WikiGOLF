#pragma once
/**
 * @file CourseInfoPanel.h
 * @brief 現在記事・目的記事・打数を右上へ表示するHUDパネル
*/

#include "../../ui/UiParts.h"
#include <string>

namespace game::components {
struct GolfGameState;
}

namespace game::controllers::hud {

/**
 * @brief コース情報パネルの部品生成と表示更新を管理します。
*/
class CourseInfoPanel {
public:
  /** @brief 受け取った入れ物にパネルを構成する部品を作ります。*/
  void Initialize(game::ui::UiParts parts);

  /**
   * @brief 現在のゲーム状態を表示へ反映します。
   * @param state 表示するWikiGolfの状態です。
*/
  void Update(const game::components::GolfGameState &state);

  /**
   * @brief 現在記事と目的記事の名前を表示へ反映します。
   * @details ゲーム状態がまだ切り替わっていない記事到着の演出中にも使います。
*/
  void SetPages(const std::wstring &currentPage,
                const std::wstring &targetPage);

  /**
   * @brief パネル全体の表示状態を変更します。
   * @param visible 表示する場合はtrueです。
*/
  void SetVisible(bool visible);

  /** @brief パネル全体へフェード透明度を適用します。*/
  void SetOpacity(float opacity);

  /** @brief パネルが生成したすべての部品を破棄します。*/
  void Shutdown();

private:
  game::ui::UiParts m_parts;
  game::ui::TextPart m_currentRule;
  game::ui::TextPart m_currentLabel;
  game::ui::TextPart m_currentPage;
  game::ui::TextPart m_targetLabel;
  game::ui::TextPart m_targetPage;
  game::ui::TextPart m_targetRule;
  game::ui::TextPart m_attribution;
  game::ui::TextPart m_scoreLabel;
  game::ui::TextPart m_scoreValue;
};

} // namespace game::controllers::hud
