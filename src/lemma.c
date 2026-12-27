#include "lemma.h"
#include "dict_data.h"
#include <string.h>

static int is_vowel(char c) {
    return (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u');
}

static int tolower_ascii(int c) {
    return (c >= 'A' && c <= 'Z') ? (c + 32) : c;
}

static int cmp_ci(const char *a, const char *b) {
    while (*a && *b) {
        int ca = tolower_ascii((unsigned char)*a++);
        int cb = tolower_ascii((unsigned char)*b++);
        if (ca != cb) return ca - cb;
    }
    return tolower_ascii((unsigned char)*a) - tolower_ascii((unsigned char)*b);
}

static int ends_with(const char *s, int len, const char *sfx) {
    int slen = (int)strlen(sfx);
    if (len <= slen) return 0;
    return strcmp(s + len - slen, sfx) == 0;
}

const char *lemma_kind_label(uint8_t kind) {
    switch (kind) {
        case LEMMA_PAST:   return "过去式";
        case LEMMA_PP:     return "过去分词";
        case LEMMA_ING:    return "分词";
        case LEMMA_3SG:    return "三单";
        case LEMMA_PLURAL: return "复数";
        case LEMMA_COMP:   return "比较级";
        case LEMMA_SUPER:  return "最高级";
        case LEMMA_ADV:    return "副词";
        case LEMMA_DERIV:  return "派生";
        default:           return "原形";
    }
}

static int try_candidate(const char *orig, const char *cand, uint8_t kind, LemmaResult *out) {
    int clen = (int)strlen(cand);
    if (clen < 2 || cmp_ci(orig, cand) == 0) return 0;
    uint32_t idx = 0;
    if (dict_find_exact(cand, &idx)) {
        out->found = 1;
        out->base_idx = idx;
        out->kind = kind;
        strncpy(out->base_word, cand, sizeof(out->base_word) - 1);
        out->base_word[sizeof(out->base_word) - 1] = '\0';
        return 1;
    }
    return 0;
}

static int lookup_irregular(const char *w, LemmaResult *out) {
    int lo = 0;
    int hi = (int)g_irreg_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        const uint8_t *rec = g_irreg_blob + g_irreg_offsets[mid];
        uint8_t kind = rec[0];
        const char *form = (const char *)(rec + 1);
        int c = strcmp(form, w);
        if (c == 0) {
            const char *base = form + strlen(form) + 1;
            return try_candidate(w, base, kind, out);
        }
        if (c < 0) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

static void make_stem(char *dst, const char *src, int keep_len, const char *add) {
    memcpy(dst, src, (size_t)keep_len);
    strcpy(dst + keep_len, add);
}

int lemma_resolve(const char *word, LemmaResult *out) {
    memset(out, 0, sizeof(*out));
    if (!word || !word[0]) return 0;

    char w[40];
    int len = 0;
    while (word[len] && len < (int)sizeof(w) - 1) {
        int c = tolower_ascii((unsigned char)word[len]);
        if (c < 'a' || c > 'z') return 0;
        w[len] = (char)c;
        len++;
    }
    w[len] = '\0';
    if (len < 2) return 0;

    /* 1. Irregular table in ROM (instant binary search, 0 flash I/O) */
    if (lookup_irregular(w, out)) return 1;

    char cand[44];

    /* 2. Plurals & 3rd-person singular */
    if (ends_with(w, len, "ies") && len > 4) {
        make_stem(cand, w, len - 3, "y");
        if (try_candidate(w, cand, LEMMA_PLURAL, out)) return 1;
    }
    if (ends_with(w, len, "ves") && len > 4) {
        make_stem(cand, w, len - 3, "fe");
        if (try_candidate(w, cand, LEMMA_PLURAL, out)) return 1;
        make_stem(cand, w, len - 3, "f");
        if (try_candidate(w, cand, LEMMA_PLURAL, out)) return 1;
    }
    if (ends_with(w, len, "ses") && len > 4) {
        make_stem(cand, w, len - 3, "sis");
        if (try_candidate(w, cand, LEMMA_PLURAL, out)) return 1;
    }
    if (ends_with(w, len, "es") && len > 3) {
        make_stem(cand, w, len - 2, "");
        if (try_candidate(w, cand, LEMMA_PLURAL, out)) return 1;
    }
    if (ends_with(w, len, "s") && len > 2 && w[len - 2] != 's') {
        make_stem(cand, w, len - 1, "");
        if (try_candidate(w, cand, LEMMA_PLURAL, out)) return 1;
    }

    /* 3. Past tense / past participle */
    if (ends_with(w, len, "ied") && len > 4) {
        make_stem(cand, w, len - 3, "y");
        if (try_candidate(w, cand, LEMMA_PAST, out)) return 1;
    }
    if (ends_with(w, len, "ed") && len > 3) {
        int sl = len - 2;
        make_stem(cand, w, sl, "");
        if (try_candidate(w, cand, LEMMA_PAST, out)) return 1;
        make_stem(cand, w, sl, "e");
        if (try_candidate(w, cand, LEMMA_PAST, out)) return 1;
        if (sl >= 3 && w[sl - 1] == w[sl - 2] && !is_vowel(w[sl - 1])) {
            make_stem(cand, w, sl - 1, "");
            if (try_candidate(w, cand, LEMMA_PAST, out)) return 1;
        }
    }

    /* 4. Present participle / gerund (-ing) */
    if (ends_with(w, len, "ying") && len > 5) {
        make_stem(cand, w, len - 4, "ie");
        if (try_candidate(w, cand, LEMMA_ING, out)) return 1;
    }
    if (ends_with(w, len, "ing") && len > 4) {
        int sl = len - 3;
        make_stem(cand, w, sl, "");
        if (try_candidate(w, cand, LEMMA_ING, out)) return 1;
        make_stem(cand, w, sl, "e");
        if (try_candidate(w, cand, LEMMA_ING, out)) return 1;
        if (sl >= 3 && w[sl - 1] == w[sl - 2] && !is_vowel(w[sl - 1])) {
            make_stem(cand, w, sl - 1, "");
            if (try_candidate(w, cand, LEMMA_ING, out)) return 1;
        }
    }

    /* 5. Comparative & superlative */
    if (ends_with(w, len, "ier") && len > 4) {
        make_stem(cand, w, len - 3, "y");
        if (try_candidate(w, cand, LEMMA_COMP, out)) return 1;
    }
    if (ends_with(w, len, "iest") && len > 5) {
        make_stem(cand, w, len - 4, "y");
        if (try_candidate(w, cand, LEMMA_SUPER, out)) return 1;
    }
    if (ends_with(w, len, "er") && len > 3) {
        int sl = len - 2;
        make_stem(cand, w, sl, "");
        if (try_candidate(w, cand, LEMMA_COMP, out)) return 1;
        make_stem(cand, w, sl, "e");
        if (try_candidate(w, cand, LEMMA_COMP, out)) return 1;
        if (sl >= 3 && w[sl - 1] == w[sl - 2] && !is_vowel(w[sl - 1])) {
            make_stem(cand, w, sl - 1, "");
            if (try_candidate(w, cand, LEMMA_COMP, out)) return 1;
        }
    }
    if (ends_with(w, len, "est") && len > 4) {
        int sl = len - 3;
        make_stem(cand, w, sl, "");
        if (try_candidate(w, cand, LEMMA_SUPER, out)) return 1;
        make_stem(cand, w, sl, "e");
        if (try_candidate(w, cand, LEMMA_SUPER, out)) return 1;
        if (sl >= 3 && w[sl - 1] == w[sl - 2] && !is_vowel(w[sl - 1])) {
            make_stem(cand, w, sl - 1, "");
            if (try_candidate(w, cand, LEMMA_SUPER, out)) return 1;
        }
    }

    /* 6. Adverbs (-ly / -ily) */
    if (ends_with(w, len, "ily") && len > 4) {
        make_stem(cand, w, len - 3, "y");
        if (try_candidate(w, cand, LEMMA_ADV, out)) return 1;
    }
    if (ends_with(w, len, "ly") && len > 3) {
        int sl = len - 2;
        make_stem(cand, w, sl, "");
        if (try_candidate(w, cand, LEMMA_ADV, out)) return 1;
        make_stem(cand, w, sl, "le");
        if (try_candidate(w, cand, LEMMA_ADV, out)) return 1;
        make_stem(cand, w, sl, "e");
        if (try_candidate(w, cand, LEMMA_ADV, out)) return 1;
    }

    /* 7. Common derivational suffixes */
    if (ends_with(w, len, "ation") && len > 6) {
        make_stem(cand, w, len - 5, "ate");
        if (try_candidate(w, cand, LEMMA_DERIV, out)) return 1;
        make_stem(cand, w, len - 5, "e");
        if (try_candidate(w, cand, LEMMA_DERIV, out)) return 1;
    }
    if (ends_with(w, len, "tion") && len > 5) {
        make_stem(cand, w, len - 3, "");
        if (try_candidate(w, cand, LEMMA_DERIV, out)) return 1;
        make_stem(cand, w, len - 3, "e");
        if (try_candidate(w, cand, LEMMA_DERIV, out)) return 1;
    }
    if (ends_with(w, len, "ment") && len > 6) {
        make_stem(cand, w, len - 4, "");
        if (try_candidate(w, cand, LEMMA_DERIV, out)) return 1;
    }
    if (ends_with(w, len, "ness") && len > 6) {
        make_stem(cand, w, len - 4, "");
        if (try_candidate(w, cand, LEMMA_DERIV, out)) return 1;
    }
    if (ends_with(w, len, "ity") && len > 5) {
        make_stem(cand, w, len - 3, "");
        if (try_candidate(w, cand, LEMMA_DERIV, out)) return 1;
        make_stem(cand, w, len - 3, "e");
        if (try_candidate(w, cand, LEMMA_DERIV, out)) return 1;
    }
    if ((ends_with(w, len, "able") || ends_with(w, len, "ible")) && len > 6) {
        make_stem(cand, w, len - 4, "");
        if (try_candidate(w, cand, LEMMA_DERIV, out)) return 1;
        make_stem(cand, w, len - 4, "e");
        if (try_candidate(w, cand, LEMMA_DERIV, out)) return 1;
    }
    if ((ends_with(w, len, "ful") || ends_with(w, len, "less")) && len > 5) {
        int sfx = ends_with(w, len, "less") ? 4 : 3;
        make_stem(cand, w, len - sfx, "");
        if (try_candidate(w, cand, LEMMA_DERIV, out)) return 1;
    }

    return 0;
}
