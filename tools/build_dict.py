"""Build built-in C dictionary + 12x12 bitmap font AND external DICT.DAT from ECDICT CSV.

License note: ECDICT (https://github.com/skywind3000/ECDICT) is MIT-licensed.
Fonts rendered from Windows SimSun (fallback: Microsoft YaHei / SimHei) into 1-bit bitmaps.
"""
from __future__ import annotations

import argparse
import csv
import re
import struct
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

EXT_MAGIC = b"CGDC"
EXT_VERSION = 1

MAX_WORD = 38
MAX_PHON = 60
MAX_ZH = 280
MAX_EN = 220
MAX_TAG = 22

# Compact display tags in priority order
TAG_ORDER = ("ox", "zk", "gk", "cet4", "cet6", "ky", "ielts", "toefl", "gre")


def find_cjk_font() -> str:
    candidates = [
        "C:/Windows/Fonts/simsun.ttc",
        "C:/Windows/Fonts/simhei.ttf",
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/Deng.ttf",
    ]
    for p in candidates:
        if Path(p).exists():
            return p
    raise FileNotFoundError("No CJK font found in C:/Windows/Fonts/")


def find_ipa_font() -> str:
    # Segoe UI / Arial / Consolas cover standard IPA symbols well
    candidates = [
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/DejaVuSans.ttf",
        "C:/Windows/Fonts/consola.ttf",
    ]
    for p in candidates:
        if Path(p).exists():
            return p
    return find_cjk_font()


def find_ascii_font() -> str:
    candidates = [
        "C:/Windows/Fonts/consola.ttf",
        "C:/Windows/Fonts/cour.ttf",
        "C:/Windows/Fonts/simsun.ttc",
    ]
    for p in candidates:
        if Path(p).exists():
            return p
    raise FileNotFoundError("No ASCII font found")


def clean_zh(raw: str, max_bytes: int = MAX_ZH) -> str:
    if not raw:
        return ""
    # ECDICT uses literal '\n' / '\r' escapes inside CSV cells
    s = raw.replace("\\r", "").replace("\\n", "\n").replace("\r", "")
    lines = []
    for line in s.split("\n"):
        line = line.strip()
        if not line:
            continue
        # Drop noisy web/rare tags to keep cards clean & compact
        if line.startswith("[网络]") or line.startswith("[人名]") or line.startswith("[地名]"):
            continue
        lines.append(line)
        if len(lines) >= 4:
            break
    out = "\n".join(lines)
    # Trim cleanly on UTF-8 char boundary
    while len(out.encode("utf-8")) > max_bytes and out:
        out = out[:-1]
    return out.strip()


def clean_en(raw: str, max_bytes: int = MAX_EN) -> str:
    if not raw:
        return ""
    s = raw.replace("\\r", "").replace("\\n", "\n").replace("\r", "")
    lines = []
    for line in s.split("\n"):
        line = line.strip()
        if not line:
            continue
        # Keep ASCII-friendly definition lines
        line = "".join(ch if 32 <= ord(ch) <= 126 else " " for ch in line)
        line = re.sub(r"\s+", " ", line).strip()
        if line:
            lines.append(line)
        if len(lines) >= 2:
            break
    out = "\n".join(lines)
    if len(out.encode("utf-8")) > max_bytes:
        out = out[: max_bytes - 3].rsplit(" ", 1)[0] + "..."
    return out.strip()


def clean_phon(raw: str) -> str:
    s = (raw or "").strip().replace("\\n", " ")
    # Keep first pronunciation if separated by ';' or ','
    s = s.split(";")[0].strip()
    if len(s) > 24:
        s = s.split(",")[0].strip()
    # Replace rare combining chars or fullwidth punctuation
    s = s.replace("ˊ", "ˈ").replace("ˋ", "ˌ").replace("ә", "ə").replace("ɡ", "g")
    # Limit length
    while len(s.encode("utf-8")) > MAX_PHON and s:
        s = s[:-1]
    return s


def build_tag(row: dict) -> str:
    tags = set((row.get("tag") or "").split())
    if row.get("oxford") == "1":
        tags.add("ox")
    ordered = [t for t in TAG_ORDER if t in tags]
    return " ".join(ordered[:3])


def normalize_row(row: dict, keep_en: bool = True) -> dict | None:
    w = (row.get("word") or "").strip()
    if not w or len(w) > MAX_WORD:
        return None
    if not re.fullmatch(r"[A-Za-z][A-Za-z'\-\.]*", w):
        return None
    # Skip abbreviations like "a.m." duplicates or pure uppercase acronyms > 5 chars? Keep reasonable ones
    zh = clean_zh(row.get("translation") or "")
    en = clean_en(row.get("definition") or "") if keep_en else ""
    if not zh and not en:
        return None
    # Skip verbose inflected-only entries that just say "过去式"/"现在分词" if we want core words cleanly
    phon = clean_phon(row.get("phonetic") or "")
    tag = build_tag(row)
    return {
        "word": w,
        "key": w.lower(),
        "phon": phon,
        "zh": zh,
        "en": en,
        "tag": tag,
    }


def is_core_word(row: dict) -> bool:
    tags = set((row.get("tag") or "").split())
    if row.get("oxford") == "1":
        return True
    if tags & {"zk", "gk"}:
        return True
    return False


def is_ext_word(row: dict) -> bool:
    tags = set((row.get("tag") or "").split())
    if row.get("oxford") == "1":
        return True
    if tags & {"zk", "gk", "cet4", "cet6", "ky", "toefl", "ielts", "gre"}:
        return True
    try:
        collins = int(row.get("collins") or 0)
    except ValueError:
        collins = 0
    if collins >= 2:
        return True
    try:
        frq = int(row.get("frq") or 0)
    except ValueError:
        frq = 0
    return 0 < frq <= 15000


def dedup_and_sort(entries: list[dict]) -> list[dict]:
    # Prefer lowercase headword when duplicates collide case-insensitively
    best: dict[str, dict] = {}
    for e in entries:
        k = e["key"]
        if k not in best:
            best[k] = e
        else:
            prev = best[k]
            prev_score = (1 if prev["word"].islower() else 0, len(prev["zh"]) > 0, len(prev["phon"]) > 0, len(prev["tag"]))
            cur_score = (1 if e["word"].islower() else 0, len(e["zh"]) > 0, len(e["phon"]) > 0, len(e["tag"]))
            if cur_score > prev_score:
                best[k] = e
    return sorted(best.values(), key=lambda x: x["key"])


def collect_extra_codepoints(entries: list[dict]) -> list[int]:
    cps: set[int] = set()
    # Always include useful UI symbols & Chinese UI labels used in C code!
    ui_chars = (
        "★☆·—…“”‘’（）【】《》，。；：？！、～／－＋×÷→←↑↓✓✗"
        "英汉词典搜索历史收藏随机测试显示隐藏返回清空跳转切换主题浅深核心外置"
        "未找到匹配词条按查看详情无释义空"
        "单词释义音标标签共条第页"
        "ˈˌːæɑɒɔəɜɪʊʌθðʃʒŋɾɫʔ"
    )
    for ch in ui_chars:
        cp = ord(ch)
        if 0x80 <= cp <= 0xFFFF:
            cps.add(cp)
    for e in entries:
        for field in ("phon", "zh", "en", "tag"):
            for ch in e[field]:
                cp = ord(ch)
                if 0x80 <= cp <= 0xFFFF:
                    cps.add(cp)
    return sorted(cps)


def render_ascii_6x12(font_path: str) -> list[list[int]]:
    # Use a crisp pixel-aligned monospace font rendered into 6x12 cells
    font = ImageFont.truetype(font_path, 11)
    glyphs: list[list[int]] = []
    for code in range(0x20, 0x7F):
        ch = chr(code)
        img = Image.new("L", (6, 12), 0)
        d = ImageDraw.Draw(img)
        if ch != " ":
            # Center horizontally and align baseline nicely
            bbox = d.textbbox((0, 0), ch, font=font)
            tw = bbox[2] - bbox[0]
            x = (6 - tw) // 2 - bbox[0]
            # Fixed baseline y=0 gives consistent height across ascenders/descenders
            d.text((x, 0), ch, font=font, fill=255)
        rows = []
        for y in range(12):
            b = 0
            for x in range(6):
                if img.getpixel((x, y)) >= 110:
                    b |= 0x80 >> x
            rows.append(b)
        glyphs.append(rows)
    return glyphs


def is_cjk_or_fullwidth(cp: int) -> bool:
    return (
        0x2E80 <= cp <= 0x9FFF
        or 0xF900 <= cp <= 0xFAFF
        or 0x3000 <= cp <= 0x303F
        or 0xFF00 <= cp <= 0xFFEF
        or cp in (0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0x2605, 0x2606)
    )


def render_extra_12x12(cps: list[int], cjk_font_path: str, ipa_font_path: str) -> list[bytes]:
    # SimSun at 12px uses authentic embedded 12x12 pixel bitmap strikes!
    cjk_font = ImageFont.truetype(cjk_font_path, 12)
    ipa_font = ImageFont.truetype(ipa_font_path, 11)
    # Render to 1-bit using threshold; for SimSun 12px use fontmode='1' (true crisp bitmap!)
    out: list[bytes] = []
    for cp in cps:
        ch = chr(cp)
        img = Image.new("L", (12, 12), 0)
        d = ImageDraw.Draw(img)
        if is_cjk_or_fullwidth(cp):
            d.fontmode = "1"
            d.text((0, 0), ch, font=cjk_font, fill=255)
            thresh = 100
            # Fallback if glyph came out completely blank (e.g., star symbols)
            if img.getbbox() is None:
                d.fontmode = "L"
                d.text((1, 0), ch, font=ipa_font, fill=255)
                thresh = 96
        else:
            # IPA / Latin extended symbols (half-width centered inside 6x12 or 8x12 slot, stored left-aligned)
            d.fontmode = "L"
            bbox = d.textbbox((0, 0), ch, font=ipa_font)
            tw = bbox[2] - bbox[0]
            x = max(0, (6 - tw) // 2) - bbox[0] if tw <= 7 else max(0, (8 - tw) // 2) - bbox[0]
            d.text((x, -1), ch, font=ipa_font, fill=255)
            thresh = 96
            if img.getbbox() is None:
                d.fontmode = "1"
                d.text((0, 0), ch, font=cjk_font, fill=255)
                thresh = 100

        buf = bytearray(24)
        for y in range(12):
            row_bits = 0
            for x in range(12):
                if img.getpixel((x, y)) >= thresh:
                    row_bits |= 0x8000 >> x
            buf[y * 2] = (row_bits >> 8) & 0xFF
            buf[y * 2 + 1] = row_bits & 0xFF
        out.append(bytes(buf))
    return out


def pack_entry(e: dict) -> bytes:
    return (
        e["word"].encode("utf-8") + b"\x00"
        + e["phon"].encode("utf-8") + b"\x00"
        + e["zh"].encode("utf-8") + b"\x00"
        + e["en"].encode("utf-8") + b"\x00"
        + e["tag"].encode("utf-8") + b"\x00"
    )


def write_builtin_c(entries: list[dict], out_path: Path):
    offsets = []
    blob = bytearray()
    for e in entries:
        offsets.append(len(blob))
        blob.extend(pack_entry(e))

    lines = [
        "#include <stdint.h>",
        '#include "dict_data.h"',
        "",
        f"const uint32_t g_builtin_word_count = {len(entries)}u;",
        "",
        "const uint32_t g_builtin_offsets[] = {",
    ]
    for i in range(0, len(offsets), 12):
        chunk = ", ".join(f"{o}u" for o in offsets[i : i + 12])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append("")
    lines.append("const uint8_t g_builtin_blob[] = {")
    for i in range(0, len(blob), 20):
        chunk = ", ".join(f"0x{b:02X}" for b in blob[i : i + 20])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append("")
    out_path.write_text("\n".join(lines), encoding="utf-8")
    print(f"Wrote {out_path.name}: {len(entries)} words, blob={len(blob):,} bytes, index={len(offsets)*4:,} bytes")


def write_font_c(ascii_glyphs: list[list[int]], cps: list[int], bmps: list[bytes], out_path: Path):
    lines = [
        "#include <stdint.h>",
        '#include "font_cjk.h"',
        "",
        "const uint8_t g_font_ascii_6x12[95][12] = {",
    ]
    for i, rows in enumerate(ascii_glyphs):
        ch = chr(0x20 + i)
        if ch in ("\\", "*"):
            comment = f"0x{0x20+i:02X}"
        else:
            comment = ch
        vals = ", ".join(f"0x{b:02X}" for b in rows)
        lines.append(f"    {{{vals}}}, /* {comment} */")
    lines.append("};")
    lines.append("")
    lines.append(f"const uint32_t g_font_extra_count = {len(cps)}u;")
    lines.append("const uint16_t g_font_extra_cps[] = {")
    for i in range(0, len(cps), 12):
        chunk = ", ".join(f"0x{cp:04X}" for cp in cps[i : i + 12])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append("")
    lines.append("const uint8_t g_font_extra_bmp[] = {")
    for bmp in bmps:
        vals = ", ".join(f"0x{b:02X}" for b in bmp)
        lines.append(f"    {vals},")
    lines.append("};")
    lines.append("")
    out_path.write_text("\n".join(lines), encoding="utf-8")
    total = 95 * 12 + len(cps) * 2 + len(bmps) * 24
    print(f"Wrote {out_path.name}: {len(cps)} extra glyphs, raw={total:,} bytes")


def write_ext_dict(entries: list[dict], cps: list[int], bmps: list[bytes], out_path: Path):
    out_path.parent.mkdir(parents=True, exist_ok=True)
    header_size = 32
    index_off = header_size
    index_size = len(entries) * 4
    data_off = index_off + index_size

    offsets = []
    blob = bytearray()
    for e in entries:
        offsets.append(len(blob))
        blob.extend(pack_entry(e))

    # Align glyph tables to 4 bytes
    while (data_off + len(blob)) % 4 != 0:
        blob.append(0)
    glyph_cp_off = data_off + len(blob)
    glyph_bmp_off = glyph_cp_off + len(cps) * 2
    if glyph_bmp_off % 2 != 0:
        glyph_bmp_off += 1

    header = struct.pack(
        ">4sIIIIIII",
        EXT_MAGIC,
        EXT_VERSION,
        len(entries),
        len(cps),
        index_off,
        data_off,
        glyph_cp_off,
        glyph_bmp_off,
    )
    assert len(header) == header_size

    with open(out_path, "wb") as f:
        f.write(header)
        for o in offsets:
            f.write(struct.pack(">I", o))
        f.write(blob)
        for cp in cps:
            f.write(struct.pack(">H", cp))
        while f.tell() < glyph_bmp_off:
            f.write(b"\x00")
        for bmp in bmps:
            f.write(bmp)

    size = out_path.stat().st_size
    print(f"Wrote {out_path}: {len(entries)} words, {len(cps)} glyphs, total={size:,} bytes ({size/1024/1024:.2f} MB)")


def write_core_csv(entries: list[dict], out_path: Path):
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["word", "phonetic", "zh", "en", "tag"])
        for e in entries:
            w.writerow([e["word"], e["phon"], e["zh"], e["en"], e["tag"]])
    print(f"Wrote {out_path}: {len(entries)} rows ({out_path.stat().st_size:,} bytes)")


def ext_rank(row: dict) -> tuple:
    tags = set((row.get("tag") or "").split())
    ox = 1 if row.get("oxford") == "1" else 0
    exam_hits = len(tags & {"zk", "gk", "cet4", "cet6", "ky", "toefl", "ielts", "gre"})
    exam = 1 if (ox or exam_hits > 0) else 0
    try:
        collins = int(row.get("collins") or 0)
    except ValueError:
        collins = 0
    try:
        frq = int(row.get("frq") or 0)
    except ValueError:
        frq = 0
    try:
        bnc = int(row.get("bnc") or 0)
    except ValueError:
        bnc = 0
    return (
        -exam,
        -ox,
        -exam_hits,
        -collins,
        frq if frq > 0 else 999999,
        bnc if bnc > 0 else 999999,
        len((row.get("word") or "").strip()),
    )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--csv", required=True, help="Path to ecdict.csv")
    parser.add_argument("--project", default=str(Path(__file__).resolve().parent.parent))
    parser.add_argument("--no-ext", action="store_true")
    parser.add_argument("--max-core", type=int, default=0, help="0 = keep all core words (A-Z)")
    parser.add_argument("--ext-limit", type=int, default=0, help="0 = default filter; >0 = top N ranked words with zh")
    parser.add_argument("--ext-no-en", action="store_true", help="Omit English definitions in DICT.DAT to fit more words")
    args = parser.parse_args()

    proj = Path(args.project)
    core_raw = []
    ext_raw = []
    ext_ranked: dict[str, tuple[tuple, dict]] = {}

    with open(args.csv, encoding="utf-8", newline="") as f:
        r = csv.DictReader(f)
        for row in r:
            if is_core_word(row):
                e = normalize_row(row, keep_en=False)  # keep built-in ultra-compact under 1 MB ROM
                if e:
                    core_raw.append(e)
            if not args.no_ext:
                if args.ext_limit > 0:
                    e2 = normalize_row(row, keep_en=not args.ext_no_en)
                    if e2 and e2["zh"]:
                        rk = ext_rank(row)
                        k = e2["key"]
                        if k not in ext_ranked or rk < ext_ranked[k][0]:
                            ext_ranked[k] = (rk, e2)
                elif is_ext_word(row):
                    e2 = normalize_row(row, keep_en=not args.ext_no_en)
                    if e2:
                        ext_raw.append(e2)

    core_entries = dedup_and_sort(core_raw)
    if args.max_core > 0 and len(core_entries) > args.max_core:
        # Rank by tag richness (ox > zk > gk) while keeping full A-Z coverage
        def core_rank(e: dict) -> tuple:
            ts = set(e["tag"].split())
            return (
                1 if "ox" in ts else 0,
                1 if "zk" in ts else 0,
                1 if "gk" in ts else 0,
                1 if e["phon"] else 0,
                -len(e["word"]),
            )
        core_entries.sort(key=core_rank, reverse=True)
        core_entries = sorted(core_entries[: args.max_core], key=lambda x: x["key"])
    print(f"Selected CORE entries: {len(core_entries)} (first={core_entries[0]['word']}, last={core_entries[-1]['word']})")

    cjk_font = find_cjk_font()
    ipa_font = find_ipa_font()
    ascii_font = find_ascii_font()
    print(f"Fonts: CJK={cjk_font}, IPA={ipa_font}, ASCII={ascii_font}")

    ascii_glyphs = render_ascii_6x12(ascii_font)
    core_cps = collect_extra_codepoints(core_entries)
    core_bmps = render_extra_12x12(core_cps, cjk_font, ipa_font)

    write_core_csv(core_entries, proj / "data" / "core_words.csv")
    write_builtin_c(core_entries, proj / "src" / "dict_builtin.c")
    write_font_c(ascii_glyphs, core_cps, core_bmps, proj / "src" / "font_cjk.c")

    if not args.no_ext:
        if args.ext_limit > 0:
            top = [x[1] for x in sorted(ext_ranked.values(), key=lambda x: x[0])[: args.ext_limit]]
            ext_entries = sorted(top, key=lambda x: x["key"])
        else:
            ext_entries = dedup_and_sort(ext_raw)
        print(f"Selected EXT entries: {len(ext_entries)} (first={ext_entries[0]['word']}, last={ext_entries[-1]['word']})")
        ext_cps = collect_extra_codepoints(ext_entries)
        ext_bmps = render_extra_12x12(ext_cps, cjk_font, ipa_font)
        write_ext_dict(ext_entries, ext_cps, ext_bmps, proj / "dict" / "DICT.DAT")


if __name__ == "__main__":
    sys.exit(main())
