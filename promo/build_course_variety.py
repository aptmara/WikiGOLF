# -*- coding: utf-8 -*-
"""「記事ごとにコースが生まれる」サムネイル（コースを真上から見た帯を並べる）。

コースは tools/CoursePreviewDump（ゲームと同じ生成処理）で作り、tools/course_preview_render.py で描く。
使い方: python build_course_variety.py <ダンプの親フォルダ> <出力PNG>
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

MAIN_REPO = Path(r"C:\Users\aptma\Downloads\WikiGOLF")
sys.path.insert(0, str(MAIN_REPO / "tools"))
import course_preview_render as cpr  # noqa: E402

FONT = str(MAIN_REPO / "Assets" / "Fonts" / "Kiwi_Maru" / "KiwiMaru-Medium.ttf")
W, H = 1920, 1080
NAVY = (13, 22, 48); GOLD = (236, 205, 110)
# (記事, 描き始める位置m) 見た目の違う地形が入る範囲を選んだ
COURSES = [("ゴルフ", 150), ("富士山", 105), ("古代エジプト", 170), ("数学", 110)]
STRIP_W, GAP, TOP, BOTTOM = 392, 56, 196, 60
STRIP_H = H - TOP - BOTTOM
PPM_RENDER = 8.0


def font(size):
    return ImageFont.truetype(FONT, size)


def strip(dump_root, title, top_m):
    d = Path(dump_root) / title
    length = STRIP_H / STRIP_W * 80.0
    img, meta = cpr.render(d, PPM_RENDER, top_m, length, 0.0)
    img = img.resize((STRIP_W, STRIP_H), Image.LANCZOS)
    # 記事ページそのもの（白い紙に記事テクスチャ）
    art = Image.open(d / "article.png")
    aw, ah = art.size; D = meta["fieldDepth"]
    page = art.crop((0, int(top_m / D * ah), aw, int((top_m + length) / D * ah))).convert("RGBA")
    paper = Image.new("RGBA", page.size, (250, 249, 244, 255))
    paper.alpha_composite(page)
    paper = paper.convert("RGB").resize((STRIP_W, STRIP_H), Image.LANCZOS)
    # 上の 3 割は記事のまま、そこから下へ向かってコースに変わる（斜めの境目）
    yy, xx = np.mgrid[0:STRIP_H, 0:STRIP_W].astype(np.float32)
    edge = STRIP_H * 0.30 + (xx - STRIP_W / 2) * 0.35
    t = np.clip((yy - edge) / 70.0 + 0.5, 0, 1)
    mask = Image.fromarray((t * 255).astype(np.uint8), "L")
    out = Image.composite(img, paper, mask)
    # 境目に沿った光の筋
    glow = np.exp(-((yy - edge) / 6.0) ** 2) * 0.55
    arr = np.asarray(out, dtype=np.float32)
    arr = arr + glow[..., None] * (np.array(GOLD, dtype=np.float32) - arr)
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8))


def build(dump_root, out_path):
    bg = Image.new("RGB", (W, H), NAVY)
    # 背景に、ゆるい光のにじみ
    glow = Image.new("L", (W, H), 0)
    ImageDraw.Draw(glow).ellipse((W * 0.15, -H * 0.4, W * 0.85, H * 0.55), fill=70)
    glow = glow.filter(ImageFilter.GaussianBlur(160))
    bg = Image.composite(Image.new("RGB", (W, H), (40, 62, 112)), bg, glow)
    canvas = bg.convert("RGBA")

    total = len(COURSES) * STRIP_W + (len(COURSES) - 1) * GAP
    x = (W - total) // 2
    label_font = font(30)
    for title, top_m in COURSES:
        s = strip(dump_root, title, top_m).convert("RGBA")
        # 影
        sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        ImageDraw.Draw(sh).rounded_rectangle((x - 2, TOP + 12, x + STRIP_W + 2, TOP + STRIP_H + 16), 22, fill=(0, 0, 0, 170))
        canvas = Image.alpha_composite(canvas, sh.filter(ImageFilter.GaussianBlur(14)))
        m = Image.new("L", (STRIP_W, STRIP_H), 0)
        ImageDraw.Draw(m).rounded_rectangle((0, 0, STRIP_W - 1, STRIP_H - 1), 20, fill=255)
        canvas.paste(s, (x, TOP), m)
        d = ImageDraw.Draw(canvas)
        d.rounded_rectangle((x, TOP, x + STRIP_W - 1, TOP + STRIP_H - 1), 20, outline=GOLD + (255,), width=3)
        # 記事名の札
        l, t, r, b = d.textbbox((0, 0), title, font=label_font)
        tw, th = r - l, b - t
        bx0 = x + (STRIP_W - tw) // 2 - 22; by0 = TOP + STRIP_H - th - 46
        d.rounded_rectangle((bx0, by0, bx0 + tw + 44, by0 + th + 26), 16, fill=NAVY + (232,), outline=GOLD + (255,), width=2)
        d.text((bx0 + 22 - l, by0 + 13 - t), title, font=label_font, fill=(255, 255, 255, 255))
        x += STRIP_W + GAP

    d = ImageDraw.Draw(canvas)

    def center(text, y, size, fill, stroke=0):
        f = font(size); l, t, r, b = d.textbbox((0, 0), text, font=f)
        d.text(((W - (r - l)) // 2 - l, y - t), text, font=f, fill=fill, stroke_width=stroke, stroke_fill=NAVY)

    center("記事の数だけコースがある", 62, 84, (255, 255, 255, 255), 4)
    canvas = canvas.convert("RGB")
    canvas.save(out_path)
    canvas.resize((1280, 720), Image.LANCZOS).save(Path(out_path).with_name(Path(out_path).stem + "_1280.png"))
    print(out_path)


if __name__ == "__main__":
    build(sys.argv[1], sys.argv[2])
