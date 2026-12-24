#include "ui.h"
#include "font_cjk.h"
#include <fxcg/display.h>
#include <stdio.h>
#include <string.h>

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))

typedef struct {
    uint16_t bg;
    uint16_t card;
    uint16_t card_border;
    uint16_t header_bg;
    uint16_t header_fg;
    uint16_t badge_bg;
    uint16_t badge_fg;
    uint16_t text;
    uint16_t text_muted;
    uint16_t accent;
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
    uint16_t input_border;
} Theme;

static const Theme THEME_LIGHT = {
    .bg           = RGB565(244, 246, 250),
    .card         = RGB565(255, 255, 255),
    .card_border  = RGB565(212, 220, 232),
    .header_bg    = RGB565(24, 72, 156),
    .header_fg    = RGB565(255, 255, 255),
    .badge_bg     = RGB565(48, 108, 204),
    .badge_fg     = RGB565(235, 244, 255),
    .text         = RGB565(22, 30, 46),
    .text_muted   = RGB565(104, 118, 140),
    .accent       = RGB565(24, 88, 196),
    .sel_bg       = RGB565(220, 234, 255),
    .sel_fg       = RGB565(12, 42, 108),
    .sel_sub      = RGB565(56, 78, 120),
    .divider      = RGB565(226, 232, 240),
    .fkey_bg      = RGB565(232, 237, 246),
    .fkey_hi_bg   = RGB565(24, 88, 196),
    .fkey_fg      = RGB565(24, 40, 72),
    .fkey_border  = RGB565(184, 196, 218),
    .pos_col      = RGB565(196, 68, 24),
    .star_col     = RGB565(232, 168, 16),
    .phon_col     = RGB565(42, 116, 88),
    .tag_bg       = RGB565(230, 238, 252),
    .tag_fg       = RGB565(28, 76, 162),
    .input_bg     = RGB565(255, 255, 255),
    .input_border = RGB565(24, 88, 196),
};

static const Theme THEME_DARK = {
    .bg           = RGB565(15, 23, 42),
    .card         = RGB565(26, 36, 56),
    .card_border  = RGB565(52, 68, 96),
    .header_bg    = RGB565(12, 18, 32),
    .header_fg    = RGB565(236, 242, 252),
    .badge_bg     = RGB565(36, 64, 112),
    .badge_fg     = RGB565(148, 206, 255),
    .text         = RGB565(228, 236, 248),
    .text_muted   = RGB565(142, 158, 184),
    .accent       = RGB565(96, 172, 255),
    .sel_bg       = RGB565(36, 64, 112),
    .sel_fg       = RGB565(255, 255, 255),
    .sel_sub      = RGB565(184, 212, 244),
    .divider      = RGB565(42, 54, 78),
    .fkey_bg      = RGB565(24, 34, 54),
    .fkey_hi_bg   = RGB565(56, 124, 224),
    .fkey_fg      = RGB565(214, 226, 244),
    .fkey_border  = RGB565(64, 82, 114),
    .pos_col      = RGB565(255, 168, 96),
    .star_col     = RGB565(252, 208, 64),
    .phon_col     = RGB565(112, 216, 172),
    .tag_bg       = RGB565(40, 58, 92),
    .tag_fg       = RGB565(152, 204, 255),
    .input_bg     = RGB565(22, 32, 52),
    .input_border = RGB565(96, 172, 255),
};

static const Theme *get_theme(const AppState *st) {
    return st->dark_mode ? &THEME_DARK : &THEME_LIGHT;
}

int ui_is_bookmarked(const AppState *st, const char *word) {
    for (int i = 0; i < st->bm_count; i++) {
        if (strcmp(st->bookmarks[i], word) == 0) return 1;
    }
    return 0;
}

static void draw_header(const AppState *st, const Theme *t, const char *subtitle) {
    fb_fill_rect(0, 0, LCD_WIDTH_PX, 22, t->header_bg);
    fb_hline(0, 22, LCD_WIDTH_PX, t->accent);

    /* Title */
    int x = font_draw_text(8, 5, 140, "EngDict", t->header_fg);
    if (subtitle && subtitle[0]) {
        font_draw_text(x + 8, 5, 230, subtitle, t->badge_fg);
    }

    /* Right badges: dictionary source + word count + alpha indicator */
    char badge[24];
    sprintf(badge, "%s %lu", dict_using_ext() ? "EXT" : "CORE", (unsigned long)dict_count());
    int bw = font_measure_utf8(badge) + 10;
    int bx = LCD_WIDTH_PX - bw - 6;
    fb_rounded_rect(bx, 3, bw, 16, t->badge_bg, t->badge_bg);
    font_draw_text(bx + 5, 5, bx + bw - 3, badge, t->badge_fg);

    if (st->view == VIEW_SEARCH) {
        const char *ab = st->alpha_lock ? "a-z" : "123";
        int aw = 26;
        int ax = bx - aw - 5;
        fb_rounded_rect(ax, 3, aw, 16, t->badge_bg, t->badge_fg);
        font_draw_text(ax + 4, 5, ax + aw - 2, ab, t->header_fg);
    }
}

static void draw_fkey_bar(const Theme *t, const char *labels[6], int hi_idx) {
    const int y = 197;
    const int h = 19;
    fb_fill_rect(0, y, LCD_WIDTH_PX, h, t->fkey_bg);
    fb_hline(0, y, LCD_WIDTH_PX, t->fkey_border);

    for (int i = 0; i < 6; i++) {
        int x = i * 64;
        int w = 64;
        int is_hi = (i == hi_idx);
        if (is_hi) {
            fb_fill_rect(x + 1, y + 1, w - 2, h - 2, t->fkey_hi_bg);
        }
        if (i > 0) {
            fb_vline(x, y + 2, h - 4, t->fkey_border);
        }
        const char *lbl = labels[i] ? labels[i] : "";
        int tw = font_measure_utf8(lbl);
        int tx = x + (w - tw) / 2;
        font_draw_text(tx, y + 4, x + w - 2, lbl, is_hi ? RGB565(255, 255, 255) : t->fkey_fg);
    }
}

static void draw_scrollbar(const Theme *t, int x, int y, int h, int total, int visible, int pos) {
    if (total <= visible || h <= 6) return;
    fb_fill_rect(x, y, 4, h, t->divider);
    int thumb_h = (h * visible) / total;
    if (thumb_h < 10) thumb_h = 10;
    int max_pos = total - visible;
    int thumb_y = y + ((h - thumb_h) * pos) / (max_pos > 0 ? max_pos : 1);
    if (thumb_y + thumb_h > y + h) thumb_y = y + h - thumb_h;
    fb_fill_rect(x, thumb_y, 4, thumb_h, t->accent);
}

static void draw_search_view(const AppState *st, const Theme *t) {
    draw_header(st, t, "英汉词典");

    /* Search box */
    const int ix = 6, iy = 27, iw = 372, ih = 22;
    fb_rounded_rect(ix, iy, iw, ih, t->input_bg, t->input_border);
    fb_draw_rect(ix + 1, iy + 1, iw - 2, ih - 2, t->input_border);

    int tx = font_draw_text(ix + 7, iy + 5, ix + 24, ">", t->accent);
    if (st->query_len > 0) {
        int endx = font_draw_text(tx + 3, iy + 5, ix + iw - 70, st->query, t->text);
        /* Solid input caret */
        fb_fill_rect(endx + 1, iy + 5, 2, 12, t->accent);
    } else {
        font_draw_text(tx + 3, iy + 5, ix + iw - 70, "输入单词... (直接按键)", t->text_muted);
        fb_fill_rect(tx + 3, iy + 5, 2, 12, t->accent);
    }

    /* Right-side index indicator inside search box */
    char pos_str[20];
    uint32_t total = dict_count();
    sprintf(pos_str, "%lu/%lu", (unsigned long)(total ? st->sel_idx + 1 : 0), (unsigned long)total);
    int pw = font_measure_utf8(pos_str);
    font_draw_text(ix + iw - pw - 6, iy + 5, ix + iw - 3, pos_str, t->text_muted);

    /* Candidate list card */
    const int ly = 53;
    const int row_h = 15;
    const int lh = LIST_ROWS * row_h + 4;
    fb_rounded_rect(6, ly, 366, lh, t->card, t->card_border);

    char wbuf[DICT_MAX_WORD];
    char zbuf[80];
    for (int r = 0; r < LIST_ROWS; r++) {
        uint32_t idx = st->scroll_top + (uint32_t)r;
        int ry = ly + 2 + r * row_h;
        if (idx >= total) break;

        int is_sel = (idx == st->sel_idx);
        if (is_sel) {
            fb_fill_rect(7, ry, 364, row_h, t->sel_bg);
            fb_fill_rect(7, ry, 3, row_h, t->accent);
        } else if (r > 0) {
            fb_hline(12, ry, 354, t->divider);
        }

        dict_get_preview(idx, wbuf, sizeof(wbuf), zbuf, sizeof(zbuf));
        int starred = ui_is_bookmarked(st, wbuf);
        int wx = 13;
        if (starred) {
            font_draw_text(wx, ry + 2, wx + 12, "★", t->star_col);
            wx += 13;
        }
        font_draw_text(wx, ry + 2, 148, wbuf, is_sel ? t->sel_fg : t->text);
        font_draw_text(154, ry + 2, 366, zbuf, is_sel ? t->sel_sub : t->text_muted);
    }

    draw_scrollbar(t, 376, ly + 2, lh - 4, (int)total, LIST_ROWS, (int)st->scroll_top);

    const char *fkeys[6] = {
        "CLR",
        "A-Z",
        "收藏",
        "历史",
        st->dark_mode ? "浅色" : "深色",
        "测试"
    };
    draw_fkey_bar(t, fkeys, -1);
}

static void draw_detail_view(const AppState *st, const Theme *t) {
    const DictEntry *e = &st->cur_entry;
    int starred = ui_is_bookmarked(st, e->word);
    draw_header(st, t, "单词详情");

    /* Top card: Headword + star + tags + phonetic */
    fb_rounded_rect(6, 26, 372, 48, t->card, t->card_border);

    /* Large 2x headword */
    int w_end = font_draw_ascii_scaled(14, 30, 310, e->word, t->accent, 2);

    /* Exam tag pills on top right */
    if (e->tag[0]) {
        int tw = font_measure_utf8(e->tag) + 8;
        int tx = 370 - tw;
        if (tx > w_end + 4) {
            fb_rounded_rect(tx, 31, tw, 15, t->tag_bg, t->card_border);
            font_draw_text(tx + 4, 33, tx + tw - 2, e->tag, t->tag_fg);
        }
    }

    /* Bookmark star indicator */
    font_draw_text(354, 52, 372, starred ? "★" : "☆", starred ? t->star_col : t->text_muted);

    /* Phonetic line */
    if (e->phon[0]) {
        char pbuf[DICT_MAX_PHON + 4];
        sprintf(pbuf, "/%s/", e->phon);
        font_draw_text(14, 56, 348, pbuf, t->phon_col);
    } else {
        font_draw_text(14, 56, 348, "(无音标)", t->text_muted);
    }

    /* Body definition card (scrollable) */
    const int by = 78, bh = 115;
    fb_rounded_rect(6, by, 366, bh, t->card, t->card_border);

    const int text_x = 14;
    const int text_y = by + 6;
    const int max_w = 348;
    const int line_h = 15;
    const int vis_lines = (bh - 10) / line_h; /* 7 lines */

    int total_zh = 0;
    if (e->zh[0]) {
        total_zh = font_draw_wrapped(text_x, text_y, max_w, line_h,
                                     e->zh, t->text,
                                     st->detail_scroll, vis_lines,
                                     1, t->pos_col);
    }

    int total_lines = total_zh;
    if (e->en[0]) {
        /* Blank separator + English definition section */
        int sep_line = total_zh;
        if (sep_line >= st->detail_scroll && sep_line < st->detail_scroll + vis_lines) {
            int sy = text_y + (sep_line - st->detail_scroll) * line_h + 7;
            fb_hline(text_x, sy, max_w, t->divider);
        }
        int en_skip = st->detail_scroll - (total_zh + 1);
        int en_draw_y = text_y;
        int en_vis = vis_lines;
        if (en_skip < 0) {
            int offset_rows = -en_skip;
            en_draw_y += offset_rows * line_h;
            en_vis -= offset_rows;
            en_skip = 0;
        }
        int total_en = 0;
        if (en_vis > 0) {
            total_en = font_draw_wrapped(text_x, en_draw_y, max_w, line_h,
                                         e->en, t->text_muted,
                                         en_skip, en_vis,
                                         0, t->pos_col);
        } else {
            /* Count total lines without drawing */
            fb_set_vram(0);
            total_en = font_draw_wrapped(text_x, text_y, max_w, line_h,
                                         e->en, t->text_muted,
                                         0, 0, 0, t->pos_col);
            fb_set_vram((uint16_t *)GetVRAMAddress());
        }
        total_lines = total_zh + 1 + total_en;
    }

    draw_scrollbar(t, 376, by + 2, bh - 4, total_lines, vis_lines, st->detail_scroll);

    if (st->status_msg[0]) {
        int mw = font_measure_utf8(st->status_msg) + 12;
        int mx = (LCD_WIDTH_PX - mw) / 2;
        fb_rounded_rect(mx, 174, mw, 17, t->header_bg, t->accent);
        font_draw_text(mx + 6, 177, mx + mw - 4, st->status_msg, t->header_fg);
    }

    const char *fkeys[6] = {
        "<上词",
        "下词>",
        starred ? "取消★" : "收藏★",
        "随机",
        st->dark_mode ? "浅色" : "深色",
        "返回"
    };
    draw_fkey_bar(t, fkeys, -1);
}

static void draw_az_jump_view(const AppState *st, const Theme *t) {
    draw_header(st, t, "字母跳转");

    fb_rounded_rect(12, 30, 360, 158, t->card, t->card_border);
    font_draw_text(24, 38, 360, "选择首字母快速跳转 (方向键 + EXE):", t->text_muted);

    /* 7 columns x 4 rows grid for A..Z */
    const int cols = 7;
    const int cw = 46, ch = 28;
    const int gx = 28, gy = 58;

    for (int i = 0; i < 26; i++) {
        int col = i % cols;
        int row = i / cols;
        int x = gx + col * (cw + 2);
        int y = gy + row * (ch + 3);
        int is_sel = (i == st->az_sel);
        fb_rounded_rect(x, y, cw, ch,
                        is_sel ? t->accent : t->bg,
                        is_sel ? t->accent : t->card_border);
        char ltr[2] = { (char)('A' + i), '\0' };
        font_draw_ascii_scaled(x + 17, y + 3, x + cw - 2, ltr,
                               is_sel ? RGB565(255, 255, 255) : t->text, 2);
    }

    const char *fkeys[6] = { "跳转", "", "", "", st->dark_mode ? "浅色" : "深色", "返回" };
    draw_fkey_bar(t, fkeys, 0);
}

static void draw_word_list_view(const AppState *st, const Theme *t,
                                const char *title,
                                const char (*items)[DICT_MAX_WORD],
                                int count, int sel, int scroll,
                                const char *empty_hint) {
    draw_header(st, t, title);

    const int ly = 28;
    const int row_h = 17;
    const int vis = 9;
    const int lh = vis * row_h + 6;
    fb_rounded_rect(6, ly, 366, lh, t->card, t->card_border);

    if (count == 0) {
        int tw = font_measure_utf8(empty_hint);
        font_draw_text((366 - tw) / 2, ly + 72, 360, empty_hint, t->text_muted);
    } else {
        for (int r = 0; r < vis; r++) {
            int idx = scroll + r;
            if (idx >= count) break;
            int ry = ly + 3 + r * row_h;
            int is_sel = (idx == sel);
            if (is_sel) {
                fb_fill_rect(7, ry, 364, row_h, t->sel_bg);
                fb_fill_rect(7, ry, 3, row_h, t->accent);
            } else if (r > 0) {
                fb_hline(12, ry, 354, t->divider);
            }
            font_draw_text(14, ry + 3, 150, items[idx], is_sel ? t->sel_fg : t->text);

            uint32_t d_idx = 0;
            if (dict_find_exact(items[idx], &d_idx)) {
                char wbuf[DICT_MAX_WORD], zbuf[72];
                dict_get_preview(d_idx, wbuf, sizeof(wbuf), zbuf, sizeof(zbuf));
                font_draw_text(156, ry + 3, 364, zbuf, is_sel ? t->sel_sub : t->text_muted);
            }
        }
        draw_scrollbar(t, 376, ly + 2, lh - 4, count, vis, scroll);
    }

    const char *fkeys[6] = {
        "查看",
        (st->view == VIEW_BOOKMARKS) ? "删除" : "清空",
        "",
        "",
        st->dark_mode ? "浅色" : "深色",
        "返回"
    };
    draw_fkey_bar(t, fkeys, -1);
}

static void draw_quiz_view(const AppState *st, const Theme *t) {
    draw_header(st, t, st->quiz_starred_only ? "收藏测试" : "随机测试");

    const DictEntry *e = &st->quiz_entry;
    int starred = ui_is_bookmarked(st, e->word);

    fb_rounded_rect(10, 28, 364, 162, t->card, t->card_border);

    if (!e->word[0]) {
        const char *msg = "暂无收藏单词，按 F4 切换到全部词库";
        int tw = font_measure_utf8(msg);
        font_draw_text((LCD_WIDTH_PX - tw) / 2, 100, 368, msg, t->text_muted);
    } else {
        /* Centered large word */
        int ww = (int)strlen(e->word) * 12;
        int wx = (LCD_WIDTH_PX - ww) / 2;
        if (wx < 18) wx = 18;
        font_draw_ascii_scaled(wx, 42, 364, e->word, t->accent, 2);

        if (e->phon[0]) {
            char pbuf[DICT_MAX_PHON + 4];
            sprintf(pbuf, "/%s/", e->phon);
            int pw = font_measure_utf8(pbuf);
            int px = (LCD_WIDTH_PX - pw) / 2;
            if (px < 18) px = 18;
            font_draw_text(px, 72, 364, pbuf, t->phon_col);
        }

        fb_hline(26, 92, 332, t->divider);

        if (st->quiz_revealed) {
            font_draw_wrapped(24, 100, 336, 16,
                              e->zh[0] ? e->zh : e->en,
                              t->text, 0, 5, 1, t->pos_col);
        } else {
            const char *hint = "按 EXE / F1 显示释义";
            int hw = font_measure_utf8(hint);
            font_draw_text((LCD_WIDTH_PX - hw) / 2, 128, 364, hint, t->text_muted);
        }

        font_draw_text(350, 36, 368, starred ? "★" : "☆", starred ? t->star_col : t->text_muted);
    }

    const char *fkeys[6] = {
        st->quiz_revealed ? "隐藏" : "显示",
        "下个",
        starred ? "取消★" : "收藏★",
        st->quiz_starred_only ? "全部" : "仅★",
        st->dark_mode ? "浅色" : "深色",
        "返回"
    };
    draw_fkey_bar(t, fkeys, 0);
}

void ui_render(const AppState *st) {
    uint16_t *vram = (uint16_t *)GetVRAMAddress();
    fb_set_vram(vram);
    const Theme *t = get_theme(st);

    fb_fill_rect(0, 0, LCD_WIDTH_PX, LCD_HEIGHT_PX, t->bg);

    switch (st->view) {
        case VIEW_SEARCH:
            draw_search_view(st, t);
            break;
        case VIEW_DETAIL:
            draw_detail_view(st, t);
            break;
        case VIEW_AZ_JUMP:
            draw_az_jump_view(st, t);
            break;
        case VIEW_BOOKMARKS:
            draw_word_list_view(st, t, "我的收藏", st->bookmarks, st->bm_count,
                                st->bm_sel, st->bm_scroll, "暂无收藏，详情页按 F3 收藏");
            break;
        case VIEW_HISTORY:
            draw_word_list_view(st, t, "历史记录", st->history, st->hist_count,
                                st->hist_sel, st->hist_scroll, "暂无查询记录");
            break;
        case VIEW_QUIZ:
            draw_quiz_view(st, t);
            break;
    }

    Bdisp_PutDisp_DD();
}
