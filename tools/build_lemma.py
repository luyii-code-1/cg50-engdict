"""Generate compact sorted irregular English inflection table (src/lemma_table.c) from ECDICT.

Only emits forms that are NOT already recoverable by the fast C rule-based stemmer,
keeping ROM footprint tiny (~15-25 KB) and RAM usage at 0 bytes.
"""
from __future__ import annotations

import argparse
import csv
import re
from pathlib import Path

KIND_MAP = {
    "p": 1,  # past tense (过去式)
    "d": 2,  # past participle (过去分词)
    "i": 3,  # -ing (现在分词)
    "3": 4,  # 3rd-person singular (三单)
    "s": 5,  # plural (复数)
    "r": 6,  # comparative (比较级)
    "t": 7,  # superlative (最高级)
}

EXTRA_MANUAL = [
    ("am", "be", 4),
    ("are", "be", 4),
    ("were", "be", 1),
    ("was", "be", 1),
    ("been", "be", 2),
    ("is", "be", 4),
    ("could", "can", 1),
    ("would", "will", 1),
    ("should", "shall", 1),
    ("might", "may", 1),
    ("worse", "bad", 6),
    ("worst", "bad", 7),
    ("better", "good", 6),
    ("best", "good", 7),
    ("further", "far", 6),
    ("furthest", "far", 7),
    ("farther", "far", 6),
    ("farthest", "far", 7),
    ("elder", "old", 6),
    ("eldest", "old", 7),
    ("less", "little", 6),
    ("least", "little", 7),
    ("more", "much", 6),
    ("most", "much", 7),
    ("went", "go", 1),
    ("gone", "go", 2),
    ("children", "child", 5),
    ("oxen", "ox", 5),
    ("mice", "mouse", 5),
    ("lice", "louse", 5),
    ("feet", "foot", 5),
    ("teeth", "tooth", 5),
    ("geese", "goose", 5),
    ("men", "man", 5),
    ("women", "woman", 5),
    ("people", "person", 5),
    ("indices", "index", 5),
    ("matrices", "matrix", 5),
    ("vertices", "vertex", 5),
    ("criteria", "criterion", 5),
    ("phenomena", "phenomenon", 5),
    ("analyses", "analysis", 5),
    ("crises", "crisis", 5),
    ("theses", "thesis", 5),
    ("hypotheses", "hypothesis", 5),
    ("diagnoses", "diagnosis", 5),
    ("oases", "oasis", 5),
    ("stimuli", "stimulus", 5),
    ("fungi", "fungus", 5),
    ("cacti", "cactus", 5),
    ("radii", "radius", 5),
    ("nuclei", "nucleus", 5),
    ("syllabi", "syllabus", 5),
    ("alumni", "alumnus", 5),
    ("foci", "focus", 5),
    ("bacteria", "bacterium", 5),
    ("curricula", "curriculum", 5),
    ("memoranda", "memorandum", 5),
    ("media", "medium", 5),
    ("data", "datum", 5),
]


def is_vowel(c: str) -> bool:
    return c in "aeiou"


def rule_matches(form: str, base: str) -> bool:
    """Mirror of the C rule stemmer in src/lemma.c (conservative check)."""
    if form == base:
        return True
    n = len(form)
    # Plurals / 3rd person
    if form.endswith("ies") and n > 4 and form[:-3] + "y" == base:
        return True
    if form.endswith("ves") and n > 4 and (form[:-3] + "f" == base or form[:-3] + "fe" == base):
        return True
    if form.endswith("ses") and n > 4 and form[:-3] + "sis" == base:
        return True
    if form.endswith("es") and n > 3 and form[:-2] == base:
        return True
    if form.endswith("s") and n > 2 and form[:-1] == base:
        return True
    # Past / participle
    if form.endswith("ied") and n > 4 and form[:-3] + "y" == base:
        return True
    if form.endswith("ed") and n > 3:
        stem = form[:-2]
        if stem == base or stem + "e" == base:
            return True
        if len(stem) >= 3 and stem[-1] == stem[-2] and not is_vowel(stem[-1]) and stem[:-1] == base:
            return True
    # -ing
    if form.endswith("ying") and n > 5 and form[:-4] + "ie" == base:
        return True
    if form.endswith("ing") and n > 4:
        stem = form[:-3]
        if stem == base or stem + "e" == base:
            return True
        if len(stem) >= 3 and stem[-1] == stem[-2] and not is_vowel(stem[-1]) and stem[:-1] == base:
            return True
    # -er / -est
    if form.endswith("ier") and n > 4 and form[:-3] + "y" == base:
        return True
    if form.endswith("iest") and n > 5 and form[:-4] + "y" == base:
        return True
    if form.endswith("er") and n > 3:
        stem = form[:-2]
        if stem == base or stem + "e" == base:
            return True
        if len(stem) >= 3 and stem[-1] == stem[-2] and not is_vowel(stem[-1]) and stem[:-1] == base:
            return True
    if form.endswith("est") and n > 4:
        stem = form[:-3]
        if stem == base or stem + "e" == base:
            return True
        if len(stem) >= 3 and stem[-1] == stem[-2] and not is_vowel(stem[-1]) and stem[:-1] == base:
            return True
    return False


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--csv", required=True)
    parser.add_argument("--out", default=str(Path(__file__).resolve().parent.parent / "src" / "lemma_table.c"))
    args = parser.parse_args()

    # Priority order: oxford/exam > collins > frq
    best: dict[str, tuple[tuple, str, int]] = {}

    def record(form: str, base: str, kind: int, score: tuple):
        if not form or not base or form == base:
            return
        if len(form) > 24 or len(base) > 24:
            return
        if not re.fullmatch(r"[a-z]+", form) or not re.fullmatch(r"[a-z]+", base):
            return
        if rule_matches(form, base):
            return
        prev = best.get(form)
        if prev is None or score < prev[0]:
            best[form] = (score, base, kind)

    for form, base, kind in EXTRA_MANUAL:
        record(form, base, kind, (-10, 0, len(base)))

    with open(args.csv, encoding="utf-8", newline="") as f:
        for row in csv.DictReader(f):
            ex = (row.get("exchange") or "").strip()
            base = (row.get("word") or "").strip().lower()
            if not ex or not base or not row.get("word", "").islower():
                continue
            tags = set((row.get("tag") or "").split())
            ox = 1 if row.get("oxford") == "1" else 0
            exam = 1 if (ox or (tags & {"zk", "gk", "cet4", "cet6", "ky", "toefl", "ielts", "gre"})) else 0
            try:
                coll = int(row.get("collins") or 0)
            except ValueError:
                coll = 0
            try:
                frq = int(row.get("frq") or 0)
            except ValueError:
                frq = 0
            if not exam and coll < 2 and not (0 < frq <= 15000):
                continue
            score = (-exam, -ox, -coll, frq if frq > 0 else 999999, len(base))
            for part in ex.split("/"):
                if ":" not in part:
                    continue
                k, v = part.split(":", 1)
                if k in KIND_MAP:
                    record(v.strip().lower(), base, KIND_MAP[k], score)

    items = sorted(best.items(), key=lambda x: x[0])

    # Pack into compact single blob + uint32 offset array (zero padding waste, 0 RAM!)
    blob = bytearray()
    offsets = []
    for form, (_, base, kind) in items:
        offsets.append(len(blob))
        blob.append(kind)
        blob.extend(form.encode("ascii") + b"\x00")
        blob.extend(base.encode("ascii") + b"\x00")

    lines = [
        "#include <stdint.h>",
        '#include "lemma.h"',
        "",
        f"const uint32_t g_irreg_count = {len(items)}u;",
        "const uint16_t g_irreg_offsets[] = {",
    ]
    assert len(blob) < 65536, f"Blob too large for uint16 offsets: {len(blob)}"
    for i in range(0, len(offsets), 12):
        lines.append("    " + ", ".join(f"{o}u" for o in offsets[i : i + 12]) + ",")
    lines.extend(["};", "", "const uint8_t g_irreg_blob[] = {"])
    for i in range(0, len(blob), 20):
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in blob[i : i + 20]) + ",")
    lines.extend(["};", ""])

    out_path = Path(args.out)
    out_path.write_text("\n".join(lines), encoding="utf-8")
    total_rom = len(offsets) * 2 + len(blob)
    print(f"Wrote {out_path.name}: {len(items)} irregular forms, blob={len(blob):,}B, index={len(offsets)*2:,}B, total={total_rom:,}B")


if __name__ == "__main__":
    main()
