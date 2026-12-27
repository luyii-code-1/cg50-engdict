#include "ui.h"
#include "font_cjk.h"
#include <fxcg/display.h>
#include <stdio.h>
#include <string.h>

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))

typedef struct {
    uint16_t bg;
    uint16_t shadow;
    uint16_t card;
    uint16_t card_border;
    uint16_t header_top;
    uint16_t header_bot;
    uint16_t header_accent;
    uint16_t header_fg;
    uint16_t badge_bg;
    uint16_t badge_fg;
    uint16_t text;
    uint16_t text_muted;
    uint16_t accent;
    uint16_t accent_soft;
    uint16_t sel_bg;
    uint16_t sel_fg;
    uint16_t sel_sub;
    uint16_t divider;
    uint16_t fkey_bg;
    uint16_t fkey_hi_bg;
    uint16_t fkey_fg;
    uint16_t fkey_border;
    uint16_t pos_col;
    uint16_t star_col;
    uint16_t phon_col;
    uint16_t tag_bg;
    uint16_t tag_fg;
    uint16_t input_bg;
    uint16_t py_col;
    uint16_t phr_col;
    uint16_t phr_soft;
} Theme;

static const Theme THEME_LIGHT = {
    .bg            = RGB565(239, 243, 249),
    .shadow        = RGB565(222, 229, 240),
    .card          = RGB565(255, 255, 255),
    .card_border   = RGB565(212, 221, 235),
    .header_top    = RGB565(28, 78, 168),
    .header_bot    = RGB565(18, 56, 132),
    .header_accent = RGB565(74, 144, 248),
    .header_fg     = RGB565(255, 255, 255),
    .badge_bg      = RGB565(44, 102, 198),
    .badge_fg      = RGB565(232, 242, 255),
    .text          = RGB565(22, 30, 46),
    .text_muted    = RGB565(100, 116, 140),
    .accent        = RGB565(24, 86, 202),
    .accent_soft   = RGB565(226, 238, 255),
    .sel_bg        = RGB565(226, 238, 255),
    .sel_fg        = RGB565(14, 48, 120),
    .sel_sub       = RGB565(58, 80, 120),
    .divider       = RGB565(232, 237, 244),
    .fkey_bg       = RGB565(230, 236, 245),
    .fkey_hi_bg    = RGB565(24, 86, 202),
    .fkey_fg       = RGB565(28, 42, 72),
    .fkey_border   = RGB565(194, 206, 224),
    .pos_col       = RGB565(204, 72, 28),
    .star_col      = RGB565(238, 168, 18),
    .phon_col      = RGB565(20, 128, 96),
    .tag_bg        = RGB565(232, 240, 254),
    .tag_fg        = RGB565(28, 76, 166),
    .input_bg      = RGB565(255, 255, 255),
    .py_col        = RGB565(16, 134, 108),
    .phr_col       = RGB565(104, 72, 208),
    .phr_soft      = RGB565(238, 234, 255),
};

static const Theme THEME_DARK = {
    .bg            = RGB565(13, 19, 32),
    .shadow        = RGB565(8, 12, 22),
    .card          = RGB565(23, 33, 51),
    .card_border   = RGB565(48, 65, 94),
    .header_top    = RGB565(18, 28, 48),
    .header_bot    = RGB565(10, 16, 28),
    .header_accent = RGB565(82, 156, 250),
    .header_fg     = RGB565(242, 247, 255),
    .badge_bg      = RGB565(34, 58, 100),
    .badge_fg      = RGB565(168, 214, 255),
    .text          = RGB565(228, 236, 248),
    .text_muted    = RGB565(142, 158, 186),
    .accent        = RGB565(96, 172, 255),
    .accent_soft   = RGB565(34, 58, 98),
    .sel_bg        = RGB565(36, 62, 108),
    .sel_fg        = RGB565(255, 255, 255),
    .sel_sub       = RGB565(184, 210, 244),
    .divider       = RGB565(38, 52, 76),
    .fkey_bg       = RGB565(18, 26, 42),
    .fkey_hi_bg    = RGB565(48, 118, 224),
    .fkey_fg       = RGB565(214, 226, 244),
    .fkey_border   = RGB565(56, 74, 104),
    .pos_col       = RGB565(255, 168, 96),
    .star_col      = RGB565(252, 208, 64),
    .phon_col      = RGB565(104, 218, 176),
    .tag_bg        = RGB565(38, 58, 92),
    .tag_fg        = RGB565(164, 210, 255),
    .input_bg      = RGB565(19, 27, 44),
    .py_col        = RGB565(26, 146, 118),
    .phr_col       = RGB565(156, 128, 252),
    .phr_soft      = RGB565(44, 36, 78),
};

typedef struct {
    char    word[DICT_MAX_WORD];
    char    sub[84];
    char    pinyin[28];
    uint8_t valid;
    uint8_t starred;
} CachedRow;

static CachedRow s_row_cache[LIST_ROWS];
static int       s_cache_view = -1;
static int       s_cache_mode = -1;
static int       s_cache_ext  = -1;
static int       s_cache_cnt  = -1;
static uint32_t  s_cache_top  = 0xFFFFFFFFu;

void ui_invalidate_row_cache(void) {
    s_cache_view = -1;
    s_cache_top  = 0xFFFFFFFFu;
}

static const Theme *get_theme(const AppState *st) {
    return st->dark_mode ? &THEME_DARK : &THEME_LIGHT;
}

static uint16_t mode_color(const AppState *st, const Theme *t) {
    if (st->search_mode == SEARCH_PY) return t->py_col;
    if (st->search_mode == SEARCH_PHRASE) return t->phr_col;
    return t->accent;
}

static uint32_t active_search_total(const AppState *st) {
    if (st->search_mode == SEARCH_PY) return dict_py_count();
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
    uint32_t total = active_search_total(st);
    if (s_cache_view == (int)VIEW_SEARCH &&
        s_cache_mode == (int)st->search_mode &&
        s_cache_ext  == ext_id &&
        s_cache_cnt  == (int)total &&
        s_cache_top  == st->scroll_top) {
        return;
    }

    for (int r = 0; r < LIST_ROWS; r++) {
        uint32_t idx = st->scroll_top + (uint32_t)r;
        CachedRow *cr = &s_row_cache[r];
        if (idx >= total) {
            cr->valid = 0;
            continue;
        }
        cr->valid = 1;
        if (st->search_mode == SEARCH_PY) {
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
    if (e->zh[0]) {
        zh_lines = font_draw_wrapped(0, 0, 348, 17, e->zh, 0, 0, 0, 0, 0);
    }
    int en_lines = 0;
    if (e->en[0]) {
        en_lines = font_draw_wrapped(0, 0, 348, 17, e->en, 0, 0, 0, 0, 0);
    }
    fb_set_vram(saved);
    st->detail_zh_lines = zh_lines;
    st->detail_en_lines = en_lines;

    int total = zh_lines;
    if (e->en[0]) total += 1 + en_lines;
    if (st->detail_phrase_cnt > 0) total += 1 + st->detail_phrase_cnt;
    st->detail_total_lines = total;
}

static void draw_header(const AppState *st, const Theme *t, const char *subtitle) {
    /* Subtle top highlight bar over clean solid header body for exact AA blending */
    fb_fill_rect(0, 0, LCD_WIDTH_PX, 2, t->header_top);
    fb_fill_rect(0, 2, LCD_WIDTH_PX, 21, t->header_bot);
    fb_hline(0, 23, LCD_WIDTH_PX, t->header_accent);

    int x = font_draw_text_bg(9, 4, 140, "EngDict", t->header_fg, t->header_bot);
    if (subtitle && subtitle[0]) {
        font_draw_text_bg(x + 8, 4, 226, subtitle, t->badge_fg, t->header_bot);
    }

    char badge[24];
    sprintf(badge, "%s %lu", dict_using_ext() ? "EXT" : "CORE", (unsigned long)dict_count());
    int bw = font_measure_utf8(badge) + 12;
    int bx = LCD_WIDTH_PX - bw - 6;
    fb_pill(bx, 3, bw, 17, t->badge_bg, t->badge_bg, t->header_bot);
    font_draw_text_bg(bx + 6, 4, bx + bw - 3, badge, t->badge_fg, t->badge_bg);

    if (st->view == VIEW_SEARCH) {
        const char *mtxt = (st->search_mode == SEARCH_PY) ? "拼音"
                         : (st->search_mode == SEARCH_PHRASE) ? "词组" : "英汉";
        uint16_t mbg = mode_color(st, t);
        int mw = font_measure_utf8(mtxt) + 10;
        int mx = bx - mw - 5;
        fb_pill(mx, 3, mw, 17, mbg, mbg, t->header_bot);
        font_draw_text_bg(mx + 5, 4, mx + mw - 2, mtxt, RGB565(255, 255, 255), mbg);
    }
}

static void draw_fkey_pill(const Theme *t, int i, const char *lbl, int is_hi, uint16_t hi_bg) {
    const int y = 195;
    const int h = 21;
    int x = i * 64;
    int w = 64;
    fb_fill_rect(x, y + 1, w, h - 1, t->fkey_bg);
    if (lbl && lbl[0]) {
        uint16_t bg = is_hi ? hi_bg : t->card;
        uint16_t bd = is_hi ? hi_bg : t->fkey_border;
        fb_pill(x + 2, y + 2, w - 4, h - 4, bg, bd, t->fkey_bg);
        int tw = font_measure_utf8(lbl);
        int tx = x + (w - tw) / 2;
        font_draw_text_bg(tx, y + 3, x + w - 4, lbl, is_hi ? RGB565(255, 255, 255) : t->fkey_fg, bg);
    }
}

static void draw_fkey_bar(const Theme *t, const char *labels[6], int hi_idx, uint16_t hi_bg) {
    const int y = 195;
    const int h = 21;
    fb_fill_rect(0, y, LCD_WIDTH_PX, h, t->fkey_bg);
    fb_hline(0, y, LCD_WIDTH_PX, t->fkey_border);
    for (int i = 0; i < 6; i++) {
        draw_fkey_pill(t, i, labels[i] ? labels[i] : "", i == hi_idx, hi_bg);
    }
}

static void draw_scrollbar(const Theme *t, int x, int y, int h, int total, int visible, int pos) {
    if (total <= visible || h <= 10) {
        fb_fill_rect(x, y, 4, h, t->bg);
        return;
    }
    fb_fill_rect(x, y, 4, h, t->divider);
    int thumb_h = (h * visible) / total;
    if (thumb_h < 12) thumb_h = 12;
    int max_pos = total - visible;
    int thumb_y = y + ((h - thumb_h) * pos) / (max_pos > 0 ? max_pos : 1);
    if (thumb_y + thumb_h > y + h) thumb_y = y + h - thumb_h;
    fb_fill_rect(x, thumb_y + 1, 4, thumb_h - 2, t->accent);
    fb_hline(x + 1, thumb_y, 2, t->accent);
    fb_hline(x + 1, thumb_y + thumb_h - 1, 2, t->accent);
}

static void draw_search_input_box(const AppState *st, const Theme *t, int draw_border) {
    const int ix = 6, iy = 28, iw = 372, ih = 24;
    uint16_t acc = mode_color(st, t);
    if (draw_border) {
        fb_hline(ix + 2, iy + ih, iw - 4, t->shadow);
        fb_card(ix, iy, iw, ih, t->input_bg, acc, t->bg);
        fb_draw_search_icon(ix + 8, iy + 6, acc);
    } else {
        fb_fill_rect(ix + 23, iy + 2, iw - 26, ih - 4, t->input_bg);
    }

    int tx = ix + 24;
    if (st->query_len > 0) {
        int endx = font_draw_text_bg(tx, iy + 5, 282, st->query, t->text, t->input_bg);
        fb_fill_rect(endx + 2, iy + 5, 2, 14, acc);
    } else {
        const char *ph = (st->search_mode == SEARCH_PY) ? "输入拼音 (如 pingguo)"
                       : (st->search_mode == SEARCH_PHRASE) ? "输入词组 (如 look up)"
                       : "输入单词 / 变形 / 空格查词组";
        font_draw_text_bg(tx + 2, iy + 5, 282, ph, t->text_muted, t->input_bg);
        fb_fill_rect(tx, iy + 5, 2, 14, acc);
    }

    uint32_t total = active_search_total(st);
    char pos_str[24];
    sprintf(pos_str, "%lu/%lu", (unsigned long)(total ? st->sel_idx + 1 : 0), (unsigned long)total);
    int pw = font_measure_utf8(pos_str);
    font_draw_text_bg(ix + iw - pw - 8, iy + 5, ix + iw - 3, pos_str, t->text_muted, t->input_bg);
}

static void draw_search_pos_only(const AppState *st, const Theme *t) {
    uint32_t total = active_search_total(st);
    char pos_str[24];
    sprintf(pos_str, "%lu/%lu", (unsigned long)(total ? st->sel_idx + 1 : 0), (unsigned long)total);
    int pw = font_measure_utf8(pos_str);
    fb_fill_rect(286, 33, 88, 14, t->input_bg);
    font_draw_text_bg(370 - pw, 33, 375, pos_str, t->text_muted, t->input_bg);
}

static void draw_lemma_banner(const AppState *st, const Theme *t) {
    const int ly = 56, row_h = 19;
    int ry = ly + 2;
    int is_sel = st->lemma_focused;
    uint16_t bg = is_sel ? t->accent_soft : (st->dark_mode ? RGB565(20, 48, 48) : RGB565(232, 246, 242));
    if (st->dark_mode && is_sel) bg = RGB565(26, 78, 72);

    fb_fill_rect(7, ry, 364, row_h, bg);
    fb_fill_rect(7, ry + 2, 3, row_h - 4, t->py_col);

    int bw = font_measure_utf8("原形") + 8;
    fb_pill(14, ry + 2, bw, 15, t->py_col, t->py_col, bg);
    font_draw_text_bg(18, ry + 2, 14 + bw - 2, "原形", RGB565(255, 255, 255), t->py_col);

    int x = font_draw_text_bg(14 + bw + 5, ry + 2, 175, st->lemma.base_word,
                              is_sel ? t->sel_fg : t->text, bg);
    char lbuf[24];
    sprintf(lbuf, "(%s)", lemma_kind_label(st->lemma.kind));
    x = font_draw_text_bg(x + 4, ry + 2, 232, lbuf, t->py_col, bg);
    if (st->lemma_zh[0] && x + 8 < 362) {
        font_draw_text_bg(x + 6, ry + 2, 364, st->lemma_zh,
                          is_sel ? t->sel_sub : t->text_muted, bg);
    }
}

static void draw_search_row(const AppState *st, const Theme *t, int r) {
    const int ly = 56, row_h = 19;
    int has_lemma = (st->search_mode == SEARCH_EN && st->lemma.found);
    if (has_lemma && r == 0) {
        draw_lemma_banner(st, t);
        return;
    }
    int data_r = has_lemma ? (r - 1) : r;
    uint32_t idx = st->scroll_top + (uint32_t)data_r;
    int ry = ly + 2 + r * row_h;
    const CachedRow *cr = &s_row_cache[data_r];
    int is_sel = (!st->lemma_focused && cr->valid && idx == st->sel_idx);
    uint16_t acc = mode_color(st, t);
    uint16_t row_bg = is_sel ? (st->search_mode == SEARCH_PHRASE ? t->phr_soft : t->sel_bg) : t->card;

    fb_fill_rect(7, ry, 364, row_h, row_bg);
    if (!cr->valid) return;

    if (is_sel) {
        fb_fill_rect(7, ry + 2, 3, row_h - 4, acc);
    } else if (r > 0) {
        fb_hline(14, ry, 350, t->divider);
    }

    int cx = 14;
    if (cr->starred) {
        fb_draw_star(cx + 5, ry + 9, t->star_col, 1, row_bg);
        cx += 14;
    }

    if (st->search_mode == SEARCH_PY) {
        font_draw_text_bg(cx, ry + 2, 128, cr->sub, is_sel ? t->sel_fg : t->text, row_bg);
        font_draw_text_bg(134, ry + 2, 232, cr->pinyin, t->py_col, row_bg);
        font_draw_text_bg(238, ry + 2, 364, cr->word, is_sel ? t->sel_fg : t->accent, row_bg);
    } else if (st->search_mode == SEARCH_PHRASE) {
        font_draw_text_bg(cx, ry + 2, 174, cr->word, is_sel ? t->phr_col : t->text, row_bg);
        font_draw_text_bg(180, ry + 2, 364, cr->sub, is_sel ? t->sel_sub : t->text_muted, row_bg);
    } else {
        font_draw_text_bg(cx, ry + 2, 148, cr->word, is_sel ? t->sel_fg : t->text, row_bg);
        font_draw_text_bg(154, ry + 2, 364, cr->sub, is_sel ? t->sel_sub : t->text_muted, row_bg);
    }
}

static void draw_search_view(const AppState *st, const Theme *t) {
    const char *sub = (st->search_mode == SEARCH_PY) ? "拼音查词"
                    : (st->search_mode == SEARCH_PHRASE) ? "常用词组" : "英汉词典";
    draw_header(st, t, sub);
    draw_search_input_box(st, t, 1);

    const int ly = 56, row_h = 19, lh = LIST_ROWS * row_h + 4;
    fb_hline(8, ly + lh, 362, t->shadow);
    fb_card(6, ly, 366, lh, t->card, t->card_border, t->bg);
    ensure_search_row_cache(st);
    for (int r = 0; r < LIST_ROWS; r++) draw_search_row(st, t, r);

    draw_scrollbar(t, 376, ly + 3, lh - 6, (int)active_search_total(st), LIST_ROWS, (int)st->scroll_top);

    const char *fkeys[6] = {
        (st->search_mode == SEARCH_PY) ? "英汉" : "拼音",
        "词组",
        "A-Z",
        "收藏",
        "历史",
        st->dark_mode ? "浅色" : "深色"
    };
    int hi = (st->search_mode == SEARCH_PHRASE) ? 1 : (st->search_mode == SEARCH_PY ? 0 : -1);
    draw_fkey_bar(t, fkeys, hi, mode_color(st, t));
}

static void draw_detail_body(const AppState *st, const Theme *t) {
    const DictEntry *e = &st->cur_entry;
    const int by = 79, bh = 112;
    fb_fill_rect(8, by + 2, 362, bh - 4, t->card);

    const int text_x = 14, text_y = by + 6, max_w = 348, line_h = 17;
    const int vis_lines = (bh - 10) / line_h; /* 6 lines */

    int cur_logical = 0;

    /* 1. Chinese definitions */
    if (e->zh[0]) {
        int n = st->detail_zh_lines;
        if (cur_logical + n > st->detail_scroll && cur_logical < st->detail_scroll + vis_lines) {
            int skip = st->detail_scroll - cur_logical;
            int dy = text_y;
            int vis = vis_lines;
            if (skip < 0) { dy += (-skip) * line_h; vis -= (-skip); skip = 0; }
            if (vis > 0) {
                font_draw_wrapped_bg(text_x, dy, max_w, line_h,
                                     e->zh, t->text, t->card, skip, vis, 1, t->pos_col);
            }
        }
        cur_logical += n;
    }

    /* 2. English definitions (if present) */
    if (e->en[0]) {
        if (cur_logical >= st->detail_scroll && cur_logical < st->detail_scroll + vis_lines) {
            int sy = text_y + (cur_logical - st->detail_scroll) * line_h + 8;
            fb_hline(text_x, sy, max_w, t->divider);
        }
        cur_logical += 1;

        int n = st->detail_en_lines;
        if (cur_logical + n > st->detail_scroll && cur_logical < st->detail_scroll + vis_lines) {
            int skip = st->detail_scroll - cur_logical;
            int dy = text_y;
            int vis = vis_lines;
            if (skip < 0) { dy += (-skip) * line_h; vis -= (-skip); skip = 0; }
            if (vis > 0) {
                font_draw_wrapped_bg(text_x, dy, max_w, line_h,
                                     e->en, t->text_muted, t->card, skip, vis, 0, t->pos_col);
            }
        }
        cur_logical += n;
    }

    /* 3. Auto-recognized common phrases section! */
    if (st->detail_phrase_cnt > 0) {
        if (cur_logical >= st->detail_scroll && cur_logical < st->detail_scroll + vis_lines) {
            int sy = text_y + (cur_logical - st->detail_scroll) * line_h;
            int pw = font_measure_utf8("常见词组") + 10;
            fb_pill(text_x, sy + 1, pw, 15, t->phr_soft, t->phr_soft, t->card);
            font_draw_text_bg(text_x + 5, sy + 1, text_x + pw - 2, "常见词组", t->phr_col, t->phr_soft);
            fb_hline(text_x + pw + 6, sy + 8, max_w - pw - 6, t->divider);
        }
        cur_logical += 1;

        for (int i = 0; i < st->detail_phrase_cnt; i++) {
            if (cur_logical >= st->detail_scroll && cur_logical < st->detail_scroll + vis_lines) {
                int dy = text_y + (cur_logical - st->detail_scroll) * line_h;
                int ex = font_draw_text_bg(text_x + 2, dy + 1, 180,
                                           st->detail_phrases[i].phrase, t->phr_col, t->card);
                font_draw_text_bg(ex + 8, dy + 1, text_x + max_w,
                                  st->detail_phrases[i].zh, t->text_muted, t->card);
            }
            cur_logical += 1;
        }
    }

    draw_scrollbar(t, 376, by + 3, bh - 6, st->detail_total_lines, vis_lines, st->detail_scroll);

    if (st->status_msg[0]) {
        int mw = font_measure_utf8(st->status_msg) + 16;
        int mx = (LCD_WIDTH_PX - mw) / 2;
        fb_pill(mx, 170, mw, 19, t->header_bot, t->header_accent, t->card);
        font_draw_text_bg(mx + 8, 172, mx + mw - 4, st->status_msg, t->header_fg, t->header_bot);
    }
}

static void draw_detail_view(const AppState *st, const Theme *t) {
    const DictEntry *e = &st->cur_entry;
    int starred = (!st->cur_is_phrase) && ui_is_bookmarked(st, e->word);
    draw_header(st, t, st->cur_is_phrase ? "词组详情" : "单词详情");

    fb_hline(8, 75, 368, t->shadow);
    fb_card(6, 27, 372, 48, t->card, t->card_border, t->bg);
    uint16_t head_col = st->cur_is_phrase ? t->phr_col : t->accent;
    int w_end = font_draw_head_bg(14, 30, 300, e->word, head_col, t->card);

    if (e->tag[0]) {
        uint16_t tbg = st->cur_is_phrase ? t->phr_soft : t->tag_bg;
        uint16_t tfg = st->cur_is_phrase ? t->phr_col : t->tag_fg;
        int tw = font_measure_utf8(e->tag) + 12;
        int tx = 370 - tw;
        if (tx > w_end + 6) {
            fb_pill(tx, 32, tw, 17, tbg, t->card_border, t->card);
            font_draw_text_bg(tx + 6, 33, tx + tw - 2, e->tag, tfg, tbg);
        }
    }

    if (!st->cur_is_phrase) {
        fb_draw_star(361, 61, starred ? t->star_col : t->text_muted, starred, t->card);
    }

    if (st->cur_is_phrase) {
        font_draw_text_bg(14, 55, 344, "常用英语词组", t->phr_col, t->card);
    } else if (e->phon[0]) {
        char pbuf[DICT_MAX_PHON + 4];
        sprintf(pbuf, "/%s/", e->phon);
        font_draw_text_bg(14, 55, 344, pbuf, t->phon_col, t->card);
    } else {
        font_draw_text_bg(14, 55, 344, "(无音标)", t->text_muted, t->card);
    }

    fb_hline(8, 191, 362, t->shadow);
    fb_card(6, 79, 366, 112, t->card, t->card_border, t->bg);
    draw_detail_body(st, t);

    const char *fkeys[6] = {
        "上词", "下词",
        st->cur_is_phrase ? "" : (starred ? "取消" : "收藏"),
        st->detail_phrase_cnt > 0 ? "词组" : "",
        st->dark_mode ? "浅色" : "深色",
        "返回"
    };
    draw_fkey_bar(t, fkeys, st->detail_phrase_cnt > 0 ? 3 : -1, t->phr_col);
}

static void draw_az_tile(const Theme *t, int i, int is_sel) {
    const int cols = 7, cw = 46, ch = 29, gx = 24, gy = 56;
    int col = i % cols, row = i / cols;
    int x = gx + col * (cw + 2), y = gy + row * (ch + 3);
    uint16_t bg = is_sel ? t->accent : t->bg;
    uint16_t bd = is_sel ? t->accent : t->card_border;
    fb_card(x, y, cw, ch, bg, bd, t->card);
    char ltr[2] = { (char)('A' + i), '\0' };
    int lw = font_measure_head(ltr);
    font_draw_head_bg(x + (cw - lw) / 2, y + 3, x + cw - 2, ltr,
                      is_sel ? RGB565(255, 255, 255) : t->text, bg);
}

static void draw_az_jump_view(const AppState *st, const Theme *t) {
    draw_header(st, t, "字母跳转");
    fb_hline(12, 189, 360, t->shadow);
    fb_card(10, 29, 364, 160, t->card, t->card_border, t->bg);
    font_draw_text_bg(22, 36, 360, "选择首字母跳转 (方向键 + EXE):", t->text_muted, t->card);
    for (int i = 0; i < 26; i++) draw_az_tile(t, i, i == st->az_sel);
    const char *fkeys[6] = { "跳转", "", "", "", st->dark_mode ? "浅色" : "深色", "返回" };
    draw_fkey_bar(t, fkeys, 0, t->accent);
}

static void draw_wordlist_row(const Theme *t, int r, int sel_row) {
    const int ly = 29, row_h = 21;
    int ry = ly + 3 + r * row_h;
    const CachedRow *cr = &s_row_cache[r];
    int is_sel = (cr->valid && r == sel_row);
    uint16_t bg = is_sel ? t->sel_bg : t->card;
    fb_fill_rect(7, ry, 364, row_h, bg);
    if (!cr->valid) return;
    if (is_sel) {
        fb_fill_rect(7, ry + 2, 3, row_h - 4, t->accent);
    } else if (r > 0) {
        fb_hline(14, ry, 350, t->divider);
    }
    font_draw_text_bg(14, ry + 3, 148, cr->word, is_sel ? t->sel_fg : t->text, bg);
    font_draw_text_bg(154, ry + 3, 364, cr->sub, is_sel ? t->sel_sub : t->text_muted, bg);
}

static void draw_word_list_view(const AppState *st, const Theme *t,
                                const char *title,
                                const char (*items)[DICT_MAX_WORD],
                                int count, int sel, int scroll,
                                const char *empty_hint) {
    draw_header(st, t, title);
    const int ly = 29, row_h = 21, lh = LIST_ROWS * row_h + 6;
    fb_hline(8, ly + lh, 362, t->shadow);
    fb_card(6, ly, 366, lh, t->card, t->card_border, t->bg);

    if (count == 0) {
        int tw = font_measure_utf8(empty_hint);
        font_draw_text_bg((366 - tw) / 2, ly + 66, 360, empty_hint, t->text_muted, t->card);
    } else {
        ensure_wordlist_row_cache(st, st->view, items, count, scroll);
        for (int r = 0; r < LIST_ROWS; r++) draw_wordlist_row(t, r, sel - scroll);
        draw_scrollbar(t, 376, ly + 3, lh - 6, count, LIST_ROWS, scroll);
    }

    const char *fkeys[6] = {
        "查看", (st->view == VIEW_BOOKMARKS) ? "删除" : "清空", "", "",
        st->dark_mode ? "浅色" : "深色", "返回"
    };
    draw_fkey_bar(t, fkeys, -1, t->accent);
}

void ui_render_dirty(const AppState *st, DirtyMode mode, uint32_t prev_sel) {
    if (mode == DIRTY_NONE) return;
    uint16_t *vram = (uint16_t *)GetVRAMAddress();
    fb_set_vram(vram);
    const Theme *t = get_theme(st);

    if (mode == DIRTY_INPUT && st->view == VIEW_SEARCH) {
        draw_search_input_box(st, t, 0);
        Bdisp_PutDisp_DD_stripe(28, 51);
        return;
    }

    if (mode == DIRTY_LIST && st->view == VIEW_SEARCH) {
        draw_search_pos_only(st, t);
        ensure_search_row_cache(st);
        for (int r = 0; r < LIST_ROWS; r++) draw_search_row(st, t, r);
        draw_scrollbar(t, 376, 59, LIST_ROWS * 19 - 2, (int)active_search_total(st), LIST_ROWS, (int)st->scroll_top);
        Bdisp_PutDisp_DD_stripe(30, 192);
        return;
    }

    if (mode == DIRTY_ROW_PAIR && st->view == VIEW_SEARCH) {
        ensure_search_row_cache(st);
        int has_lemma = (st->search_mode == SEARCH_EN && st->lemma.found);
        int r_off = has_lemma ? 1 : 0;
        draw_search_pos_only(st, t);
        Bdisp_PutDisp_DD_stripe(31, 48);
        if (has_lemma) draw_search_row(st, t, 0);
        int r_old = (int)(prev_sel - st->scroll_top) + r_off;
        int r_new = (int)(st->sel_idx - st->scroll_top) + r_off;
        if (r_old >= r_off && r_old < LIST_ROWS) draw_search_row(st, t, r_old);
        if (r_new >= r_off && r_new < LIST_ROWS && r_new != r_old) draw_search_row(st, t, r_new);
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
        if (r_old >= 0 && r_old < LIST_ROWS) draw_wordlist_row(t, r_old, r_new);
        if (r_new >= 0 && r_new < LIST_ROWS && r_new != r_old) draw_wordlist_row(t, r_new, r_new);
        int rmin = r_old < r_new ? r_old : r_new;
        int rmax = r_old > r_new ? r_old : r_new;
        if (rmin < 0) rmin = 0;
        if (rmax >= LIST_ROWS) rmax = LIST_ROWS - 1;
        Bdisp_PutDisp_DD_stripe(32 + rmin * 21, 32 + (rmax + 1) * 21);
        return;
    }

    if (mode == DIRTY_DETAIL_BODY && st->view == VIEW_DETAIL) {
        draw_detail_body(st, t);
        Bdisp_PutDisp_DD_stripe(80, 190);
        return;
    }

    if (mode == DIRTY_AZ_PAIR && st->view == VIEW_AZ_JUMP) {
        int i_old = (int)prev_sel;
        int i_new = st->az_sel;
        draw_az_tile(t, i_old, 0);
        draw_az_tile(t, i_new, 1);
        int y_old = 56 + (i_old / 7) * 32;
        int y_new = 56 + (i_new / 7) * 32;
        int ymin = y_old < y_new ? y_old : y_new;
        int ymax = (y_old > y_new ? y_old : y_new) + 29;
        Bdisp_PutDisp_DD_stripe(ymin, ymax);
        return;
    }

    fb_fill_rect(0, 0, LCD_WIDTH_PX, LCD_HEIGHT_PX, t->bg);
    switch (st->view) {
        case VIEW_SEARCH:    draw_search_view(st, t); break;
        case VIEW_DETAIL:    draw_detail_view(st, t); break;
        case VIEW_AZ_JUMP:   draw_az_jump_view(st, t); break;
        case VIEW_BOOKMARKS:
            draw_word_list_view(st, t, "我的收藏", st->bookmarks, st->bm_count,
                                st->bm_sel, st->bm_scroll, "暂无收藏，详情页按 F3 收藏");
            break;
        case VIEW_HISTORY:
            draw_word_list_view(st, t, "历史记录", st->history, st->hist_count,
                                st->hist_sel, st->hist_scroll, "暂无查询记录");
            break;
    }
    Bdisp_PutDisp_DD();
}

void ui_render(const AppState *st) {
    ui_render_dirty(st, DIRTY_ALL, st->sel_idx);
}
