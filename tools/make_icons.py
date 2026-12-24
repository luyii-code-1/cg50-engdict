"""Generate crisp 92x64 24-bit uncompressed BMP icons for CASIO fx-CG50 (mkg3a)."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

W, H = 92, 64


def load_font(size: int, bold: bool = False):
    candidates = (
        ["C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf", "C:/Windows/Fonts/consolab.ttf"]
        if bold
        else ["C:/Windows/Fonts/segoeui.ttf", "C:/Windows/Fonts/arial.ttf", "C:/Windows/Fonts/consola.ttf"]
    )
    for path in candidates:
        if Path(path).exists():
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


def draw_icon(selected: bool) -> Image.Image:
    # fx-CG50 native icon style: crisp rounded card with book emblem + "Aa"
    img = Image.new("RGB", (W, H), (255, 255, 255))
    d = ImageDraw.Draw(img)

    if selected:
        # Deep royal blue gradient background
        for y in range(H):
            t = y / (H - 1)
            r = int(20 + (12 - 20) * t)
            g = int(78 + (48 - 78) * t)
            b = int(175 + (128 - 175) * t)
            d.line([(0, y), (W - 1, y)], fill=(r, g, b))
        # Subtle rounded frame highlight
        d.rounded_rectangle([1, 1, W - 2, H - 2], radius=6, outline=(130, 185, 255), width=2)
        book_body = (248, 251, 255)
        book_edge = (15, 42, 102)
        spine_col = (255, 198, 56)
        letter_col = (18, 66, 152)
        label_col = (232, 242, 255)
        line_col = (180, 200, 232)
    else:
        # Soft light-gray/ice gradient matching Casio menu icons
        for y in range(H):
            t = y / (H - 1)
            v = int(248 + (226 - 248) * t)
            d.line([(0, y), (W - 1, y)], fill=(v - 2, v, min(255, v + 4)))
        d.rounded_rectangle([1, 1, W - 2, H - 2], radius=6, outline=(170, 184, 206), width=1)
        book_body = (44, 102, 196)
        book_edge = (24, 58, 122)
        spine_col = (240, 178, 42)
        letter_col = (255, 255, 255)
        label_col = (34, 56, 98)
        line_col = (118, 158, 224)

    # Draw open/hardcover dictionary book emblem centered slightly high
    bx1, by1, bx2, by2 = 20, 6, 72, 41
    # Shadow
    d.rounded_rectangle([bx1 + 2, by1 + 2, bx2 + 2, by2 + 2], radius=4, fill=(10, 32, 80) if selected else (196, 204, 218))
    # Book cover
    d.rounded_rectangle([bx1, by1, bx2, by2], radius=4, fill=book_body, outline=book_edge, width=2)
    # Left spine band
    d.rectangle([bx1 + 1, by1 + 1, bx1 + 8, by2 - 1], fill=spine_col)
    # Bookmark ribbon peeking at bottom
    d.polygon([(bx1 + 14, by2 - 1), (bx1 + 20, by2 - 1), (bx1 + 20, by2 + 4), (bx1 + 17, by2 + 1), (bx1 + 14, by2 + 4)], fill=(224, 68, 64))
    # Subtle horizontal lines on right side representing definitions
    for ly in (18, 24, 30, 36):
        pass  # keep clean for "Aa"

    f_big = load_font(20, bold=True)
    bbox = d.textbbox((0, 0), "Aa", font=f_big)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    tx = bx1 + 9 + (bx2 - (bx1 + 9) - tw) // 2 - bbox[0]
    ty = by1 + (by2 - by1 - th) // 2 - bbox[1] - 2
    d.text((tx, ty), "Aa", font=f_big, fill=letter_col)

    # Small bottom line decoration inside book
    d.line([(bx1 + 16, by2 - 6), (bx2 - 8, by2 - 6)], fill=line_col, width=2)

    # Label text at bottom
    f_lbl = load_font(10, bold=True)
    lbl = "EngDict"
    lb = d.textbbox((0, 0), lbl, font=f_lbl)
    lw = lb[2] - lb[0]
    d.text(((W - lw) // 2 - lb[0], 49 - lb[1]), lbl, font=f_lbl, fill=label_col)

    return img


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
