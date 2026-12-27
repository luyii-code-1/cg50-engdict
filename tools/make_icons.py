"""Generate sleek 4x-supersampled anti-aliased 92x64 24-bit BMP icons for CASIO fx-CG50 (mkg3a)."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

W, H = 92, 64
S = 4  # 4x supersampling -> silky smooth curves & typography
SW, SH = W * S, H * S


def load_font(size: int, bold: bool = False):
    candidates = (
        ["C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf"]
        if bold
        else ["C:/Windows/Fonts/segoeui.ttf", "C:/Windows/Fonts/arial.ttf"]
    )
    for path in candidates:
        if Path(path).exists():
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


def draw_vertical_gradient(img: Image.Image, c_top: tuple, c_bot: tuple):
    d = ImageDraw.Draw(img)
    for y in range(img.height):
        t = y / max(1, img.height - 1)
        col = tuple(int(a + (b - a) * t) for a, b in zip(c_top, c_bot))
        d.line([(0, y), (img.width - 1, y)], fill=col)


def draw_icon(selected: bool) -> Image.Image:
    # Draw crisp rounded card on white outer corners (matches fx-CG50 main menu canvas)
    base = Image.new("RGB", (SW, SH), (255, 255, 255) if not selected else (24, 56, 138))
    mask = Image.new("L", (SW, SH), 0)
    md = ImageDraw.Draw(mask)
    md.rounded_rectangle([2 * S, 1 * S, SW - 2 * S, SH - 1 * S], radius=8 * S, fill=255)

    bg = Image.new("RGB", (SW, SH), (255, 255, 255))
    if selected:
        draw_vertical_gradient(bg, (30, 98, 214), (16, 48, 128))
        # Soft top sheen highlight
        sheen = Image.new("RGBA", (SW, SH), (0, 0, 0, 0))
        sd = ImageDraw.Draw(sheen)
        sd.ellipse([-10 * S, -18 * S, SW + 10 * S, 34 * S], fill=(255, 255, 255, 34))
        bg = Image.alpha_composite(bg.convert("RGBA"), sheen).convert("RGB")
        base.paste(bg, (0, 0), mask)
        d = ImageDraw.Draw(base)
        # Luminous border
        d.rounded_rectangle([2 * S, 1 * S, SW - 2 * S, SH - 1 * S], radius=8 * S, outline=(146, 202, 255), width=2 * S)
        # Fill full corners cleanly for selected tile
        full = Image.new("RGB", (SW, SH), (20, 62, 152))
        draw_vertical_gradient(full, (26, 86, 196), (14, 42, 114))
        fd = ImageDraw.Draw(full)
        sheen2 = Image.new("RGBA", (SW, SH), (0, 0, 0, 0))
        ImageDraw.Draw(sheen2).ellipse([-8 * S, -20 * S, SW + 8 * S, 32 * S], fill=(255, 255, 255, 30))
        full = Image.alpha_composite(full.convert("RGBA"), sheen2).convert("RGB")
        d = ImageDraw.Draw(full)
        d.rounded_rectangle([1 * S, 1 * S, SW - 2 * S, SH - 2 * S], radius=7 * S, outline=(148, 204, 255), width=int(1.6 * S))
        base = full
        d = ImageDraw.Draw(base)
        book_cover = (250, 252, 255)
        book_edge = (12, 34, 88)
        spine_top = (255, 212, 82)
        spine_bot = (232, 156, 24)
        page_edge = (206, 222, 246)
        letter_col = (20, 68, 166)
        accent_bar = (156, 186, 232)
        ribbon_col = (242, 82, 72)
        label_col = (240, 246, 255)
        shadow_col = (8, 26, 72)
        tag_bg = (255, 196, 56)
        tag_fg = (72, 40, 0)
    else:
        draw_vertical_gradient(bg, (250, 252, 255), (229, 235, 245))
        base.paste(bg, (0, 0), mask)
        d = ImageDraw.Draw(base)
        d.rounded_rectangle([2 * S, 1 * S, SW - 2 * S, SH - 1 * S], radius=8 * S, outline=(188, 200, 218), width=int(1.2 * S))
        book_cover = (34, 92, 198)
        book_edge = (18, 50, 114)
        spine_top = (250, 202, 70)
        spine_bot = (224, 148, 20)
        page_edge = (244, 247, 252)
        letter_col = (255, 255, 255)
        accent_bar = (132, 174, 238)
        ribbon_col = (228, 72, 62)
        label_col = (30, 50, 92)
        shadow_col = (196, 206, 222)
        tag_bg = (16, 144, 116)
        tag_fg = (255, 255, 255)

    # Hardcover book geometry (slightly elevated for clean label breathing room)
    bx1, by1, bx2, by2 = 22 * S, 7 * S, 70 * S, 42 * S

    # Soft offset drop shadow
    d.rounded_rectangle([bx1 + 2 * S, by1 + 2 * S, bx2 + 2 * S, by2 + 3 * S], radius=5 * S, fill=shadow_col)
    # Visible page block at bottom edge
    d.rounded_rectangle([bx1 + 2 * S, by2 - 4 * S, bx2 - 1 * S, by2 + 2 * S], radius=3 * S, fill=page_edge, outline=book_edge, width=S)
    # Main book cover
    d.rounded_rectangle([bx1, by1, bx2, by2 - 1 * S], radius=5 * S, fill=book_cover, outline=book_edge, width=int(1.4 * S))

    # Gradient spine band on left
    spine_w = 9 * S
    spine_img = Image.new("RGB", (spine_w, by2 - by1 - 2 * S), spine_top)
    draw_vertical_gradient(spine_img, spine_top, spine_bot)
    smask = Image.new("L", spine_img.size, 0)
    ImageDraw.Draw(smask).rounded_rectangle([0, 0, spine_w + 6 * S, spine_img.height], radius=4 * S, fill=255)
    base.paste(spine_img, (bx1 + S, by1 + S), smask)
    # Crisp spine groove line
    d.line([(bx1 + spine_w + S, by1 + 2 * S), (bx1 + spine_w + S, by2 - 3 * S)], fill=book_edge, width=S)

    # Bookmark ribbon peeking neatly below the page block (no overlap with label!)
    rx1, rx2 = bx1 + 14 * S, bx1 + 20 * S
    ry_top, ry_bot = by2 - 1 * S, by2 + 5 * S
    d.polygon([(rx1, ry_top), (rx2, ry_top), (rx2, ry_bot), ((rx1 + rx2) // 2, ry_bot - 2 * S), (rx1, ry_bot)], fill=ribbon_col)

    # Crisp bold "Aa" monogram centered on right cover face
    f_big = load_font(20 * S, bold=True)
    bbox = d.textbbox((0, 0), "Aa", font=f_big)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    tx = bx1 + spine_w + (bx2 - (bx1 + spine_w) - tw) // 2 - bbox[0]
    ty = by1 + (by2 - by1 - th) // 2 - bbox[1] - 3 * S
    d.text((tx, ty), "Aa", font=f_big, fill=letter_col)

    # Subtle embossed line below "Aa"
    d.rounded_rectangle([bx1 + 15 * S, by2 - 7 * S, bx2 - 7 * S, by2 - 5 * S], radius=S, fill=accent_bar)

    # Small corner accent dot badge ("中" / dictionary indicator) on top-right of book
    cx1, cy1, cx2, cy2 = bx2 - 8 * S, by1 - 2 * S, bx2 + 6 * S, by1 + 12 * S
    d.ellipse([cx1, cy1, cx2, cy2], fill=tag_bg, outline=(255, 255, 255) if not selected else (20, 56, 138), width=S)
    f_sm = load_font(7 * S, bold=True)
    cb = d.textbbox((0, 0), "EN", font=f_sm)
    d.text((cx1 + (cx2 - cx1 - (cb[2] - cb[0])) // 2 - cb[0], cy1 + (cy2 - cy1 - (cb[3] - cb[1])) // 2 - cb[1]), "EN", font=f_sm, fill=tag_fg)

    # Clean bottom caption
    f_lbl = load_font(11 * S, bold=True)
    lbl = "EngDict"
    lb = d.textbbox((0, 0), lbl, font=f_lbl)
    lw = lb[2] - lb[0]
    d.text(((SW - lw) // 2 - lb[0], 50 * S - lb[1]), lbl, font=f_lbl, fill=label_col)

    # LANCZOS downsample to exact 92x64 24-bit uncompressed BMP
    return base.resize((W, H), Image.LANCZOS)


def main():
    out_dir = Path(__file__).resolve().parent.parent / "assets"
    out_dir.mkdir(parents=True, exist_ok=True)
    uns = draw_icon(selected=False)
    sel = draw_icon(selected=True)
    uns.save(out_dir / "unselected.bmp", format="BMP")
    sel.save(out_dir / "selected.bmp", format="BMP")
    for name in ("unselected.bmp", "selected.bmp"):
        p = out_dir / name
        print(f"Wrote {p.name}: {p.stat().st_size} bytes")


if __name__ == "__main__":
    main()
