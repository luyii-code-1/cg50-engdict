#ifndef DICT_DATA_H
#define DICT_DATA_H

#include <stdint.h>

#define DICT_BLOCK_SIZE   24
#define GLYPH_BLOCK_SIZE  32
#define PY_BLOCK_SIZE     32
#define KEY_PREFIX_LEN    16

/*
 * Block descriptor (8 bytes, big-endian in DICT.DAT):
 *   off:      offset from start of section blob (built-in) or start of file (DICT.DAT)
 *   comp_len: compressed length in bytes; 0 means stored uncompressed (size = raw_len)
 *   raw_len:  decompressed length in bytes
 */
typedef struct {
    uint32_t off;
    uint16_t comp_len;
    uint16_t raw_len;
} BlockDesc;

/* Built-in CORE dictionary (compressed in flash .rodata) */
extern const uint32_t  g_core_word_count;
extern const uint32_t  g_core_block_count;
extern const char      g_core_block_keys[][KEY_PREFIX_LEN];
extern const BlockDesc g_core_blocks[];
extern const uint8_t   g_core_blob[];

/* Built-in CORE pinyin reverse index (compressed in flash .rodata) */
extern const uint32_t  g_core_py_count;
extern const uint32_t  g_core_py_block_count;
extern const char      g_core_py_keys[][KEY_PREFIX_LEN];
extern const BlockDesc g_core_py_blocks[];
extern const uint8_t   g_core_py_blob[];

/* External DICT.DAT v2 header constants (ALL integers big-endian, 64-byte header) */
#define EXT_DICT_MAGIC_0 'C'
#define EXT_DICT_MAGIC_1 'G'
#define EXT_DICT_MAGIC_2 'D'
#define EXT_DICT_MAGIC_3 'C'
#define EXT_DICT_VERSION 2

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

typedef struct {
    uint32_t word_idx;
    char     pinyin[28];
    char     zh_term[36];
} PinyinHit;

/* Unified dictionary interface */
int      dict_init(void);
void     dict_close(void);
int      dict_using_ext(void);
int      dict_ext_available(void);
int      dict_toggle_source(void);
uint32_t dict_count(void);
int      dict_get_word(uint32_t idx, char *out, int out_sz);
int      dict_get_entry(uint32_t idx, DictEntry *out);
int      dict_get_preview(uint32_t idx, char *word_out, int w_sz, char *zh_out, int z_sz);
uint32_t dict_lower_bound(const char *prefix);
int      dict_find_exact(const char *word, uint32_t *out_idx);

/* Unified Pinyin reverse lookup interface */
uint32_t dict_py_count(void);
uint32_t dict_py_lower_bound(const char *prefix);
int      dict_py_get(uint32_t py_idx, PinyinHit *out);

#endif /* DICT_DATA_H */
