#include "fuzzy_py.h"
#include <string.h>

static int is_vowel(char c) {
    return (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u');
}

static int is_nasal_vowel(char c) {
    return (c == 'a' || c == 'e' || c == 'i' || c == 'o');
}

static int add_variant(const char *orig, const char *cand,
                       char out[][MAX_FUZZY_LEN], int *cnt, int max_out) {
    if (*cnt >= max_out) return 0;
    if (!cand[0] || strcmp(cand, orig) == 0) return 0;
    for (int i = 0; i < *cnt; i++) {
        if (strcmp(out[i], cand) == 0) return 0;
    }
    int len = (int)strlen(cand);
    if (len >= MAX_FUZZY_LEN) return 0;
    memcpy(out[*cnt], cand, (size_t)(len + 1));
    (*cnt)++;
    return 1;
}

static int replace_at(const char *src, int src_len, int pos, int old_len,
                      const char *rep, int rep_len, char dst[MAX_FUZZY_LEN]) {
    int new_len = src_len - old_len + rep_len;
    if (new_len <= 0 || new_len >= MAX_FUZZY_LEN) return 0;
    if (pos > 0) memcpy(dst, src, (size_t)pos);
    if (rep_len > 0) memcpy(dst + pos, rep, (size_t)rep_len);
    int tail = src_len - pos - old_len;
    if (tail > 0) memcpy(dst + pos + rep_len, src + pos + old_len, (size_t)tail);
    dst[new_len] = '\0';
    return 1;
}

typedef struct {
    const char *from;
    const char *to;
    uint8_t flen;
    uint8_t tlen;
    uint8_t guard_h;
} SwapRule;

static const SwapRule INIT_RULES[] = {
    { "zh", "z",  2, 1, 0 },
    { "ch", "c",  2, 1, 0 },
    { "sh", "s",  2, 1, 0 },
    { "z",  "zh", 1, 2, 1 },
    { "c",  "ch", 1, 2, 1 },
    { "s",  "sh", 1, 2, 1 },
    { "n",  "l",  1, 1, 0 },
    { "l",  "n",  1, 1, 0 },
    { "f",  "h",  1, 1, 0 },
    { "h",  "f",  1, 1, 0 },
    { "r",  "l",  1, 1, 0 },
    { "l",  "r",  1, 1, 0 },
};

static const SwapRule NASAL_RULES[] = {
    { "ang", "an",  3, 2, 0 },
    { "eng", "en",  3, 2, 0 },
    { "ing", "in",  3, 2, 0 },
    { "ong", "on",  3, 2, 0 },
    { "an",  "ang", 2, 3, 0 },
    { "en",  "eng", 2, 3, 0 },
    { "in",  "ing", 2, 3, 0 },
    { "on",  "ong", 2, 3, 0 },
};

static int match_rule_at(const char *s, int len, int pos, const SwapRule *r) {
    if (pos + r->flen > len) return 0;
    for (int i = 0; i < r->flen; i++) {
        if (s[pos + i] != r->from[i]) return 0;
    }
    if (r->guard_h && pos + 1 < len && s[pos + 1] == 'h') return 0;
    return 1;
}

static void emit_nasal_swaps(const char *orig, const char *s, int len,
                             char out[][MAX_FUZZY_LEN], int *cnt, int max_out) {
    char tmp[MAX_FUZZY_LEN];
    int n_rules = (int)(sizeof(NASAL_RULES) / sizeof(NASAL_RULES[0]));
    for (int i = 0; i < n_rules && *cnt < max_out; i++) {
        const SwapRule *r = &NASAL_RULES[i];
        for (int p = 0; p + r->flen <= len && *cnt < max_out; p++) {
            if (!match_rule_at(s, len, p, r)) continue;
            if (r->flen == 2 && p + 2 < len && s[p + 2] == 'g') {
                /* Skip turning "ang" into "angg" unless followed by a vowel (pinguo->pingguo). */
                if (!(p + 3 < len && is_vowel(s[p + 3]))) continue;
            }
            if (replace_at(s, len, p, r->flen, r->to, r->tlen, tmp)) {
                add_variant(orig, tmp, out, cnt, max_out);
            }
        }
    }
}

static void emit_secondary_inits(const char *orig, const char *s, int len,
                                 char out[][MAX_FUZZY_LEN], int *cnt, int max_out,
                                 int max_rule_idx) {
    char tmp[MAX_FUZZY_LEN];
    for (int p = 1; p < len && *cnt < max_out; p++) {
        char prev = s[p - 1];
        if (!is_vowel(prev) && prev != 'g' && prev != 'n') continue;
        for (int i = 0; i < max_rule_idx && *cnt < max_out; i++) {
            const SwapRule *r = &INIT_RULES[i];
            if (!match_rule_at(s, len, p, r)) continue;
            /* Do not turn a trailing nasal 'n' (e.g. an, en, in) into 'l'. */
            if (r->from[0] == 'n' && r->flen == 1 && is_nasal_vowel(prev) &&
                (p + 1 >= len || !is_vowel(s[p + 1]))) {
                continue;
            }
            if (replace_at(s, len, p, r->flen, r->to, r->tlen, tmp)) {
                add_variant(orig, tmp, out, cnt, max_out);
            }
        }
    }
}

int fuzzy_py_gen_variants(const char *query, char out[][MAX_FUZZY_LEN], int max_out) {
    if (!query || max_out <= 0) return 0;
    char q[MAX_FUZZY_LEN];
    int len = 0;
    while (query[len]) {
        char c = query[len];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if (c < 'a' || c > 'z') return 0;
        if (len >= MAX_FUZZY_LEN - 1) return 0;
        q[len++] = c;
    }
    q[len] = '\0';
    if (len < 2) return 0;

    int cnt = 0;
    char tmp[MAX_FUZZY_LEN];
    char init_cands[4][MAX_FUZZY_LEN];
    int init_cnt = 0;

    /* 1. Primary initial consonant swap at index 0 */
    int n_init = (int)(sizeof(INIT_RULES) / sizeof(INIT_RULES[0]));
    for (int i = 0; i < n_init && cnt < max_out; i++) {
        const SwapRule *r = &INIT_RULES[i];
        if (!match_rule_at(q, len, 0, r)) continue;
        if (replace_at(q, len, 0, r->flen, r->to, r->tlen, tmp)) {
            if (add_variant(q, tmp, out, &cnt, max_out) && init_cnt < 4) {
                strcpy(init_cands[init_cnt++], tmp);
            }
        }
    }

    /* 2. High-precision typo fixes */
    /* 2a. gn -> ng (e.g. zhogn -> zhong) */
    for (int p = 1; p + 1 < len && cnt < max_out; p++) {
        if (is_nasal_vowel(q[p - 1]) && q[p] == 'g' && q[p + 1] == 'n') {
            if (replace_at(q, len, p, 2, "ng", 2, tmp)) {
                add_variant(q, tmp, out, &cnt, max_out);
            }
        }
    }
    /* 2b. m after a/e/i/o -> ng or n (e.g. pimguo -> pingguo / pinguo) */
    for (int p = 1; p < len && cnt < max_out; p++) {
        if (is_nasal_vowel(q[p - 1]) && q[p] == 'm' &&
            (p + 1 >= len || !is_vowel(q[p + 1]))) {
            if (replace_at(q, len, p, 1, "ng", 2, tmp)) {
                add_variant(q, tmp, out, &cnt, max_out);
            }
            if (replace_at(q, len, p, 1, "n", 1, tmp)) {
                add_variant(q, tmp, out, &cnt, max_out);
            }
        }
    }
    /* 2c. Missing 'g' in (a/e/i/o)n + g + vowel (e.g. pinguo -> pingguo) */
    for (int p = 1; p + 2 < len && cnt < max_out; p++) {
        if (is_nasal_vowel(q[p - 1]) && q[p] == 'n' && q[p + 1] == 'g' && is_vowel(q[p + 2])) {
            if (replace_at(q, len, p, 1, "ng", 2, tmp)) {
                add_variant(q, tmp, out, &cnt, max_out);
            }
        }
    }
    /* 2d. Collapse consecutive duplicate letters (e.g. pinggguo -> pinguo) */
    {
        int w = 0;
        for (int i = 0; i < len; i++) {
            if (w == 0 || tmp[w - 1] != q[i]) tmp[w++] = q[i];
        }
        tmp[w] = '\0';
        if (w != len) {
            add_variant(q, tmp, out, &cnt, max_out);
            /* Also try missing-'g' fix on collapsed form (pinggguo -> pinguo -> pingguo) */
            for (int p = 1; p + 2 < w && cnt < max_out; p++) {
                if (is_nasal_vowel(tmp[p - 1]) && tmp[p] == 'n' && tmp[p + 1] == 'g' && is_vowel(tmp[p + 2])) {
                    char tmp2[MAX_FUZZY_LEN];
                    if (replace_at(tmp, w, p, 1, "ng", 2, tmp2)) {
                        add_variant(q, tmp2, out, &cnt, max_out);
                    }
                }
            }
        }
    }
    /* 2e. Missing doubled 'n' at syllable boundary (e.g. dianao -> diannao) */
    for (int p = 1; p + 1 < len && cnt < max_out; p++) {
        if (is_nasal_vowel(q[p - 1]) && q[p] == 'n' && is_vowel(q[p + 1])) {
            if (replace_at(q, len, p, 1, "nn", 2, tmp)) {
                add_variant(q, tmp, out, &cnt, max_out);
            }
        }
    }

    /* 3. Nasal final/medial swaps (ang<->an, eng<->en, ing<->in, ong<->on) */
    emit_nasal_swaps(q, q, len, out, &cnt, max_out);

    /* 4. Secondary syllable initial swaps (prefer zh/ch/sh/n/l/f/h over r/l) */
    emit_secondary_inits(q, q, len, out, &cnt, max_out, 10);

    /* 5. Combo passes: primary initial + nasal, and primary initial + secondary initial */
    for (int k = 0; k < init_cnt && cnt < max_out; k++) {
        int ilen = (int)strlen(init_cands[k]);
        emit_nasal_swaps(q, init_cands[k], ilen, out, &cnt, max_out);
        emit_secondary_inits(q, init_cands[k], ilen, out, &cnt, max_out, 6);
    }

    return cnt;
}
