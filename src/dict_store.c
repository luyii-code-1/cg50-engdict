#include "dict_data.h"
#include "font_cjk.h"
#include <fxcg/file.h>
#include <string.h>

/* Big-endian unaligned-safe decoders (SuperH SH4a is big-endian, strict alignment) */
static uint16_t read_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) |
           ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |
           (uint32_t)p[3];
}

static int tolower_ascii(int c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

static int cmp_word_ci(const char *a, const char *b) {
    while (*a && *b) {
        int ca = tolower_ascii((unsigned char)*a++);
        int cb = tolower_ascii((unsigned char)*b++);
        if (ca != cb) return ca - cb;
    }
    return tolower_ascii((unsigned char)*a) - tolower_ascii((unsigned char)*b);
}

static void copy_str_bounded(char *dst, int dst_sz, const char *src) {
    if (dst_sz <= 0) return;
    int i = 0;
    while (i < dst_sz - 1 && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

/* External DICT.DAT state */
static int      g_ext_handle = -1;
static int      g_ext_avail = 0;
static int      g_use_ext = 0;
static uint32_t g_ext_word_count = 0;
static uint32_t g_ext_glyph_count = 0;
static uint32_t g_ext_index_off = 0;
static uint32_t g_ext_data_off = 0;
static uint32_t g_ext_glyph_cp_off = 0;
static uint32_t g_ext_glyph_bmp_off = 0;
static uint32_t g_ext_file_size = 0;

/* Small direct-mapped glyph cache (32 slots * 28 bytes = 896 bytes RAM) */
#define GLYPH_CACHE_SLOTS 32
typedef struct {
    uint16_t cp;
    uint8_t  valid;
    uint8_t  pad;
    uint8_t  bmp[24];
} GlyphCacheSlot;

static GlyphCacheSlot g_glyph_cache[GLYPH_CACHE_SLOTS];
static uint8_t        g_ext_buf[768];

static int ext_read_at(uint32_t off, void *buf, int len) {
    if (g_ext_handle < 0 || off + (uint32_t)len > g_ext_file_size) return 0;
    return Bfile_ReadFile_OS(g_ext_handle, buf, len, (int)off) >= 0;
}

static int ext_glyph_cb(uint16_t cp, uint8_t out_bmp[24]) {
    if (!g_use_ext || g_ext_handle < 0 || g_ext_glyph_count == 0) return 0;

    uint32_t slot = cp & (GLYPH_CACHE_SLOTS - 1);
    if (g_glyph_cache[slot].valid && g_glyph_cache[slot].cp == cp) {
        memcpy(out_bmp, g_glyph_cache[slot].bmp, 24);
        return 1;
    }

    int lo = 0;
    int hi = (int)g_ext_glyph_count - 1;
    uint8_t tmp[2];
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        if (!ext_read_at(g_ext_glyph_cp_off + (uint32_t)mid * 2u, tmp, 2)) {
            return 0;
        }
        uint16_t v = read_be16(tmp);
        if (v == cp) {
            if (!ext_read_at(g_ext_glyph_bmp_off + (uint32_t)mid * 24u, out_bmp, 24)) {
                return 0;
            }
            g_glyph_cache[slot].cp = cp;
            g_glyph_cache[slot].valid = 1;
            memcpy(g_glyph_cache[slot].bmp, out_bmp, 24);
            return 1;
        }
        if (v < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

static void clear_glyph_cache(void) {
    memset(g_glyph_cache, 0, sizeof(g_glyph_cache));
}

static int ext_open(void) {
    unsigned short path16[64];
    Bfile_StrToName_ncpy(path16, "\\\\fls0\\DICT.DAT", 63);
    int h = Bfile_OpenFile_OS(path16, READ, 0);
    if (h < 0) return 0;

    int fsz = Bfile_GetFileSize_OS(h);
    if (fsz < 32) {
        Bfile_CloseFile_OS(h);
        return 0;
    }

    uint8_t hdr[32];
    if (Bfile_ReadFile_OS(h, hdr, 32, 0) != 32) {
        Bfile_CloseFile_OS(h);
        return 0;
    }
    if (hdr[0] != EXT_DICT_MAGIC_0 || hdr[1] != EXT_DICT_MAGIC_1 ||
        hdr[2] != EXT_DICT_MAGIC_2 || hdr[3] != EXT_DICT_MAGIC_3) {
        Bfile_CloseFile_OS(h);
        return 0;
    }

    uint32_t ver = read_be32(hdr + 4);
    uint32_t wc  = read_be32(hdr + 8);
    uint32_t gc  = read_be32(hdr + 12);
    uint32_t idx_off = read_be32(hdr + 16);
    uint32_t dat_off = read_be32(hdr + 20);
    uint32_t gcp_off = read_be32(hdr + 24);
    uint32_t gbm_off = read_be32(hdr + 28);

    if (ver != EXT_DICT_VERSION || wc == 0 ||
        idx_off >= (uint32_t)fsz || dat_off >= (uint32_t)fsz) {
        Bfile_CloseFile_OS(h);
        return 0;
    }

    g_ext_handle = h;
    g_ext_file_size = (uint32_t)fsz;
    g_ext_word_count = wc;
    g_ext_glyph_count = gc;
    g_ext_index_off = idx_off;
    g_ext_data_off = dat_off;
    g_ext_glyph_cp_off = gcp_off;
    g_ext_glyph_bmp_off = gbm_off;
    g_ext_avail = 1;
    clear_glyph_cache();
    return 1;
}

int dict_init(void) {
    g_use_ext = 0;
    g_ext_avail = 0;
    g_ext_handle = -1;
    font_set_ext_glyph_cb(ext_glyph_cb);

    if (ext_open()) {
        g_use_ext = 1;
    }
    return 1;
}

void dict_close(void) {
    if (g_ext_handle >= 0) {
        Bfile_CloseFile_OS(g_ext_handle);
        g_ext_handle = -1;
    }
    g_use_ext = 0;
}

int dict_using_ext(void) {
    return g_use_ext;
}

int dict_ext_available(void) {
    return g_ext_avail;
}

int dict_toggle_source(void) {
    if (!g_ext_avail) return 0;
    g_use_ext = !g_use_ext;
    clear_glyph_cache();
    return 1;
}

uint32_t dict_count(void) {
    return g_use_ext ? g_ext_word_count : g_builtin_word_count;
}

static const uint8_t *ext_read_record(uint32_t idx, int max_len) {
    uint8_t off_bytes[4];
    if (!ext_read_at(g_ext_index_off + idx * 4u, off_bytes, 4)) return 0;
    uint32_t rel = read_be32(off_bytes);
    uint32_t abs_off = g_ext_data_off + rel;
    if (abs_off >= g_ext_file_size) return 0;
    int avail = (int)(g_ext_file_size - abs_off);
    if (max_len > (int)sizeof(g_ext_buf) - 1) max_len = (int)sizeof(g_ext_buf) - 1;
    if (avail > max_len) avail = max_len;
    if (Bfile_ReadFile_OS(g_ext_handle, g_ext_buf, avail, (int)abs_off) < 0) return 0;
    g_ext_buf[avail] = '\0';
    return g_ext_buf;
}

static const uint8_t *get_record_ptr(uint32_t idx, int max_len) {
    if (idx >= dict_count()) return 0;
    if (g_use_ext) {
        return ext_read_record(idx, max_len);
    }
    return g_builtin_blob + g_builtin_offsets[idx];
}

int dict_get_word(uint32_t idx, char *out, int out_sz) {
    const uint8_t *rec = get_record_ptr(idx, DICT_MAX_WORD + 2);
    if (!rec) {
        if (out_sz > 0) out[0] = '\0';
        return 0;
    }
    copy_str_bounded(out, out_sz, (const char *)rec);
    return 1;
}

int dict_get_preview(uint32_t idx, char *word_out, int w_sz, char *zh_out, int z_sz) {
    const uint8_t *rec = get_record_ptr(idx, DICT_MAX_WORD + DICT_MAX_PHON + 96);
    if (!rec) {
        if (w_sz > 0) word_out[0] = '\0';
        if (z_sz > 0) zh_out[0] = '\0';
        return 0;
    }
    const char *p = (const char *)rec;
    copy_str_bounded(word_out, w_sz, p);
    p += strlen(p) + 1; /* skip word */
    p += strlen(p) + 1; /* skip phon */
    copy_str_bounded(zh_out, z_sz, p);
    /* Flatten newlines to spaces for single-line preview */
    for (int i = 0; zh_out[i]; i++) {
        if (zh_out[i] == '\n' || zh_out[i] == '\r') zh_out[i] = ' ';
    }
    return 1;
}

int dict_get_entry(uint32_t idx, DictEntry *out) {
    memset(out, 0, sizeof(*out));
    const uint8_t *rec = get_record_ptr(idx, (int)sizeof(g_ext_buf) - 1);
    if (!rec) return 0;

    const char *p = (const char *)rec;
    const char *end = g_use_ext ? (const char *)(g_ext_buf + sizeof(g_ext_buf) - 1) : 0;

    copy_str_bounded(out->word, DICT_MAX_WORD, p);
    p += strlen(p) + 1;
    if (end && p >= end) return 1;

    copy_str_bounded(out->phon, DICT_MAX_PHON, p);
    p += strlen(p) + 1;
    if (end && p >= end) return 1;

    copy_str_bounded(out->zh, DICT_MAX_ZH, p);
    p += strlen(p) + 1;
    if (end && p >= end) return 1;

    copy_str_bounded(out->en, DICT_MAX_EN, p);
    p += strlen(p) + 1;
    if (end && p >= end) return 1;

    copy_str_bounded(out->tag, DICT_MAX_TAG, p);
    return 1;
}

uint32_t dict_lower_bound(const char *prefix) {
    uint32_t n = dict_count();
    if (n == 0 || !prefix || !prefix[0]) return 0;

    uint32_t lo = 0;
    uint32_t hi = n;
    char wbuf[DICT_MAX_WORD];

    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        dict_get_word(mid, wbuf, sizeof(wbuf));
        if (cmp_word_ci(wbuf, prefix) < 0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo;
}

int dict_find_exact(const char *word, uint32_t *out_idx) {
    if (!word || !word[0]) return 0;
    uint32_t idx = dict_lower_bound(word);
    if (idx >= dict_count()) return 0;
    char wbuf[DICT_MAX_WORD];
    dict_get_word(idx, wbuf, sizeof(wbuf));
    if (cmp_word_ci(wbuf, word) == 0) {
        if (out_idx) *out_idx = idx;
        return 1;
    }
    return 0;
}
