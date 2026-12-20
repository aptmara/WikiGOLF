#pragma once
/**
 * @file ClubSelectionPanel.h
 * @brief 選択中クラブと操作キーを表示するHUDパネル
*/

#include "../../ui/UiParts.h"
#include <string>
#include <vector>

namespace graphics {
class TextRenderer;
}

namespace game::controllers {

/** @brief クラブ選択UIへ渡す表示用データです。*/
struct ClubUIData {
  std::string name;
  std::string iconTexture;
  std::string shortName;
  std::string categoryEN;
  float maxPower = 0.0f;
  float baseCarryDistance = 0.0f;
};

namespace hud {

/**
 * @brief Q/E操作と選択中クラブ1本の表示を管理します。
*/
class ClubSelectionPanel {
public:
  /** @brief 受け取った入れ物に固定見出しと着弾予測ボタンを作ります。*/
  void Initialize(game::ui::UiParts parts);

  /**
   * @brief クラブ数に合わせて行を構築し、選択位置を表示へ反映します。
   * @param textRenderer クラブ名の文字サイズを決めるために文字の高さを測る描画器です。nullptrなら測らず元の大きさにします。
   * @param elapsedTime HUD開始からの経過時間です。
*/
  void Update(graphics::TextRenderer *textRenderer, float elapsedTime,
              const std::vector<ClubUIData> &clubs, int currentClubIndex);

  /** @brief ショット中のクラブ選択UIの表示状態を切り替えます。*/
  void SetShotPhaseVisible(bool shotPhase);

  /** @brief パネル全体の表示状態を変更します。*/
  void SetVisible(bool visible);

  /** @brief パネル全体へフェード透明度を適用します。*/
  void SetOpacity(float opacity);

  /** @brief パネルが生成したすべての部品を破棄します。*/
  void Shutdown();

private:
  void RebuildSelectedClub(graphics::TextRenderer *textRenderer,
                           const ClubUIData &club);
  void RemoveSelectedClub();

  game::ui::UiParts m_parts;
  game::ui::TextPart m_background;
  game::ui::ImagePart m_qKey;
  game::ui::ImagePart m_eKey;
  game::ui::ImagePart m_pinIcon;
  game::ui::TextPart m_pinHint;
  game::ui::ImagePart m_clubIcon;     ///< 選択中クラブの部品。切り替えのたびに作り直す
  game::ui::TextPart m_clubName;
  game::ui::TextPart m_clubSubName;
  int m_selectedIndex = -1;
};

} // namespace hud
} // namespace game::controllers
