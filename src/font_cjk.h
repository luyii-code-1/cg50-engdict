#ifndef FONT_CJK_H
#define FONT_CJK_H

#include <stdint.h>
#include "dict_data.h"

#define FONT_HEAD_H 22
#define FONT_BODY_H 14
#define FONT_CJK_SZ 14
#define FONT_CJK_BYTES 56 /* 14 rows * 4 bytes/row (2-bit AA) */

typedef struct {
    uint8_t  width;
    uint8_t  stride;
    uint16_t offset;
} PropGlyphMeta;

extern const PropGlyphMeta g_font_head_meta[95];
extern const uint8_t       g_font_head_data[];

extern const PropGlyphMeta g_font_body_meta[95];
extern const uint8_t       g_font_body_data[];

extern const uint32_t  g_font_extra_count;
extern const uint32_t  g_font_extra_blk_count;
extern const uint16_t  g_font_extra_cps[];
extern const uint8_t   g_font_extra_blob[];

/* External compressed glyph lookup callback (when DICT.DAT v2 is active) */
typedef int (*ExtGlyphFn)(uint16_t cp, uint8_t out_bmp[FONT_CJK_BYTES]);
void font_set_ext_glyph_cb(ExtGlyphFn cb);
void font_clear_cache(void);

/* UTF-8 decoder */
uint32_t utf8_next(const char **p);

/* Metrics */
int font_char_width(uint32_t cp);
int font_measure_utf8(const char *s);
int font_measure_head(const char *s);

/* VRAM drawing primitives */
void fb_set_vram(uint16_t *vram);
void fb_fill_rect(int x, int y, int w, int h, uint16_t color);
void fb_draw_rect(int x, int y, int w, int h, uint16_t color);
void fb_hline(int x, int y, int w, uint16_t color);
void fb_vline(int x, int y, int h, uint16_t color);
void fb_card(int x, int y, int w, int h, uint16_t fill, uint16_t border, uint16_t outer_bg);
void fb_pill(int x, int y, int w, int h, uint16_t fill, uint16_t border, uint16_t outer_bg);
void fb_draw_star(int cx, int cy, uint16_t color, int filled, uint16_t bg);
void fb_draw_search_icon(int x, int y, uint16_t color);

/* Smooth 2-bit anti-aliased text rendering */
int font_draw_text(int x, int y, int max_x, const char *s, uint16_t color);
/* Fast path using precomputed 4-level RGB565 LUT for solid background `bg` */
int font_draw_text_bg(int x, int y, int max_x, const char *s, uint16_t color, uint16_t bg);
int font_draw_head(int x, int y, int max_x, const char *s, uint16_t color);
int font_draw_head_bg(int x, int y, int max_x, const char *s, uint16_t color, uint16_t bg);

/* Word-wrapped UTF-8 body rendering with optional POS color highlight */
int font_draw_wrapped(int x, int y, int max_w, int line_h,
                      const char *text, uint16_t color,
                      int skip_lines, int max_lines,
                      int color_pos_prefix, uint16_t pos_color);
int font_draw_wrapped_bg(int x, int y, int max_w, int line_h,
                         const char *text, uint16_t color, uint16_t bg,
                         int skip_lines, int max_lines,
                         int color_pos_prefix, uint16_t pos_color);

#endif /* FONT_CJK_H */
