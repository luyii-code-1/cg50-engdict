#ifndef FUZZY_PY_H
#define FUZZY_PY_H

#include <stdint.h>
#include "dict_data.h"

#define MAX_FUZZY_LEN      32
#define MAX_FUZZY_VARIANTS 14
#define MAX_FUZZY_HITS     14

typedef struct {
    PinyinHit hit;
    uint8_t   is_fuzzy;
} FuzzyHit;

/*
 * Generate prioritized fuzzy-pinyin & typo-tolerant query variants
 * (z<->zh, c<->ch, s<->sh, n<->l, f<->h, r<->l, an<->ang, en<->eng,
 *  in<->ing, on<->ong, missing 'g' in ing+V, missing 'n' in n+V,
 *  gn->ng, m->ng/n, collapsed duplicate letters, plus top combo swaps).
 * Returns number of unique variants written to `out` (excluding `query`).
 */
int fuzzy_py_gen_variants(const char *query, char out[][MAX_FUZZY_LEN], int max_out);

#endif /* FUZZY_PY_H */
