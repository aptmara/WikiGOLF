#pragma once
/**
 * @file TitleMenuArt.h
 * @brief タイトルメニューの挿絵（検索の候補・プレビュー札）を Direct2D で描く
 *
 * 絵は見本 HTML の SVG（320x192 の座標）をそのまま写した自作の挿絵。画像ファイルは使わず、
 * 描くたびに図形から描く。UICustomDraw の描画関数の中から呼ぶ。
 */

#include <d2d1_1.h>

namespace graphics {
class TextRenderer;
}

namespace game::scenes::menu_art {

/** @brief 挿絵の種類（見本の art のキー） */
enum class Art { Flag, Ball, Cal, Map, Opt, Club, Course, Golfer, Hist, NoHint };

/** @brief 今日の日付（カレンダーの絵で使う。ローカル時刻） */
struct Today {
  int year = 2000;
  int month = 1;
  int day = 1;
  int weekday = 0; ///< 0 = 日曜
};
Today GetToday();

/** @brief 見出し用の明朝体の名前（Noto Serif JP があればそれ、無ければ游明朝） */
const char *SerifHeadingFont(bool black);

/** @brief 0xRRGGBB から色を作ります。 */
D2D1_COLOR_F Rgb(unsigned hex, float alpha = 1.0f);

/**
 * @brief 挿絵を dest の矩形に描きます（矩形の外へははみ出さない）。
 * @param cropCenter true なら絵の中央 192x192 だけを正方形に切り出す（候補の小さな絵）
 */
void DrawArt(graphics::TextRenderer &tr, Art art, const D2D1_RECT_F &dest, bool cropCenter);

/** @brief 挿絵の無い記事の「画像」アイコン（20x20 の座標を dest に拡縮）。 */
void DrawImageIcon(graphics::TextRenderer &tr, const D2D1_RECT_F &dest, const D2D1_COLOR_F &color);

/** @brief 虫眼鏡のアイコン（20x20 の座標を dest に拡縮）。 */
void DrawSearchIcon(graphics::TextRenderer &tr, const D2D1_RECT_F &dest, const D2D1_COLOR_F &color);

/** @brief 「〜 を含むページを検索」の行頭のアイコン（紙に虫眼鏡。20x20 の座標を dest に拡縮）。 */
void DrawPageSearchIcon(graphics::TextRenderer &tr, const D2D1_RECT_F &dest,
                        const D2D1_COLOR_F &color);

} // namespace game::scenes::menu_art
