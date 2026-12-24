"""Render pixel-accurate 384x216 v2 previews using EXACT 2-bit AA fonts + compressed DICT.DAT v2."""
from __future__ import annotations

import re
import struct
import sys
from pathlib import Path
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_dict as bd

W, H = 384, 216
ROOT = Path(__file__).resolve().parent.parent


def blend_rgb(bg, fg, alpha):
    if alpha >= 3:
        return fg
    if alpha <= 0:
        return bg
    if alpha == 1:
        return tuple((f + b + b) // 3 for f, b in zip(fg, bg))
    return tuple((f + f + b) // 3 for f, b in zip(fg, bg))


def parse_prop_font(txt: str, meta_name: str, data_name: str):
    mm = re.search(rf"{meta_name}\[95\]\s*=\s*\{{(.*?)\n\}};", txt, re.S)
    meta = [(int(a), int(b), int(c)) for a, b, c in re.findall(r"\{(\d+)u,\s*(\d+)u,\s*(\d+)u\}", mm.group(1))]
    md = re.search(rf"{data_name}\[\]\s*=\s*\{{(.*?)\n\}};", txt, re.S)
    data = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", md.group(1)))
    return meta, data


def load_ext_v2(path: Path):
    raw = path.read_bytes()
    hdr = struct.unpack(">4sIIIIIIIIIIIIIII", raw[:64])
    magic, ver, wc, bs, bc, dtbl, dkeys, gc, gbs, gbc, gcpo, gtbl, pyc, pybc, pykeys, pytbl = hdr
    assert magic == b"CGDC" and ver == 2

    def load_blk(tbl, blk):
        off, clen, rlen = struct.unpack(">IHH", raw[tbl + blk * 8 : tbl + blk * 8 + 8])
        return raw[off : off + rlen] if clen == 0 else bd.lz4lite_decompress(raw[off : off + clen])

    glyphs = {}
    for gblk in range(gbc):
        dec = load_blk(gtbl, gblk)
        for j in range(gbs):
            gi = gblk * gbs + j
            if gi >= gc:
                break
            cp = struct.unpack(">H", raw[gcpo + gi * 2 : gcpo + gi * 2 + 2])[0]
            glyphs[cp] = dec[j * 56 : (j + 1) * 56]

    def get_entry(idx):
        b = load_blk(dtbl, idx // bs)
        pos = 0
        for _ in range(idx % bs):
            for _ in range(5):
                pos = b.index(b"\x00", pos) + 1
        out = []
        for _ in range(5):
            e = b.index(b"\x00", pos)
            out.append(b[pos:e].decode("utf-8"))
            pos = e + 1
        return out

    def find_word(prefix):
        lo, hi = 0, bc
        while lo < hi:
            m = (lo + hi) // 2
            k = raw[dkeys + m * 16 : dkeys + m * 16 + 16].split(b"\x00", 1)[0].decode("ascii")
            if k < prefix:
                lo = m + 1
            else:
                hi = m
        blk = max(0, lo - 1)
        for bi in (blk, min(bc - 1, blk + 1)):
            for idx in range(bi * bs, min(wc, (bi + 1) * bs)):
                if get_entry(idx)[0].lower() >= prefix:
                    return idx
        return 0

    def find_py(prefix):
        lo, hi = 0, pybc
        while lo < hi:
            m = (lo + hi) // 2
            k = raw[pykeys + m * 16 : pykeys + m * 16 + 16].split(b"\x00", 1)[0].decode("ascii")
            if k < prefix:
                lo = m + 1
            else:
                hi = m
        blk = max(0, lo - 1)
        hits = []
        for bi in (blk, min(pybc - 1, blk + 1)):
            b = load_blk(pytbl, bi)
            pos = 0
            while pos < len(b):
                widx = struct.unpack(">I", b[pos : pos + 4])[0]
                pos += 4
                pe = b.index(b"\x00", pos)
                py = b[pos:pe].decode("ascii")
                pos = pe + 1
                te = b.index(b"\x00", pos)
                tm = b[pos:te].decode("utf-8")
                pos = te + 1
                if py >= prefix:
                    hits.append((widx, py, tm))
        return hits

    return wc, pyc, glyphs, get_entry, find_word, find_py


def main():
    txt = (ROOT / "src" / "font_cjk.c").read_text(encoding="utf-8")
    head_meta, head_data = parse_prop_font(txt, "g_font_head_meta", "g_font_head_data")
    body_meta, body_data = parse_prop_font(txt, "g_font_body_meta", "g_font_body_data")
    wc, pyc, glyphs, get_entry, find_word, find_py = load_ext_v2(ROOT / "dict" / "DICT.DAT")

    def cw(cp):
        if cp < 0x80:
            return body_meta[cp - 0x20][0] if 0x20 <= cp <= 0x7E else body_meta[ord("?") - 0x20][0]
        return 14 if bd.is_fullwidth(cp) else 8

    def measure(s):
        return sum(cw(ord(c)) for c in s.split("\n")[0])

    def measure_head(s):
        return sum(head_meta[ord(c) - 0x20][0] if 0x20 <= ord(c) <= 0x7E else 10 for c in s)

    def draw_text(px, x, y, max_x, s, color):
        cx = x
        for ch in s:
            if ch == "\n":
                break
            cp = ord(ch)
            adv = cw(cp)
            if max_x > 0 and cx + adv > max_x:
                break
            if cp < 0x80:
                w, st, off = body_meta[cp - 0x20] if 0x20 <= cp <= 0x7E else body_meta[ord("?") - 0x20]
                if st > 0:
                    for ry in range(14):
                        row = body_data[off + ry * st : off + (ry + 1) * st]
                        for rx in range(w):
                            q = (row[rx >> 2] >> (6 - ((rx & 3) << 1))) & 3
                            if q and 0 <= cx + rx < W and 0 <= y + ry < H:
                                px[cx + rx, y + ry] = blend_rgb(px[cx + rx, y + ry], color, q)
            elif cp in glyphs:
                bmp = glyphs[cp]
                for ry in range(14):
                    row = bmp[ry * 4 : ry * 4 + 4]
                    for rx in range(adv):
                        q = (row[rx >> 2] >> (6 - ((rx & 3) << 1))) & 3
                        if q and 0 <= cx + rx < W and 0 <= y + ry < H:
                            px[cx + rx, y + ry] = blend_rgb(px[cx + rx, y + ry], color, q)
            cx += adv
        return cx

    def draw_head(px, x, y, s, color):
        cx = x
        for ch in s:
            cp = ord(ch)
            w, st, off = head_meta[cp - 0x20] if 0x20 <= cp <= 0x7E else head_meta[ord("?") - 0x20]
            if st > 0:
                for ry in range(22):
                    row = head_data[off + ry * st : off + (ry + 1) * st]
                    for rx in range(w):
                        q = (row[rx >> 2] >> (6 - ((rx & 3) << 1))) & 3
                        if q and 0 <= cx + rx < W and 0 <= y + ry < H:
                            px[cx + rx, y + ry] = blend_rgb(px[cx + rx, y + ry], color, q)
            cx += w
        return cx

    def draw_card(d, px, x, y, w, h, fill, border, outer):
        d.rectangle([x + 1, y + 1, x + w - 2, y + h - 2], fill=fill)
        d.line([(x + 3, y), (x + w - 4, y)], fill=border)
        d.line([(x + 3, y + h - 1), (x + w - 4, y + h - 1)], fill=border)
        d.line([(x, y + 3), (x, y + h - 4)], fill=border)
        d.line([(x + w - 1, y + 3), (x + w - 1, y + h - 4)], fill=border)
        ao, am, ai = blend_rgb(outer, border, 1), blend_rgb(outer, border, 2), blend_rgb(fill, border, 1)
        for sx, dx, sy, dy in [(x, 1, y, 1), (x + w - 1, -1, y, 1), (x, 1, y + h - 1, -1), (x + w - 1, -1, y + h - 1, -1)]:
            px[sx, sy] = outer; px[sx + dx, sy] = ao; px[sx + 2 * dx, sy] = am
            px[sx, sy + dy] = ao; px[sx + dx, sy + dy] = border; px[sx + 2 * dx, sy + dy] = ai
            px[sx, sy + 2 * dy] = am; px[sx + dx, sy + 2 * dy] = ai

    def draw_star(px, cx, cy, col):
        STAR = [
            "     *     ", "    ***    ", "    ***    ", "   *****   ", "***********",
            " ********* ", "  *******  ", "   *****   ", "  *** ***  ", " **     ** ", " *       * ",
        ]
        for ry, row in enumerate(STAR):
            for rx, ch in enumerate(row):
                if ch == "*":
                    px[cx - 5 + rx, cy - 5 + ry] = col

    def draw_search_icon(px, x, y, col):
        pts = [(2,0,2),(3,0,3),(4,0,3),(5,0,2),(1,1,3),(6,1,3),(0,2,2),(0,3,3),(0,4,3),(0,5,2),
               (7,2,2),(7,3,3),(7,4,3),(7,5,2),(1,6,3),(6,6,3),(2,7,2),(3,7,3),(4,7,3),(5,7,2),
               (7,7,3),(8,7,3),(7,8,3),(8,8,3),(9,8,3),(8,9,3),(9,9,3),(10,9,3),(9,10,3),(10,10,3)]
        for dx, dy, a in pts:
            px[x + dx, y + dy] = blend_rgb(px[x + dx, y + dy], col, a)

    def theme(dark):
        if dark:
            return dict(
                bg=(14,20,34), card=(24,34,52), bd=(48,64,92), hbg=(10,16,28), hacc=(78,152,248),
                bbg=(34,58,100), bfg=(164,212,255), text=(228,236,248), muted=(144,160,186),
                acc=(96,172,255), sel=(36,62,108), selfg=(255,255,255), selsub=(184,210,242),
                div=(38,52,76), fbg=(20,28,44), fbd=(56,74,104), ffg=(214,226,244), fhi=(48,118,224),
                pos=(255,168,96), star=(252,208,64), phon=(104,218,176), tagbg=(38,58,92), tagfg=(160,208,255),
                pybg=(22,128,102),
            )
        return dict(
            bg=(241,244,249), card=(255,255,255), bd=(214,222,234), hbg=(22,66,148), hacc=(56,128,236),
            bbg=(42,96,192), bfg=(228,240,255), text=(24,32,48), muted=(100,116,139),
            acc=(26,86,200), sel=(226,238,255), selfg=(16,52,124), selsub=(62,84,122),
            div=(230,235,242), fbg=(233,238,246), fbd=(198,208,224), ffg=(30,44,72), fhi=(26,86,200),
            pos=(204,72,28), star=(238,168,18), phon=(24,124,96), tagbg=(232,240,254), tagfg=(30,78,168),
            pybg=(16,132,108),
        )

    def draw_hdr(d, px, t, sub, is_py=False, show_mode=False):
        d.rectangle([0, 0, W, 22], fill=t["hbg"])
        d.line([(0, 23), (W, 23)], fill=t["hacc"])
        x = draw_text(px, 9, 4, 140, "EngDict", (255,255,255))
        draw_text(px, x + 8, 4, 226, sub, t["bfg"])
        badge = f"EXT {wc}"
        bw = measure(badge) + 12
        bx = W - bw - 6
        draw_card(d, px, bx, 3, bw, 17, t["bbg"], t["bbg"], t["hbg"])
        draw_text(px, bx + 6, 4, bx + bw - 3, badge, t["bfg"])
        if show_mode:
            mt = "拼音" if is_py else "英汉"
            mw = measure(mt) + 10
            mx = bx - mw - 5
            mc = t["pybg"] if is_py else t["hacc"]
            draw_card(d, px, mx, 3, mw, 17, mc, mc, t["hbg"])
            draw_text(px, mx + 5, 4, mx + mw - 2, mt, (255,255,255))

    def draw_fkeys(d, px, t, labels, hi=0):
        d.rectangle([0, 195, W, H], fill=t["fbg"])
        d.line([(0, 195), (W, 195)], fill=t["fbd"])
        for i, lbl in enumerate(labels):
            x = i * 64
            bg = t["fhi"] if i == hi else t["card"]
            bd_ = t["fhi"] if i == hi else t["fbd"]
            draw_card(d, px, x + 2, 197, 60, 17, bg, bd_, t["fbg"])
            lw = measure(lbl)
            draw_text(px, x + (64 - lw) // 2, 198, x + 60, lbl, (255,255,255) if i == hi else t["ffg"])

    def render_search(query, is_py=False, dark=False):
        t = theme(dark)
        img = Image.new("RGB", (W, H), t["bg"])
        d = ImageDraw.Draw(img); px = img.load()
        draw_hdr(d, px, t, "拼音查词" if is_py else "英汉词典", is_py=is_py, show_mode=True)
        mc = t["pybg"] if is_py else t["acc"]
        draw_card(d, px, 6, 28, 372, 24, t["card"], mc, t["bg"])
        draw_search_icon(px, 14, 34, mc)
        ex = draw_text(px, 30, 33, 290, query, t["text"])
        d.rectangle([ex + 2, 33, ex + 3, 46], fill=mc)
        if is_py:
            hits = find_py(query)
            pos_s = f"1/{pyc}"
        else:
            start = find_word(query)
            pos_s = f"{start + 1}/{wc}"
        draw_text(px, 370 - measure(pos_s), 33, 375, pos_s, t["muted"])
        draw_card(d, px, 6, 56, 366, 7 * 19 + 4, t["card"], t["bd"], t["bg"])
        for r in range(7):
            ry = 58 + r * 19
            if r == 0:
                d.rectangle([7, ry, 370, ry + 18], fill=t["sel"])
                d.rectangle([7, ry + 1, 9, ry + 17], fill=mc)
            else:
                d.line([(14, ry), (364, ry)], fill=t["div"])
            if is_py:
                if r >= len(hits): break
                widx, py, tm = hits[r]
                ew = get_entry(widx)[0]
                cx = 14
                if r == 0:
                    draw_star(px, cx + 5, ry + 9, t["star"]); cx += 14
                draw_text(px, cx, ry + 2, 128, tm, t["selfg"] if r == 0 else t["text"])
                draw_text(px, 134, ry + 2, 232, py, t["pybg"])
                draw_text(px, 238, ry + 2, 364, ew, t["selfg"] if r == 0 else t["acc"])
            else:
                w, ph, zh, en, tg = get_entry(start + r)
                cx = 14
                if r == 0:
                    draw_star(px, cx + 5, ry + 9, t["star"]); cx += 14
                draw_text(px, cx, ry + 2, 148, w, t["selfg"] if r == 0 else t["text"])
                draw_text(px, 154, ry + 2, 364, zh.replace("\n", " "), t["selsub"] if r == 0 else t["muted"])
        d.rectangle([376, 59, 379, 187], fill=t["div"])
        d.rectangle([376, 62, 379, 78], fill=t["acc"])
        draw_fkeys(d, px, t, ["切英" if is_py else "切拼", "A-Z", "收藏", "历史", "浅色" if dark else "深色", "测试"], hi=0)
        return img

    def render_detail(word, dark=False):
        t = theme(dark)
        w, ph, zh, en, tg = get_entry(find_word(word))
        img = Image.new("RGB", (W, H), t["bg"])
        d = ImageDraw.Draw(img); px = img.load()
        draw_hdr(d, px, t, "单词详情")
        draw_card(d, px, 6, 27, 372, 48, t["card"], t["bd"], t["bg"])
        draw_head(px, 14, 30, w, t["acc"])
        if tg:
            tw = measure(tg) + 12
            draw_card(d, px, 370 - tw, 32, tw, 17, t["tagbg"], t["bd"], t["card"])
            draw_text(px, 370 - tw + 6, 33, 368, tg, t["tagfg"])
        draw_star(px, 361, 61, t["star"])
        draw_text(px, 14, 55, 344, f"/{ph}/", t["phon"])
        draw_card(d, px, 6, 79, 366, 112, t["card"], t["bd"], t["bg"])
        dy = 85
        for ln in zh.split("\n")[:3]:
            m = re.match(r"^([a-z/]{1,6}\.)", ln)
            cx = 14
            if m:
                cx = draw_text(px, cx, dy, 358, m.group(1), t["pos"])
                ln = ln[len(m.group(1)):]
            draw_text(px, cx, dy, 358, ln, t["text"])
            dy += 17
        d.line([(14, dy + 5), (362, dy + 5)], fill=t["div"])
        dy += 12
        # Wrap english definition
        words = en.replace("\n", " ").split()
        cur = ""
        for wd in words:
            cand = wd if not cur else cur + " " + wd
            if measure(cand) > 346 and cur:
                draw_text(px, 14, dy, 360, cur, t["muted"])
                dy += 17
                cur = wd
            else:
                cur = cand
        if cur and dy < 176:
            draw_text(px, 14, dy, 360, cur, t["muted"])
        draw_fkeys(d, px, t, ["上词", "下词", "取消", "随机", "浅色" if dark else "深色", "返回"], hi=-1)
        return img

    out = ROOT / "preview"
    out.mkdir(parents=True, exist_ok=True)
    art = Path(r"C:\Users\seewo\.gemini\antigravity\brain\6398fc66-111a-475b-b816-0569a89b753d")

    s_en = render_search("alg", is_py=False, dark=False)
    s_py = render_search("ping", is_py=True, dark=False)
    s_dk = render_search("alg", is_py=False, dark=True)
    d_en = render_detail("algorithm", dark=False)
    d_dk = render_detail("character", dark=True)

    for name, im in [
        ("v2_search_en.png", s_en),
        ("v2_search_pinyin.png", s_py),
        ("v2_search_dark.png", s_dk),
        ("v2_detail_light.png", d_en),
        ("v2_detail_dark.png", d_dk),
    ]:
        big = im.resize((W * 2, H * 2), Image.NEAREST)
        big.save(out / name)
        big.save(art / name)

    # Combined 2x3 contact sheet
    sheet = Image.new("RGB", (W * 2 * 2 + 24 * 3, H * 2 * 3 + 24 * 4), (20, 24, 32))
    sd = ImageDraw.Draw(sheet)
    for fn, c, r in [
        ("v2_search_en.png", 0, 0),
        ("v2_search_pinyin.png", 1, 0),
        ("v2_detail_light.png", 0, 1),
        ("v2_detail_dark.png", 1, 1),
        ("v2_search_dark.png", 0, 2),
    ]:
        sheet.paste(Image.open(out / fn), (24 + c * (768 + 24), 24 + r * (432 + 24)))
    ix0, iy0 = 24 + 768 + 24, 24 + 2 * (432 + 24)
    sd.rectangle([ix0, iy0, ix0 + 768, iy0 + 432], fill=(34, 40, 52), outline=(64, 76, 100), width=2)
    iu = Image.open(ROOT / "assets" / "unselected.bmp").resize((184, 128), Image.NEAREST)
    is_ = Image.open(ROOT / "assets" / "selected.bmp").resize((184, 128), Image.NEAREST)
    sheet.paste(iu, (ix0 + 160, iy0 + (432 - 128) // 2))
    sheet.paste(is_, (ix0 + 768 - 160 - 184, iy0 + (432 - 128) // 2))
    sheet.save(out / "v2_all_previews.png")
    sheet.save(art / "v2_all_previews.png")
    print("Saved v2 previews to", out)


if __name__ == "__main__":
    main()
