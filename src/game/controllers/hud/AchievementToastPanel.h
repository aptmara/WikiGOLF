#pragma once
/**
 * @file AchievementToastPanel.h
 * @brief 実績解除時に画面右下へ積み重ねて表示するトースト通知パネル
 * @details シーンに紐づかない独立コントローラ。AchievementManagerからのみ
 *          呼び出される。スタック先頭（最前面）のみが表示タイマーを進め、
 *          消えると次のトーストが繰り上がる＝「上から順に消える」演出になる。
*/

#include "../../ui/UiParts.h"
#include <string>
#include <vector>

namespace graphics {
class TextRenderer;
}

namespace game::controllers::hud {

/** @brief 右下スタック型の実績解除トースト通知。*/
class AchievementToastPanel {
public:
  /** @brief トーストの部品を作る入れ物を先に受け取ります。部品はPushToastで作ります。*/
  void SetParts(game::ui::UiParts parts);

  /** @brief 新規解除トーストをスタック最前面へ追加します。*/
  void PushToast(const std::wstring &name, const std::wstring &description);

  /** @brief 毎フレーム呼び出し、位置・明るさ・表示タイマーを更新します。*/
  void Update(float dt);

  /** @brief 全UI描画パス・シーンオーバーレイの後に呼び出し、
   *         どの要素よりも手前へ直接描画します。*/
  void Render(graphics::TextRenderer &renderer) const;

  /** @brief 生成した全部品を破棄します。*/
  void Shutdown();

private:
  struct ToastEntry {
    game::ui::TextPart background;
    game::ui::TextPart title;
    game::ui::TextPart description;
    std::wstring name;
    std::wstring descriptionText;
    float age = 0.0f;         ///< 先頭に立ってからの経過時間
    float fadeProgress = 0.0f; ///< 0=不透明, 1=消滅
    bool fadingOut = false;
    float currentY = 0.0f;    ///< 補間中のY座標（スタック移動を滑らかに）
    float currentBrightness = 1.0f; ///< 補間中の明るさ倍率
  };

  void SpawnParts(ToastEntry &entry);
  void ApplyVisualState(ToastEntry &entry, float targetY,
                        float targetBrightness, float dt);
  void DestroyEntry(ToastEntry &entry);

  std::vector<ToastEntry> m_active;
  game::ui::UiParts m_parts;
};

} // namespace game::controllers::hud
