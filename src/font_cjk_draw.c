#include "font_cjk.h"
#include <fxcg/display.h>

static uint16_t *g_vram = 0;
static ExtGlyphFn g_ext_glyph_cb = 0;

void fb_set_vram(uint16_t *vram) {
    g_vram = vram;
}

void font_set_ext_glyph_cb(ExtGlyphFn cb) {
    g_ext_glyph_cb = cb;
}

static inline void put_px(int x, int y, uint16_t c) {
    if ((unsigned)x < LCD_WIDTH_PX && (unsigned)y < LCD_HEIGHT_PX) {
        g_vram[y * LCD_WIDTH_PX + x] = c;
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

void fb_rounded_rect(int x, int y, int w, int h, uint16_t fill, uint16_t border) {
    if (w < 4 || h < 4) {
        fb_fill_rect(x, y, w, h, fill);
        return;
    }
    /* Interior fill with 1px chamfered corners */
    fb_fill_rect(x + 1, y + 1, w - 2, h - 2, fill);
    fb_hline(x + 1, y, w - 2, border);
    fb_hline(x + 1, y + h - 1, w - 2, border);
    fb_vline(x, y + 1, h - 2, border);
    fb_vline(x + w - 1, y + 1, h - 2, border);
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
    if ((c0 & 0xF8) == 0xF0) {
        if (s[0] && s[1] && s[2]) {
            *p = (const char *)(s + 3);
        } else {
            *p = (const char *)s;
        }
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
    if (cp < 0x80) return 6;
    if (is_fullwidth_cp(cp)) return 12;
    return 6; /* IPA / half-width extended symbols */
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

static const uint8_t *find_builtin_glyph(uint16_t cp) {
    int lo = 0;
    int hi = (int)g_font_extra_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        uint16_t v = g_font_extra_cps[mid];
        if (v == cp) {
            return g_font_extra_bmp + (mid * 24);
        }
        if (v < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

static void draw_ascii_6x12(int x, int y, uint32_t cp, uint16_t color) {
    if (cp < 0x20 || cp > 0x7E) cp = '?';
    const uint8_t *rows = g_font_ascii_6x12[cp - 0x20];
    for (int ry = 0; ry < 12; ry++) {
        uint8_t bits = rows[ry];
        if (!bits) continue;
        for (int rx = 0; rx < 6; rx++) {
            if (bits & (0x80 >> rx)) {
                put_px(x + rx, y + ry, color);
            }
        }
    }
}

static void draw_bmp_12x12(int x, int y, const uint8_t *bmp, int adv, uint16_t color) {
    for (int ry = 0; ry < 12; ry++) {
        uint16_t bits = ((uint16_t)bmp[ry * 2] << 8) | bmp[ry * 2 + 1];
        if (!bits) continue;
        for (int rx = 0; rx < adv; rx++) {
            if (bits & (0x8000 >> rx)) {
                put_px(x + rx, y + ry, color);
            }
        }
    }
}

static void draw_cp(int x, int y, uint32_t cp, int adv, uint16_t color) {
    if (cp < 0x80) {
        draw_ascii_6x12(x, y, cp, color);
        return;
    }
    if (cp <= 0xFFFF) {
        uint16_t u16 = (uint16_t)cp;
        const uint8_t *bmp = find_builtin_glyph(u16);
        if (bmp) {
            draw_bmp_12x12(x, y, bmp, adv, color);
            return;
        }
        if (g_ext_glyph_cb) {
            uint8_t ext_buf[24];
            if (g_ext_glyph_cb(u16, ext_buf)) {
                draw_bmp_12x12(x, y, ext_buf, adv, color);
                return;
            }
        }
    }
    /* Missing glyph fallback box */
    fb_draw_rect(x + 1, y + 2, adv - 2, 9, color);
}

int font_draw_text(int x, int y, int max_x, const char *s, uint16_t color) {
    if (!g_vram || !s) return x;
    const char *p = s;
    int cx = x;
    while (*p && *p != '\n') {
        uint32_t cp = utf8_next(&p);
        int adv = font_char_width(cp);
        if (max_x > 0 && cx + adv > max_x) {
            break;
        }
        draw_cp(cx, y, cp, adv, color);
        cx += adv;
    }
    return cx;
}

int font_draw_ascii_scaled(int x, int y, int max_x, const char *s, uint16_t color, int scale) {
    if (!g_vram || !s) return x;
    if (scale < 1) scale = 1;
    int cx = x;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c < 0x20 || c > 0x7E) c = '?';
        int adv = 6 * scale;
        if (max_x > 0 && cx + adv > max_x) break;
        const uint8_t *rows = g_font_ascii_6x12[c - 0x20];
        for (int ry = 0; ry < 12; ry++) {
            uint8_t bits = rows[ry];
            if (!bits) continue;
            for (int rx = 0; rx < 6; rx++) {
                if (bits & (0x80 >> rx)) {
                    if (scale == 1) {
                        put_px(cx + rx, y + ry, color);
                    } else {
                        fb_fill_rect(cx + rx * scale, y + ry * scale, scale, scale, color);
                    }
                }
            }
        }
        cx += adv;
    }
    return cx;
}

static int is_pos_token(const char *s, int *out_len) {
    /* Detect concise part-of-speech prefixes like "n. ", "vt. ", "vi. ", "adj. ", "adv. " */
    int i = 0;
    while (i < 8 && ((s[i] >= 'a' && s[i] <= 'z') || s[i] == '/')) i++;
    if (i > 0 && i <= 6 && s[i] == '.') {
        *out_len = i + 1;
        return 1;
    }
    return 0;
}

int font_draw_wrapped(int x, int y, int max_w, int line_h,
                      const char *text, uint16_t color,
                      int skip_lines, int max_lines,
                      int color_pos_prefix, uint16_t pos_color) {
    if (!text || !*text || max_w <= 12) return 0;

    int line_idx = 0;
    const char *p = text;

    while (*p) {
        /* Start of a paragraph/logical source line */
        const char *line_start = p;
        int cur_w = 0;
        const char *last_space = 0;
        const char *last_space_after = 0;
        const char *line_end = p;

        int pos_len = 0;
        int at_para_start = 1;
        if (color_pos_prefix && is_pos_token(line_start, &pos_len)) {
            at_para_start = 1;
        } else {
            pos_len = 0;
        }

        while (*p && *p != '\n') {
            const char *char_start = p;
            uint32_t cp = utf8_next(&p);
            int adv = font_char_width(cp);

            if (cur_w + adv > max_w && char_start > line_start) {
                /* Break at last ASCII space if close enough, otherwise hard-wrap */
                if (last_space && last_space > line_start && (char_start - last_space) <= 18) {
                    line_end = last_space;
                    p = last_space_after;
                } else {
                    line_end = char_start;
                    p = char_start;
                }
                break;
            }
            cur_w += adv;
            line_end = p;
            if (cp == ' ') {
                last_space = char_start;
                last_space_after = p;
            }
        }

        if (*p == '\n') {
            p++;
        }

        /* Draw this visual line if within visible scroll window */
        if (line_idx >= skip_lines && line_idx < skip_lines + max_lines && g_vram) {
            int dy = y + (line_idx - skip_lines) * line_h;
            int cx = x;
            const char *q = line_start;
            while (q < line_end) {
                int in_pos = (at_para_start && pos_len > 0 && (q - line_start) < pos_len);
                uint32_t cp = utf8_next(&q);
                int adv = font_char_width(cp);
                draw_cp(cx, dy, cp, adv, in_pos ? pos_color : color);
                cx += adv;
            }
        }
        line_idx++;

        /* Subsequent wrapped lines of the same paragraph do not highlight POS prefix */
        if (p > line_start && *(p - 1) != '\n') {
            /* Continue wrapping remainder of the same paragraph */
            while (*p) {
                const char *sub_start = p;
                /* Skip a leading space after soft wrap */
                while (*sub_start == ' ') sub_start++;
                p = sub_start;
                if (*p == '\0') break;
                if (*p == '\n') {
                    p++;
                    break;
                }

                cur_w = 0;
                last_space = 0;
                last_space_after = 0;
                line_end = p;
                while (*p && *p != '\n') {
                    const char *cs = p;
                    uint32_t cp = utf8_next(&p);
                    int adv = font_char_width(cp);
                    if (cur_w + adv > max_w && cs > sub_start) {
                        if (last_space && last_space > sub_start && (cs - last_space) <= 18) {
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
                    const char *q = sub_start;
                    while (q < line_end) {
                        uint32_t cp = utf8_next(&q);
                        int adv = font_char_width(cp);
                        draw_cp(cx, dy, cp, adv, color);
                        cx += adv;
                    }
                }
                line_idx++;
                if (hit_nl) break;
            }
        }
    }
    return line_idx;
}
