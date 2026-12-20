#pragma once
/**
 * @file AimDistancePanel.h
 * @brief エイムピンまでの距離を縦グラフで示すHUDパネル
 * @details 画面中央右に、現在クラブのフルスイング基準飛距離を満尺とした縦バーを
 *          表示する。バー右側にはエイムピン（中クリックで設置した狙い所）へ
 *          届くのに必要なパワーをマーカーで示し、パワーゲージをそのマーカーの
 *          高さで止めれば狙い通りに届く、という目安として使う。
 *          マーカーの高さは単純な水平距離比ではなく、高低差と風を織り込んで
 *          求めた必要パワー比(AimPinState::requiredPowerRatio)に置く。
 *          エイムピンが設置されていない間、およびパワー/インパクト以外の
 *          フェーズでは非表示にする。
*/

#include "ClubSelectionPanel.h"
#include "../../components/WikiComponents.h"
#include "../../ui/UiParts.h"

namespace game::controllers::hud {

class AimDistancePanel {
public:
  /** @brief 受け取った入れ物にバー・ラベル・ピンマーカーを作ります。*/
  void Initialize(game::ui::UiParts parts);

  /**
   * @brief 現在のショット状態に合わせて表示を更新します。
   * @param phase 現在のショットフェーズ
   * @param currentPower パワーゲージの現在位置 (0.0〜1.0)
   * @param confirmedPower 確定済みパワー (0.0〜1.0, 未確定は0.0)
   * @param aimPin 設置中のエイムピン状態（nullptrまたはactive=falseなら非表示）
   * @param currentClub 現在選択中クラブの表示用データ
*/
  void Update(game::components::ShotState::Phase phase, float currentPower,
              float confirmedPower, const game::components::AimPinState *aimPin,
              const ClubUIData &currentClub);

  /** @brief パネル全体の表示状態を変更します。*/
  void SetVisible(bool visible);

  /** @brief 生成したすべての部品を破棄します。*/
  void Shutdown();

private:
  game::ui::UiParts m_parts;
  game::ui::TextPart m_track;       ///< バー背景（枠）
  game::ui::TextPart m_fill;        ///< 現在のパワー位置までの塗り
  game::ui::TextPart m_maxLabel;    ///< 上端: クラブの最大飛距離
  game::ui::TextPart m_valueLabel;  ///< 塗り上端に追従する現在距離
  game::ui::TextPart m_pinLine;     ///< ピン距離の高さを示す横線
  game::ui::ImagePart m_pinMarker;  ///< バー右のピン形マーカー（画像）
  game::ui::TextPart m_pinLabel;    ///< ピンまでの距離テキスト
  bool m_manuallyHidden = false; ///< SetVisible(false)中はUpdateでも表示しない
};

} // namespace game::controllers::hud
