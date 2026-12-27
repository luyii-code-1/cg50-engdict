"""Extract compact high-value English phrases table (src/phrase_table.c) from ECDICT.

Includes:
  1. All Oxford / exam-tagged / Collins multi-word phrases (2-4 words)
  2. Common phrasal verbs & idioms starting with high-frequency verbs/prepositions
  3. Curated student essentials to guarantee zero gaps (look up, take off, etc.)
Stored in flash .rodata (0 bytes static RAM, 0 flash I/O!).
"""
from __future__ import annotations

import argparse
import csv
import re
from pathlib import Path

CURATED_ESSENTIALS = [
    ("a lot of", "许多，大量"),
    ("all of a sudden", "突然，猛然"),
    ("as soon as", "一……就……"),
    ("as well as", "以及；和……一样"),
    ("at least", "至少"),
    ("at most", "至多"),
    ("be able to", "能够"),
    ("because of", "因为，由于"),
    ("belong to", "属于"),
    ("break down", "出故障；崩溃；分解"),
    ("by the way", "顺便说一下"),
    ("calm down", "冷静下来"),
    ("carry out", "执行，实施"),
    ("catch up with", "赶上"),
    ("come up with", "想出，提出"),
    ("consist of", "由……组成"),
    ("deal with", "处理，应对"),
    ("depend on", "取决于；依赖"),
    ("even though", "尽管，即使"),
    ("figure out", "弄清楚，算出"),
    ("find out", "发现，查明"),
    ("focus on", "专注于"),
    ("for example", "例如"),
    ("get along with", "与……相处融洽"),
    ("give in", "屈服，让步"),
    ("give up", "放弃"),
    ("in fact", "事实上"),
    ("in front of", "在……前面"),
    ("in order to", "为了"),
    ("in time", "及时"),
    ("instead of", "代替，而不是"),
    ("keep in touch", "保持联系"),
    ("look after", "照顾，照看"),
    ("look for", "寻找"),
    ("look forward to", "期待，盼望"),
    ("look up", "查阅；抬头看"),
    ("make sure", "确保，确认"),
    ("make up", "组成；编造；弥补"),
    ("no longer", "不再"),
    ("on time", "准时"),
    ("out of", "出于；在……之外"),
    ("pay attention to", "注意，关注"),
    ("pick up", "捡起；接人；学会"),
    ("point out", "指出"),
    ("put away", "收起来，放好"),
    ("put off", "推迟，拖延"),
    ("put on", "穿上；上演"),
    ("right away", "立刻，马上"),
    ("run out of", "用完，耗尽"),
    ("set up", "建立，设立"),
    ("show up", "出现，露面"),
    ("slow down", "减速，放慢"),
    ("so far", "到目前为止"),
    ("take care of", "照顾；处理"),
    ("take off", "脱下；起飞；成功"),
    ("take part in", "参加，参与"),
    ("take place", "发生，举行"),
    ("turn down", "调小；拒绝"),
    ("turn off", "关掉"),
    ("turn on", "打开"),
    ("turn up", "调大；出现"),
    ("used to", "过去常常"),
]

CORE_HEADS = {
    "a", "all", "as", "at", "be", "break", "bring", "by", "call", "carry", "come",
    "cut", "do", "fall", "find", "for", "get", "give", "go", "have", "hold", "in",
    "keep", "look", "make", "no", "of", "on", "out", "pay", "pick", "point", "put",
    "run", "set", "show", "so", "stand", "take", "to", "turn", "up", "with", "work",
}

NOISE_PREFIXES = (
    "[网络]", "[人名]", "[地名]", "[电影]", "[书名]", "[音乐]", "[机]",
    "[电]", "[化]", "[生]", "[矿]", "[建]", "[海]", "[军]", "[航]", "[计]",
    "[法]", "[经]", "[医]", "[农]", "[体]", "[乐]", "[语]", "[天]", "[地]",
)

BAD_ZH_CHARS = re.compile(r"[a-zA-Z0-9\[\]<>]")


def clean_phrase_zh(raw: str) -> str:
    s = (raw or "").replace("\\r", "").replace("\\n", "\n").strip()
    if not s:
        return ""
    for ln in s.split("\n"):
        ln = ln.strip()
        if not ln:
            continue
        if ln.startswith(NOISE_PREFIXES):
            continue
        # Strip leading POS markers like "n. " or "v. "
        ln = re.sub(r"^(?:[a-z]+\.\s*)+", "", ln).strip()
        if not ln:
            continue
        # Trim overly long translations at separator
        if len(ln) > 22:
            parts = re.split(r"[；;，,]", ln)
            acc = []
            for pt in parts:
                pt = pt.strip()
                if not pt:
                    continue
                if sum(len(x) for x in acc) + len(pt) <= 18 or not acc:
                    acc.append(pt)
                else:
                    break
            ln = "，".join(acc)
        while len(ln.encode("utf-8")) > 54 and ln:
            ln = ln[:-1]
        if ln and not BAD_ZH_CHARS.search(ln):
            return ln.strip("，,；; ")
    return ""


def load_core_cps(font_c_path: Path) -> set[int]:
    txt = font_c_path.read_text(encoding="utf-8")
    m = re.search(r"g_font_extra_cps\[\]\s*=\s*\{(.*?)\n\};", txt, re.S)
    return set(int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]+", m.group(1)))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--csv", required=True)
    parser.add_argument("--project", default=str(Path(__file__).resolve().parent.parent))
    parser.add_argument("--max-phrases", type=int, default=1400)
    args = parser.parse_args()

    proj = Path(args.project)
    core_cps = load_core_cps(proj / "src" / "font_cjk.c")

    best: dict[str, tuple[tuple, str]] = {}

    def add_phrase(ph: str, zh: str, score: tuple, require_core_glyphs: bool = False):
        if not ph or not zh:
            return
        if len(ph) > 28:
            return
        if require_core_glyphs:
            for ch in zh:
                cp = ord(ch)
                if cp >= 0x80 and cp not in core_cps:
                    return
        prev = best.get(ph)
        if prev is None or score < prev[0]:
            best[ph] = (score, zh)

    for ph, zh in CURATED_ESSENTIALS:
        add_phrase(ph, zh, (-10, 0, len(ph)), require_core_glyphs=False)

    with open(args.csv, encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f):
            w = (r.get("word") or "").strip().lower()
            if " " not in w or len(w) > 28:
                continue
            if not re.fullmatch(r"[a-z]+(?: [a-z]+){1,3}", w):
                continue
            words = w.split(" ")
            ox = 1 if r.get("oxford") == "1" else 0
            tags = set((r.get("tag") or "").split())
            try:
                coll = int(r.get("collins") or 0)
            except ValueError:
                coll = 0
            try:
                frq = int(r.get("frq") or 0)
            except ValueError:
                frq = 0
            is_high = bool(ox or tags or coll > 0)
            is_core_head = (words[0] in CORE_HEADS and len(words) <= 3)
            if not is_high and not is_core_head:
                continue
            zh = clean_phrase_zh(r.get("translation") or "")
            if not zh:
                continue
            # Prefer tagged/oxford/collins phrases, short crisp idioms, and glyphs already in core ROM
            all_in_core = all((ord(c) < 0x80 or ord(c) in core_cps) for c in zh)
            score = (
                -ox,
                -len(tags),
                -coll,
                0 if is_high else 1,
                0 if all_in_core else 1,
                frq if frq > 0 else 999999,
                len(words),
                len(w),
            )
            add_phrase(w, zh, score, require_core_glyphs=(not is_high))

    ranked = sorted(best.items(), key=lambda x: x[1][0])[: args.max_phrases]
    # Sort alphabetically for fast O(log n) binary search
    items = sorted(((ph, zh) for ph, (_, zh) in ranked), key=lambda x: x[0])

    blob = bytearray()
    offsets = []
    miss_chars = set()
    for ph, zh in items:
        offsets.append(len(blob))
        blob.extend(ph.encode("ascii") + b"\x00")
        blob.extend(zh.encode("utf-8") + b"\x00")
        for c in zh:
            if ord(c) >= 0x80 and ord(c) not in core_cps:
                miss_chars.add(c)

    lines = [
        "#include <stdint.h>",
        '#include "phrase.h"',
        "",
        f"const uint32_t g_phrase_count = {len(items)}u;",
        "const uint16_t g_phrase_offsets[] = {",
    ]
    assert len(blob) < 65536, f"Phrase blob too big for uint16 offsets: {len(blob)}"
    for i in range(0, len(offsets), 12):
        lines.append("    " + ", ".join(f"{o}u" for o in offsets[i : i + 12]) + ",")
    lines.extend(["};", "", "const uint8_t g_phrase_blob[] = {"])
    for i in range(0, len(blob), 20):
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in blob[i : i + 20]) + ",")
    lines.extend(["};", ""])

    out_path = proj / "src" / "phrase_table.c"
    out_path.write_text("\n".join(lines), encoding="utf-8")
    print(
        f"Wrote {out_path.name}: {len(items)} phrases, blob={len(blob):,}B, "
        f"index={len(offsets)*2:,}B, total={len(blob)+len(offsets)*2:,}B, "
        f"chars_needing_ext_font={len(miss_chars)}"
    )
    # Show sample phrases for 'look' and 'take'
    for h in ("look ", "take ", "give ", "in "):
        s = [p for p in items if p[0].startswith(h)][:6]
        print(f"  {h!r}: {s}")


if __name__ == "__main__":
    main()
