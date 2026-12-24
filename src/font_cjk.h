#ifndef FONT_CJK_H
#define FONT_CJK_H

#include <stdint.h>

extern const uint8_t  g_font_ascii_6x12[95][12];
extern const uint32_t g_font_extra_count;
extern const uint16_t g_font_extra_cps[];
extern const uint8_t  g_font_extra_bmp[];

/* Optional external glyph lookup callback (used when DICT.DAT is active) */
typedef int (*ExtGlyphFn)(uint16_t cp, uint8_t out_bmp[24]);
void font_set_ext_glyph_cb(ExtGlyphFn cb);

/* UTF-8 decoder: advances *p and returns Unicode codepoint (0 on NUL). */
uint32_t utf8_next(const char **p);

/* Returns glyph advance width in pixels (6 for ASCII/IPA, 12 for CJK/fullwidth). */
int font_char_width(uint32_t cp);

/* Measures rendered pixel width of a UTF-8 string (stops at '\0' or '\n'). */
int font_measure_utf8(const char *s);

/* Low-level VRAM pixel / shape drawing helpers */
void fb_set_vram(uint16_t *vram);
void fb_fill_rect(int x, int y, int w, int h, uint16_t color);
void fb_draw_rect(int x, int y, int w, int h, uint16_t color);
void fb_hline(int x, int y, int w, uint16_t color);
void fb_vline(int x, int y, int h, uint16_t color);
void fb_rounded_rect(int x, int y, int w, int h, uint16_t fill, uint16_t border);

/* Draw single UTF-8 string at (x, y); stops at max_x if max_x > 0. Returns ending x. */
int font_draw_text(int x, int y, int max_x, const char *s, uint16_t color);

/* Draw ASCII string scaled by factor (1 or 2) with optional bold offset. */
int font_draw_ascii_scaled(int x, int y, int max_x, const char *s, uint16_t color, int scale);

/*
 * Word-wrap UTF-8 text into lines of pixel width <= max_w.
 * Draws lines starting at logical line offset `skip_lines`, up to `max_lines`.
 * Returns total logical line count (useful for scrolling/scrollbar).
 */
int font_draw_wrapped(int x, int y, int max_w, int line_h,
                      const char *text, uint16_t color,
                      int skip_lines, int max_lines,
                      int color_pos_prefix, uint16_t pos_color);

#endif /* FONT_CJK_H */
