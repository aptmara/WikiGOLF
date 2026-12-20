#pragma once
/**
 * @file GoalNoticePanel.h
 * @brief 記事到着の演出中に右上へ出す、ゲーム中と同じ現在地・ゴールの表示
*/

#include "../ui/UiParts.h"
#include "../utils/GoalNoticeRules.h"
#include "hud/CourseInfoPanel.h"
#include <string>
#include <vector>

namespace game::controllers {

/**
 * @brief 記事到着の演出中、右上にゲーム中と同じ現在地・ゴールの表示を出します。
 * @details ゲーム中のHUDと同じ CourseInfoPanel を使うので、演出が終わってHUDが
 *          戻っても見た目が変わりません。帰属表示もこのパネルに含まれます。
 *          道のりの演出は GoalRouteEffect が担当します。
*/
class GoalNoticePanel {
public:
  /** @brief パネルに表示する内容です。*/
  struct Content {
    bool useVeil = false; ///< 紙を出せないとき、代わりに紙面色で画面を覆います
    std::wstring currentTitle; ///< 到着した記事
    std::wstring goalTitle;
  };

  /**
   * @brief 右上の表示と、必要なら紙の代わりの幕を作ります。
   * @param courseInfoParts 右上の現在地・ゴール表示の部品を作る入れ物です。
   * @param veilParts 紙の代わりの幕を作る入れ物です。
*/
  void Initialize(game::ui::UiParts courseInfoParts,
                  game::ui::UiParts veilParts, const Content &content);

  /** @brief 経過時間に合わせて、右上の表示を出し、紙の代わりの幕を薄くします。*/
  void Update(float elapsed, const utils::ArticleArrivalTiming &timing);

  /** @brief 生成した部品をすべて破棄します。*/
  void Shutdown();

private:
  hud::CourseInfoPanel m_courseInfo;
  float m_courseInfoOpacity = 1.0f; ///< 右上のゴール表示の不透明度
  game::ui::UiParts m_veilParts;
  game::ui::TextPart m_veil;
};

} // namespace game::controllers
