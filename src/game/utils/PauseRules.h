#pragma once

namespace game::utils {

/** @brief Esc でマップが閉じたときだけ、同じ入力でのポーズを抑止します。 */
constexpr bool ShouldPauseOnEscape(bool pauseAllowed, bool wasMapView,
                                   bool isMapView) {
  const bool mapClosed = wasMapView && !isMapView;
  return pauseAllowed && !mapClosed;
}

} // namespace game::utils
