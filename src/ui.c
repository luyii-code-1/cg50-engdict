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
    uint16_t py_badge_bg;
} Theme;

static const Theme THEME_LIGHT = {
    .bg            = RGB565(241, 244, 249),
    .card          = RGB565(255, 255, 255),
    .card_border   = RGB565(214, 222, 234),
    .header_bg     = RGB565(22, 66, 148),
    .header_accent = RGB565(56, 128, 236),
    .header_fg     = RGB565(255, 255, 255),
    .badge_bg      = RGB565(42, 96, 192),
    .badge_fg      = RGB565(228, 240, 255),
    .text          = RGB565(24, 32, 48),
    .text_muted    = RGB565(100, 116, 139),
    .accent        = RGB565(26, 86, 200),
    .accent_soft   = RGB565(228, 238, 255),
    .sel_bg        = RGB565(226, 238, 255),
    .sel_fg        = RGB565(16, 52, 124),
    .sel_sub       = RGB565(62, 84, 122),
    .divider       = RGB565(230, 235, 242),
    .fkey_bg       = RGB565(233, 238, 246),
    .fkey_hi_bg    = RGB565(26, 86, 200),
    .fkey_fg       = RGB565(30, 44, 72),
    .fkey_border   = RGB565(198, 208, 224),
    .pos_col       = RGB565(204, 72, 28),
    .star_col      = RGB565(238, 168, 18),
    .phon_col      = RGB565(24, 124, 96),
    .tag_bg        = RGB565(232, 240, 254),
    .tag_fg        = RGB565(30, 78, 168),
    .input_bg      = RGB565(255, 255, 255),
    .py_badge_bg   = RGB565(16, 132, 108),
};

static const Theme THEME_DARK = {
    .bg            = RGB565(14, 20, 34),
    .card          = RGB565(24, 34, 52),
    .card_border   = RGB565(48, 64, 92),
    .header_bg     = RGB565(10, 16, 28),
    .header_accent = RGB565(78, 152, 248),
    .header_fg     = RGB565(240, 246, 255),
    .badge_bg      = RGB565(34, 58, 100),
    .badge_fg      = RGB565(164, 212, 255),
    .text          = RGB565(228, 236, 248),
    .text_muted    = RGB565(144, 160, 186),
    .accent        = RGB565(96, 172, 255),
    .accent_soft   = RGB565(32, 54, 92),
    .sel_bg        = RGB565(36, 62, 108),
    .sel_fg        = RGB565(255, 255, 255),
    .sel_sub       = RGB565(184, 210, 242),
    .divider       = RGB565(38, 52, 76),
    .fkey_bg       = RGB565(20, 28, 44),
    .fkey_hi_bg    = RGB565(48, 118, 224),
    .fkey_fg       = RGB565(214, 226, 244),
    .fkey_border   = RGB565(56, 74, 104),
    .pos_col       = RGB565(255, 168, 96),
    .star_col      = RGB565(252, 208, 64),
    .phon_col      = RGB565(104, 218, 176),
    .tag_bg        = RGB565(38, 58, 92),
    .tag_fg        = RGB565(160, 208, 255),
    .input_bg      = RGB565(20, 28, 46),
    .py_badge_bg   = RGB565(22, 128, 102),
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
    fb_fill_rect(0, 0, LCD_WIDTH_PX, 23, t->header_bg);
    fb_hline(0, 23, LCD_WIDTH_PX, t->header_accent);

    int x = font_draw_text(9, 4, 140, "EngDict", t->header_fg);
    if (subtitle && subtitle[0]) {
        font_draw_text(x + 8, 4, 226, subtitle, t->badge_fg);
    }

    /* Right dictionary badge */
    char badge[24];
    sprintf(badge, "%s %lu", dict_using_ext() ? "EXT" : "CORE", (unsigned long)dict_count());
    int bw = font_measure_utf8(badge) + 12;
    int bx = LCD_WIDTH_PX - bw - 6;
    fb_pill(bx, 3, bw, 17, t->badge_bg, t->badge_bg, t->header_bg);
    font_draw_text(bx + 6, 4, bx + bw - 3, badge, t->badge_fg);

    /* Mode pill in search view */
    if (st->view == VIEW_SEARCH) {
        const char *mtxt = (st->search_mode == SEARCH_PY) ? "拼音" : "英汉";
        int mw = font_measure_utf8(mtxt) + 10;
        int mx = bx - mw - 5;
        uint16_t mbg = (st->search_mode == SEARCH_PY) ? t->py_badge_bg : t->header_accent;
        fb_pill(mx, 3, mw, 17, mbg, mbg, t->header_bg);
        font_draw_text(mx + 5, 4, mx + mw - 2, mtxt, RGB565(255, 255, 255));
    }
}

static void draw_fkey_bar(const Theme *t, const char *labels[6], int hi_idx) {
    const int y = 195;
    const int h = 21;
    fb_fill_rect(0, y, LCD_WIDTH_PX, h, t->fkey_bg);
    fb_hline(0, y, LCD_WIDTH_PX, t->fkey_border);

    for (int i = 0; i < 6; i++) {
        int x = i * 64;
        int w = 64;
        int is_hi = (i == hi_idx);
        const char *lbl = labels[i] ? labels[i] : "";
        if (lbl[0]) {
            uint16_t bg = is_hi ? t->fkey_hi_bg : t->card;
            uint16_t bd = is_hi ? t->fkey_hi_bg : t->fkey_border;
            fb_pill(x + 2, y + 2, w - 4, h - 4, bg, bd, t->fkey_bg);
            int tw = font_measure_utf8(lbl);
            int tx = x + (w - tw) / 2;
            font_draw_text(tx, y + 3, x + w - 4, lbl, is_hi ? RGB565(255, 255, 255) : t->fkey_fg);
        }
    }
}

static void draw_scrollbar(const Theme *t, int x, int y, int h, int total, int visible, int pos) {
    if (total <= visible || h <= 10) return;
    fb_fill_rect(x, y, 4, h, t->divider);
    int thumb_h = (h * visible) / total;
    if (thumb_h < 12) thumb_h = 12;
    int max_pos = total - visible;
    int thumb_y = y + ((h - thumb_h) * pos) / (max_pos > 0 ? max_pos : 1);
    if (thumb_y + thumb_h > y + h) thumb_y = y + h - thumb_h;
    fb_fill_rect(x, thumb_y, 4, thumb_h, t->accent);
}

static void draw_search_view(const AppState *st, const Theme *t) {
    int is_py = (st->search_mode == SEARCH_PY);
    draw_header(st, t, is_py ? "拼音查词" : "英汉词典");

    /* Rounded search bar with magnifying glass icon */
    const int ix = 6, iy = 28, iw = 372, ih = 24;
    fb_card(ix, iy, iw, ih, t->input_bg, is_py ? t->py_badge_bg : t->accent, t->bg);
    fb_draw_search_icon(ix + 8, iy + 6, is_py ? t->py_badge_bg : t->accent);

    int tx = ix + 24;
    if (st->query_len > 0) {
        int endx = font_draw_text(tx, iy + 5, ix + iw - 78, st->query, t->text);
        fb_fill_rect(endx + 2, iy + 5, 2, 14, is_py ? t->py_badge_bg : t->accent);
    } else {
        const char *ph = is_py ? "输入拼音 (如 pingguo)" : "输入单词 (直接按键)";
        font_draw_text(tx + 2, iy + 5, ix + iw - 78, ph, t->text_muted);
        fb_fill_rect(tx, iy + 5, 2, 14, is_py ? t->py_badge_bg : t->accent);
    }

    uint32_t total = is_py ? dict_py_count() : dict_count();
    char pos_str[24];
    sprintf(pos_str, "%lu/%lu", (unsigned long)(total ? st->sel_idx + 1 : 0), (unsigned long)total);
    int pw = font_measure_utf8(pos_str);
    font_draw_text(ix + iw - pw - 8, iy + 5, ix + iw - 3, pos_str, t->text_muted);

    /* Spacious 7-row candidate list card (20px rows!) */
    const int ly = 56;
    const int row_h = 19;
    const int lh = LIST_ROWS * row_h + 4;
    fb_card(6, ly, 366, lh, t->card, t->card_border, t->bg);

    char wbuf[DICT_MAX_WORD];
    char zbuf[96];
    for (int r = 0; r < LIST_ROWS; r++) {
        uint32_t idx = st->scroll_top + (uint32_t)r;
        int ry = ly + 2 + r * row_h;
        if (idx >= total) break;

        int is_sel = (idx == st->sel_idx);
        if (is_sel) {
            fb_fill_rect(7, ry, 364, row_h, t->sel_bg);
            fb_fill_rect(7, ry + 1, 3, row_h - 2, is_py ? t->py_badge_bg : t->accent);
        } else if (r > 0) {
            fb_hline(14, ry, 350, t->divider);
        }

        if (is_py) {
            PinyinHit hit;
            if (dict_py_get(idx, &hit)) {
                dict_get_word(hit.word_idx, wbuf, sizeof(wbuf));
                int starred = ui_is_bookmarked(st, wbuf);
                int cx = 14;
                if (starred) {
                    fb_draw_star(cx + 5, ry + 9, t->star_col, 1, is_sel ? t->sel_bg : t->card);
                    cx += 14;
                }
                int ex = font_draw_text(cx, ry + 2, 128, hit.zh_term, is_sel ? t->sel_fg : t->text);
                (void)ex;
                font_draw_text(134, ry + 2, 232, hit.pinyin, t->py_badge_bg);
                font_draw_text(238, ry + 2, 364, wbuf, is_sel ? t->sel_fg : t->accent);
            }
        } else {
            dict_get_preview(idx, wbuf, sizeof(wbuf), zbuf, sizeof(zbuf));
            int starred = ui_is_bookmarked(st, wbuf);
            int cx = 14;
            if (starred) {
                fb_draw_star(cx + 5, ry + 9, t->star_col, 1, is_sel ? t->sel_bg : t->card);
                cx += 14;
            }
            font_draw_text(cx, ry + 2, 148, wbuf, is_sel ? t->sel_fg : t->text);
            font_draw_text(154, ry + 2, 364, zbuf, is_sel ? t->sel_sub : t->text_muted);
        }
    }

    draw_scrollbar(t, 376, ly + 3, lh - 6, (int)total, LIST_ROWS, (int)st->scroll_top);

    const char *fkeys[6] = {
        is_py ? "切英" : "切拼",
        "A-Z",
        "收藏",
        "历史",
        st->dark_mode ? "浅色" : "深色",
        "测试"
    };
    draw_fkey_bar(t, fkeys, 0);
}

static void draw_detail_view(const AppState *st, const Theme *t) {
    const DictEntry *e = &st->cur_entry;
    int starred = ui_is_bookmarked(st, e->word);
    draw_header(st, t, "单词详情");

    /* Top headword card (true 22px bold AA font!) */
    fb_card(6, 27, 372, 48, t->card, t->card_border, t->bg);

    int w_end = font_draw_head(14, 30, 300, e->word, t->accent);

    if (e->tag[0]) {
        int tw = font_measure_utf8(e->tag) + 12;
        int tx = 370 - tw;
        if (tx > w_end + 6) {
            fb_pill(tx, 32, tw, 17, t->tag_bg, t->card_border, t->card);
            font_draw_text(tx + 6, 33, tx + tw - 2, e->tag, t->tag_fg);
        }
    }

    fb_draw_star(361, 61, starred ? t->star_col : t->text_muted, starred, t->card);

    if (e->phon[0]) {
        char pbuf[DICT_MAX_PHON + 4];
        sprintf(pbuf, "/%s/", e->phon);
        font_draw_text(14, 55, 344, pbuf, t->phon_col);
    } else {
        font_draw_text(14, 55, 344, "(无音标)", t->text_muted);
    }

    /* Scrollable definition card (14px AA font, spacious 17px line height!) */
    const int by = 79, bh = 112;
    fb_card(6, by, 366, bh, t->card, t->card_border, t->bg);

    const int text_x = 14;
    const int text_y = by + 6;
    const int max_w = 348;
    const int line_h = 17;
    const int vis_lines = (bh - 10) / line_h; /* 6 crisp spacious lines */

    int total_zh = 0;
    if (e->zh[0]) {
        total_zh = font_draw_wrapped(text_x, text_y, max_w, line_h,
                                     e->zh, t->text,
                                     st->detail_scroll, vis_lines,
                                     1, t->pos_col);
    }

    int total_lines = total_zh;
    if (e->en[0]) {
        int sep_line = total_zh;
        if (sep_line >= st->detail_scroll && sep_line < st->detail_scroll + vis_lines) {
            int sy = text_y + (sep_line - st->detail_scroll) * line_h + 8;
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
            fb_set_vram(0);
            total_en = font_draw_wrapped(text_x, text_y, max_w, line_h,
                                         e->en, t->text_muted,
                                         0, 0, 0, t->pos_col);
            fb_set_vram((uint16_t *)GetVRAMAddress());
        }
        total_lines = total_zh + 1 + total_en;
    }

    draw_scrollbar(t, 376, by + 3, bh - 6, total_lines, vis_lines, st->detail_scroll);

    if (st->status_msg[0]) {
        int mw = font_measure_utf8(st->status_msg) + 16;
        int mx = (LCD_WIDTH_PX - mw) / 2;
        fb_pill(mx, 170, mw, 19, t->header_bg, t->accent, t->card);
        font_draw_text(mx + 8, 172, mx + mw - 4, st->status_msg, t->header_fg);
    }

    const char *fkeys[6] = {
        "上词",
        "下词",
        starred ? "取消" : "收藏",
        "随机",
        st->dark_mode ? "浅色" : "深色",
        "返回"
    };
    draw_fkey_bar(t, fkeys, -1);
}

static void draw_az_jump_view(const AppState *st, const Theme *t) {
    draw_header(st, t, "字母跳转");
    fb_card(10, 29, 364, 160, t->card, t->card_border, t->bg);
    font_draw_text(22, 36, 360, "选择首字母跳转 (方向键 + EXE):", t->text_muted);

    const int cols = 7;
    const int cw = 46, ch = 29;
    const int gx = 24, gy = 56;
    for (int i = 0; i < 26; i++) {
        int col = i % cols;
        int row = i / cols;
        int x = gx + col * (cw + 2);
        int y = gy + row * (ch + 3);
        int is_sel = (i == st->az_sel);
        fb_card(x, y, cw, ch,
                is_sel ? t->accent : t->bg,
                is_sel ? t->accent : t->card_border,
                t->card);
        char ltr[2] = { (char)('A' + i), '\0' };
        int lw = font_measure_head(ltr);
        font_draw_head(x + (cw - lw) / 2, y + 3, x + cw - 2, ltr,
                       is_sel ? RGB565(255, 255, 255) : t->text);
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

    const int ly = 29;
    const int row_h = 21;
    const int vis = 7;
    const int lh = vis * row_h + 6;
    fb_card(6, ly, 366, lh, t->card, t->card_border, t->bg);

    if (count == 0) {
        int tw = font_measure_utf8(empty_hint);
        font_draw_text((366 - tw) / 2, ly + 66, 360, empty_hint, t->text_muted);
    } else {
        for (int r = 0; r < vis; r++) {
            int idx = scroll + r;
            if (idx >= count) break;
            int ry = ly + 3 + r * row_h;
            int is_sel = (idx == sel);
            if (is_sel) {
                fb_fill_rect(7, ry, 364, row_h, t->sel_bg);
                fb_fill_rect(7, ry + 1, 3, row_h - 2, t->accent);
            } else if (r > 0) {
                fb_hline(14, ry, 350, t->divider);
            }
            font_draw_text(14, ry + 3, 148, items[idx], is_sel ? t->sel_fg : t->text);
            uint32_t d_idx = 0;
            if (dict_find_exact(items[idx], &d_idx)) {
                char wbuf[DICT_MAX_WORD], zbuf[80];
                dict_get_preview(d_idx, wbuf, sizeof(wbuf), zbuf, sizeof(zbuf));
                font_draw_text(154, ry + 3, 364, zbuf, is_sel ? t->sel_sub : t->text_muted);
            }
        }
        draw_scrollbar(t, 376, ly + 3, lh - 6, count, vis, scroll);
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

    fb_card(10, 29, 364, 160, t->card, t->card_border, t->bg);

    if (!e->word[0]) {
        const char *msg = "暂无收藏单词，按 F4 切换到全部词库";
        int tw = font_measure_utf8(msg);
        font_draw_text((LCD_WIDTH_PX - tw) / 2, 100, 368, msg, t->text_muted);
    } else {
        int ww = font_measure_head(e->word);
        int wx = (LCD_WIDTH_PX - ww) / 2;
        if (wx < 18) wx = 18;
        font_draw_head(wx, 42, 356, e->word, t->accent);

        if (e->phon[0]) {
            char pbuf[DICT_MAX_PHON + 4];
            sprintf(pbuf, "/%s/", e->phon);
            int pw = font_measure_utf8(pbuf);
            int px = (LCD_WIDTH_PX - pw) / 2;
            if (px < 18) px = 18;
            font_draw_text(px, 70, 364, pbuf, t->phon_col);
        }

        fb_draw_star(357, 44, starred ? t->star_col : t->text_muted, starred, t->card);
        fb_hline(26, 92, 332, t->divider);

        if (st->quiz_revealed) {
            font_draw_wrapped(24, 100, 336, 18,
                              e->zh[0] ? e->zh : e->en,
                              t->text, 0, 4, 1, t->pos_col);
        } else {
            const char *hint = "按 EXE / F1 显示释义";
            int hw = font_measure_utf8(hint);
            font_draw_text((LCD_WIDTH_PX - hw) / 2, 128, 364, hint, t->text_muted);
        }
    }

    const char *fkeys[6] = {
        st->quiz_revealed ? "隐藏" : "显示",
        "下个",
        starred ? "取消" : "收藏",
        st->quiz_starred_only ? "全部" : "仅收藏",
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
        case VIEW_QUIZ:      draw_quiz_view(st, t); break;
    }

    Bdisp_PutDisp_DD();
}
