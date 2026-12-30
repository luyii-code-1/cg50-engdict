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
    ("above all", "首先，尤其是"),
    ("according to", "根据，按照"),
    ("after all", "毕竟，终究"),
    ("ahead of", "在……前面；提前"),
    ("all right", "好吧；行"),
    ("apart from", "除……之外"),
    ("as a result", "结果，因此"),
    ("as far as", "就……而言"),
    ("as long as", "只要"),
    ("as usual", "像往常一样"),
    ("at first", "起初，起先"),
    ("at last", "终于，最后"),
    ("at length", "最后；详细地"),
    ("at once", "立刻，马上"),
    ("at present", "目前，现在"),
    ("at random", "随机地"),
    ("at risk", "处于危险中"),
    ("be worth", "值得"),
    ("break into", "闯入；突然开始"),
    ("by accident", "偶然，意外地"),
    ("by chance", "偶然，碰巧"),
    ("by hand", "手工地"),
    ("by heart", "牢记，背诵"),
    ("by mistake", "错误地"),
    ("carry on", "继续"),
    ("check out", "结账离开；查看"),
    ("come across", "偶然遇到"),
    ("day by day", "日复一日"),
    ("due to", "由于，因为"),
    ("even if", "即使"),
    ("ever since", "自从那时起"),
    ("face to face", "面对面地"),
    ("fall asleep", "入睡"),
    ("first of all", "首先"),
    ("for free", "免费地"),
    ("for good", "永久地"),
    ("for sure", "肯定地，确定"),
    ("get rid of", "摆脱，除掉"),
    ("get used to", "习惯于"),
    ("go through", "经历；浏览；通过"),
    ("grow up", "长大，成长"),
    ("had better", "最好"),
    ("hand in hand", "手拉手；密切关联"),
    ("hang out", "闲逛"),
    ("have to", "不得不"),
    ("in addition", "此外，另外"),
    ("in advance", "提前，预先"),
    ("in case", "以防，万一"),
    ("in charge of", "负责，掌管"),
    ("in common", "共同的"),
    ("in danger", "处于危险中"),
    ("in doubt", "不确定，怀疑"),
    ("in general", "通常，大体上"),
    ("in particular", "尤其，特别"),
    ("in person", "亲自"),
    ("in private", "私下地"),
    ("in public", "公开地"),
    ("in return", "作为回报"),
    ("in short", "简而言之"),
    ("in spite of", "尽管"),
    ("in total", "总共"),
    ("in trouble", "处于困境中"),
    ("in turn", "依次，轮流"),
    ("little by little", "逐渐地"),
    ("look into", "调查，研究"),
    ("make sense", "有意义；讲得通"),
    ("more or less", "或多或少；大约"),
    ("no doubt", "毫无疑问"),
    ("no matter", "无论，不管"),
    ("now and then", "时不时地"),
    ("of course", "当然"),
    ("on board", "在船/车/飞机上"),
    ("on business", "出差"),
    ("on duty", "值班"),
    ("on fire", "着火"),
    ("on purpose", "故意地"),
    ("on sale", "出售；打折"),
    ("on the other hand", "另一方面"),
    ("once in a while", "偶尔"),
    ("other than", "除了"),
    ("ought to", "应该"),
    ("out of breath", "气喘吁吁"),
    ("out of date", "过时的"),
    ("out of order", "出故障；无序"),
    ("out of stock", "缺货"),
    ("over and over", "反复，再三"),
    ("pay off", "还清；取得成功"),
    ("peace of mind", "内心平静"),
    ("point of view", "观点，看法"),
    ("pros and cons", "利与弊"),
    ("put forward", "提出"),
    ("run into", "偶遇；撞上"),
    ("side by side", "并排，并肩"),
    ("so that", "以便，为了"),
    ("sooner or later", "迟早"),
    ("stay up", "熬夜"),
    ("step by step", "逐步地"),
    ("such as", "例如"),
    ("take over", "接管，接任"),
    ("thanks to", "多亏，由于"),
    ("time after time", "屡次，一再"),
    ("turn around", "转身；好转"),
    ("up to", "多达；取决于"),
    ("ups and downs", "起起落落"),
    ("wake up", "醒来"),
    ("work out", "解决；锻炼；算出"),
    ("would rather", "宁愿"),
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
    parser.add_argument("--max-phrases", type=int, default=4500)
    args = parser.parse_args()

    proj = Path(args.project)
    core_cps = load_core_cps(proj / "src" / "font_cjk.c")

    # Pass 1: collect single-word frequency ranks so we select genuinely common phrases
    word_frq: dict[str, int] = {}
    with open(args.csv, encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f):
            w = (r.get("word") or "").strip().lower()
            if " " in w or not re.fullmatch(r"[a-z]+", w):
                continue
            try:
                frq = int(r.get("frq") or 0)
            except ValueError:
                frq = 0
            try:
                bnc = int(r.get("bnc") or 0)
            except ValueError:
                bnc = 0
            best_f = frq if frq > 0 else (bnc if bnc > 0 else 0)
            if best_f > 0 and (w not in word_frq or best_f < word_frq[w]):
                word_frq[w] = best_f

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
        add_phrase(ph, zh, (-10, 0, 0, len(ph)), require_core_glyphs=False)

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

            # Check constituent word commonness (avoid obscure technical/proper jargon)
            ranks = [word_frq.get(tok, 99999) for tok in words]
            max_rk = max(ranks)
            sum_rk = sum(ranks)
            is_common_combo = (len(words) <= 3 and max_rk <= 8000 and sum_rk <= 14000)

            if not is_high and not is_core_head and not is_common_combo:
                continue
            zh = clean_phrase_zh(r.get("translation") or "")
            if not zh:
                continue
            # Prefer tagged/oxford/collins phrases, core phrasal heads, then high-frequency everyday combos
            all_in_core = all((ord(c) < 0x80 or ord(c) in core_cps) for c in zh)
            tier = 0 if is_high else (1 if (is_core_head and max_rk <= 6000) else (2 if is_common_combo else 3))
            score = (
                -ox,
                -len(tags),
                -coll,
                tier,
                0 if all_in_core else 1,
                sum_rk if not is_high else (frq if frq > 0 else sum_rk),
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
        "const uint32_t g_phrase_offsets[] = {",
    ]
    for i in range(0, len(offsets), 10):
        lines.append("    " + ", ".join(f"{o}u" for o in offsets[i : i + 10]) + ",")
    lines.extend(["};", "", "const uint8_t g_phrase_blob[] = {"])
    for i in range(0, len(blob), 20):
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in blob[i : i + 20]) + ",")
    lines.extend(["};", ""])

    out_path = proj / "src" / "phrase_table.c"
    out_path.write_text("\n".join(lines), encoding="utf-8")
    print(
        f"Wrote {out_path.name}: {len(items)} phrases, blob={len(blob):,}B, "
        f"index={len(offsets)*4:,}B, total={len(blob)+len(offsets)*4:,}B, "
        f"chars_needing_ext_font={len(miss_chars)}"
    )
    # Show sample phrases for 'look' and 'take'
    for h in ("look ", "take ", "give ", "in "):
        s = [p for p in items if p[0].startswith(h)][:6]
        print(f"  {h!r}: {s}")


if __name__ == "__main__":
    main()
