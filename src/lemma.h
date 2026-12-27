#ifndef LEMMA_H
#define LEMMA_H

#include <stdint.h>

/* Inflection kind codes (shared with tools/build_lemma.py) */
#define LEMMA_NONE   0
#define LEMMA_PAST   1  /* 过去式 */
#define LEMMA_PP     2  /* 过去分词 */
#define LEMMA_ING    3  /* 分词 */
#define LEMMA_3SG    4  /* 三单/复数 */
#define LEMMA_PLURAL 5  /* 复数 */
#define LEMMA_COMP   6  /* 比较级 */
#define LEMMA_SUPER  7  /* 最高级 */
#define LEMMA_ADV    8  /* 副词 */
#define LEMMA_DERIV  9  /* 派生 */

/* Generated irregular table in flash .rodata (0 RAM!) */
extern const uint32_t g_irreg_count;
extern const uint16_t g_irreg_offsets[];
extern const uint8_t  g_irreg_blob[];

typedef struct {
    int      found;
    uint32_t base_idx;
    uint8_t  kind;
    char     base_word[40];
} LemmaResult;

/* Human-readable Chinese label for inflection kind */
const char *lemma_kind_label(uint8_t kind);

/*
 * Resolve an inflected English query word to a dictionary base form.
 * Checks irregular ROM table first (0 flash I/O), then fast rule-based stems.
 * Returns 1 if a base form exists in the active dictionary and differs from `word`.
 */
int lemma_resolve(const char *word, LemmaResult *out);

#endif /* LEMMA_H */
