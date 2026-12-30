"""EngDict v2 Builder: LZ4-lite compressed dictionary + 2-bit AA fonts + Pinyin index.

Data source: ECDICT (https://github.com/skywind3000/ECDICT, MIT License).
Fonts rendered into 4-level (2-bit) anti-aliased bitmaps for smooth RGB565 blending on fx-CG50.
"""
from __future__ import annotations

import argparse
import csv
import re
import struct
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
from pypinyin import lazy_pinyin

EXT_MAGIC = b"CGDC"
EXT_VERSION = 2

DICT_BLOCK_SIZE = 24
GLYPH_BLOCK_SIZE = 32
PY_BLOCK_SIZE = 32
KEY_PREFIX_LEN = 16

MAX_WORD = 38
MAX_PHON = 60
MAX_ZH = 220
MAX_EN = 160
MAX_TAG = 23

# Prioritize domestic exam tags ahead of 'ox' so zk/gk/ky/cet4/cet6 are never dropped
TAG_ORDER = ("zk", "gk", "ky", "cet4", "cet6", "ielts", "toefl", "gre", "ox")


# ---------------------------------------------------------------------------
# Fast LZ4-lite compressor & Python reference decoder (exact match to C code)
# ---------------------------------------------------------------------------
def _emit_len(out: bytearray, extra: int):
    while extra >= 255:
        out.append(255)
        extra -= 255
    out.append(extra)


def lz4lite_compress(data: bytes) -> bytes:
    n = len(data)
    if n < 8:
        return b""
    out = bytearray()
    ht: dict[bytes, int] = {}
    anchor = 0
    i = 0
    limit = n - 5

    while i < limit:
        key = data[i : i + 4]
        prev = ht.get(key)
        ht[key] = i
        if prev is not None and 0 < i - prev <= 65535 and data[prev : prev + 4] == key:
            # Extend match greedily
            mlen = 4
            max_mlen = n - i
            while mlen < max_mlen and data[prev + mlen] == data[i + mlen]:
                mlen += 1
            off = i - prev
            lit_len = i - anchor
            tok_lit = min(lit_len, 15)
            tok_mat = min(mlen - 4, 15)
            out.append((tok_lit << 4) | tok_mat)
            if tok_lit == 15:
                _emit_len(out, lit_len - 15)
            out.extend(data[anchor:i])
            out.append((off >> 8) & 0xFF)
            out.append(off & 0xFF)
            if tok_mat == 15:
                _emit_len(out, (mlen - 4) - 15)
            i += mlen
            anchor = i
            if i < limit:
                ht[data[i - 2 : i + 2]] = i - 2
        else:
            i += 1

    lit_len = n - anchor
    tok_lit = min(lit_len, 15)
    out.append(tok_lit << 4)
    if tok_lit == 15:
        _emit_len(out, lit_len - 15)
    out.extend(data[anchor:n])
    return bytes(out)


def lz4lite_decompress(src: bytes) -> bytes:
    sp = 0
    sn = len(src)
    dst = bytearray()
    while sp < sn:
        tok = src[sp]
        sp += 1
        lit_len = tok >> 4
        if lit_len == 15:
            while True:
                b = src[sp]
                sp += 1
                lit_len += b
                if b != 255:
                    break
        dst.extend(src[sp : sp + lit_len])
        sp += lit_len
        if sp >= sn:
            break
        off = (src[sp] << 8) | src[sp + 1]
        sp += 2
        mlen = (tok & 0x0F) + 4
        if (tok & 0x0F) == 15:
            while True:
                b = src[sp]
                sp += 1
                mlen += b
                if b != 255:
                    break
        start = len(dst) - off
        for k in range(mlen):
            dst.append(dst[start + k])
    return bytes(dst)


def pack_block(raw: bytes) -> tuple[bytes, int, int]:
    """Returns (payload_bytes, comp_len_or_0_if_raw, raw_len)."""
    comp = lz4lite_compress(raw)
    if comp and len(comp) < len(raw):
        assert lz4lite_decompress(comp) == raw, "LZ4-lite roundtrip failed!"
        return comp, len(comp), len(raw)
    return raw, 0, len(raw)


# ---------------------------------------------------------------------------
# Font rendering (2-bit anti-aliased: levels 0, 1, 2, 3)
# ---------------------------------------------------------------------------
def quantize_2bit(v: int) -> int:
    if v < 36:
        return 0
    if v < 118:
        return 1
    if v < 204:
        return 2
    return 3


def pack_2bit_rows(img: Image.Image, w: int, h: int) -> bytes:
    stride = (w * 2 + 7) // 8
    out = bytearray(stride * h)
    for y in range(h):
        row_off = y * stride
        for x in range(w):
            q = quantize_2bit(img.getpixel((x, y)))
            if q:
                byte_idx = row_off + (x >> 2)
                shift = 6 - ((x & 3) << 1)
                out[byte_idx] |= q << shift
    return bytes(out)


def render_prop_ascii(font_path: str, font_size: int, cell_h: int, baseline_y: int):
    font = ImageFont.truetype(font_path, font_size)
    # Ascent metric for consistent baseline alignment across all characters
    ascent, _ = font.getmetrics()
    meta = []  # (width, stride, offset)
    blob = bytearray()
    for code in range(0x20, 0x7F):
        ch = chr(code)
        if ch == " ":
            adv = max(4, cell_h // 4)
            meta.append((adv, 0, len(blob)))
            continue
        adv = max(2, int(round(font.getlength(ch))))
        img = Image.new("L", (adv + 2, cell_h), 0)
        d = ImageDraw.Draw(img)
        d.text((0, baseline_y - ascent), ch, font=font, fill=255)
        # Crop strictly to adv (or expand by 1 if rightmost pixel lit)
        bbox = img.getbbox()
        w = adv
        if bbox and bbox[2] > w:
            w = min(bbox[2], adv + 2)
        stride = (w * 2 + 7) // 8
        raw = pack_2bit_rows(img, w, cell_h)
        meta.append((w, stride, len(blob)))
        blob.extend(raw)
    return meta, bytes(blob)


def is_fullwidth(cp: int) -> bool:
    return (
        0x2E80 <= cp <= 0x9FFF
        or 0xF900 <= cp <= 0xFAFF
        or 0x3000 <= cp <= 0x303F
        or 0xFF00 <= cp <= 0xFFEF
        or cp in (0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0x2605, 0x2606)
    )


def render_cjk_14_aa(cps: list[int], cjk_font_path: str, ipa_font_path: str) -> list[bytes]:
    # 14x14 cell, 2 bits/px -> 4 bytes/row (16 px padded), 56 bytes/glyph (compresses well!)
    cjk_font = ImageFont.truetype(cjk_font_path, 13)
    cjk_asc, _ = cjk_font.getmetrics()
    ipa_font = ImageFont.truetype(ipa_font_path, 13)
    ipa_asc, _ = ipa_font.getmetrics()

    out = []
    for cp in cps:
        ch = chr(cp)
        img = Image.new("L", (14, 14), 0)
        d = ImageDraw.Draw(img)
        if is_fullwidth(cp):
            bbox = d.textbbox((0, 0), ch, font=cjk_font)
            tw = bbox[2] - bbox[0]
            x = (14 - tw) // 2 - bbox[0]
            y = 12 - cjk_asc
            d.text((x, y), ch, font=cjk_font, fill=255)
            # Boost slightly for crispness on LCD
            if img.getbbox() is None:
                d.text((1, 0), ch, font=ipa_font, fill=255)
            # Slight contrast gamma boost so thin strokes stay dark & legible
            img = img.point(lambda v: min(255, int(v * 1.18)) if v > 20 else 0)
        else:
            # Half-width IPA / extended Latin (centered in 8px slot!)
            bbox = d.textbbox((0, 0), ch, font=ipa_font)
            tw = bbox[2] - bbox[0]
            slot = 8 if tw <= 8 else 10
            x = max(0, (slot - tw) // 2) - bbox[0]
            y = 11 - ipa_asc
            d.text((x, y), ch, font=ipa_font, fill=255)
            if img.getbbox() is None:
                d.text((0, 12 - cjk_asc), ch, font=cjk_font, fill=255)
            img = img.point(lambda v: min(255, int(v * 1.15)) if v > 20 else 0)

        out.append(pack_2bit_rows(img, 14, 14))  # 56 bytes (stride=4, h=14)
    return out


# ---------------------------------------------------------------------------
# Dictionary parsing & Pinyin index extraction
# ---------------------------------------------------------------------------
def clean_zh(raw: str, max_bytes: int = MAX_ZH) -> str:
    if not raw:
        return ""
    s = raw.replace("\\r", "").replace("\\n", "\n").replace("\r", "")
    lines = []
    for line in s.split("\n"):
        line = line.strip()
        if not line:
            continue
        if line.startswith("[网络]") or line.startswith("[人名]") or line.startswith("[地名]"):
            continue
        lines.append(line)
        if len(lines) >= 4:
            break
    out = "\n".join(lines)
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
    s = (raw or "").strip().replace("\\r", "").replace("\\n", " ")
    s = s.split(";")[0].strip()
    if len(s) > 24:
        s = s.split(",")[0].strip()
    s = s.replace("ˊ", "ˈ").replace("ˋ", "ˌ").replace("ә", "ə").replace("ɡ", "g")
    while len(s.encode("utf-8")) > MAX_PHON and s:
        s = s[:-1]
    return s


def build_tag(row: dict) -> str:
    tags = set((row.get("tag") or "").split())
    if row.get("oxford") == "1":
        tags.add("ox")
    ordered = [t for t in TAG_ORDER if t in tags]
    out = []
    cur_len = 0
    for t in ordered[:4]:
        add = len(t) + (1 if out else 0)
        if cur_len + add > MAX_TAG:
            break
        out.append(t)
        cur_len += add
    return " ".join(out)


def normalize_row(row: dict, keep_en: bool = True) -> dict | None:
    w = (row.get("word") or "").strip()
    if not w or len(w) > MAX_WORD:
        return None
    if not re.fullmatch(r"[A-Za-z][A-Za-z'\-\.]*", w):
        return None
    zh = clean_zh(row.get("translation") or "")
    en = clean_en(row.get("definition") or "") if keep_en else ""
    if not zh and not en:
        return None
    phon = clean_phon(row.get("phonetic") or "")
    tag = build_tag(row)
    return {"word": w, "key": w.lower(), "phon": phon, "zh": zh, "en": en, "tag": tag}


def is_core_word(row: dict) -> bool:
    tags = set((row.get("tag") or "").split())
    return row.get("oxford") == "1" or bool(tags & {"zk", "gk"})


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


def dedup_and_sort(entries: list[dict]) -> list[dict]:
    best: dict[str, dict] = {}
    for e in entries:
        k = e["key"]
        if k not in best:
            best[k] = e
        else:
            p = best[k]
            ps = (1 if p["word"].islower() else 0, len(p["zh"]) > 0, len(p["phon"]) > 0, len(p["tag"]))
            cs = (1 if e["word"].islower() else 0, len(e["zh"]) > 0, len(e["phon"]) > 0, len(e["tag"]))
            if cs > ps:
                best[k] = e
    return sorted(best.values(), key=lambda x: x["key"])


def extract_zh_terms(zh: str, max_terms: int = 2) -> list[str]:
    """Extract 1-2 clean short Chinese head-meanings for Pinyin reverse lookup."""
    terms = []
    seen = set()
    # Strip POS prefixes, bracket tags like [计], parentheses
    cleaned = re.sub(r"\[[^\]]*\]|（[^）]*）|\([^)]*\)|<[^>]*>", "", zh)
    cleaned = re.sub(r"\b[a-z/]{1,6}\.", "", cleaned)
    parts = re.split(r"[\n,;；，、。/]+", cleaned)
    for part in parts:
        # Keep CJK characters only
        han = "".join(ch for ch in part if "\u4e00" <= ch <= "\u9fff")
        if 1 <= len(han) <= 4 and han not in seen:
            seen.add(han)
            terms.append(han)
            if len(terms) >= max_terms:
                break
    return terms


def build_pinyin_index(entries: list[dict], max_terms_per_word: int = 2) -> list[tuple[str, int, str]]:
    """Returns sorted list of (pinyin_ascii, word_idx, zh_term)."""
    pairs = []
    py_cache: dict[str, str] = {}
    for idx, e in enumerate(entries):
        if not e["zh"]:
            continue
        for term in extract_zh_terms(e["zh"], max_terms=max_terms_per_word):
            py = py_cache.get(term)
            if py is None:
                py = "".join(lazy_pinyin(term)).lower()
                py = re.sub(r"[^a-z]", "", py)
                py_cache[term] = py
            if 1 <= len(py) <= 24:
                pairs.append((py, idx, term))
    pairs.sort(key=lambda x: (x[0], x[1]))
    return pairs


def collect_extra_codepoints(entries: list[dict], py_pairs: list[tuple[str, int, str]]) -> list[int]:
    cps: set[int] = set()
    ui_chars = (
        "★☆·—…“”‘’（）【】《》，。；：？！、～／－＋×÷→←↑↓✓✗"
        "英汉词典拼音搜索历史收藏随机测试显示隐藏返回清空跳转切换主题浅深核心外置"
        "未找到匹配词条按查看详情无释义空"
        "单词释义音标标签共条第页全部仅取消删除上词下个入"
        "选择首字母快速方向键暂无查询记录已加入收藏夹满英拼"
        "模糊近似精准容错提示开启关闭左右光标移动简全"
        "中考高考考研四级六级雅思托福牛津扩展内置精整关机确认其他键再常见原形词组"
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
    for _, _, term in py_pairs:
        for ch in term:
            cp = ord(ch)
            if 0x80 <= cp <= 0xFFFF:
                cps.add(cp)
    return sorted(cps)


def pack_entry(e: dict) -> bytes:
    return (
        e["word"].encode("utf-8") + b"\x00"
        + e["phon"].encode("utf-8") + b"\x00"
        + e["zh"].encode("utf-8") + b"\x00"
        + e["en"].encode("utf-8") + b"\x00"
        + e["tag"].encode("utf-8") + b"\x00"
    )


def pad_key(s: str) -> bytes:
    b = s.lower().encode("ascii", "ignore")[: KEY_PREFIX_LEN - 1]
    return b + b"\x00" * (KEY_PREFIX_LEN - len(b))


def build_dict_blocks(entries: list[dict]):
    keys = []
    descs = []  # (off_in_blob, comp_len, raw_len)
    blob = bytearray()
    max_raw = 0
    for start in range(0, len(entries), DICT_BLOCK_SIZE):
        chunk = entries[start : start + DICT_BLOCK_SIZE]
        keys.append(pad_key(chunk[0]["key"]))
        raw = b"".join(pack_entry(e) for e in chunk)
        max_raw = max(max_raw, len(raw))
        payload, clen, rlen = pack_block(raw)
        descs.append((len(blob), clen, rlen))
        blob.extend(payload)
    assert max_raw <= 12288, f"Block raw size {max_raw} exceeds 12KB buffer!"
    return keys, descs, bytes(blob), max_raw


def build_py_blocks(pairs: list[tuple[str, int, str]]):
    keys = []
    descs = []
    blob = bytearray()
    max_raw = 0
    for start in range(0, len(pairs), PY_BLOCK_SIZE):
        chunk = pairs[start : start + PY_BLOCK_SIZE]
        keys.append(pad_key(chunk[0][0]))
        raw = bytearray()
        for py, widx, term in chunk:
            raw.extend(struct.pack(">I", widx))
            raw.extend(py.encode("ascii") + b"\x00")
            raw.extend(term.encode("utf-8") + b"\x00")
        raw_b = bytes(raw)
        max_raw = max(max_raw, len(raw_b))
        payload, clen, rlen = pack_block(raw_b)
        descs.append((len(blob), clen, rlen))
        blob.extend(payload)
    assert max_raw <= 4096, f"Pinyin block raw size {max_raw} exceeds 4KB buffer!"
    return keys, descs, bytes(blob), max_raw


def build_glyph_blocks(bmps: list[bytes]):
    descs = []
    blob = bytearray()
    for start in range(0, len(bmps), GLYPH_BLOCK_SIZE):
        raw = b"".join(bmps[start : start + GLYPH_BLOCK_SIZE])
        payload, clen, rlen = pack_block(raw)
        descs.append((len(blob), clen, rlen))
        blob.extend(payload)
    return descs, bytes(blob)


# ---------------------------------------------------------------------------
# C source writers
# ---------------------------------------------------------------------------
def _c_hex_array(lines: list[str], name: str, data: bytes, per_line: int = 20):
    lines.append(f"const uint8_t {name}[] = {{")
    for i in range(0, len(data), per_line):
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in data[i : i + per_line]) + ",")
    lines.append("};")
    lines.append("")


def _c_keys_array(lines: list[str], name: str, keys: list[bytes]):
    lines.append(f"const char {name}[][KEY_PREFIX_LEN] = {{")
    for k in keys:
        s = k.split(b"\x00", 1)[0].decode("ascii", "ignore")
        lines.append(f'    "{s}",')
    lines.append("};")
    lines.append("")


def _c_descs_array(lines: list[str], name: str, descs: list[tuple[int, int, int]]):
    lines.append(f"const BlockDesc {name}[] = {{")
    for i in range(0, len(descs), 4):
        chunk = ", ".join(f"{{{o}u,{c}u,{r}u}}" for o, c, r in descs[i : i + 4])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append("")


def write_font_c(head_meta, head_blob, body_meta, body_blob, cps, g_descs, g_blob, out_path: Path):
    lines = [
        "#include <stdint.h>",
        '#include "dict_data.h"',
        '#include "font_cjk.h"',
        "",
        "const PropGlyphMeta g_font_head_meta[95] = {",
    ]
    for w, s, off in head_meta:
        lines.append(f"    {{{w}u, {s}u, {off}u}},")
    lines.extend(["};", ""])
    _c_hex_array(lines, "g_font_head_data", head_blob)

    lines.append("const PropGlyphMeta g_font_body_meta[95] = {")
    for w, s, off in body_meta:
        lines.append(f"    {{{w}u, {s}u, {off}u}},")
    lines.extend(["};", ""])
    _c_hex_array(lines, "g_font_body_data", body_blob)

    lines.append(f"const uint32_t g_font_extra_count = {len(cps)}u;")
    lines.append(f"const uint32_t g_font_extra_blk_count = {len(g_descs)}u;")
    lines.append("const uint16_t g_font_extra_cps[] = {")
    for i in range(0, len(cps), 12):
        lines.append("    " + ", ".join(f"0x{cp:04X}" for cp in cps[i : i + 12]) + ",")
    lines.extend(["};", ""])
    _c_descs_array(lines, "g_font_extra_blocks", g_descs)
    _c_hex_array(lines, "g_font_extra_blob", g_blob)
    out_path.write_text("\n".join(lines), encoding="utf-8")
    raw_cjk = len(cps) * 56
    print(
        f"Wrote {out_path.name}: head22={len(head_blob):,}B, body14={len(body_blob):,}B, "
        f"cjk14={len(cps)} glyphs ({len(g_blob):,}B compressed vs {raw_cjk:,}B raw, "
        f"{raw_cjk/max(1,len(g_blob)):.2f}x)"
    )


def write_builtin_c(entries, d_keys, d_descs, d_blob, py_pairs, p_keys, p_descs, p_blob, out_path: Path):
    lines = [
        "#include <stdint.h>",
        '#include "dict_data.h"',
        "",
        f"const uint32_t g_core_word_count = {len(entries)}u;",
        f"const uint32_t g_core_block_count = {len(d_descs)}u;",
        "",
    ]
    _c_keys_array(lines, "g_core_block_keys", d_keys)
    _c_descs_array(lines, "g_core_blocks", d_descs)
    _c_hex_array(lines, "g_core_blob", d_blob)

    lines.append(f"const uint32_t g_core_py_count = {len(py_pairs)}u;")
    lines.append(f"const uint32_t g_core_py_block_count = {len(p_descs)}u;")
    lines.append("")
    _c_keys_array(lines, "g_core_py_keys", p_keys)
    _c_descs_array(lines, "g_core_py_blocks", p_descs)
    _c_hex_array(lines, "g_core_py_blob", p_blob)
    out_path.write_text("\n".join(lines), encoding="utf-8")
    raw_d = sum(r for _, _, r in d_descs)
    raw_p = sum(r for _, _, r in p_descs)
    print(
        f"Wrote {out_path.name}: {len(entries)} words ({len(d_blob):,}B comp vs {raw_d:,}B raw, {raw_d/max(1,len(d_blob)):.2f}x), "
        f"{len(py_pairs)} pinyin ({len(p_blob):,}B comp vs {raw_p:,}B raw, {raw_p/max(1,len(p_blob)):.2f}x)"
    )


def write_ext_dict_v2(entries, cps, py_pairs, d_keys, d_descs, d_blob, g_descs, g_blob, p_keys, p_descs, p_blob, out_path: Path):
    out_path.parent.mkdir(parents=True, exist_ok=True)
    header_size = 64

    pos = header_size
    dict_tbl_off = pos
    pos += len(d_descs) * 8
    dict_keys_off = pos
    pos += len(d_keys) * KEY_PREFIX_LEN
    dict_blob_off = pos
    pos += len(d_blob)
    while pos % 4 != 0:
        pos += 1

    glyph_cp_off = pos
    pos += len(cps) * 2
    while pos % 4 != 0:
        pos += 1
    glyph_tbl_off = pos
    pos += len(g_descs) * 8
    glyph_blob_off = pos
    pos += len(g_blob)
    while pos % 4 != 0:
        pos += 1

    py_keys_off = pos
    pos += len(p_keys) * KEY_PREFIX_LEN
    py_tbl_off = pos
    pos += len(p_descs) * 8
    py_blob_off = pos
    pos += len(p_blob)

    header = struct.pack(
        ">4sIIIIIIIIIIIIIII",
        EXT_MAGIC,
        EXT_VERSION,
        len(entries),
        DICT_BLOCK_SIZE,
        len(d_descs),
        dict_tbl_off,
        dict_keys_off,
        len(cps),
        GLYPH_BLOCK_SIZE,
        len(g_descs),
        glyph_cp_off,
        glyph_tbl_off,
        len(py_pairs),
        len(p_descs),
        py_keys_off,
        py_tbl_off,
    )
    assert len(header) == header_size

    with open(out_path, "wb") as f:
        f.write(header)
        for o, c, r in d_descs:
            f.write(struct.pack(">IHH", dict_blob_off + o, c, r))
        for k in d_keys:
            f.write(k)
        f.write(d_blob)
        while f.tell() < glyph_cp_off:
            f.write(b"\x00")
        for cp in cps:
            f.write(struct.pack(">H", cp))
        while f.tell() < glyph_tbl_off:
            f.write(b"\x00")
        for o, c, r in g_descs:
            f.write(struct.pack(">IHH", glyph_blob_off + o, c, r))
        f.write(g_blob)
        while f.tell() < py_keys_off:
            f.write(b"\x00")
        for k in p_keys:
            f.write(k)
        for o, c, r in p_descs:
            f.write(struct.pack(">IHH", py_blob_off + o, c, r))
        f.write(p_blob)

    sz = out_path.stat().st_size
    raw_d = sum(r for _, _, r in d_descs)
    raw_g = sum(r for _, _, r in g_descs)
    raw_p = sum(r for _, _, r in p_descs)
    print(
        f"Wrote {out_path}: {sz:,}B ({sz/1024/1024:.2f} MB) | "
        f"dict={len(d_blob):,}B/{raw_d:,}B ({raw_d/max(1,len(d_blob)):.2f}x) | "
        f"font={len(g_blob):,}B/{raw_g:,}B ({raw_g/max(1,len(g_blob)):.2f}x) | "
        f"py={len(p_blob):,}B/{raw_p:,}B ({raw_p/max(1,len(p_blob)):.2f}x)"
    )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--csv", required=True)
    parser.add_argument("--project", default=str(Path(__file__).resolve().parent.parent))
    parser.add_argument("--no-ext", action="store_true")
    parser.add_argument("--ext-limit", type=int, default=48000)
    args = parser.parse_args()

    proj = Path(args.project)
    core_raw = []
    ext_ranked: dict[str, tuple[tuple, dict]] = {}

    with open(args.csv, encoding="utf-8", newline="") as f:
        for row in csv.DictReader(f):
            if is_core_word(row):
                e = normalize_row(row, keep_en=False)
                if e:
                    core_raw.append(e)
            if not args.no_ext and args.ext_limit > 0:
                tags = set((row.get("tag") or "").split())
                ox = 1 if row.get("oxford") == "1" else 0
                try:
                    coll = int(row.get("collins") or 0)
                except ValueError:
                    coll = 0
                keep_en = bool(ox or (tags & {"zk", "gk", "cet4", "cet6", "ky", "ielts", "toefl", "gre"}) or coll > 0)
                e2 = normalize_row(row, keep_en=keep_en)
                if e2 and e2["zh"]:
                    rk = ext_rank(row)
                    k = e2["key"]
                    if k not in ext_ranked or rk < ext_ranked[k][0]:
                        ext_ranked[k] = (rk, e2)

    core_entries = dedup_and_sort(core_raw)
    print(f"CORE: {len(core_entries)} words ({core_entries[0]['word']}..{core_entries[-1]['word']})")

    cjk_font = "C:/Windows/Fonts/msyh.ttc"
    ipa_font = "C:/Windows/Fonts/segoeui.ttf"
    head_font = "C:/Windows/Fonts/segoeuib.ttf"
    body_font = "C:/Windows/Fonts/segoeui.ttf"

    head_meta, head_blob = render_prop_ascii(head_font, 20, 22, 17)
    body_meta, body_blob = render_prop_ascii(body_font, 13, 14, 11)

    core_py = build_pinyin_index(core_entries, max_terms_per_word=2)
    core_cps = collect_extra_codepoints(core_entries, core_py)
    core_bmps = render_cjk_14_aa(core_cps, cjk_font, ipa_font)

    cd_keys, cd_descs, cd_blob, cd_max = build_dict_blocks(core_entries)
    cp_keys, cp_descs, cp_blob, cp_max = build_py_blocks(core_py)
    cg_descs, cg_blob = build_glyph_blocks(core_bmps)
    print(f"Max CORE raw block sizes: dict={cd_max}B, py={cp_max}B")

    write_font_c(head_meta, head_blob, body_meta, body_blob, core_cps, cg_descs, cg_blob, proj / "src" / "font_cjk.c")
    write_builtin_c(core_entries, cd_keys, cd_descs, cd_blob, core_py, cp_keys, cp_descs, cp_blob, proj / "src" / "dict_builtin.c")

    if not args.no_ext:
        top = [x[1] for x in sorted(ext_ranked.values(), key=lambda x: x[0])[: args.ext_limit]]
        ext_entries = sorted(top, key=lambda x: x["key"])
        print(f"EXT: {len(ext_entries)} words ({ext_entries[0]['word']}..{ext_entries[-1]['word']})")
        ext_py = build_pinyin_index(ext_entries, max_terms_per_word=2)
        ext_cps = collect_extra_codepoints(ext_entries, ext_py)
        ext_bmps = render_cjk_14_aa(ext_cps, cjk_font, ipa_font)

        ed_keys, ed_descs, ed_blob, ed_max = build_dict_blocks(ext_entries)
        ep_keys, ep_descs, ep_blob, ep_max = build_py_blocks(ext_py)
        eg_descs, eg_blob = build_glyph_blocks(ext_bmps)
        print(f"Max EXT raw block sizes: dict={ed_max}B, py={ep_max}B")

        write_ext_dict_v2(
            ext_entries, ext_cps, ext_py,
            ed_keys, ed_descs, ed_blob,
            eg_descs, eg_blob,
            ep_keys, ep_descs, ep_blob,
            proj / "dict" / "DICT.DAT",
        )


if __name__ == "__main__":
    sys.exit(main())
