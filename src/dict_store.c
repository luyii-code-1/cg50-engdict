#include "dict_data.h"
#include "font_cjk.h"
#include "lz4lite.h"
#include <fxcg/file.h>
#include <string.h>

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
    return (c >= 'A' && c <= 'Z') ? (c + 32) : c;
}

static int cmp_str_ci(const char *a, const char *b) {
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

/* External DICT.DAT v2 metadata */
static int      g_ext_handle = -1;
static uint32_t g_ext_file_size = 0;
static int      g_ext_avail = 0;
static int      g_use_ext = 0;

static uint32_t g_ext_word_count = 0;
static uint32_t g_ext_blk_size = DICT_BLOCK_SIZE;
static uint32_t g_ext_blk_count = 0;
static uint32_t g_ext_dict_tbl_off = 0;
static uint32_t g_ext_dict_keys_off = 0;

static uint32_t g_ext_glyph_count = 0;
static uint32_t g_ext_glyph_blk_size = GLYPH_BLOCK_SIZE;
static uint32_t g_ext_glyph_blk_count = 0;
static uint32_t g_ext_glyph_cp_off = 0;
static uint32_t g_ext_glyph_tbl_off = 0;

static uint32_t g_ext_py_count = 0;
static uint32_t g_ext_py_blk_count = 0;
static uint32_t g_ext_py_keys_off = 0;
static uint32_t g_ext_py_tbl_off = 0;

/* In-RAM accelerated indexes (eliminates ~90% of flash Bfile_ReadFile_OS syscalls!) */
#define MAX_EXT_GLYPH_CPS  5120
#define SPARSE_STEP        24
#define MAX_DICT_SPARSE    96    /* covers up to 55,296 words */
#define MAX_PY_SPARSE      128   /* covers up to 98,304 pinyin entries */

static uint16_t g_ext_glyph_cps[MAX_EXT_GLYPH_CPS];
static int      g_ext_glyph_cps_loaded = 0;

static char     g_dict_sparse_keys[MAX_DICT_SPARSE][KEY_PREFIX_LEN];
static uint32_t g_dict_sparse_count = 0;

static char     g_py_sparse_keys[MAX_PY_SPARSE][KEY_PREFIX_LEN];
static uint32_t g_py_sparse_count = 0;

/* Decompressed block caches + O(1) entry offset tables */
static uint8_t  g_dict_raw[4096];
static uint8_t  g_dict_dec[5120];
static uint16_t g_dict_entry_off[DICT_BLOCK_SIZE];
static int      g_dict_entry_cnt = 0;
static int      g_dict_blk_loaded = -1;
static int      g_dict_blk_src = -1;
static int      g_dict_blk_len = 0;

static uint8_t  g_py_raw[1536];
static uint8_t  g_py_dec[1536];
static uint16_t g_py_entry_off[PY_BLOCK_SIZE];
static int      g_py_entry_cnt = 0;
static int      g_py_blk_loaded = -1;
static int      g_py_blk_src = -1;
static int      g_py_blk_len = 0;

static uint8_t  g_gblk_raw[2048];
static uint8_t  g_gblk_dec[GLYPH_BLOCK_SIZE * FONT_CJK_BYTES];
static int      g_ext_gblk_loaded = -1;

static int ext_read_at(uint32_t off, void *buf, int len) {
    if (g_ext_handle < 0 || len <= 0 || off + (uint32_t)len > g_ext_file_size) return 0;
    return Bfile_ReadFile_OS(g_ext_handle, buf, len, (int)off) >= 0;
}

static int ext_read_desc(uint32_t tbl_off, uint32_t blk, BlockDesc *out) {
    uint8_t b[8];
    if (!ext_read_at(tbl_off + blk * 8u, b, 8)) return 0;
    out->off = read_be32(b);
    out->comp_len = read_be16(b + 4);
    out->raw_len = read_be16(b + 6);
    return 1;
}

static void index_loaded_dict_block(void) {
    const uint8_t *p = g_dict_dec;
    const uint8_t *end = g_dict_dec + g_dict_blk_len;
    int count = 0;
    int limit = (g_use_ext ? (int)g_ext_blk_size : DICT_BLOCK_SIZE);
    if (limit > DICT_BLOCK_SIZE) limit = DICT_BLOCK_SIZE;

    while (count < limit && p < end) {
        g_dict_entry_off[count++] = (uint16_t)(p - g_dict_dec);
        for (int f = 0; f < 5; f++) {
            while (p < end && *p) p++;
            if (p >= end) break;
            p++;
        }
    }
    g_dict_entry_cnt = count;
}

static void index_loaded_py_block(void) {
    const uint8_t *p = g_py_dec;
    const uint8_t *end = g_py_dec + g_py_blk_len;
    int count = 0;
    while (count < PY_BLOCK_SIZE && p + 4 < end) {
        g_py_entry_off[count++] = (uint16_t)(p - g_py_dec);
        p += 4;
        while (p < end && *p) p++;
        if (p >= end) break;
        p++;
        while (p < end && *p) p++;
        if (p >= end) break;
        p++;
    }
    g_py_entry_cnt = count;
}

static int load_block_common(int is_ext, uint32_t tbl_off, const BlockDesc *core_tbl,
                             const uint8_t *core_blob, uint32_t blk,
                             uint8_t *raw_buf, int raw_cap,
                             uint8_t *dec_buf, int dec_cap, int *out_len) {
    BlockDesc bd;
    if (is_ext) {
        if (!ext_read_desc(tbl_off, blk, &bd)) return 0;
        if ((int)bd.raw_len > dec_cap) return 0;
        if (bd.comp_len == 0) {
            if (!ext_read_at(bd.off, dec_buf, (int)bd.raw_len)) return 0;
            *out_len = (int)bd.raw_len;
            return 1;
        }
        if ((int)bd.comp_len > raw_cap) return 0;
        if (!ext_read_at(bd.off, raw_buf, (int)bd.comp_len)) return 0;
        int n = lz4lite_decompress(raw_buf, (int)bd.comp_len, dec_buf, dec_cap);
        if (n < 0) return 0;
        *out_len = n;
        return 1;
    } else {
        bd = core_tbl[blk];
        if ((int)bd.raw_len > dec_cap) return 0;
        const uint8_t *src = core_blob + bd.off;
        if (bd.comp_len == 0) {
            memcpy(dec_buf, src, bd.raw_len);
            *out_len = (int)bd.raw_len;
            return 1;
        }
        int n = lz4lite_decompress(src, (int)bd.comp_len, dec_buf, dec_cap);
        if (n < 0) return 0;
        *out_len = n;
        return 1;
    }
}

static int ensure_dict_block(uint32_t blk) {
    int src_id = g_use_ext ? 1 : 0;
    if (g_dict_blk_loaded == (int)blk && g_dict_blk_src == src_id) return 1;
    int len = 0;
    int ok = load_block_common(g_use_ext, g_ext_dict_tbl_off, g_core_blocks, g_core_blob,
                               blk, g_dict_raw, (int)sizeof(g_dict_raw),
                               g_dict_dec, (int)sizeof(g_dict_dec), &len);
    if (!ok) return 0;
    g_dict_blk_loaded = (int)blk;
    g_dict_blk_src = src_id;
    g_dict_blk_len = len;
    index_loaded_dict_block();
    return 1;
}

static int ensure_py_block(uint32_t blk) {
    int src_id = g_use_ext ? 1 : 0;
    if (g_py_blk_loaded == (int)blk && g_py_blk_src == src_id) return 1;
    int len = 0;
    int ok = load_block_common(g_use_ext, g_ext_py_tbl_off, g_core_py_blocks, g_core_py_blob,
                               blk, g_py_raw, (int)sizeof(g_py_raw),
                               g_py_dec, (int)sizeof(g_py_dec), &len);
    if (!ok) return 0;
    g_py_blk_loaded = (int)blk;
    g_py_blk_src = src_id;
    g_py_blk_len = len;
    index_loaded_py_block();
    return 1;
}

static const uint8_t *get_entry_ptr(int idx_in_blk) {
    if (idx_in_blk < 0 || idx_in_blk >= g_dict_entry_cnt) return 0;
    return g_dict_dec + g_dict_entry_off[idx_in_blk];
}

static int ext_glyph_cb(uint16_t cp, uint8_t out_bmp[FONT_CJK_BYTES]) {
    if (!g_use_ext || g_ext_handle < 0 || g_ext_glyph_count == 0) return 0;

    int mid = -1;
    if (g_ext_glyph_cps_loaded) {
        /* ZERO flash I/O binary search in RAM! */
        int lo = 0, hi = (int)g_ext_glyph_count - 1;
        while (lo <= hi) {
            int m = (lo + hi) >> 1;
            uint16_t v = g_ext_glyph_cps[m];
            if (v == cp) { mid = m; break; }
            if (v < cp) lo = m + 1;
            else hi = m - 1;
        }
    } else {
        int lo = 0, hi = (int)g_ext_glyph_count - 1;
        uint8_t tmp[2];
        while (lo <= hi) {
            int m = (lo + hi) >> 1;
            if (!ext_read_at(g_ext_glyph_cp_off + (uint32_t)m * 2u, tmp, 2)) return 0;
            uint16_t v = read_be16(tmp);
            if (v == cp) { mid = m; break; }
            if (v < cp) lo = m + 1;
            else hi = m - 1;
        }
    }
    if (mid < 0) return 0;

    uint32_t blk = (uint32_t)mid / g_ext_glyph_blk_size;
    uint32_t off_in_blk = (uint32_t)mid % g_ext_glyph_blk_size;
    if ((int)blk != g_ext_gblk_loaded) {
        BlockDesc bd;
        if (!ext_read_desc(g_ext_glyph_tbl_off, blk, &bd)) return 0;
        if ((int)bd.raw_len > (int)sizeof(g_gblk_dec)) return 0;
        if (bd.comp_len == 0) {
            if (!ext_read_at(bd.off, g_gblk_dec, (int)bd.raw_len)) return 0;
        } else {
            if ((int)bd.comp_len > (int)sizeof(g_gblk_raw)) return 0;
            if (!ext_read_at(bd.off, g_gblk_raw, (int)bd.comp_len)) return 0;
            if (lz4lite_decompress(g_gblk_raw, (int)bd.comp_len, g_gblk_dec, (int)sizeof(g_gblk_dec)) < 0) {
                return 0;
            }
        }
        g_ext_gblk_loaded = (int)blk;
    }
    memcpy(out_bmp, g_gblk_dec + off_in_blk * FONT_CJK_BYTES, FONT_CJK_BYTES);
    return 1;
}

static void invalidate_all_caches(void) {
    g_dict_blk_loaded = -1;
    g_py_blk_loaded = -1;
    g_ext_gblk_loaded = -1;
    font_clear_cache();
}

static void load_sparse_table(uint32_t base_off, uint32_t blk_count,
                              char out[][KEY_PREFIX_LEN], uint32_t max_entries,
                              uint32_t *out_count) {
    /* Read keys in 4 KB chunks into g_dict_raw to minimize startup flash syscalls */
    uint32_t count = 0;
    uint32_t chunk_blks = (uint32_t)(sizeof(g_dict_raw) / KEY_PREFIX_LEN);
    for (uint32_t start = 0; start < blk_count && count < max_entries; start += chunk_blks) {
        uint32_t nblks = blk_count - start;
        if (nblks > chunk_blks) nblks = chunk_blks;
        if (!ext_read_at(base_off + start * KEY_PREFIX_LEN, g_dict_raw, (int)(nblks * KEY_PREFIX_LEN))) {
            break;
        }
        /* Pick every SPARSE_STEP-th block relative to index 0 */
        uint32_t first = (start % SPARSE_STEP == 0) ? 0 : (SPARSE_STEP - (start % SPARSE_STEP));
        for (uint32_t i = first; i < nblks && count < max_entries; i += SPARSE_STEP) {
            memcpy(out[count], g_dict_raw + i * KEY_PREFIX_LEN, KEY_PREFIX_LEN);
            out[count][KEY_PREFIX_LEN - 1] = '\0';
            count++;
        }
    }
    *out_count = count;
}

static void build_sparse_keys(void) {
    load_sparse_table(g_ext_dict_keys_off, g_ext_blk_count,
                      g_dict_sparse_keys, MAX_DICT_SPARSE, &g_dict_sparse_count);
    load_sparse_table(g_ext_py_keys_off, g_ext_py_blk_count,
                      g_py_sparse_keys, MAX_PY_SPARSE, &g_py_sparse_count);
    /* g_dict_raw was reused as scratch buffer, ensure dict block cache stays invalidated */
    g_dict_blk_loaded = -1;
}

static int ext_open(void) {
    unsigned short path16[64];
    Bfile_StrToName_ncpy(path16, "\\\\fls0\\DICT.DAT", 63);
    int h = Bfile_OpenFile_OS(path16, READ, 0);
    if (h < 0) return 0;
    int fsz = Bfile_GetFileSize_OS(h);
    if (fsz < 64) {
        Bfile_CloseFile_OS(h);
        return 0;
    }
    uint8_t hdr[64];
    if (Bfile_ReadFile_OS(h, hdr, 64, 0) != 64) {
        Bfile_CloseFile_OS(h);
        return 0;
    }
    if (hdr[0] != EXT_DICT_MAGIC_0 || hdr[1] != EXT_DICT_MAGIC_1 ||
        hdr[2] != EXT_DICT_MAGIC_2 || hdr[3] != EXT_DICT_MAGIC_3 ||
        read_be32(hdr + 4) != EXT_DICT_VERSION) {
        Bfile_CloseFile_OS(h);
        return 0;
    }
    g_ext_handle = h;
    g_ext_file_size = (uint32_t)fsz;
    g_ext_word_count = read_be32(hdr + 8);
    g_ext_blk_size = read_be32(hdr + 12);
    g_ext_blk_count = read_be32(hdr + 16);
    g_ext_dict_tbl_off = read_be32(hdr + 20);
    g_ext_dict_keys_off = read_be32(hdr + 24);
    g_ext_glyph_count = read_be32(hdr + 28);
    g_ext_glyph_blk_size = read_be32(hdr + 32);
    g_ext_glyph_blk_count = read_be32(hdr + 36);
    g_ext_glyph_cp_off = read_be32(hdr + 40);
    g_ext_glyph_tbl_off = read_be32(hdr + 44);
    g_ext_py_count = read_be32(hdr + 48);
    g_ext_py_blk_count = read_be32(hdr + 52);
    g_ext_py_keys_off = read_be32(hdr + 56);
    g_ext_py_tbl_off = read_be32(hdr + 60);

    if (g_ext_word_count == 0 || g_ext_blk_size == 0 || g_ext_blk_count == 0) {
        Bfile_CloseFile_OS(h);
        g_ext_handle = -1;
        return 0;
    }

    /* Preload glyph codepoint table into RAM once (single flash read, big-endian SH4a direct!) */
    g_ext_glyph_cps_loaded = 0;
    if (g_ext_glyph_count > 0 && g_ext_glyph_count <= MAX_EXT_GLYPH_CPS) {
        int bytes = (int)(g_ext_glyph_count * 2u);
        if (ext_read_at(g_ext_glyph_cp_off, g_ext_glyph_cps, bytes)) {
            g_ext_glyph_cps_loaded = 1;
        }
    }

    /* Preload sparse key indexes for fast 4-syscall binary search */
    build_sparse_keys();

    g_ext_avail = 1;
    return 1;
}

int dict_init(void) {
    g_use_ext = 0;
    g_ext_avail = 0;
    g_ext_handle = -1;
    g_ext_glyph_cps_loaded = 0;
    invalidate_all_caches();
    font_set_ext_glyph_cb(ext_glyph_cb);
    if (ext_open()) g_use_ext = 1;
    return 1;
}

void dict_close(void) {
    if (g_ext_handle >= 0) {
        Bfile_CloseFile_OS(g_ext_handle);
        g_ext_handle = -1;
    }
    g_use_ext = 0;
}

int dict_using_ext(void) { return g_use_ext; }
int dict_ext_available(void) { return g_ext_avail; }

int dict_toggle_source(void) {
    if (!g_ext_avail) return 0;
    g_use_ext = !g_use_ext;
    invalidate_all_caches();
    return 1;
}

uint32_t dict_count(void) {
    return g_use_ext ? g_ext_word_count : g_core_word_count;
}

static uint32_t active_blk_size(void) {
    return g_use_ext ? g_ext_blk_size : DICT_BLOCK_SIZE;
}

static uint32_t active_blk_count(void) {
    return g_use_ext ? g_ext_blk_count : g_core_block_count;
}

int dict_get_word(uint32_t idx, char *out, int out_sz) {
    if (out_sz > 0) out[0] = '\0';
    if (idx >= dict_count()) return 0;
    uint32_t bs = active_blk_size();
    if (!ensure_dict_block(idx / bs)) return 0;
    const uint8_t *rec = get_entry_ptr((int)(idx % bs));
    if (!rec) return 0;
    copy_str_bounded(out, out_sz, (const char *)rec);
    return 1;
}

int dict_get_preview(uint32_t idx, char *word_out, int w_sz, char *zh_out, int z_sz) {
    if (w_sz > 0) word_out[0] = '\0';
    if (z_sz > 0) zh_out[0] = '\0';
    if (idx >= dict_count()) return 0;
    uint32_t bs = active_blk_size();
    if (!ensure_dict_block(idx / bs)) return 0;
    const uint8_t *rec = get_entry_ptr((int)(idx % bs));
    if (!rec) return 0;
    const char *p = (const char *)rec;
    copy_str_bounded(word_out, w_sz, p);
    p += strlen(p) + 1;
    p += strlen(p) + 1;
    copy_str_bounded(zh_out, z_sz, p);
    for (int i = 0; zh_out[i]; i++) {
        if (zh_out[i] == '\n' || zh_out[i] == '\r') zh_out[i] = ' ';
    }
    return 1;
}

int dict_get_entry(uint32_t idx, DictEntry *out) {
    memset(out, 0, sizeof(*out));
    if (idx >= dict_count()) return 0;
    uint32_t bs = active_blk_size();
    if (!ensure_dict_block(idx / bs)) return 0;
    const uint8_t *rec = get_entry_ptr((int)(idx % bs));
    if (!rec) return 0;
    const char *p = (const char *)rec;
    copy_str_bounded(out->word, DICT_MAX_WORD, p); p += strlen(p) + 1;
    copy_str_bounded(out->phon, DICT_MAX_PHON, p); p += strlen(p) + 1;
    copy_str_bounded(out->zh,   DICT_MAX_ZH,   p); p += strlen(p) + 1;
    copy_str_bounded(out->en,   DICT_MAX_EN,   p); p += strlen(p) + 1;
    copy_str_bounded(out->tag,  DICT_MAX_TAG,  p);
    return 1;
}

static int read_block_key(int is_py, uint32_t blk, char out[KEY_PREFIX_LEN]) {
    if (g_use_ext) {
        uint32_t base = is_py ? g_ext_py_keys_off : g_ext_dict_keys_off;
        if (!ext_read_at(base + blk * KEY_PREFIX_LEN, out, KEY_PREFIX_LEN)) return 0;
        out[KEY_PREFIX_LEN - 1] = '\0';
        return 1;
    } else {
        const char (*tbl)[KEY_PREFIX_LEN] = is_py ? g_core_py_keys : g_core_block_keys;
        memcpy(out, tbl[blk], KEY_PREFIX_LEN);
        out[KEY_PREFIX_LEN - 1] = '\0';
        return 1;
    }
}

static uint32_t find_candidate_block(int is_py, uint32_t bc, const char *prefix) {
    uint32_t lo = 0, hi = bc;
    if (g_use_ext) {
        const char (*sp)[KEY_PREFIX_LEN] = is_py ? g_py_sparse_keys : g_dict_sparse_keys;
        uint32_t sp_cnt = is_py ? g_py_sparse_count : g_dict_sparse_count;
        if (sp_cnt > 0) {
            uint32_t slo = 0, shi = sp_cnt;
            while (slo < shi) {
                uint32_t m = slo + ((shi - slo) >> 1);
                if (cmp_str_ci(sp[m], prefix) < 0) slo = m + 1;
                else shi = m;
            }
            lo = (slo > 0) ? ((slo - 1) * SPARSE_STEP) : 0;
            hi = (slo < sp_cnt) ? (slo * SPARSE_STEP + 1) : bc;
            if (hi > bc) hi = bc;
        }
    }

    char kbuf[KEY_PREFIX_LEN];
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        read_block_key(is_py, mid, kbuf);
        if (cmp_str_ci(kbuf, prefix) < 0) lo = mid + 1;
        else hi = mid;
    }
    return (lo > 0) ? (lo - 1) : 0;
}

uint32_t dict_lower_bound(const char *prefix) {
    uint32_t n = dict_count();
    uint32_t bc = active_blk_count();
    uint32_t bs = active_blk_size();
    if (n == 0 || bc == 0 || !prefix || !prefix[0]) return 0;

    int src_id = g_use_ext ? 1 : 0;
    /* FAST PATH: if the currently cached block already brackets `prefix`, 0 flash reads! */
    if (g_dict_blk_loaded >= 0 && g_dict_blk_src == src_id && g_dict_entry_cnt > 0) {
        const char *first = (const char *)get_entry_ptr(0);
        const char *last  = (const char *)get_entry_ptr(g_dict_entry_cnt - 1);
        if (first && last && cmp_str_ci(first, prefix) < 0 && cmp_str_ci(last, prefix) >= 0) {
            uint32_t base = (uint32_t)g_dict_blk_loaded * bs;
            for (int i = 0; i < g_dict_entry_cnt; i++) {
                if (cmp_str_ci((const char *)get_entry_ptr(i), prefix) >= 0) return base + (uint32_t)i;
            }
        }
    }

    uint32_t blk = find_candidate_block(0, bc, prefix);
    for (int step = 0; step < 2 && blk < bc; step++, blk++) {
        if (!ensure_dict_block(blk)) break;
        uint32_t base = blk * bs;
        for (int i = 0; i < g_dict_entry_cnt; i++) {
            if (cmp_str_ci((const char *)get_entry_ptr(i), prefix) >= 0) {
                return base + (uint32_t)i;
            }
        }
    }
    return n > 0 ? n - 1 : 0;
}

int dict_find_exact(const char *word, uint32_t *out_idx) {
    if (!word || !word[0]) return 0;
    uint32_t idx = dict_lower_bound(word);
    if (idx >= dict_count()) return 0;
    char wbuf[DICT_MAX_WORD];
    dict_get_word(idx, wbuf, sizeof(wbuf));
    if (cmp_str_ci(wbuf, word) == 0) {
        if (out_idx) *out_idx = idx;
        return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------------------
 * Pinyin reverse lookup (accelerated with O(1) offsets + sparse keys)
 * --------------------------------------------------------------------------- */
uint32_t dict_py_count(void) {
    return g_use_ext ? g_ext_py_count : g_core_py_count;
}

static uint32_t active_py_blk_count(void) {
    return g_use_ext ? g_ext_py_blk_count : g_core_py_block_count;
}

int dict_py_get(uint32_t py_idx, PinyinHit *out) {
    memset(out, 0, sizeof(*out));
    if (py_idx >= dict_py_count()) return 0;
    uint32_t blk = py_idx / PY_BLOCK_SIZE;
    int idx_in_blk = (int)(py_idx % PY_BLOCK_SIZE);
    if (!ensure_py_block(blk)) return 0;
    if (idx_in_blk >= g_py_entry_cnt) return 0;

    const uint8_t *p = g_py_dec + g_py_entry_off[idx_in_blk];
    out->word_idx = read_be32(p);
    p += 4;
    copy_str_bounded(out->pinyin, (int)sizeof(out->pinyin), (const char *)p);
    p += strlen((const char *)p) + 1;
    copy_str_bounded(out->zh_term, (int)sizeof(out->zh_term), (const char *)p);
    return 1;
}

uint32_t dict_py_lower_bound(const char *prefix) {
    uint32_t n = dict_py_count();
    uint32_t bc = active_py_blk_count();
    if (n == 0 || bc == 0 || !prefix || !prefix[0]) return 0;

    int src_id = g_use_ext ? 1 : 0;
    if (g_py_blk_loaded >= 0 && g_py_blk_src == src_id && g_py_entry_cnt > 0) {
        const char *first = (const char *)(g_py_dec + g_py_entry_off[0] + 4);
        const char *last  = (const char *)(g_py_dec + g_py_entry_off[g_py_entry_cnt - 1] + 4);
        if (cmp_str_ci(first, prefix) < 0 && cmp_str_ci(last, prefix) >= 0) {
            uint32_t base = (uint32_t)g_py_blk_loaded * PY_BLOCK_SIZE;
            for (int i = 0; i < g_py_entry_cnt; i++) {
                if (cmp_str_ci((const char *)(g_py_dec + g_py_entry_off[i] + 4), prefix) >= 0) {
                    return base + (uint32_t)i;
                }
            }
        }
    }

    uint32_t blk = find_candidate_block(1, bc, prefix);
    for (int step = 0; step < 2 && blk < bc; step++, blk++) {
        if (!ensure_py_block(blk)) break;
        uint32_t base = blk * PY_BLOCK_SIZE;
        for (int i = 0; i < g_py_entry_cnt; i++) {
            if (cmp_str_ci((const char *)(g_py_dec + g_py_entry_off[i] + 4), prefix) >= 0) {
                return base + (uint32_t)i;
            }
        }
    }
    return n > 0 ? n - 1 : 0;
}
