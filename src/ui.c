#include "ui.h"
#include "font_cjk.h"
#include <fxcg/display.h>
#include <stdio.h>
#include <string.h>

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))

/*
 * Ant Design v5 High-Contrast Light Tokens (tuned for fx-CG50 TFT LCD)
 * Deeper text, slate borders, stronger tints & richer accent shades.
 */
#define ANT_BG_LAYOUT      RGB565(228, 233, 240) /* #E4E9F0 cool gray canvas */
#define ANT_BG_CONTAINER   RGB565(255, 255, 255) /* #FFFFFF pure white card */
#define ANT_BG_SUBTLE      RGB565(238, 241, 245) /* #EEF1F5 subtle pill/tile */
#define ANT_BORDER         RGB565(140, 149, 163) /* #8C95A3 crisp slate border */
#define ANT_BORDER_SPLIT   RGB565(200, 208, 218) /* #C8D0DA visible hairline */
#define ANT_SHADOW         RGB565(184, 194, 207) /* #B8C2CF crisp card shadow */

#define ANT_TEXT           RGB565(0, 0, 0)       /* #000000 max-contrast black */
#define ANT_TEXT_SUB       RGB565(38, 38, 38)    /* #262626 dark charcoal */
#define ANT_TEXT_MUTED     RGB565(82, 89, 101)   /* #525965 readable muted slate */

#define ANT_BLUE           RGB565(9, 88, 217)    /* #0958D9 Daybreak Blue 7 */
#define ANT_BLUE_BG        RGB565(207, 229, 255) /* #CFE5FF clear blue tint */
#define ANT_BLUE_BORDER    RGB565(64, 150, 255)  /* #4096FF Blue 5 */
#define ANT_BLUE_TEXT      RGB565(0, 62, 179)    /* #003EB3 Blue 8 */

#define ANT_GREEN          RGB565(35, 120, 4)    /* #237804 Polar Green 8 */
#define ANT_GREEN_BG       RGB565(217, 247, 190) /* #D9F7BE Green 2 */
#define ANT_GREEN_BORDER   RGB565(82, 196, 26)   /* #52C41A Green 6 */

#define ANT_PURPLE         RGB565(83, 29, 171)   /* #531DAB Golden Purple 8 */
#define ANT_PURPLE_BG      RGB565(239, 219, 255) /* #EFDBFF Purple 2 */
#define ANT_PURPLE_BORDER  RGB565(146, 84, 222)  /* #9254DE Purple 5 */

#define ANT_ORANGE         RGB565(173, 78, 0)    /* #AD4E00 Sunset Orange 8 */
#define ANT_ORANGE_BG      RGB565(255, 231, 186) /* #FFE7BA Orange 2 */
#define ANT_ORANGE_BORDER  RGB565(255, 169, 64)  /* #FFA940 Orange 4 */
#define ANT_GOLD           RGB565(212, 136, 6)   /* #D48806 Calendula Gold 7 */

typedef struct {
    char    word[DICT_MAX_WORD];
    char    sub[84];
    char    pinyin[28];
    uint8_t valid;
    uint8_t starred;
    uint8_t is_fuzzy;
} CachedRow;

static CachedRow s_row_cache[LIST_ROWS];
static int       s_cache_view = -1;
static int       s_cache_mode = -1;
static int       s_cache_ext  = -1;
static int       s_cache_cnt  = -1;
static int       s_cache_fuz  = -1;
static uint32_t  s_cache_top  = 0xFFFFFFFFu;

void ui_invalidate_row_cache(void) {
    s_cache_view = -1;
    s_cache_fuz  = -1;
    s_cache_top  = 0xFFFFFFFFu;
}

static uint16_t mode_color(const AppState *st) {
    if (st->search_mode == SEARCH_PY) return ANT_GREEN;
    if (st->search_mode == SEARCH_PHRASE) return ANT_PURPLE;
    return ANT_BLUE;
}

static uint16_t mode_bg(const AppState *st) {
    if (st->search_mode == SEARCH_PY) return ANT_GREEN_BG;
    if (st->search_mode == SEARCH_PHRASE) return ANT_PURPLE_BG;
    return ANT_BLUE_BG;
}

static uint16_t mode_border(const AppState *st) {
    if (st->search_mode == SEARCH_PY) return ANT_GREEN_BORDER;
    if (st->search_mode == SEARCH_PHRASE) return ANT_PURPLE_BORDER;
    return ANT_BLUE_BORDER;
}

static uint32_t active_search_total(const AppState *st) {
    if (st->search_mode == SEARCH_PY) {
        return st->fuzzy_active ? (uint32_t)st->fuzzy_count : dict_py_count();
    }
    if (st->search_mode == SEARCH_PHRASE) return g_phrase_count;
    return dict_count();
}

int ui_is_bookmarked(const AppState *st, const char *word) {
    if (st->bm_count <= 0 || !word || !word[0]) return 0;
    char c0 = word[0];
    for (int i = 0; i < st->bm_count; i++) {
        if (st->bookmarks[i][0] == c0 && strcmp(st->bookmarks[i], word) == 0) return 1;
    }
    return 0;
}

static void ensure_search_row_cache(const AppState *st) {
    int ext_id = dict_using_ext();
    int fuz_id = (st->search_mode == SEARCH_PY && st->fuzzy_active) ? 1 : 0;
    uint32_t total = active_search_total(st);
    if (s_cache_view == (int)VIEW_SEARCH &&
        s_cache_mode == (int)st->search_mode &&
        s_cache_ext  == ext_id &&
        s_cache_fuz  == fuz_id &&
        s_cache_cnt  == (int)total &&
        s_cache_top  == st->scroll_top) {
        return;
    }

    for (int r = 0; r < LIST_ROWS; r++) {
        uint32_t idx = st->scroll_top + (uint32_t)r;
        CachedRow *cr = &s_row_cache[r];
        if (idx >= total) {
            cr->valid = 0;
            cr->is_fuzzy = 0;
            continue;
        }
        cr->valid = 1;
        cr->is_fuzzy = 0;
        if (st->search_mode == SEARCH_PY) {
            if (st->fuzzy_active) {
                const FuzzyHit *fh = &st->fuzzy_hits[idx];
                dict_get_word(fh->hit.word_idx, cr->word, sizeof(cr->word));
                strncpy(cr->sub, fh->hit.zh_term, sizeof(cr->sub) - 1);
                cr->sub[sizeof(cr->sub) - 1] = '\0';
                strncpy(cr->pinyin, fh->hit.pinyin, sizeof(cr->pinyin) - 1);
                cr->pinyin[sizeof(cr->pinyin) - 1] = '\0';
                cr->starred = (uint8_t)ui_is_bookmarked(st, cr->word);
                cr->is_fuzzy = fh->is_fuzzy;
            } else {
                PinyinHit hit;
                if (dict_py_get(idx, &hit)) {
                    dict_get_word(hit.word_idx, cr->word, sizeof(cr->word));
                    strncpy(cr->sub, hit.zh_term, sizeof(cr->sub) - 1);
                    cr->sub[sizeof(cr->sub) - 1] = '\0';
                    strncpy(cr->pinyin, hit.pinyin, sizeof(cr->pinyin) - 1);
                    cr->pinyin[sizeof(cr->pinyin) - 1] = '\0';
                    cr->starred = (uint8_t)ui_is_bookmarked(st, cr->word);
                } else {
                    cr->valid = 0;
                }
            }
        } else if (st->search_mode == SEARCH_PHRASE) {
            PhraseEntry pe;
            if (phrase_get(idx, &pe)) {
                strncpy(cr->word, pe.phrase, sizeof(cr->word) - 1);
                cr->word[sizeof(cr->word) - 1] = '\0';
                strncpy(cr->sub, pe.zh, sizeof(cr->sub) - 1);
                cr->sub[sizeof(cr->sub) - 1] = '\0';
                cr->pinyin[0] = '\0';
                cr->starred = 0;
            } else {
                cr->valid = 0;
            }
        } else {
            dict_get_preview(idx, cr->word, sizeof(cr->word), cr->sub, sizeof(cr->sub));
            cr->pinyin[0] = '\0';
            cr->starred = (uint8_t)ui_is_bookmarked(st, cr->word);
        }
    }

    s_cache_view = (int)VIEW_SEARCH;
    s_cache_mode = (int)st->search_mode;
    s_cache_ext  = ext_id;
    s_cache_fuz  = fuz_id;
    s_cache_cnt  = (int)total;
    s_cache_top  = st->scroll_top;
}

static void ensure_wordlist_row_cache(const AppState *st, AppView view,
                                      const char (*items)[DICT_MAX_WORD],
                                      int count, int scroll) {
    int ext_id = dict_using_ext();
    if (s_cache_view == (int)view &&
        s_cache_ext  == ext_id &&
        s_cache_cnt  == count &&
        s_cache_top  == (uint32_t)scroll) {
        return;
    }

    for (int r = 0; r < LIST_ROWS; r++) {
        int idx = scroll + r;
        CachedRow *cr = &s_row_cache[r];
        if (idx >= count) {
            cr->valid = 0;
            continue;
        }
        cr->valid = 1;
        strncpy(cr->word, items[idx], sizeof(cr->word) - 1);
        cr->word[sizeof(cr->word) - 1] = '\0';
        cr->sub[0] = '\0';
        uint32_t d_idx = 0;
        if (dict_find_exact(cr->word, &d_idx)) {
            char tmpw[DICT_MAX_WORD];
            dict_get_preview(d_idx, tmpw, sizeof(tmpw), cr->sub, sizeof(cr->sub));
        }
    }

    s_cache_view = (int)view;
    s_cache_mode = 0;
    s_cache_ext  = ext_id;
    s_cache_cnt  = count;
    s_cache_top  = (uint32_t)scroll;
}

void ui_compute_detail_metrics(AppState *st) {
    const DictEntry *e = &st->cur_entry;
    uint16_t *saved = (uint16_t *)GetVRAMAddress();
    fb_set_vram(0);
    int zh_lines = 0;
    if (e->zh[0]) zh_lines = font_draw_wrapped(0, 0, 348, 17, e->zh, 0, 0, 0, 0, 0);
    int en_lines = 0;
    if (e->en[0]) en_lines = font_draw_wrapped(0, 0, 348, 17, e->en, 0, 0, 0, 0, 0);
    fb_set_vram(saved);
    st->detail_zh_lines = zh_lines;
    st->detail_en_lines = en_lines;

    int total = zh_lines;
    if (e->en[0]) total += 1 + en_lines;
    if (st->detail_phrase_cnt > 0) total += 1 + st->detail_phrase_cnt;
    st->detail_total_lines = total;
}

/* Ant Design v5 crisp white top bar (blends seamlessly with fx-CG50 bezel!) */
static void draw_header(const AppState *st, const char *subtitle) {
    fb_fill_rect(0, 0, LCD_WIDTH_PX, 2, ANT_BLUE);
    fb_fill_rect(0, 2, LCD_WIDTH_PX, 21, ANT_BG_CONTAINER);
    fb_hline(0, 23, LCD_WIDTH_PX, ANT_BORDER_SPLIT);

    /* Subtle blue dot accent + clean dark title */
    fb_fill_rect(8, 9, 4, 7, mode_color(st));
    int x = font_draw_text_bg(16, 5, 130, "EngDict", ANT_TEXT, ANT_BG_CONTAINER);
    if (subtitle && subtitle[0]) {
        fb_vline(x + 6, 6, 12, ANT_BORDER);
        font_draw_text_bg(x + 12, 5, 224, subtitle, ANT_TEXT_SUB, ANT_BG_CONTAINER);
    }

    /* Outlined Ant Design <Tag> for active dictionary source */
    char badge[28];
    sprintf(badge, "%s %lu", dict_using_ext() ? "扩展" : "内置", (unsigned long)dict_count());
    int bw = font_measure_utf8(badge) + 12;
    int bx = LCD_WIDTH_PX - bw - 6;
    fb_pill(bx, 4, bw, 16, ANT_BG_SUBTLE, ANT_BORDER, ANT_BG_CONTAINER);
    font_draw_text_bg(bx + 6, 5, bx + bw - 3, badge, ANT_TEXT_SUB, ANT_BG_SUBTLE);

    /* Color-coded Ant Design <Tag> for active search mode */
    if (st->view == VIEW_SEARCH) {
        const char *mtxt = (st->search_mode == SEARCH_PY) ? "拼音"
                         : (st->search_mode == SEARCH_PHRASE) ? "词组" : "英汉";
        uint16_t mfg = mode_color(st);
        uint16_t mbg = mode_bg(st);
        uint16_t mbd = mode_border(st);
        int mw = font_measure_utf8(mtxt) + 10;
        int mx = bx - mw - 5;
        fb_pill(mx, 4, mw, 16, mbg, mbd, ANT_BG_CONTAINER);
        font_draw_text_bg(mx + 5, 5, mx + mw - 2, mtxt, mfg, mbg);
    }
}

static void draw_fkey_pill(int i, const char *lbl, int is_hi, uint16_t hi_bg) {
    const int y = 195;
    const int h = 21;
    int x = i * 64;
    int w = 64;
    fb_fill_rect(x, y + 1, w, h - 1, ANT_BG_CONTAINER);
    if (lbl && lbl[0]) {
        uint16_t bg = is_hi ? hi_bg : ANT_BG_SUBTLE;
        uint16_t bd = is_hi ? hi_bg : ANT_BORDER;
        fb_pill(x + 2, y + 2, w - 4, h - 4, bg, bd, ANT_BG_CONTAINER);
        int tw = font_measure_utf8(lbl);
        int tx = x + (w - tw) / 2;
        font_draw_text_bg(tx, y + 3, x + w - 4, lbl, is_hi ? ANT_BG_CONTAINER : ANT_TEXT, bg);
    }
}

static void draw_fkey_bar(const char *labels[6], int hi_idx, uint16_t hi_bg) {
    const int y = 195;
    const int h = 21;
    fb_fill_rect(0, y, LCD_WIDTH_PX, h, ANT_BG_CONTAINER);
    fb_hline(0, y, LCD_WIDTH_PX, ANT_BORDER_SPLIT);
    for (int i = 0; i < 6; i++) {
        draw_fkey_pill(i, labels[i] ? labels[i] : "", i == hi_idx, hi_bg);
    }
}

static void draw_scrollbar(int x, int y, int h, int total, int visible, int pos) {
    if (total <= visible || h <= 10) {
        fb_fill_rect(x, y, 4, h, ANT_BG_LAYOUT);
        return;
    }
    fb_fill_rect(x, y, 4, h, ANT_BORDER_SPLIT);
    int thumb_h = (h * visible) / total;
    if (thumb_h < 12) thumb_h = 12;
    int max_pos = total - visible;
    int thumb_y = y + ((h - thumb_h) * pos) / (max_pos > 0 ? max_pos : 1);
    if (thumb_y + thumb_h > y + h) thumb_y = y + h - thumb_h;
    fb_fill_rect(x, thumb_y + 1, 4, thumb_h - 2, ANT_BORDER);
    fb_hline(x + 1, thumb_y, 2, ANT_BORDER);
    fb_hline(x + 1, thumb_y + thumb_h - 1, 2, ANT_BORDER);
}

static int measure_ascii_range(const char *s, int start, int end) {
    int w = 0;
    for (int i = start; i < end && s[i]; i++) {
        w += font_char_width((uint32_t)(unsigned char)s[i]);
    }
    return w;
}

static void draw_search_input_box(const AppState *st, int draw_border) {
    const int ix = 6, iy = 28, iw = 372, ih = 24;
    uint16_t acc = mode_color(st);
    if (draw_border) {
        fb_hline(ix + 2, iy + ih, iw - 4, ANT_SHADOW);
        fb_card(ix, iy, iw, ih, ANT_BG_CONTAINER, acc, ANT_BG_LAYOUT);
        fb_draw_search_icon(ix + 8, iy + 6, acc);
    } else {
        fb_fill_rect(ix + 23, iy + 2, iw - 26, ih - 4, ANT_BG_CONTAINER);
    }

    uint32_t total = active_search_total(st);
    char pos_str[24];
    sprintf(pos_str, "%lu/%lu", (unsigned long)(total ? st->sel_idx + 1 : 0), (unsigned long)total);
    int pw = font_measure_utf8(pos_str);
    int pos_x = ix + iw - pw - 8;
    font_draw_text_bg(pos_x, iy + 5, ix + iw - 3, pos_str, ANT_TEXT_MUTED, ANT_BG_CONTAINER);

    int tx = ix + 24;
    int max_text_x = pos_x - 8;
    if (max_text_x > 286) max_text_x = 286;
    int avail_w = max_text_x - tx - 3;

    if (st->query_len > 0) {
        int cur = st->query_cursor;
        if (cur < 0) cur = 0;
        if (cur > st->query_len) cur = st->query_len;

        /* Horizontal viewport windowing so long queries never clip the caret or overlap pos_str */
        int view_start = 0;
        while (view_start < cur && measure_ascii_range(st->query, view_start, cur) > avail_w) {
            view_start++;
        }

        if (view_start > 0) {
            /* Subtle left-overflow indicator dot column */
            fb_fill_rect(tx - 2, iy + 11, 1, 2, ANT_BORDER);
        }

        font_draw_text_bg(tx, iy + 5, max_text_x, st->query + view_start, ANT_TEXT, ANT_BG_CONTAINER);

        int prefix_w = measure_ascii_range(st->query, view_start, cur);
        int cx = tx + prefix_w;
        int cw = (cur < st->query_len) ? 1 : 2;
        int cy = (cur < st->query_len) ? (iy + 4) : (iy + 5);
        int ch = (cur < st->query_len) ? 15 : 14;
        if (cur == st->query_len && prefix_w > 0) cx += 1;
        if (cx + cw > max_text_x) cx = max_text_x - cw;
        if (cx < tx) cx = tx;
        fb_fill_rect(cx, cy, cw, ch, acc);
    } else {
        const char *ph = (st->search_mode == SEARCH_PY)
                       ? (st->fuzzy_py ? "输入拼音 (模糊如 zishi/pinguo)" : "输入拼音 (精确如 pingguo)")
                       : (st->search_mode == SEARCH_PHRASE) ? "输入词组 (如 look up)"
                       : "输入单词 / 变形 / 空格查词组";
        fb_fill_rect(tx, iy + 5, 2, 14, acc);
        font_draw_text_bg(tx + 4, iy + 5, max_text_x, ph, ANT_TEXT_MUTED, ANT_BG_CONTAINER);
    }
}

static void draw_search_pos_only(const AppState *st) {
    uint32_t total = active_search_total(st);
    char pos_str[24];
    sprintf(pos_str, "%lu/%lu", (unsigned long)(total ? st->sel_idx + 1 : 0), (unsigned long)total);
    int pw = font_measure_utf8(pos_str);
    fb_fill_rect(286, 33, 88, 14, ANT_BG_CONTAINER);
    font_draw_text_bg(370 - pw, 33, 375, pos_str, ANT_TEXT_MUTED, ANT_BG_CONTAINER);
}

static void draw_lemma_banner(const AppState *st) {
    const int ly = 56, row_h = 19;
    int ry = ly + 2;
    int is_sel = st->lemma_focused;
    uint16_t bg = is_sel ? ANT_GREEN_BG : ANT_BG_SUBTLE;

    fb_fill_rect(7, ry, 364, row_h, bg);
    fb_fill_rect(7, ry + 1, 4, row_h - 2, ANT_GREEN);

    int bw = font_measure_utf8("原形") + 8;
    fb_pill(14, ry + 2, bw, 15, ANT_GREEN, ANT_GREEN, bg);
    font_draw_text_bg(18, ry + 2, 14 + bw - 2, "原形", ANT_BG_CONTAINER, ANT_GREEN);

    int x = font_draw_text_bg(14 + bw + 5, ry + 2, 175, st->lemma.base_word,
                              is_sel ? ANT_GREEN : ANT_TEXT, bg);
    char lbuf[24];
    sprintf(lbuf, "(%s)", lemma_kind_label(st->lemma.kind));
    x = font_draw_text_bg(x + 4, ry + 2, 232, lbuf, ANT_GREEN, bg);
    if (st->lemma_zh[0] && x + 8 < 362) {
        font_draw_text_bg(x + 6, ry + 2, 364, st->lemma_zh, ANT_TEXT_SUB, bg);
    }
}

static void draw_search_row(const AppState *st, int r) {
    const int ly = 56, row_h = 19;
    int has_lemma = (st->search_mode == SEARCH_EN && st->lemma.found);
    if (has_lemma && r == 0) {
        draw_lemma_banner(st);
        return;
    }
    int data_r = has_lemma ? (r - 1) : r;
    uint32_t idx = st->scroll_top + (uint32_t)data_r;
    int ry = ly + 2 + r * row_h;
    const CachedRow *cr = &s_row_cache[data_r];
    int is_sel = (!st->lemma_focused && cr->valid && idx == st->sel_idx);
    uint16_t acc = mode_color(st);
    uint16_t row_bg = is_sel ? mode_bg(st) : ANT_BG_CONTAINER;

    fb_fill_rect(7, ry, 364, row_h, row_bg);
    if (!cr->valid) return;

    if (is_sel) {
        fb_fill_rect(7, ry + 1, 4, row_h - 2, acc);
    } else if (r > 0) {
        fb_hline(14, ry, 350, ANT_BORDER_SPLIT);
    }

    int cx = 14;
    if (cr->starred) {
        fb_draw_star(cx + 5, ry + 9, ANT_GOLD, 1, row_bg);
        cx += 14;
    }

    if (st->search_mode == SEARCH_PY) {
        font_draw_text_bg(cx, ry + 2, 128, cr->sub, is_sel ? ANT_GREEN : ANT_TEXT, row_bg);
        font_draw_text_bg(134, ry + 2, 232, cr->pinyin, ANT_GREEN, row_bg);
        int word_max_x = cr->is_fuzzy ? 340 : 364;
        font_draw_text_bg(238, ry + 2, word_max_x, cr->word, is_sel ? ANT_BLUE_TEXT : ANT_BLUE, row_bg);
        if (cr->is_fuzzy) {
            fb_pill(344, ry + 2, 20, 15, ANT_GREEN_BG, ANT_GREEN_BORDER, row_bg);
            font_draw_text_bg(347, ry + 2, 363, "近", ANT_GREEN, ANT_GREEN_BG);
        }
    } else if (st->search_mode == SEARCH_PHRASE) {
        font_draw_text_bg(cx, ry + 2, 174, cr->word, is_sel ? ANT_PURPLE : ANT_TEXT, row_bg);
        font_draw_text_bg(180, ry + 2, 364, cr->sub, is_sel ? ANT_TEXT_SUB : ANT_TEXT_MUTED, row_bg);
    } else {
        font_draw_text_bg(cx, ry + 2, 148, cr->word, is_sel ? ANT_BLUE_TEXT : ANT_TEXT, row_bg);
        font_draw_text_bg(154, ry + 2, 364, cr->sub, is_sel ? ANT_TEXT_SUB : ANT_TEXT_MUTED, row_bg);
    }
}

static void draw_search_view(const AppState *st) {
    const char *sub = (st->search_mode == SEARCH_PY) ? "拼音查词"
                    : (st->search_mode == SEARCH_PHRASE) ? "常用词组" : "英汉词典";
    draw_header(st, sub);
    draw_search_input_box(st, 1);

    const int ly = 56, row_h = 19, lh = LIST_ROWS * row_h + 4;
    fb_hline(8, ly + lh, 362, ANT_SHADOW);
    fb_card(6, ly, 366, lh, ANT_BG_CONTAINER, ANT_BORDER, ANT_BG_LAYOUT);
    ensure_search_row_cache(st);
    for (int r = 0; r < LIST_ROWS; r++) draw_search_row(st, r);

    draw_scrollbar(376, ly + 3, lh - 6, (int)active_search_total(st), LIST_ROWS, (int)st->scroll_top);

    if (st->power_confirm) {
        const char *msg = "再按 F6 确认关机，其他键取消";
        int mw = font_measure_utf8(msg) + 16;
        int mx = (LCD_WIDTH_PX - mw) / 2;
        fb_pill(mx, 165, mw, 21, ANT_TEXT, ANT_TEXT, ANT_BG_CONTAINER);
        font_draw_text_bg(mx + 8, 168, mx + mw - 4, msg, ANT_BG_CONTAINER, ANT_TEXT);
    }

    const char *f6_lbl = (st->query_len > 0) ? "清空" : (st->power_confirm ? "确认" : "关机");
    const char *fkeys[6] = {
        (st->search_mode == SEARCH_PY) ? "英汉" : "拼音",
        "词组",
        (st->search_mode == SEARCH_PY) ? "模糊" : "A-Z",
        "收藏",
        "历史",
        f6_lbl
    };
    int hi = st->power_confirm ? 5
           : (st->search_mode == SEARCH_PHRASE) ? 1
           : (st->search_mode == SEARCH_PY) ? (st->fuzzy_py ? 2 : -1)
           : -1;
    uint16_t hi_col = st->power_confirm ? ANT_ORANGE : mode_color(st);
    draw_fkey_bar(fkeys, hi, hi_col);
}

static void draw_detail_body(const AppState *st) {
    const DictEntry *e = &st->cur_entry;
    const int by = 79, bh = 112;
    fb_fill_rect(8, by + 2, 362, bh - 4, ANT_BG_CONTAINER);

    const int text_x = 14, text_y = by + 6, max_w = 348, line_h = 17;
    const int vis_lines = (bh - 10) / line_h; /* 6 lines */
    int cur_logical = 0;

    if (e->zh[0]) {
        int n = st->detail_zh_lines;
        if (cur_logical + n > st->detail_scroll && cur_logical < st->detail_scroll + vis_lines) {
            int skip = st->detail_scroll - cur_logical;
            int dy = text_y, vis = vis_lines;
            if (skip < 0) { dy += (-skip) * line_h; vis -= (-skip); skip = 0; }
            if (vis > 0) {
                font_draw_wrapped_bg(text_x, dy, max_w, line_h,
                                     e->zh, ANT_TEXT, ANT_BG_CONTAINER, skip, vis, 1, ANT_ORANGE);
            }
        }
        cur_logical += n;
    }

    if (e->en[0]) {
        if (cur_logical >= st->detail_scroll && cur_logical < st->detail_scroll + vis_lines) {
            int sy = text_y + (cur_logical - st->detail_scroll) * line_h + 8;
            fb_hline(text_x, sy, max_w, ANT_BORDER_SPLIT);
        }
        cur_logical += 1;

        int n = st->detail_en_lines;
        if (cur_logical + n > st->detail_scroll && cur_logical < st->detail_scroll + vis_lines) {
            int skip = st->detail_scroll - cur_logical;
            int dy = text_y, vis = vis_lines;
            if (skip < 0) { dy += (-skip) * line_h; vis -= (-skip); skip = 0; }
            if (vis > 0) {
                font_draw_wrapped_bg(text_x, dy, max_w, line_h,
                                     e->en, ANT_TEXT_SUB, ANT_BG_CONTAINER, skip, vis, 0, ANT_ORANGE);
            }
        }
        cur_logical += n;
    }

    if (st->detail_phrase_cnt > 0) {
        if (cur_logical >= st->detail_scroll && cur_logical < st->detail_scroll + vis_lines) {
            int sy = text_y + (cur_logical - st->detail_scroll) * line_h;
            int pw = font_measure_utf8("常见词组") + 10;
            fb_pill(text_x, sy + 1, pw, 15, ANT_PURPLE_BG, ANT_PURPLE_BORDER, ANT_BG_CONTAINER);
            font_draw_text_bg(text_x + 5, sy + 1, text_x + pw - 2, "常见词组", ANT_PURPLE, ANT_PURPLE_BG);
            fb_hline(text_x + pw + 6, sy + 8, max_w - pw - 6, ANT_BORDER_SPLIT);
        }
        cur_logical += 1;

        for (int i = 0; i < st->detail_phrase_cnt; i++) {
            if (cur_logical >= st->detail_scroll && cur_logical < st->detail_scroll + vis_lines) {
                int dy = text_y + (cur_logical - st->detail_scroll) * line_h;
                int ex = font_draw_text_bg(text_x + 2, dy + 1, 180,
                                           st->detail_phrases[i].phrase, ANT_PURPLE, ANT_BG_CONTAINER);
                font_draw_text_bg(ex + 8, dy + 1, text_x + max_w,
                                  st->detail_phrases[i].zh, ANT_TEXT_SUB, ANT_BG_CONTAINER);
            }
            cur_logical += 1;
        }
    }

    draw_scrollbar(376, by + 3, bh - 6, st->detail_total_lines, vis_lines, st->detail_scroll);

    if (st->status_msg[0]) {
        int mw = font_measure_utf8(st->status_msg) + 16;
        int mx = (LCD_WIDTH_PX - mw) / 2;
        fb_pill(mx, 170, mw, 19, ANT_TEXT, ANT_TEXT, ANT_BG_CONTAINER);
        font_draw_text_bg(mx + 8, 172, mx + mw - 4, st->status_msg, ANT_BG_CONTAINER, ANT_TEXT);
    }
}

static int map_exam_tag(const char *tok, const char **out_label,
                        uint16_t *out_fg, uint16_t *out_bg, uint16_t *out_bd) {
    if (strcmp(tok, "zk") == 0) {
        *out_label = "中考"; *out_fg = ANT_BLUE_TEXT; *out_bg = ANT_BLUE_BG; *out_bd = ANT_BLUE_BORDER; return 1;
    }
    if (strcmp(tok, "gk") == 0) {
        *out_label = "高考"; *out_fg = ANT_GREEN; *out_bg = ANT_GREEN_BG; *out_bd = ANT_GREEN_BORDER; return 1;
    }
    if (strcmp(tok, "ky") == 0) {
        *out_label = "考研"; *out_fg = ANT_ORANGE; *out_bg = ANT_ORANGE_BG; *out_bd = ANT_ORANGE_BORDER; return 1;
    }
    if (strcmp(tok, "cet4") == 0) {
        *out_label = "四级"; *out_fg = ANT_BLUE_TEXT; *out_bg = ANT_BLUE_BG; *out_bd = ANT_BLUE_BORDER; return 1;
    }
    if (strcmp(tok, "cet6") == 0) {
        *out_label = "六级"; *out_fg = ANT_PURPLE; *out_bg = ANT_PURPLE_BG; *out_bd = ANT_PURPLE_BORDER; return 1;
    }
    if (strcmp(tok, "ielts") == 0) {
        *out_label = "雅思"; *out_fg = ANT_PURPLE; *out_bg = ANT_PURPLE_BG; *out_bd = ANT_PURPLE_BORDER; return 1;
    }
    if (strcmp(tok, "toefl") == 0) {
        *out_label = "托福"; *out_fg = ANT_BLUE_TEXT; *out_bg = ANT_BLUE_BG; *out_bd = ANT_BLUE_BORDER; return 1;
    }
    if (strcmp(tok, "gre") == 0) {
        *out_label = "GRE"; *out_fg = ANT_ORANGE; *out_bg = ANT_ORANGE_BG; *out_bd = ANT_ORANGE_BORDER; return 1;
    }
    if (strcmp(tok, "ox") == 0) {
        *out_label = "牛津"; *out_fg = ANT_TEXT_SUB; *out_bg = ANT_BG_SUBTLE; *out_bd = ANT_BORDER; return 1;
    }
    if (strcmp(tok, "phrase") == 0) {
        *out_label = "词组"; *out_fg = ANT_PURPLE; *out_bg = ANT_PURPLE_BG; *out_bd = ANT_PURPLE_BORDER; return 1;
    }
    return 0;
}

static void draw_tag_pills(const char *tag_str, int right_x, int min_x, int y) {
    if (!tag_str || !tag_str[0] || right_x <= min_x) return;
    const char *lbls[4];
    uint16_t fgs[4], bgs[4], bds[4];
    int widths[4];
    int count = 0;

    const char *p = tag_str;
    while (*p && count < 4) {
        while (*p == ' ') p++;
        if (!*p) break;
        char tok[12];
        int tl = 0;
        while (*p && *p != ' ' && tl < (int)sizeof(tok) - 1) tok[tl++] = *p++;
        tok[tl] = '\0';
        while (*p && *p != ' ') p++;
        if (map_exam_tag(tok, &lbls[count], &fgs[count], &bgs[count], &bds[count])) {
            widths[count] = font_measure_utf8(lbls[count]) + 8;
            count++;
        }
    }
    if (count == 0) return;

    /* Select as many leading pills as fit comfortably beside the headword */
    int fit = 0;
    int total_w = 0;
    for (int i = 0; i < count; i++) {
        int add = widths[i] + (fit > 0 ? 3 : 0);
        if (right_x - (total_w + add) < min_x) break;
        total_w += add;
        fit++;
    }
    int tx = right_x - total_w;
    for (int i = 0; i < fit; i++) {
        fb_pill(tx, y, widths[i], 17, bgs[i], bds[i], ANT_BG_CONTAINER);
        font_draw_text_bg(tx + 4, y + 1, tx + widths[i] - 2, lbls[i], fgs[i], bgs[i]);
        tx += widths[i] + 3;
    }
}

static void draw_detail_view(const AppState *st) {
    const DictEntry *e = &st->cur_entry;
    int starred = (!st->cur_is_phrase) && ui_is_bookmarked(st, e->word);
    draw_header(st, st->cur_is_phrase ? "词组详情" : "单词详情");

    fb_hline(8, 75, 368, ANT_SHADOW);
    fb_card(6, 27, 372, 48, ANT_BG_CONTAINER, ANT_BORDER, ANT_BG_LAYOUT);
    uint16_t head_col = st->cur_is_phrase ? ANT_PURPLE : ANT_BLUE;
    int w_end = font_draw_head_bg(14, 30, 260, e->word, head_col, ANT_BG_CONTAINER);

    if (e->tag[0]) {
        draw_tag_pills(e->tag, 370, w_end + 8, 32);
    }

    if (!st->cur_is_phrase) {
        fb_draw_star(361, 61, starred ? ANT_GOLD : ANT_BORDER, starred, ANT_BG_CONTAINER);
    }

    if (st->cur_is_phrase) {
        font_draw_text_bg(14, 55, 344, "常用英语词组", ANT_PURPLE, ANT_BG_CONTAINER);
    } else if (e->phon[0]) {
        char pbuf[DICT_MAX_PHON + 4];
        sprintf(pbuf, "/%s/", e->phon);
        font_draw_text_bg(14, 55, 344, pbuf, ANT_GREEN, ANT_BG_CONTAINER);
    } else {
        font_draw_text_bg(14, 55, 344, "(无音标)", ANT_TEXT_MUTED, ANT_BG_CONTAINER);
    }

    fb_hline(8, 191, 362, ANT_SHADOW);
    fb_card(6, 79, 366, 112, ANT_BG_CONTAINER, ANT_BORDER, ANT_BG_LAYOUT);
    draw_detail_body(st);

    const char *fkeys[6] = {
        "上词", "下词",
        st->cur_is_phrase ? "" : (starred ? "取消" : "收藏"),
        st->detail_phrase_cnt > 0 ? "词组" : "",
        dict_ext_available() ? (dict_using_ext() ? "内置" : "扩展") : "",
        "返回"
    };
    draw_fkey_bar(fkeys, st->detail_phrase_cnt > 0 ? 3 : -1, ANT_PURPLE);
}

static void draw_az_tile(int i, int is_sel) {
    const int cols = 7, cw = 46, ch = 29, gx = 24, gy = 56;
    int col = i % cols, row = i / cols;
    int x = gx + col * (cw + 2), y = gy + row * (ch + 3);
    uint16_t bg = is_sel ? ANT_BLUE : ANT_BG_SUBTLE;
    uint16_t bd = is_sel ? ANT_BLUE : ANT_BORDER;
    fb_card(x, y, cw, ch, bg, bd, ANT_BG_CONTAINER);
    char ltr[2] = { (char)('A' + i), '\0' };
    int lw = font_measure_head(ltr);
    font_draw_head_bg(x + (cw - lw) / 2, y + 3, x + cw - 2, ltr,
                      is_sel ? ANT_BG_CONTAINER : ANT_TEXT, bg);
}

static void draw_az_jump_view(const AppState *st) {
    draw_header(st, "字母跳转");
    fb_hline(12, 189, 360, ANT_SHADOW);
    fb_card(10, 29, 364, 160, ANT_BG_CONTAINER, ANT_BORDER, ANT_BG_LAYOUT);
    font_draw_text_bg(22, 36, 360, "选择首字母跳转 (方向键 + EXE):", ANT_TEXT_MUTED, ANT_BG_CONTAINER);
    for (int i = 0; i < 26; i++) draw_az_tile(i, i == st->az_sel);
    const char *fkeys[6] = { "跳转", "", "", "", "", "返回" };
    draw_fkey_bar(fkeys, 0, ANT_BLUE);
}

static void draw_wordlist_row(int r, int sel_row) {
    const int ly = 29, row_h = 21;
    int ry = ly + 3 + r * row_h;
    const CachedRow *cr = &s_row_cache[r];
    int is_sel = (cr->valid && r == sel_row);
    uint16_t bg = is_sel ? ANT_BLUE_BG : ANT_BG_CONTAINER;
    fb_fill_rect(7, ry, 364, row_h, bg);
    if (!cr->valid) return;
    if (is_sel) {
        fb_fill_rect(7, ry + 1, 4, row_h - 2, ANT_BLUE);
    } else if (r > 0) {
        fb_hline(14, ry, 350, ANT_BORDER_SPLIT);
    }
    font_draw_text_bg(14, ry + 3, 148, cr->word, is_sel ? ANT_BLUE_TEXT : ANT_TEXT, bg);
    font_draw_text_bg(154, ry + 3, 364, cr->sub, is_sel ? ANT_TEXT_SUB : ANT_TEXT_MUTED, bg);
}

static void draw_word_list_view(const AppState *st,
                                const char *title,
                                const char (*items)[DICT_MAX_WORD],
                                int count, int sel, int scroll,
                                const char *empty_hint) {
    draw_header(st, title);
    const int ly = 29, row_h = 21, lh = LIST_ROWS * row_h + 6;
    fb_hline(8, ly + lh, 362, ANT_SHADOW);
    fb_card(6, ly, 366, lh, ANT_BG_CONTAINER, ANT_BORDER, ANT_BG_LAYOUT);

    if (count == 0) {
        int tw = font_measure_utf8(empty_hint);
        font_draw_text_bg((366 - tw) / 2, ly + 66, 360, empty_hint, ANT_TEXT_MUTED, ANT_BG_CONTAINER);
    } else {
        ensure_wordlist_row_cache(st, st->view, items, count, scroll);
        for (int r = 0; r < LIST_ROWS; r++) draw_wordlist_row(r, sel - scroll);
        draw_scrollbar(376, ly + 3, lh - 6, count, LIST_ROWS, scroll);
    }

    const char *fkeys[6] = {
        "查看", (st->view == VIEW_BOOKMARKS) ? "删除" : "清空", "", "", "", "返回"
    };
    draw_fkey_bar(fkeys, -1, ANT_BLUE);
}

void ui_render_dirty(const AppState *st, DirtyMode mode, uint32_t prev_sel) {
    if (mode == DIRTY_NONE) return;
    uint16_t *vram = (uint16_t *)GetVRAMAddress();
    fb_set_vram(vram);

    if (mode == DIRTY_HEADER) {
        const char *sub = "EngDict";
        if (st->view == VIEW_SEARCH) {
            sub = (st->search_mode == SEARCH_PY) ? "拼音查词"
                : (st->search_mode == SEARCH_PHRASE) ? "常用词组" : "英汉词典";
        } else if (st->view == VIEW_DETAIL) {
            sub = st->cur_is_phrase ? "词组详情" : "单词详情";
        } else if (st->view == VIEW_AZ_JUMP) {
            sub = "字母跳转";
        } else if (st->view == VIEW_BOOKMARKS) {
            sub = "我的收藏";
        } else if (st->view == VIEW_HISTORY) {
            sub = "历史记录";
        }
        draw_header(st, sub);
        Bdisp_PutDisp_DD_stripe(0, 23);
        return;
    }

    if (mode == DIRTY_INPUT && st->view == VIEW_SEARCH) {
        draw_search_input_box(st, 0);
        Bdisp_PutDisp_DD_stripe(28, 51);
        return;
    }

    if (mode == DIRTY_LIST && st->view == VIEW_SEARCH) {
        draw_search_pos_only(st);
        ensure_search_row_cache(st);
        for (int r = 0; r < LIST_ROWS; r++) draw_search_row(st, r);
        draw_scrollbar(376, 59, LIST_ROWS * 19 - 2, (int)active_search_total(st), LIST_ROWS, (int)st->scroll_top);
        Bdisp_PutDisp_DD_stripe(30, 192);
        return;
    }

    if (mode == DIRTY_ROW_PAIR && st->view == VIEW_SEARCH) {
        ensure_search_row_cache(st);
        int has_lemma = (st->search_mode == SEARCH_EN && st->lemma.found);
        int r_off = has_lemma ? 1 : 0;
        draw_search_pos_only(st);
        Bdisp_PutDisp_DD_stripe(31, 48);
        if (has_lemma) draw_search_row(st, 0);
        int r_old = (int)(prev_sel - st->scroll_top) + r_off;
        int r_new = (int)(st->sel_idx - st->scroll_top) + r_off;
        if (r_old >= r_off && r_old < LIST_ROWS) draw_search_row(st, r_old);
        if (r_new >= r_off && r_new < LIST_ROWS && r_new != r_old) draw_search_row(st, r_new);
        int rmin = has_lemma ? 0 : (r_old < r_new ? r_old : r_new);
        int rmax = r_old > r_new ? r_old : r_new;
        if (rmin < 0) rmin = 0;
        if (rmax >= LIST_ROWS) rmax = LIST_ROWS - 1;
        Bdisp_PutDisp_DD_stripe(58 + rmin * 19, 58 + (rmax + 1) * 19);
        return;
    }

    if (mode == DIRTY_ROW_PAIR && (st->view == VIEW_BOOKMARKS || st->view == VIEW_HISTORY)) {
        int sel = (st->view == VIEW_BOOKMARKS) ? st->bm_sel : st->hist_sel;
        int scroll = (st->view == VIEW_BOOKMARKS) ? st->bm_scroll : st->hist_scroll;
        int r_old = (int)prev_sel - scroll;
        int r_new = sel - scroll;
        if (r_old >= 0 && r_old < LIST_ROWS) draw_wordlist_row(r_old, r_new);
        if (r_new >= 0 && r_new < LIST_ROWS && r_new != r_old) draw_wordlist_row(r_new, r_new);
        int rmin = r_old < r_new ? r_old : r_new;
        int rmax = r_old > r_new ? r_old : r_new;
        if (rmin < 0) rmin = 0;
        if (rmax >= LIST_ROWS) rmax = LIST_ROWS - 1;
        Bdisp_PutDisp_DD_stripe(32 + rmin * 21, 32 + (rmax + 1) * 21);
        return;
    }

    if (mode == DIRTY_DETAIL_BODY && st->view == VIEW_DETAIL) {
        draw_detail_body(st);
        Bdisp_PutDisp_DD_stripe(80, 190);
        return;
    }

    if (mode == DIRTY_AZ_PAIR && st->view == VIEW_AZ_JUMP) {
        int i_old = (int)prev_sel;
        int i_new = st->az_sel;
        draw_az_tile(i_old, 0);
        draw_az_tile(i_new, 1);
        int y_old = 56 + (i_old / 7) * 32;
        int y_new = 56 + (i_new / 7) * 32;
        int ymin = y_old < y_new ? y_old : y_new;
        int ymax = (y_old > y_new ? y_old : y_new) + 29;
        Bdisp_PutDisp_DD_stripe(ymin, ymax);
        return;
    }

    FrameColor(1, ANT_BG_CONTAINER);
    fb_fill_rect(0, 0, LCD_WIDTH_PX, LCD_HEIGHT_PX, ANT_BG_LAYOUT);
    switch (st->view) {
        case VIEW_SEARCH:    draw_search_view(st); break;
        case VIEW_DETAIL:    draw_detail_view(st); break;
        case VIEW_AZ_JUMP:   draw_az_jump_view(st); break;
        case VIEW_BOOKMARKS:
            draw_word_list_view(st, "我的收藏", st->bookmarks, st->bm_count,
                                st->bm_sel, st->bm_scroll, "暂无收藏，详情页按 F3 收藏");
            break;
        case VIEW_HISTORY:
            draw_word_list_view(st, "历史记录", st->history, st->hist_count,
                                st->hist_sel, st->hist_scroll, "暂无查询记录");
            break;
    }
    Bdisp_PutDisp_DD();
}

void ui_render(const AppState *st) {
    ui_render_dirty(st, DIRTY_ALL, st->sel_idx);
}
