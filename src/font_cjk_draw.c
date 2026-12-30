#include "font_cjk.h"
#include "dict_data.h"
#include "lz4lite.h"
#include <fxcg/display.h>
#include <string.h>

extern const BlockDesc g_font_extra_blocks[];

static uint16_t *g_vram = 0;
static ExtGlyphFn g_ext_glyph_cb = 0;

/* Built-in compressed glyph block cache + 64-slot hot-glyph cache */
static int      g_core_gblk_loaded = -1;
static uint8_t  g_core_gblk_dec[GLYPH_BLOCK_SIZE * FONT_CJK_BYTES];

#define HOT_CACHE_SLOTS 64
typedef struct {
    uint16_t cp;
    uint8_t  valid;
    uint8_t  pad;
    uint8_t  bmp[FONT_CJK_BYTES];
} HotGlyphSlot;

static HotGlyphSlot g_hot_cache[HOT_CACHE_SLOTS];

void fb_set_vram(uint16_t *vram) {
    g_vram = vram;
}

void font_set_ext_glyph_cb(ExtGlyphFn cb) {
    g_ext_glyph_cb = cb;
}

void font_clear_cache(void) {
    memset(g_hot_cache, 0, sizeof(g_hot_cache));
    g_core_gblk_loaded = -1;
}

/* Fast integer RGB565 4-level anti-alias blend (alpha: 0..3) */
static inline uint16_t blend_rgb565(uint16_t bg, uint16_t fg, int alpha) {
    if (alpha >= 3) return fg;
    if (alpha <= 0) return bg;

    int br = (bg >> 11) & 0x1F;
    int bg_ = (bg >> 5) & 0x3F;
    int bb = bg & 0x1F;

    int fr = (fg >> 11) & 0x1F;
    int fg_ = (fg >> 5) & 0x3F;
    int fb = fg & 0x1F;

    int rr, rg, rb;
    if (alpha == 1) {
        rr = ((fr + br + br) * 86) >> 8;
        rg = ((fg_ + bg_ + bg_) * 86) >> 8;
        rb = ((fb + bb + bb) * 86) >> 8;
    } else {
        rr = ((fr + fr + br) * 86) >> 8;
        rg = ((fg_ + fg_ + bg_) * 86) >> 8;
        rb = ((fb + fb + bb) * 86) >> 8;
    }
    return (uint16_t)((rr << 11) | (rg << 5) | rb);
}

static inline void build_aa_lut(uint16_t fg, uint16_t bg, uint16_t lut[4]) {
    lut[0] = bg;
    lut[1] = blend_rgb565(bg, fg, 1);
    lut[2] = blend_rgb565(bg, fg, 2);
    lut[3] = fg;
}

static inline void put_px(int x, int y, uint16_t c) {
    if ((unsigned)x < LCD_WIDTH_PX && (unsigned)y < LCD_HEIGHT_PX) {
        g_vram[y * LCD_WIDTH_PX + x] = c;
    }
}

static inline void blend_px(int x, int y, uint16_t fg, int alpha) {
    if (alpha <= 0) return;
    if ((unsigned)x < LCD_WIDTH_PX && (unsigned)y < LCD_HEIGHT_PX) {
        uint16_t *p = &g_vram[y * LCD_WIDTH_PX + x];
        *p = (alpha >= 3) ? fg : blend_rgb565(*p, fg, alpha);
    }
}

void fb_fill_rect(int x, int y, int w, int h, uint16_t color) {
    if (w <= 0 || h <= 0 || !g_vram) return;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w;
    int y1 = y + h;
    if (x1 > LCD_WIDTH_PX) x1 = LCD_WIDTH_PX;
    if (y1 > LCD_HEIGHT_PX) y1 = LCD_HEIGHT_PX;
    for (int py = y0; py < y1; py++) {
        uint16_t *row = g_vram + py * LCD_WIDTH_PX;
        for (int px = x0; px < x1; px++) {
            row[px] = color;
        }
    }
}

void fb_hline(int x, int y, int w, uint16_t color) {
    fb_fill_rect(x, y, w, 1, color);
}

void fb_vline(int x, int y, int h, uint16_t color) {
    fb_fill_rect(x, y, 1, h, color);
}

void fb_draw_rect(int x, int y, int w, int h, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    fb_hline(x, y, w, color);
    fb_hline(x, y + h - 1, w, color);
    fb_vline(x, y, h, color);
    fb_vline(x + w - 1, y, h, color);
}

void fb_card(int x, int y, int w, int h, uint16_t fill, uint16_t border, uint16_t outer_bg) {
    if (!g_vram || w < 8 || h < 8) {
        fb_fill_rect(x, y, w, h, fill);
        return;
    }
    fb_fill_rect(x + 1, y + 1, w - 2, h - 2, fill);
    fb_hline(x + 3, y, w - 6, border);
    fb_hline(x + 3, y + h - 1, w - 6, border);
    fb_vline(x, y + 3, h - 6, border);
    fb_vline(x + w - 1, y + 3, h - 6, border);

    uint16_t aa_out = blend_rgb565(outer_bg, border, 1);
    uint16_t aa_mid = blend_rgb565(outer_bg, border, 2);
    uint16_t aa_in  = blend_rgb565(fill, border, 1);

    put_px(x, y, outer_bg); put_px(x + 1, y, aa_out); put_px(x + 2, y, aa_mid);
    put_px(x, y + 1, aa_out); put_px(x + 1, y + 1, border); put_px(x + 2, y + 1, aa_in);
    put_px(x, y + 2, aa_mid); put_px(x + 1, y + 2, aa_in);
    int rx = x + w - 1;
    put_px(rx, y, outer_bg); put_px(rx - 1, y, aa_out); put_px(rx - 2, y, aa_mid);
    put_px(rx, y + 1, aa_out); put_px(rx - 1, y + 1, border); put_px(rx - 2, y + 1, aa_in);
    put_px(rx, y + 2, aa_mid); put_px(rx - 1, y + 2, aa_in);
    int by = y + h - 1;
    put_px(x, by, outer_bg); put_px(x + 1, by, aa_out); put_px(x + 2, by, aa_mid);
    put_px(x, by - 1, aa_out); put_px(x + 1, by - 1, border); put_px(x + 2, by - 1, aa_in);
    put_px(x, by - 2, aa_mid); put_px(x + 1, by - 2, aa_in);
    put_px(rx, by, outer_bg); put_px(rx - 1, by, aa_out); put_px(rx - 2, by, aa_mid);
    put_px(rx, by - 1, aa_out); put_px(rx - 1, by - 1, border); put_px(rx - 2, by - 1, aa_in);
    put_px(rx, by - 2, aa_mid); put_px(rx - 1, by - 2, aa_in);
}

void fb_pill(int x, int y, int w, int h, uint16_t fill, uint16_t border, uint16_t outer_bg) {
    fb_card(x, y, w, h, fill, border, outer_bg);
}

/* 11x11 8x-supersampled 2-bit AA symmetric 5-pointed stars */
static const uint8_t STAR_FILL[11][3] = {
    {0x00, 0x10, 0x00}, {0x00, 0x30, 0x00}, {0x00, 0x78, 0x00}, {0x00, 0xFC, 0x00},
    {0x7F, 0xFF, 0xF4}, {0x1F, 0xFF, 0xD0}, {0x03, 0xFF, 0x00}, {0x03, 0xFF, 0x00},
    {0x07, 0xDF, 0x40}, {0x0A, 0x02, 0x80}, {0x00, 0x00, 0x00},
};
static const uint8_t STAR_OUT[11][3] = {
    {0x00, 0x20, 0x00}, {0x00, 0xB8, 0x00}, {0x00, 0xFC, 0x00}, {0x6A, 0xDE, 0xA4},
    {0xFF, 0x8B, 0xFC}, {0x2D, 0x01, 0xE0}, {0x0B, 0x03, 0x80}, {0x0B, 0x27, 0x80},
    {0x0F, 0xFF, 0xC0}, {0x0F, 0x47, 0xC0}, {0x04, 0x00, 0x40},
};

void fb_draw_star(int cx, int cy, uint16_t color, int filled, uint16_t bg) {
    if (!g_vram) return;
    int x0 = cx - 5;
    int y0 = cy - 5;
    const uint8_t (*bmp)[3] = filled ? STAR_FILL : STAR_OUT;
    uint16_t lut[4];
    build_aa_lut(color, bg, lut);
    for (int ry = 0; ry < 11; ry++) {
        const uint8_t *row = bmp[ry];
        for (int rx = 0; rx < 11; rx++) {
            int q = (row[rx >> 2] >> (6 - ((rx & 3) << 1))) & 0x03;
            if (q) put_px(x0 + rx, y0 + ry, lut[q]);
        }
    }
}

void fb_draw_search_icon(int x, int y, uint16_t color) {
    if (!g_vram) return;
    blend_px(x + 2, y, color, 2); blend_px(x + 3, y, color, 3); blend_px(x + 4, y, color, 3); blend_px(x + 5, y, color, 2);
    blend_px(x + 1, y + 1, color, 3); blend_px(x + 6, y + 1, color, 3);
    blend_px(x, y + 2, color, 2); blend_px(x, y + 3, color, 3); blend_px(x, y + 4, color, 3); blend_px(x, y + 5, color, 2);
    blend_px(x + 7, y + 2, color, 2); blend_px(x + 7, y + 3, color, 3); blend_px(x + 7, y + 4, color, 3); blend_px(x + 7, y + 5, color, 2);
    blend_px(x + 1, y + 6, color, 3); blend_px(x + 6, y + 6, color, 3);
    blend_px(x + 2, y + 7, color, 2); blend_px(x + 3, y + 7, color, 3); blend_px(x + 4, y + 7, color, 3); blend_px(x + 5, y + 7, color, 2);
    put_px(x + 7, y + 7, color); put_px(x + 8, y + 7, color);
    put_px(x + 7, y + 8, color); put_px(x + 8, y + 8, color); put_px(x + 9, y + 8, color);
    put_px(x + 8, y + 9, color); put_px(x + 9, y + 9, color); put_px(x + 10, y + 9, color);
    put_px(x + 9, y + 10, color); put_px(x + 10, y + 10, color);
}

uint32_t utf8_next(const char **p) {
    const unsigned char *s = (const unsigned char *)(*p);
    if (!s || *s == 0) return 0;
    unsigned char c0 = *s++;
    if (c0 < 0x80) {
        *p = (const char *)s;
        return c0;
    }
    if ((c0 & 0xE0) == 0xC0) {
        unsigned char c1 = s[0];
        if ((c1 & 0xC0) == 0x80) {
            *p = (const char *)(s + 1);
            return ((uint32_t)(c0 & 0x1F) << 6) | (uint32_t)(c1 & 0x3F);
        }
        *p = (const char *)s;
        return '?';
    }
    if ((c0 & 0xF0) == 0xE0) {
        unsigned char c1 = s[0];
        unsigned char c2 = s[1];
        if ((c1 & 0xC0) == 0x80 && (c2 & 0xC0) == 0x80) {
            *p = (const char *)(s + 2);
            return ((uint32_t)(c0 & 0x0F) << 12) |
                   ((uint32_t)(c1 & 0x3F) << 6) |
                   (uint32_t)(c2 & 0x3F);
        }
        *p = (const char *)s;
        return '?';
    }
    if ((c0 & 0xF8) == 0xF0 && s[0] && s[1] && s[2]) {
        *p = (const char *)(s + 3);
        return '?';
    }
    *p = (const char *)s;
    return '?';
}

static int is_fullwidth_cp(uint32_t cp) {
    if ((cp >= 0x2E80 && cp <= 0x9FFF) ||
        (cp >= 0xF900 && cp <= 0xFAFF) ||
        (cp >= 0x3000 && cp <= 0x303F) ||
        (cp >= 0xFF00 && cp <= 0xFFEF) ||
        cp == 0x2014 || cp == 0x2018 || cp == 0x2019 ||
        cp == 0x201C || cp == 0x201D || cp == 0x2026 ||
        cp == 0x2605 || cp == 0x2606) {
        return 1;
    }
    return 0;
}

int font_char_width(uint32_t cp) {
    if (cp == 0) return 0;
    if (cp < 0x80) {
        if (cp < 0x20 || cp > 0x7E) cp = '?';
        return (int)g_font_body_meta[cp - 0x20].width;
    }
    if (is_fullwidth_cp(cp)) return FONT_CJK_SZ;
    return 8;
}

int font_measure_utf8(const char *s) {
    int w = 0;
    const char *p = s;
    while (*p && *p != '\n') {
        uint32_t cp = utf8_next(&p);
        w += font_char_width(cp);
    }
    return w;
}

int font_measure_head(const char *s) {
    int w = 0;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c < 0x20 || c > 0x7E) c = '?';
        w += (int)g_font_head_meta[c - 0x20].width;
    }
    return w;
}

static int find_core_glyph(uint16_t cp, uint8_t out_bmp[FONT_CJK_BYTES]) {
    int lo = 0;
    int hi = (int)g_font_extra_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        uint16_t v = g_font_extra_cps[mid];
        if (v == cp) {
            int blk = mid / GLYPH_BLOCK_SIZE;
            int idx_in_blk = mid % GLYPH_BLOCK_SIZE;
            if (blk != g_core_gblk_loaded) {
                const BlockDesc *bd = &g_font_extra_blocks[blk];
                const uint8_t *src = g_font_extra_blob + bd->off;
                if (bd->comp_len == 0) {
                    memcpy(g_core_gblk_dec, src, bd->raw_len);
                } else {
                    if (lz4lite_decompress(src, (int)bd->comp_len, g_core_gblk_dec, (int)sizeof(g_core_gblk_dec)) < 0) {
                        return 0;
                    }
                }
                g_core_gblk_loaded = blk;
            }
            memcpy(out_bmp, g_core_gblk_dec + idx_in_blk * FONT_CJK_BYTES, FONT_CJK_BYTES);
            return 1;
        }
        if (v < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

static void draw_prop_glyph(int x, int y, const PropGlyphMeta *m, const uint8_t *data, int h,
                            uint16_t color, const uint16_t *lut) {
    if (m->stride == 0) return;
    const uint8_t *p = data + m->offset;
    int fast = (x >= 0 && y >= 0 && x + m->width <= LCD_WIDTH_PX && y + h <= LCD_HEIGHT_PX);

    if (lut && fast) {
        uint16_t *dst_row = g_vram + y * LCD_WIDTH_PX + x;
        for (int ry = 0; ry < h; ry++) {
            const uint8_t *row = p + ry * m->stride;
            for (int rx = 0; rx < m->width; rx++) {
                int q = (row[rx >> 2] >> (6 - ((rx & 3) << 1))) & 0x03;
                if (q) dst_row[rx] = lut[q];
            }
            dst_row += LCD_WIDTH_PX;
        }
    } else if (lut) {
        for (int ry = 0; ry < h; ry++) {
            const uint8_t *row = p + ry * m->stride;
            for (int rx = 0; rx < m->width; rx++) {
                int q = (row[rx >> 2] >> (6 - ((rx & 3) << 1))) & 0x03;
                if (q) put_px(x + rx, y + ry, lut[q]);
            }
        }
    } else {
        for (int ry = 0; ry < h; ry++) {
            const uint8_t *row = p + ry * m->stride;
            for (int rx = 0; rx < m->width; rx++) {
                int q = (row[rx >> 2] >> (6 - ((rx & 3) << 1))) & 0x03;
                if (q) blend_px(x + rx, y + ry, color, q);
            }
        }
    }
}

static void draw_cjk_14_aa(int x, int y, const uint8_t *bmp, int adv, uint16_t color, const uint16_t *lut) {
    int fast = (x >= 0 && y >= 0 && x + adv <= LCD_WIDTH_PX && y + FONT_CJK_SZ <= LCD_HEIGHT_PX);
    if (lut && fast) {
        uint16_t *dst_row = g_vram + y * LCD_WIDTH_PX + x;
        for (int ry = 0; ry < FONT_CJK_SZ; ry++) {
            const uint8_t *row = bmp + ry * 4;
            uint8_t b0 = row[0], b1 = row[1], b2 = row[2], b3 = row[3];
            if ((b0 | b1 | b2 | b3) != 0) {
                for (int rx = 0; rx < adv; rx++) {
                    int q = (row[rx >> 2] >> (6 - ((rx & 3) << 1))) & 0x03;
                    if (q) dst_row[rx] = lut[q];
                }
            }
            dst_row += LCD_WIDTH_PX;
        }
    } else if (lut) {
        for (int ry = 0; ry < FONT_CJK_SZ; ry++) {
            const uint8_t *row = bmp + ry * 4;
            for (int rx = 0; rx < adv; rx++) {
                int q = (row[rx >> 2] >> (6 - ((rx & 3) << 1))) & 0x03;
                if (q) put_px(x + rx, y + ry, lut[q]);
            }
        }
    } else {
        for (int ry = 0; ry < FONT_CJK_SZ; ry++) {
            const uint8_t *row = bmp + ry * 4;
            for (int rx = 0; rx < adv; rx++) {
                int q = (row[rx >> 2] >> (6 - ((rx & 3) << 1))) & 0x03;
                if (q) blend_px(x + rx, y + ry, color, q);
            }
        }
    }
}

static void draw_cp(int x, int y, uint32_t cp, int adv, uint16_t color, const uint16_t *lut) {
    if (cp < 0x80) {
        if (cp < 0x20 || cp > 0x7E) cp = '?';
        draw_prop_glyph(x, y, &g_font_body_meta[cp - 0x20], g_font_body_data, FONT_BODY_H, color, lut);
        return;
    }
    if (cp <= 0xFFFF) {
        uint16_t u16 = (uint16_t)cp;
        uint32_t slot = u16 & (HOT_CACHE_SLOTS - 1);
        if (g_hot_cache[slot].valid && g_hot_cache[slot].cp == u16) {
            draw_cjk_14_aa(x, y, g_hot_cache[slot].bmp, adv, color, lut);
            return;
        }
        uint8_t bmp[FONT_CJK_BYTES];
        /* FAST PATH: check memory-mapped core ROM glyphs FIRST (~95% hit rate, 0 flash I/O!) */
        int ok = find_core_glyph(u16, bmp);
        if (!ok && g_ext_glyph_cb) {
            ok = g_ext_glyph_cb(u16, bmp);
        }
        if (ok) {
            g_hot_cache[slot].cp = u16;
            g_hot_cache[slot].valid = 1;
            memcpy(g_hot_cache[slot].bmp, bmp, FONT_CJK_BYTES);
            draw_cjk_14_aa(x, y, bmp, adv, color, lut);
            return;
        }
    }
    fb_draw_rect(x + 1, y + 2, adv - 2, 10, color);
}

static int draw_text_impl(int x, int y, int max_x, const char *s, uint16_t color, const uint16_t *lut) {
    if (!g_vram || !s) return x;
    const char *p = s;
    int cx = x;
    while (*p && *p != '\n') {
        uint32_t cp = utf8_next(&p);
        int adv = font_char_width(cp);
        if (max_x > 0 && cx + adv > max_x) break;
        draw_cp(cx, y, cp, adv, color, lut);
        cx += adv;
    }
    return cx;
}

int font_draw_text(int x, int y, int max_x, const char *s, uint16_t color) {
    return draw_text_impl(x, y, max_x, s, color, 0);
}

int font_draw_text_bg(int x, int y, int max_x, const char *s, uint16_t color, uint16_t bg) {
    uint16_t lut[4];
    build_aa_lut(color, bg, lut);
    return draw_text_impl(x, y, max_x, s, color, lut);
}

static int draw_head_impl(int x, int y, int max_x, const char *s, uint16_t color, const uint16_t *lut) {
    if (!g_vram || !s) return x;
    int cx = x;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c < 0x20 || c > 0x7E) c = '?';
        const PropGlyphMeta *m = &g_font_head_meta[c - 0x20];
        if (max_x > 0 && cx + m->width > max_x) break;
        draw_prop_glyph(cx, y, m, g_font_head_data, FONT_HEAD_H, color, lut);
        cx += m->width;
    }
    return cx;
}

int font_draw_head(int x, int y, int max_x, const char *s, uint16_t color) {
    return draw_head_impl(x, y, max_x, s, color, 0);
}

int font_draw_head_bg(int x, int y, int max_x, const char *s, uint16_t color, uint16_t bg) {
    uint16_t lut[4];
    build_aa_lut(color, bg, lut);
    return draw_head_impl(x, y, max_x, s, color, lut);
}

static int is_pos_token(const char *s, int *out_len) {
    int i = 0;
    while (i < 8 && ((s[i] >= 'a' && s[i] <= 'z') || s[i] == '/')) i++;
    if (i > 0 && i <= 6 && s[i] == '.') {
        *out_len = i + 1;
        return 1;
    }
    return 0;
}

static int draw_wrapped_impl(int x, int y, int max_w, int line_h,
                             const char *text, uint16_t color,
                             const uint16_t *lut,
                             int skip_lines, int max_lines,
                             int color_pos_prefix, uint16_t pos_color,
                             const uint16_t *pos_lut) {
    if (!text || !*text || max_w <= 16) return 0;

    int line_idx = 0;
    const char *p = text;

    while (*p) {
        const char *line_start = p;
        int cur_w = 0;
        const char *last_space = 0;
        const char *last_space_after = 0;
        const char *line_end = p;

        int pos_len = 0;
        int has_pos = (color_pos_prefix && is_pos_token(line_start, &pos_len));

        while (*p && *p != '\n') {
            const char *cs = p;
            uint32_t cp = utf8_next(&p);
            int adv = font_char_width(cp);
            if (cur_w + adv > max_w && cs > line_start) {
                if (last_space && last_space > line_start && (cs - last_space) <= 20) {
                    line_end = last_space;
                    p = last_space_after;
                } else {
                    line_end = cs;
                    p = cs;
                }
                break;
            }
            cur_w += adv;
            line_end = p;
            if (cp == ' ') {
                last_space = cs;
                last_space_after = p;
            }
        }
        int hit_nl = (*p == '\n');
        if (hit_nl) p++;

        if (line_idx >= skip_lines && line_idx < skip_lines + max_lines && g_vram) {
            int dy = y + (line_idx - skip_lines) * line_h;
            int cx = x;
            const char *q = line_start;
            while (q < line_end) {
                int in_pos = (has_pos && (q - line_start) < pos_len);
                uint32_t cp = utf8_next(&q);
                int adv = font_char_width(cp);
                draw_cp(cx, dy, cp, adv, in_pos ? pos_color : color, in_pos ? pos_lut : lut);
                cx += adv;
            }
        }
        line_idx++;

        if (!hit_nl) {
            while (*p) {
                const char *sub_start = p;
                while (*sub_start == ' ') sub_start++;
                p = sub_start;
                if (*p == '\0') break;
                if (*p == '\n') { p++; break; }

                cur_w = 0;
                last_space = 0;
                last_space_after = 0;
                line_end = p;
                while (*p && *p != '\n') {
                    const char *cs = p;
                    uint32_t cp = utf8_next(&p);
                    int adv = font_char_width(cp);
                    if (cur_w + adv > max_w && cs > sub_start) {
                        if (last_space && last_space > sub_start && (cs - last_space) <= 20) {
                            line_end = last_space;
                            p = last_space_after;
                        } else {
                            line_end = cs;
                            p = cs;
                        }
                        break;
                    }
                    cur_w += adv;
                    line_end = p;
                    if (cp == ' ') {
                        last_space = cs;
                        last_space_after = p;
                    }
                }
                int sub_nl = (*p == '\n');
                if (sub_nl) p++;

                if (line_idx >= skip_lines && line_idx < skip_lines + max_lines && g_vram) {
                    int dy = y + (line_idx - skip_lines) * line_h;
                    int cx = x;
                    const char *q = sub_start;
                    while (q < line_end) {
                        uint32_t cp = utf8_next(&q);
                        int adv = font_char_width(cp);
                        draw_cp(cx, dy, cp, adv, color, lut);
                        cx += adv;
                    }
                }
                line_idx++;
                if (sub_nl) break;
            }
        }
    }
    return line_idx;
}

int font_draw_wrapped(int x, int y, int max_w, int line_h,
                      const char *text, uint16_t color,
                      int skip_lines, int max_lines,
                      int color_pos_prefix, uint16_t pos_color) {
    return draw_wrapped_impl(x, y, max_w, line_h, text, color, 0,
                             skip_lines, max_lines, color_pos_prefix, pos_color, 0);
}

int font_draw_wrapped_bg(int x, int y, int max_w, int line_h,
                         const char *text, uint16_t color, uint16_t bg,
                         int skip_lines, int max_lines,
                         int color_pos_prefix, uint16_t pos_color) {
    uint16_t lut[4], pos_lut[4];
    build_aa_lut(color, bg, lut);
    build_aa_lut(pos_color, bg, pos_lut);
    return draw_wrapped_impl(x, y, max_w, line_h, text, color, lut,
                             skip_lines, max_lines, color_pos_prefix, pos_color, pos_lut);
}
