#ifndef DICT_DATA_H
#define DICT_DATA_H

#include <stdint.h>

/*
 * Built-in dictionary data layout (stored in flash .rodata, big-endian SH4a).
 *
 * Each entry packs:
 *   word\0phonetic\0translation\0definition\0tag\0
 * sequentially into dict_blob[], indexed by dict_offsets[i].
 * Using a compact single offset table keeps flash overhead at just 4 bytes/word.
 */
extern const uint32_t g_builtin_word_count;
extern const uint32_t g_builtin_offsets[];
extern const uint8_t  g_builtin_blob[];

/*
 * External dictionary pack format: \\fls0\DICT.DAT  ("CGDC" v1, ALL ints big-endian)
 *
 * Header (32 bytes):
 *   0x00: magic[4]       = "CGDC"
 *   0x04: version        = 1 (uint32 BE)
 *   0x08: word_count     (uint32 BE)
 *   0x0C: glyph_count    (uint32 BE, 0 if pure ASCII)
 *   0x10: index_offset   (uint32 BE, table of word_count * uint32 BE offsets)
 *   0x14: data_offset    (uint32 BE, packed word\0phon\0zh\0en\0tag\0 strings)
 *   0x18: glyph_cp_off   (uint32 BE, sorted uint16 BE Unicode codepoints)
 *   0x1C: glyph_bmp_off  (uint32 BE, glyph_count * 24 bytes, 12x12 1-bit MSB-first)
 */
#define EXT_DICT_MAGIC_0 'C'
#define EXT_DICT_MAGIC_1 'G'
#define EXT_DICT_MAGIC_2 'D'
#define EXT_DICT_MAGIC_3 'C'
#define EXT_DICT_VERSION 1

#define DICT_MAX_WORD 40
#define DICT_MAX_PHON 64
#define DICT_MAX_ZH   320
#define DICT_MAX_EN   320
#define DICT_MAX_TAG  24

typedef struct {
    char word[DICT_MAX_WORD];
    char phon[DICT_MAX_PHON];
    char zh[DICT_MAX_ZH];
    char en[DICT_MAX_EN];
    char tag[DICT_MAX_TAG];
} DictEntry;

/* Unified dictionary interface (switches smoothly between CORE and EXT). */
int      dict_init(void);
void     dict_close(void);
int      dict_using_ext(void);
uint32_t dict_count(void);
int      dict_get_word(uint32_t idx, char *out, int out_sz);
int      dict_get_entry(uint32_t idx, DictEntry *out);
int      dict_get_preview(uint32_t idx, char *word_out, int w_sz, char *zh_out, int z_sz);
uint32_t dict_lower_bound(const char *prefix);
int      dict_find_exact(const char *word, uint32_t *out_idx);
int      dict_toggle_source(void);
int      dict_ext_available(void);

#endif /* DICT_DATA_H */
