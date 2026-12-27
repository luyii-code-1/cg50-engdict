#include "phrase.h"
#include <string.h>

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

static int starts_with_ci(const char *s, const char *prefix) {
    while (*prefix) {
        if (!*s) return 0;
        if (tolower_ascii((unsigned char)*s++) != tolower_ascii((unsigned char)*prefix++)) {
            return 0;
        }
    }
    return 1;
}

static void copy_bounded(char *dst, int dst_sz, const char *src) {
    int i = 0;
    while (i < dst_sz - 1 && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static const char *phrase_key_ptr(uint32_t idx) {
    return (const char *)(g_phrase_blob + g_phrase_offsets[idx]);
}

int phrase_get(uint32_t idx, PhraseEntry *out) {
    if (idx >= g_phrase_count) {
        out->phrase[0] = '\0';
        out->zh[0] = '\0';
        return 0;
    }
    const char *p = phrase_key_ptr(idx);
    copy_bounded(out->phrase, (int)sizeof(out->phrase), p);
    p += strlen(p) + 1;
    copy_bounded(out->zh, (int)sizeof(out->zh), p);
    return 1;
}

uint32_t phrase_lower_bound(const char *prefix) {
    if (g_phrase_count == 0 || !prefix || !prefix[0]) return 0;
    uint32_t lo = 0, hi = g_phrase_count;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        if (cmp_ci(phrase_key_ptr(mid), prefix) < 0) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

int phrase_has_prefix(const char *prefix) {
    if (!prefix || !prefix[0]) return 0;
    uint32_t idx = phrase_lower_bound(prefix);
    if (idx >= g_phrase_count) return 0;
    return starts_with_ci(phrase_key_ptr(idx), prefix);
}

int phrase_find_for_word(const char *word, PhraseEntry *out, int max_hits) {
    if (!word || !word[0] || max_hits <= 0) return 0;
    char prefix[34];
    int len = 0;
    while (word[len] && len < 30) {
        prefix[len] = (char)tolower_ascii((unsigned char)word[len]);
        len++;
    }
    if (len == 0) return 0;
    prefix[len++] = ' ';
    prefix[len] = '\0';

    uint32_t idx = phrase_lower_bound(prefix);
    int count = 0;
    while (idx < g_phrase_count && count < max_hits) {
        if (!starts_with_ci(phrase_key_ptr(idx), prefix)) break;
        phrase_get(idx, &out[count]);
        count++;
        idx++;
    }
    return count;
}
