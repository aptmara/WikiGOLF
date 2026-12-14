#pragma once
/** @file TitleMenuLayout.h
 * @brief 1280×720の仮想画面上の座標と寸法。角度は度、時間は秒。
 */
#include "../../core/ScreenConstants.h"
#include <DirectXMath.h>

namespace game::scenes::title_menu {
constexpr float kScreenWidthPercent = core::kVirtualScreenWidth / 100.0f; ///< 仮想画面幅の1%。
constexpr float kLogoRight = core::kVirtualScreenWidth * 0.97f;
constexpr float kLogoTop = core::kVirtualScreenHeight * 0.03f;
constexpr float kLogoFontSize = 5.4f * kScreenWidthPercent;

constexpr float kSheetLeft = 4.0f * kScreenWidthPercent;
constexpr float kSheetTop = 180.0f;
constexpr float kSheetWidth = 33.0f * kScreenWidthPercent;
constexpr float kSheetHeight = 458.0f;
constexpr float kSheetTiltDeg = 14.0f;
constexpr float kSheetPerspective = 80.0f * kScreenWidthPercent;
constexpr int kSheetPerspectiveGroup = 1;

constexpr float kSheetBorder = 0.25f * kScreenWidthPercent;
constexpr float kPadTop = 1.6f * kScreenWidthPercent;
constexpr float kPadSide = 2.2f * kScreenWidthPercent;
constexpr float kContentLeft = kSheetLeft + kSheetBorder + kPadSide;
constexpr float kContentWidth = kSheetWidth - 2.0f * (kSheetBorder + kPadSide);
constexpr float kHeadingFontSize = 3.0f * kScreenWidthPercent;

constexpr float kSearchButtonWidth = 77.0f;
constexpr float kSearchHeight = 48.0f;
constexpr float kSearchTextLeft = 49.0f;
constexpr float kSearchFontSize = 21.0f;
constexpr float kSearchCenterY = kSearchHeight * 0.5f;
constexpr float kSearchTextTop = kSearchCenterY - kSearchFontSize * 0.5f;

constexpr float kLinkGap = 0.75f * kScreenWidthPercent;
constexpr float kLinkPaddingY = 0.85f * kScreenWidthPercent;
constexpr float kLinkPaddingX = 1.4f * kScreenWidthPercent;
constexpr float kLinkFontSize = 1.9f * kScreenWidthPercent;
constexpr float kLinkEdge = 0.2f * kScreenWidthPercent;
constexpr float kLinkHeight = kLinkFontSize + 2.0f * kLinkPaddingY + kLinkEdge;
constexpr float kLinkRadius = 0.5f * kScreenWidthPercent;

constexpr float kPreviewWidth = 368.0f;
constexpr float kPreviewImageHeight = 0.0f;
constexpr float kPreviewGap = 26.0f;
constexpr float kPreviewShowSec = 0.2f;
constexpr float kPreviewLeaveSec = 0.3f;

constexpr float kSearchStart = 0.05f; ///< TitleMenuSheet::kIntroAnchor からの経過秒数。
constexpr float kSheetOpen = 2.95f;
constexpr float kFirstLinkDelay = 0.26f;
constexpr float kLinkStagger = 0.07f;
constexpr float kLinkDuration = 0.55f;
constexpr float kLinkOffsetX = -18.0f;
constexpr float kFirstTagDelay = 0.62f;
constexpr float kTagStagger = 0.05f;
constexpr float kInputEnabled = 3.85f;
constexpr float kIntroEnd = 4.4f;

constexpr float kRingSize = 9.0f * kScreenWidthPercent;
constexpr float kRingLine = 0.35f * kScreenWidthPercent;
constexpr float kRingDuration = 0.70f;
constexpr float kRingStagger = 0.12f;

constexpr float kFlashCx = 640.0f;
constexpr float kFlashCy = 345.0f;
constexpr float kFlashBase = 10.0f * kScreenWidthPercent;
constexpr float kFlashDelay = 0.16f;
constexpr float kFlashDuration = 0.90f;

inline constexpr DirectX::XMFLOAT4 kLinkBlue{0.165f, 0.310f, 0.659f, 1.0f}; // #2a4fa8
inline constexpr DirectX::XMFLOAT4 kLinkFace{0.914f, 0.929f, 0.965f, 1.0f}; // #e9edf6
inline constexpr DirectX::XMFLOAT4 kLinkFaceOn{1.0f, 1.0f, 1.0f, 1.0f};
inline constexpr DirectX::XMFLOAT4 kInk{0.125f, 0.129f, 0.133f, 1.0f};  // #202122
inline constexpr DirectX::XMFLOAT4 kMute{0.329f, 0.349f, 0.365f, 1.0f}; // #54595d
inline constexpr DirectX::XMFLOAT4 kNoHintOnColor{0.80f, 0.20f, 0.20f, 1.0f};
inline constexpr DirectX::XMFLOAT4 kNoHintOffTrack{0.784f, 0.800f, 0.820f, 1.0f}; // #c8ccd1
} // namespace game::scenes::title_menu
