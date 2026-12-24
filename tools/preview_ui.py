"""Render pixel-accurate 384x216 previews of EngDict using the EXACT generated C font bitmaps."""
from __future__ import annotations

import csv
import re
from pathlib import Path
from PIL import Image, ImageDraw

W, H = 384, 216
ROOT = Path(__file__).resolve().parent.parent


def parse_font_c(path: Path):
    txt = path.read_text(encoding="utf-8")
    # ASCII 6x12
    m = re.search(r"g_font_ascii_6x12\[95\]\[12\]\s*=\s*\{(.*?)\n\};", txt, re.S)
    ascii_g = []
    for row in re.findall(r"^\s*\{(0x[^}]+)\}", m.group(1), re.M):
        ascii_g.append([int(x.strip(), 16) for x in row.split(",")])
    # Extra cps
    m2 = re.search(r"g_font_extra_cps\[\]\s*=\s*\{(.*?)\n\};", txt, re.S)
    cps = [int(x.strip(), 16) for x in re.findall(r"0x[0-9A-Fa-f]+", m2.group(1))]
    # Extra bmps
    m3 = re.search(r"g_font_extra_bmp\[\]\s*=\s*\{(.*?)\n\};", txt, re.S)
    all_bytes = [int(x.strip(), 16) for x in re.findall(r"0x[0-9A-Fa-f]+", m3.group(1))]
    bmps = {}
    for i, cp in enumerate(cps):
        bmps[cp] = all_bytes[i * 24 : (i + 1) * 24]
    return ascii_g, bmps


def is_fullwidth(cp: int) -> bool:
    return (
        0x2E80 <= cp <= 0x9FFF
        or 0xF900 <= cp <= 0xFAFF
        or 0x3000 <= cp <= 0x303F
        or 0xFF00 <= cp <= 0xFFEF
        or cp in (0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0x2605, 0x2606)
    )


def char_w(cp: int) -> int:
    if cp < 0x80:
        return 6
    return 12 if is_fullwidth(cp) else 6


def measure(s: str) -> int:
    return sum(char_w(ord(c)) for c in s.split("\n")[0])


def draw_text(px, x, y, max_x, s, color, ascii_g, bmps):
    cx = x
    for ch in s:
        if ch == "\n":
            break
        cp = ord(ch)
        adv = char_w(cp)
        if max_x > 0 and cx + adv > max_x:
            break
        if cp < 0x80:
            rows = ascii_g[cp - 0x20] if 0x20 <= cp <= 0x7E else ascii_g[ord("?") - 0x20]
            for ry in range(12):
                b = rows[ry]
                for rx in range(6):
                    if b & (0x80 >> rx):
                        if 0 <= cx + rx < W and 0 <= y + ry < H:
                            px[cx + rx, y + ry] = color
        elif cp in bmps:
            bmp = bmps[cp]
            for ry in range(12):
                bits = (bmp[ry * 2] << 8) | bmp[ry * 2 + 1]
                for rx in range(adv):
                    if bits & (0x8000 >> rx):
                        if 0 <= cx + rx < W and 0 <= y + ry < H:
                            px[cx + rx, y + ry] = color
        else:
            # Missing glyph marker (red box) so we immediately catch any gap!
            for rx in range(1, adv - 1):
                if 0 <= cx + rx < W and 0 <= y + 2 < H:
                    px[cx + rx, y + 2] = (255, 0, 0)
                    px[cx + rx, y + 10] = (255, 0, 0)
        cx += adv
    return cx


def draw_ascii_2x(px, x, y, s, color, ascii_g):
    cx = x
    for ch in s:
        cp = ord(ch)
        rows = ascii_g[cp - 0x20] if 0x20 <= cp <= 0x7E else ascii_g[ord("?") - 0x20]
        for ry in range(12):
            b = rows[ry]
            for rx in range(6):
                if b & (0x80 >> rx):
                    for sy in range(2):
                        for sx in range(2):
                            tx, ty = cx + rx * 2 + sx, y + ry * 2 + sy
                            if 0 <= tx < W and 0 <= ty < H:
                                px[tx, ty] = color
        cx += 12


def render_search_preview(words, ascii_g, bmps, dark=False):
    img = Image.new("RGB", (W, H), (15, 23, 42) if dark else (244, 246, 250))
    d = ImageDraw.Draw(img)
    px = img.load()
    hdr_bg = (12, 18, 32) if dark else (24, 72, 156)
    accent = (96, 172, 255) if dark else (24, 88, 196)
    card = (26, 36, 56) if dark else (255, 255, 255)
    border = (52, 68, 96) if dark else (212, 220, 232)
    text = (228, 236, 248) if dark else (22, 30, 46)
    muted = (142, 158, 184) if dark else (104, 118, 140)
    sel_bg = (36, 64, 112) if dark else (220, 234, 255)
    sel_fg = (255, 255, 255) if dark else (12, 42, 108)
    div = (42, 54, 78) if dark else (226, 232, 240)
    fkey_bg = (24, 34, 54) if dark else (232, 237, 246)
    fkey_fg = (214, 226, 244) if dark else (24, 40, 72)

    d.rectangle([0, 0, W, 21], fill=hdr_bg)
    d.line([(0, 22), (W, 22)], fill=accent)
    x = draw_text(px, 8, 5, 140, "EngDict", (255, 255, 255), ascii_g, bmps)
    draw_text(px, x + 8, 5, 230, "英汉词典", (200, 224, 255), ascii_g, bmps)
    d.rounded_rectangle([310, 3, 378, 19], radius=2, fill=(36, 64, 112) if dark else (48, 108, 204))
    draw_text(px, 316, 5, 374, f"CORE {len(words)}", (235, 244, 255), ascii_g, bmps)
    d.rounded_rectangle([278, 3, 305, 19], radius=2, outline=(235, 244, 255), fill=(36, 64, 112) if dark else (48, 108, 204))
    draw_text(px, 283, 5, 304, "a-z", (255, 255, 255), ascii_g, bmps)

    d.rounded_rectangle([6, 27, 377, 48], radius=2, fill=card, outline=accent, width=2)
    tx = draw_text(px, 13, 32, 30, ">", accent, ascii_g, bmps)
    ex = draw_text(px, tx + 3, 32, 300, "alg", text, ascii_g, bmps)
    d.rectangle([ex + 1, 32, ex + 2, 43], fill=accent)
    draw_text(px, 320, 32, 372, "108/4621", muted, ascii_g, bmps)

    start = next(i for i, r in enumerate(words) if r[0].lower().startswith("al"))
    d.rounded_rectangle([6, 53, 371, 191], radius=2, fill=card, outline=border)
    for r in range(9):
        ry = 55 + r * 15
        w, ph, zh, en, tg = words[start + r]
        zh1 = zh.replace("\n", " ")
        if r == 0:
            d.rectangle([7, ry, 370, ry + 14], fill=sel_bg)
            d.rectangle([7, ry, 9, ry + 14], fill=accent)
        elif r > 0:
            d.line([(12, ry), (366, ry)], fill=div)
        wx = 13
        if r == 0:
            draw_text(px, wx, ry + 2, wx + 12, "★", (252, 208, 64) if dark else (232, 168, 16), ascii_g, bmps)
            wx += 13
        draw_text(px, wx, ry + 2, 148, w, sel_fg if r == 0 else text, ascii_g, bmps)
        draw_text(px, 154, ry + 2, 366, zh1, sel_fg if r == 0 else muted, ascii_g, bmps)

    d.rectangle([376, 55, 379, 189], fill=div)
    d.rectangle([376, 62, 379, 78], fill=accent)

    d.rectangle([0, 197, W, H], fill=fkey_bg)
    d.line([(0, 197), (W, 197)], fill=border)
    labels = ["CLR", "A-Z", "收藏", "历史", "浅色" if dark else "深色", "测试"]
    for i, lbl in enumerate(labels):
        lx = i * 64
        if i > 0:
            d.line([(lx, 199), (lx, 213)], fill=border)
        lw = measure(lbl)
        draw_text(px, lx + (64 - lw) // 2, 201, lx + 62, lbl, fkey_fg, ascii_g, bmps)
    return img


def render_detail_preview(entry, ascii_g, bmps):
    w, ph, zh, en, tg = entry
    img = Image.new("RGB", (W, H), (244, 246, 250))
    d = ImageDraw.Draw(img)
    px = img.load()
    d.rectangle([0, 0, W, 21], fill=(24, 72, 156))
    d.line([(0, 22), (W, 22)], fill=(24, 88, 196))
    x = draw_text(px, 8, 5, 140, "EngDict", (255, 255, 255), ascii_g, bmps)
    draw_text(px, x + 8, 5, 230, "单词详情", (200, 224, 255), ascii_g, bmps)

    d.rounded_rectangle([6, 26, 377, 73], radius=2, fill=(255, 255, 255), outline=(212, 220, 232))
    draw_ascii_2x(px, 14, 30, w, (24, 88, 196), ascii_g)
    if tg:
        tw = measure(tg) + 8
        d.rounded_rectangle([370 - tw, 31, 370, 46], radius=2, fill=(230, 238, 252), outline=(212, 220, 232))
        draw_text(px, 370 - tw + 4, 33, 368, tg, (28, 76, 162), ascii_g, bmps)
    draw_text(px, 354, 52, 372, "★", (232, 168, 16), ascii_g, bmps)
    draw_text(px, 14, 56, 348, f"/{ph}/", (42, 116, 88), ascii_g, bmps)

    d.rounded_rectangle([6, 78, 371, 192], radius=2, fill=(255, 255, 255), outline=(212, 220, 232))
    dy = 84
    for line in zh.split("\n"):
        # Color POS prefix
        m = re.match(r"^([a-z/]{1,6}\.)", line)
        cx = 14
        if m:
            cx = draw_text(px, cx, dy, 360, m.group(1), (196, 68, 24), ascii_g, bmps)
            line = line[len(m.group(1)):]
        draw_text(px, cx, dy, 360, line, (22, 30, 46), ascii_g, bmps)
        dy += 15

    d.rectangle([0, 197, W, H], fill=(232, 237, 246))
    d.line([(0, 197), (W, 197)], fill=(184, 196, 218))
    for i, lbl in enumerate(["←上词", "下词→", "取消★", "随机", "深色", "返回"]):
        lx = i * 64
        if i > 0:
            d.line([(lx, 199), (lx, 213)], fill=(184, 196, 218))
        lw = measure(lbl)
        draw_text(px, lx + (64 - lw) // 2, 201, lx + 62, lbl, (24, 40, 72), ascii_g, bmps)
    return img


def main():
    ascii_g, bmps = parse_font_c(ROOT / "src" / "font_cjk.c")
    with open(ROOT / "data" / "core_words.csv", encoding="utf-8") as f:
        rows = list(csv.reader(f))[1:]

    out_dir = Path(r"C:\Users\seewo\.gemini\antigravity\brain\6398fc66-111a-475b-b816-0569a89b753d\scratch")
    out_dir.mkdir(parents=True, exist_ok=True)
    s1 = render_search_preview(rows, ascii_g, bmps, dark=False)
    s2 = render_search_preview(rows, ascii_g, bmps, dark=True)
    sample = next(r for r in rows if r[0].lower() == "character")
    s3 = render_detail_preview(sample, ascii_g, bmps)
    # 2x upscale so we can inspect individual pixels clearly
    s1.resize((W * 2, H * 2), Image.NEAREST).save(out_dir / "preview_search_light.png")
    s2.resize((W * 2, H * 2), Image.NEAREST).save(out_dir / "preview_search_dark.png")
    s3.resize((W * 2, H * 2), Image.NEAREST).save(out_dir / "preview_detail.png")
    print("Saved 3 preview PNGs to", out_dir)


if __name__ == "__main__":
    main()
