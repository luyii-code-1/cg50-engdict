#include <fxcg/display.h>
#include <fxcg/file.h>
#include <fxcg/keyboard.h>
#include <fxcg/system.h>
#include <string.h>
#include "dict_data.h"
#include "ui.h"

#define MCS_DIR  "ENGDICT"
#define MCS_ITEM "MARKS"
#define BM_STORE_MAGIC 0x45444D4Bu /* "EDMK" */

static AppState g_state;

typedef struct {
    uint32_t magic;
    uint32_t count;
    char     words[MAX_BOOKMARKS][DICT_MAX_WORD];
} BookmarkStore;

static BookmarkStore g_bm_store;

static uint32_t active_search_count(const AppState *st) {
    if (st->search_mode == SEARCH_PY) {
        return st->fuzzy_active ? (uint32_t)st->fuzzy_count : dict_py_count();
    }
    if (st->search_mode == SEARCH_PHRASE) return g_phrase_count;
    return dict_count();
}

static void clamp_cursor(AppState *st) {
    if (st->query_cursor < 0) st->query_cursor = 0;
    if (st->query_cursor > st->query_len) st->query_cursor = st->query_len;
}

static void bookmarks_load(AppState *st) {
    int dlen = 0;
    unsigned char dir[] = MCS_DIR;
    unsigned char item[] = MCS_ITEM;
    st->bm_count = 0;
    if (MCSGetDlen2(dir, item, &dlen) == 0 && dlen == (int)sizeof(BookmarkStore)) {
        if (MCSGetData1(0, dlen, &g_bm_store) == 0 &&
            g_bm_store.magic == BM_STORE_MAGIC &&
            g_bm_store.count <= MAX_BOOKMARKS) {
            st->bm_count = (int)g_bm_store.count;
            memcpy(st->bookmarks, g_bm_store.words, sizeof(st->bookmarks));
        }
    }
}

static void bookmarks_save(const AppState *st) {
    unsigned char dir[] = MCS_DIR;
    unsigned char item[] = MCS_ITEM;
    MCS_CreateDirectory(dir);
    g_bm_store.magic = BM_STORE_MAGIC;
    g_bm_store.count = (uint32_t)st->bm_count;
    memcpy(g_bm_store.words, st->bookmarks, sizeof(st->bookmarks));
    MCSPutVar2(dir, item, (int)sizeof(BookmarkStore), &g_bm_store);
}

static void toggle_bookmark(AppState *st, const char *word) {
    if (!word || !word[0]) return;
    ui_invalidate_row_cache();
    for (int i = 0; i < st->bm_count; i++) {
        if (strcmp(st->bookmarks[i], word) == 0) {
            for (int j = i; j < st->bm_count - 1; j++) {
                memcpy(st->bookmarks[j], st->bookmarks[j + 1], DICT_MAX_WORD);
            }
            st->bm_count--;
            if (st->bm_sel >= st->bm_count && st->bm_sel > 0) st->bm_sel--;
            bookmarks_save(st);
            strcpy(st->status_msg, "已取消收藏");
            return;
        }
    }
    if (st->bm_count < MAX_BOOKMARKS) {
        strncpy(st->bookmarks[st->bm_count], word, DICT_MAX_WORD - 1);
        st->bookmarks[st->bm_count][DICT_MAX_WORD - 1] = '\0';
        st->bm_count++;
        bookmarks_save(st);
        strcpy(st->status_msg, "已加入收藏");
    } else {
        strcpy(st->status_msg, "收藏夹已满");
    }
}

static void push_history(AppState *st, const char *word) {
    if (!word || !word[0]) return;
    for (int i = 0; i < st->hist_count; i++) {
        if (strcmp(st->history[i], word) == 0) {
            if (i == 0) return;
            char tmp[DICT_MAX_WORD];
            memcpy(tmp, st->history[i], DICT_MAX_WORD);
            for (int j = i; j > 0; j--) memcpy(st->history[j], st->history[j - 1], DICT_MAX_WORD);
            memcpy(st->history[0], tmp, DICT_MAX_WORD);
            return;
        }
    }
    int limit = st->hist_count < MAX_HISTORY ? st->hist_count : MAX_HISTORY - 1;
    for (int j = limit; j > 0; j--) memcpy(st->history[j], st->history[j - 1], DICT_MAX_WORD);
    strncpy(st->history[0], word, DICT_MAX_WORD - 1);
    st->history[0][DICT_MAX_WORD - 1] = '\0';
    if (st->hist_count < MAX_HISTORY) st->hist_count++;
}

static void ensure_list_scroll(uint32_t sel, uint32_t *scroll_top, uint32_t total, uint32_t vis) {
    if (sel < *scroll_top) *scroll_top = sel;
    else if (sel >= *scroll_top + vis) *scroll_top = sel - vis + 1;
    if (total > vis && *scroll_top > total - vis) *scroll_top = total - vis;
    if (total <= vis) *scroll_top = 0;
}

static int py_prefix_match_ci(const char *py, const char *prefix) {
    while (*prefix) {
        int a = (unsigned char)*py++;
        int b = (unsigned char)*prefix++;
        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b) return 0;
    }
    return 1;
}

static int fuzzy_contains_word(const FuzzyHit *arr, int cnt, uint32_t word_idx) {
    for (int i = 0; i < cnt; i++) {
        if (arr[i].hit.word_idx == word_idx) return 1;
    }
    return 0;
}

static int refresh_search_py_fuzzy(AppState *st) {
    if (!st->fuzzy_py || st->query_len < 2) return 0;

    int cnt = 0;
    uint32_t py_total = dict_py_count();
    uint32_t exact_lb = dict_py_lower_bound(st->query);

    /* Step 1: collect up to LIST_ROWS exact prefix matches first */
    int exact_cnt = 0;
    for (uint32_t i = exact_lb; i < py_total && exact_cnt < LIST_ROWS; i++) {
        PinyinHit h;
        if (!dict_py_get(i, &h)) break;
        if (!py_prefix_match_ci(h.pinyin, st->query)) break;
        if (!fuzzy_contains_word(st->fuzzy_hits, cnt, h.word_idx)) {
            st->fuzzy_hits[cnt].hit = h;
            st->fuzzy_hits[cnt].is_fuzzy = 0;
            cnt++;
        }
        exact_cnt++;
    }
    /* Fast path: when exact matches already fill a full page, skip all fuzzy flash reads */
    if (exact_cnt >= LIST_ROWS) return 0;

    /* Step 2: probe bounded prioritized fuzzy variants */
    char variants[MAX_FUZZY_VARIANTS][MAX_FUZZY_LEN];
    int vcnt = fuzzy_py_gen_variants(st->query, variants, MAX_FUZZY_VARIANTS);
    int fuzzy_only = 0;

    for (int v = 0; v < vcnt && cnt < MAX_FUZZY_HITS; v++) {
        uint32_t vlb = dict_py_lower_bound(variants[v]);
        int added_this_var = 0;
        for (uint32_t i = vlb; i < py_total && added_this_var < 4 && cnt < MAX_FUZZY_HITS; i++) {
            PinyinHit h;
            if (!dict_py_get(i, &h)) break;
            if (!py_prefix_match_ci(h.pinyin, variants[v])) break;
            if (!fuzzy_contains_word(st->fuzzy_hits, cnt, h.word_idx)) {
                st->fuzzy_hits[cnt].hit = h;
                st->fuzzy_hits[cnt].is_fuzzy = 1;
                cnt++;
                fuzzy_only++;
                added_this_var++;
            }
        }
    }

    if (fuzzy_only > 0) {
        st->fuzzy_count = cnt;
        st->fuzzy_active = 1;
        st->sel_idx = 0;
        st->scroll_top = 0;
        ui_invalidate_row_cache();
        return 1;
    }
    return 0;
}

static void refresh_search(AppState *st) {
    st->lemma.found = 0;
    st->lemma.base_word[0] = '\0';
    st->lemma_zh[0] = '\0';
    st->lemma_focused = 0;
    st->fuzzy_active = 0;
    st->fuzzy_count = 0;

    if (st->search_mode == SEARCH_PY) {
        if (refresh_search_py_fuzzy(st)) {
            return;
        }
    }

    uint32_t total = active_search_count(st);
    if (total == 0) {
        st->sel_idx = 0;
        st->scroll_top = 0;
        return;
    }

    uint32_t idx = 0;
    if (st->search_mode == SEARCH_PY) {
        idx = dict_py_lower_bound(st->query);
    } else if (st->search_mode == SEARCH_PHRASE) {
        idx = phrase_lower_bound(st->query);
    } else {
        idx = dict_lower_bound(st->query);
    }
    if (idx >= total) idx = total - 1;
    st->sel_idx = idx;
    st->scroll_top = idx;

    if (st->search_mode == SEARCH_EN && st->query_len >= 2) {
        char wbuf[DICT_MAX_WORD];
        int is_exact = 0;
        if (dict_get_word(idx, wbuf, sizeof(wbuf))) {
            is_exact = (strcasecmp(wbuf, st->query) == 0);
        }
        if (lemma_resolve(st->query, &st->lemma)) {
            char tmpw[DICT_MAX_WORD];
            dict_get_preview(st->lemma.base_idx, tmpw, sizeof(tmpw),
                             st->lemma_zh, sizeof(st->lemma_zh));
            st->lemma_focused = is_exact ? 0 : 1;
        }
    }

    uint32_t vis = (st->search_mode == SEARCH_EN && st->lemma.found) ? (LIST_ROWS - 1) : LIST_ROWS;
    if (total > vis && st->scroll_top > total - vis) {
        st->scroll_top = total - vis;
    }
}

static void open_detail(AppState *st, uint32_t idx, AppView from_view) {
    if (idx >= dict_count()) return;
    st->prev_view = from_view;
    st->cur_idx = idx;
    st->cur_is_phrase = 0;
    st->detail_scroll = 0;
    st->status_msg[0] = '\0';
    dict_get_entry(idx, &st->cur_entry);
    st->detail_phrase_cnt = phrase_find_for_word(st->cur_entry.word, st->detail_phrases, MAX_DETAIL_PHR);
    ui_compute_detail_metrics(st);
    push_history(st, st->cur_entry.word);
    st->view = VIEW_DETAIL;
}

static void open_phrase_detail(AppState *st, uint32_t pidx, AppView from_view) {
    PhraseEntry pe;
    if (!phrase_get(pidx, &pe)) return;
    st->prev_view = from_view;
    st->cur_idx = pidx;
    st->cur_is_phrase = 1;
    st->detail_scroll = 0;
    st->status_msg[0] = '\0';
    memset(&st->cur_entry, 0, sizeof(st->cur_entry));
    strncpy(st->cur_entry.word, pe.phrase, DICT_MAX_WORD - 1);
    strncpy(st->cur_entry.zh, pe.zh, DICT_MAX_ZH - 1);
    strcpy(st->cur_entry.tag, "phrase");
    st->detail_phrase_cnt = 0;
    ui_compute_detail_metrics(st);
    st->view = VIEW_DETAIL;
}

static void suppress_os_status_area(void) {
    /* Clear all OS status flags AND disable status bar so OS never overwrites y=0..23 */
    DefineStatusAreaFlags(DSA_CLEAR, 0, 0, 0);
    EnableStatusArea(3);
}

static void apply_alpha_mode(const AppState *st) {
    /*
     * Keep OS setup 0x14 at 0x00 (normal mode) instead of forcing 0x88 alpha-lock!
     * We decode raw physical letter keys directly in key_to_search_char(), so
     * SHIFT and SHIFT+AC/ON (PowerOff) work natively without fighting the OS.
     */
    (void)st;
    SetSetupSetting((unsigned int)0x14, 0x00);
}

static void do_power_off(AppState *st) {
    st->power_confirm = 0;
    SetSetupSetting((unsigned int)0x14, 0x00);
    DefineStatusAreaFlags(DSA_SETDEFAULT, 0, 0, 0);
    EnableStatusArea(0);
    PowerOff(1);
    /* Resumes here when powered back on */
    suppress_os_status_area();
    SetSetupSetting((unsigned int)0x14, 0x00);
}

static void quit_handler(void) {
    SetSetupSetting((unsigned int)0x14, 0x00);
    DefineStatusAreaFlags(DSA_SETDEFAULT, 0, 0, 0);
    EnableStatusArea(0);
    FrameColor(0, 0);
    dict_close();
}

static int key_to_search_char(int key) {
    /* Already translated alpha keys (if user pressed ALPHA) */
    if (key >= KEY_CHAR_A && key <= KEY_CHAR_Z) return key + 32;
    if (key >= KEY_CHAR_LOWER_A && key <= KEY_CHAR_LOWER_Z) return key;
    if (key == KEY_CHAR_SPACE) return ' ';
    if (key == KEY_CHAR_PMINUS || key == KEY_ALPHA_MINUS) return '-';

    /* Direct fx-CG50 physical key -> lowercase letter mapping (matches red legends!) */
    switch (key) {
        case KEY_CTRL_XTT:    return 'a'; /* X,θ,T */
        case KEY_CHAR_LOG:    return 'b'; /* log */
        case KEY_CHAR_LN:     return 'c'; /* ln */
        case KEY_CHAR_SIN:    return 'd'; /* sin */
        case KEY_CHAR_COS:    return 'e'; /* cos */
        case KEY_CHAR_TAN:    return 'f'; /* tan */
        case KEY_CHAR_FRAC:   return 'g'; /* a b/c */
        case KEY_CTRL_FD:     return 'h'; /* F<->D */
        case KEY_CHAR_LPAR:   return 'i'; /* ( */
        case KEY_CHAR_RPAR:   return 'j'; /* ) */
        case KEY_CHAR_COMMA:  return 'k'; /* , */
        case KEY_CHAR_STORE:  return 'l'; /* -> */
        case KEY_CHAR_7:      return 'm'; /* 7 */
        case KEY_CHAR_8:      return 'n'; /* 8 */
        case KEY_CHAR_9:      return 'o'; /* 9 */
        case KEY_CHAR_4:      return 'p'; /* 4 */
        case KEY_CHAR_5:      return 'q'; /* 5 */
        case KEY_CHAR_6:      return 'r'; /* 6 */
        case KEY_CHAR_MULT:   return 's'; /* x */
        case KEY_CHAR_DIV:    return 't'; /* / */
        case KEY_CHAR_1:      return 'u'; /* 1 */
        case KEY_CHAR_2:      return 'v'; /* 2 */
        case KEY_CHAR_3:      return 'w'; /* 3 */
        case KEY_CHAR_PLUS:   return 'x'; /* + */
        case KEY_CHAR_MINUS:  return 'y'; /* - */
        case KEY_CHAR_0:      return 'z'; /* 0 */
        case KEY_CHAR_DP:     return ' '; /* . (SPACE legend) */
    }
    return 0;
}

static int query_has_space(const AppState *st) {
    for (int i = 0; i < st->query_len; i++) {
        if (st->query[i] == ' ') return 1;
    }
    return 0;
}

static DirtyMode handle_search_key(AppState *st, int key, uint32_t *out_prev_sel) {
    uint32_t total = active_search_count(st);
    uint32_t old_sel = st->sel_idx;
    uint32_t old_top = st->scroll_top;
    int old_lemma = st->lemma.found;
    uint32_t old_lemma_idx = st->lemma.base_idx;
    int old_lfocus = st->lemma_focused;
    int old_fuz_active = st->fuzzy_active;
    uint32_t vis = (st->search_mode == SEARCH_EN && st->lemma.found) ? (LIST_ROWS - 1) : LIST_ROWS;
    *out_prev_sel = old_sel;

    clamp_cursor(st);

    int had_pwr = st->power_confirm;
    if (key != KEY_CTRL_F6) {
        st->power_confirm = 0;
    }

    int ch = key_to_search_char(key);
    if (ch) {
        if (st->query_len >= MAX_QUERY) return had_pwr ? DIRTY_ALL : DIRTY_NONE;
        /* Ignore leading spaces */
        if (ch == ' ' && st->query_cursor == 0) return had_pwr ? DIRTY_ALL : DIRTY_NONE;
        for (int i = st->query_len; i >= st->query_cursor; i--) {
            st->query[i + 1] = st->query[i];
        }
        st->query[st->query_cursor++] = (char)ch;
        st->query_len++;

        /* Auto-switch EN -> PHRASE as soon as user types a space! */
        if (ch == ' ' && st->search_mode == SEARCH_EN) {
            st->search_mode = SEARCH_PHRASE;
            ui_invalidate_row_cache();
            refresh_search(st);
            return DIRTY_ALL;
        }

        if (had_pwr) {
            refresh_search(st);
            return DIRTY_ALL;
        }
        ui_render_dirty(st, DIRTY_INPUT, old_sel);
        refresh_search(st);
        return (st->fuzzy_active || old_fuz_active ||
                st->scroll_top != old_top || st->sel_idx != old_sel ||
                st->lemma.found != old_lemma || st->lemma.base_idx != old_lemma_idx ||
                st->lemma_focused != old_lfocus)
                   ? DIRTY_LIST : DIRTY_NONE;
    }

    switch (key) {
        case KEY_CTRL_LEFT:
            if (st->query_cursor <= 0) return had_pwr ? DIRTY_ALL : DIRTY_NONE;
            st->query_cursor--;
            return had_pwr ? DIRTY_ALL : DIRTY_INPUT;
        case KEY_CTRL_RIGHT:
            if (st->query_cursor >= st->query_len) return had_pwr ? DIRTY_ALL : DIRTY_NONE;
            st->query_cursor++;
            return had_pwr ? DIRTY_ALL : DIRTY_INPUT;
        case KEY_CTRL_DEL:
            if (st->query_cursor == 0) return had_pwr ? DIRTY_ALL : DIRTY_NONE;
            for (int i = st->query_cursor - 1; i < st->query_len; i++) {
                st->query[i] = st->query[i + 1];
            }
            st->query_cursor--;
            st->query_len--;
            if (had_pwr) {
                refresh_search(st);
                return DIRTY_ALL;
            }
            ui_render_dirty(st, DIRTY_INPUT, old_sel);
            refresh_search(st);
            return (st->fuzzy_active || old_fuz_active ||
                    st->scroll_top != old_top || st->sel_idx != old_sel ||
                    st->lemma.found != old_lemma || st->lemma.base_idx != old_lemma_idx ||
                    st->lemma_focused != old_lfocus)
                       ? DIRTY_LIST : DIRTY_NONE;
        case KEY_CTRL_AC:
            if (st->query_len == 0 && st->sel_idx == 0 && !st->lemma.found) {
                return had_pwr ? DIRTY_ALL : DIRTY_NONE;
            }
            st->query_len = 0;
            st->query_cursor = 0;
            st->query[0] = '\0';
            refresh_search(st);
            return DIRTY_ALL;
        case KEY_CTRL_F1:
            st->search_mode = (st->search_mode == SEARCH_PY) ? SEARCH_EN : SEARCH_PY;
            st->query_len = 0;
            st->query_cursor = 0;
            st->query[0] = '\0';
            ui_invalidate_row_cache();
            refresh_search(st);
            return DIRTY_ALL;
        case KEY_CTRL_F2:
            if (st->search_mode == SEARCH_PHRASE) {
                st->search_mode = SEARCH_EN;
                if (query_has_space(st)) {
                    st->query_len = 0;
                    st->query_cursor = 0;
                    st->query[0] = '\0';
                }
            } else {
                st->search_mode = SEARCH_PHRASE;
                if (st->query_len > 0 && st->query[0] == ' ') {
                    st->query_len = 0;
                    st->query_cursor = 0;
                    st->query[0] = '\0';
                }
            }
            clamp_cursor(st);
            ui_invalidate_row_cache();
            refresh_search(st);
            return DIRTY_ALL;
        case KEY_CTRL_UP:
            if (st->lemma_focused) return had_pwr ? DIRTY_ALL : DIRTY_NONE;
            if (st->search_mode == SEARCH_EN && st->lemma.found && st->sel_idx == st->scroll_top) {
                st->lemma_focused = 1;
                return had_pwr ? DIRTY_ALL : DIRTY_ROW_PAIR;
            }
            if (st->sel_idx == 0) return had_pwr ? DIRTY_ALL : DIRTY_NONE;
            st->sel_idx--;
            ensure_list_scroll(st->sel_idx, &st->scroll_top, total, vis);
            if (had_pwr) return DIRTY_ALL;
            return (st->scroll_top == old_top) ? DIRTY_ROW_PAIR : DIRTY_LIST;
        case KEY_CTRL_DOWN:
            if (st->lemma_focused) {
                st->lemma_focused = 0;
                return had_pwr ? DIRTY_ALL : DIRTY_ROW_PAIR;
            }
            if (total == 0 || st->sel_idx + 1 >= total) return had_pwr ? DIRTY_ALL : DIRTY_NONE;
            st->sel_idx++;
            ensure_list_scroll(st->sel_idx, &st->scroll_top, total, vis);
            if (had_pwr) return DIRTY_ALL;
            return (st->scroll_top == old_top) ? DIRTY_ROW_PAIR : DIRTY_LIST;
        case KEY_CTRL_PAGEUP:
            st->lemma_focused = 0;
            if (st->sel_idx == 0) return had_pwr ? DIRTY_ALL : DIRTY_NONE;
            if (st->sel_idx >= vis) st->sel_idx -= vis;
            else st->sel_idx = 0;
            ensure_list_scroll(st->sel_idx, &st->scroll_top, total, vis);
            return had_pwr ? DIRTY_ALL : DIRTY_LIST;
        case KEY_CTRL_PAGEDOWN:
            st->lemma_focused = 0;
            if (total == 0 || st->sel_idx + 1 >= total) return had_pwr ? DIRTY_ALL : DIRTY_NONE;
            if (st->sel_idx + vis < total) st->sel_idx += vis;
            else st->sel_idx = total - 1;
            ensure_list_scroll(st->sel_idx, &st->scroll_top, total, vis);
            return had_pwr ? DIRTY_ALL : DIRTY_LIST;
        case KEY_CTRL_EXE:
            if (st->search_mode == SEARCH_EN && st->lemma.found && st->lemma_focused) {
                open_detail(st, st->lemma.base_idx, VIEW_SEARCH);
                strncpy(st->status_msg, lemma_kind_label(st->lemma.kind), sizeof(st->status_msg) - 1);
                st->status_msg[sizeof(st->status_msg) - 1] = '\0';
                return DIRTY_ALL;
            }
            if (st->search_mode == SEARCH_PY) {
                if (st->fuzzy_active) {
                    if (st->sel_idx < (uint32_t)st->fuzzy_count) {
                        open_detail(st, st->fuzzy_hits[st->sel_idx].hit.word_idx, VIEW_SEARCH);
                        return DIRTY_ALL;
                    }
                } else {
                    PinyinHit hit;
                    if (dict_py_get(st->sel_idx, &hit)) {
                        open_detail(st, hit.word_idx, VIEW_SEARCH);
                        return DIRTY_ALL;
                    }
                }
            } else if (st->search_mode == SEARCH_PHRASE) {
                open_phrase_detail(st, st->sel_idx, VIEW_SEARCH);
                return DIRTY_ALL;
            } else {
                open_detail(st, st->sel_idx, VIEW_SEARCH);
                return DIRTY_ALL;
            }
            return had_pwr ? DIRTY_ALL : DIRTY_NONE;
        case KEY_CTRL_F3:
            if (st->search_mode == SEARCH_PY) {
                st->fuzzy_py = !st->fuzzy_py;
                ui_invalidate_row_cache();
                refresh_search(st);
                return DIRTY_ALL;
            }
            if (st->query_len > 0 && st->query[0] >= 'a' && st->query[0] <= 'z') {
                st->az_sel = st->query[0] - 'a';
            }
            st->view = VIEW_AZ_JUMP;
            return DIRTY_ALL;
        case KEY_CTRL_F4:
            st->bm_sel = 0;
            st->bm_scroll = 0;
            st->view = VIEW_BOOKMARKS;
            return DIRTY_ALL;
        case KEY_CTRL_F5:
            st->hist_sel = 0;
            st->hist_scroll = 0;
            st->view = VIEW_HISTORY;
            return DIRTY_ALL;
        case KEY_CTRL_F6:
            if (st->query_len == 0) {
                if (st->power_confirm) {
                    do_power_off(st);
                    return DIRTY_ALL;
                }
                st->power_confirm = 1;
                return DIRTY_ALL;
            }
            st->power_confirm = 0;
            st->query_len = 0;
            st->query_cursor = 0;
            st->query[0] = '\0';
            refresh_search(st);
            return DIRTY_ALL;
        case KEY_CTRL_QUIT:
            do_power_off(st);
            return DIRTY_ALL;
        case KEY_CTRL_OPTN:
            if (dict_toggle_source()) {
                ui_invalidate_row_cache();
                refresh_search(st);
                return DIRTY_ALL;
            }
            return had_pwr ? DIRTY_ALL : DIRTY_NONE;
        case KEY_CTRL_SHIFT:
        case KEY_CTRL_ALPHA:
        case KEY_CTRL_SETUP:
        case KEY_CTRL_CAPTURE:
        case KEY_CTRL_CLIP:
        case KEY_CTRL_PASTE:
        case KEY_CTRL_CATALOG:
        case KEY_CTRL_FORMAT:
        case KEY_CTRL_INS:
        case KEY_CTRL_PRGM:
            /* Safely absorb stray SHIFT/ALPHA modifier combos and heal header if OS touched y=0..23 */
            return had_pwr ? DIRTY_ALL : DIRTY_HEADER;
    }
    return had_pwr ? DIRTY_ALL : DIRTY_NONE;
}

static DirtyMode handle_detail_key(AppState *st, int key) {
    uint32_t total = st->cur_is_phrase ? g_phrase_count : dict_count();
    int had_msg = (st->status_msg[0] != '\0');
    st->status_msg[0] = '\0';

    int max_scroll = st->detail_total_lines - 6;
    if (max_scroll < 0) max_scroll = 0;

    switch (key) {
        case KEY_CTRL_UP:
            if (st->detail_scroll <= 0) return had_msg ? DIRTY_DETAIL_BODY : DIRTY_NONE;
            st->detail_scroll--;
            return DIRTY_DETAIL_BODY;
        case KEY_CTRL_DOWN:
            if (st->detail_scroll >= max_scroll) return had_msg ? DIRTY_DETAIL_BODY : DIRTY_NONE;
            st->detail_scroll++;
            return DIRTY_DETAIL_BODY;
        case KEY_CTRL_LEFT:
        case KEY_CTRL_F1:
            if (st->cur_idx > 0) {
                if (st->cur_is_phrase) open_phrase_detail(st, st->cur_idx - 1, st->prev_view);
                else open_detail(st, st->cur_idx - 1, st->prev_view);
                return DIRTY_ALL;
            }
            return had_msg ? DIRTY_DETAIL_BODY : DIRTY_NONE;
        case KEY_CTRL_RIGHT:
        case KEY_CTRL_F2:
            if (total > 0 && st->cur_idx + 1 < total) {
                if (st->cur_is_phrase) open_phrase_detail(st, st->cur_idx + 1, st->prev_view);
                else open_detail(st, st->cur_idx + 1, st->prev_view);
                return DIRTY_ALL;
            }
            return had_msg ? DIRTY_DETAIL_BODY : DIRTY_NONE;
        case KEY_CTRL_F3:
            if (!st->cur_is_phrase) {
                toggle_bookmark(st, st->cur_entry.word);
                return DIRTY_ALL;
            }
            return DIRTY_NONE;
        case KEY_CTRL_F4:
            if (!st->cur_is_phrase && st->detail_phrase_cnt > 0) {
                /* Jump straight to phrase search filtered by "<word> " */
                int wl = (int)strlen(st->cur_entry.word);
                if (wl > MAX_QUERY - 1) wl = MAX_QUERY - 1;
                memcpy(st->query, st->cur_entry.word, (size_t)wl);
                st->query[wl] = ' ';
                st->query[wl + 1] = '\0';
                st->query_len = wl + 1;
                st->query_cursor = st->query_len;
                st->search_mode = SEARCH_PHRASE;
                ui_invalidate_row_cache();
                refresh_search(st);
                st->view = VIEW_SEARCH;
                return DIRTY_ALL;
            }
            return had_msg ? DIRTY_DETAIL_BODY : DIRTY_NONE;
        case KEY_CTRL_F5:
            if (dict_toggle_source()) {
                ui_invalidate_row_cache();
                if (!st->cur_is_phrase) {
                    uint32_t new_idx = 0;
                    if (dict_find_exact(st->cur_entry.word, &new_idx)) {
                        open_detail(st, new_idx, st->prev_view);
                    } else {
                        refresh_search(st);
                        st->view = VIEW_SEARCH;
                    }
                }
                return DIRTY_ALL;
            }
            return DIRTY_NONE;
        case KEY_CTRL_F6:
        case KEY_CTRL_EXIT:
        case KEY_CTRL_AC:
            st->view = st->prev_view;
            return DIRTY_ALL;
    }
    return had_msg ? DIRTY_DETAIL_BODY : DIRTY_NONE;
}

static DirtyMode handle_az_key(AppState *st, int key, uint32_t *out_prev_sel) {
    *out_prev_sel = (uint32_t)st->az_sel;
    switch (key) {
        case KEY_CTRL_LEFT:
            if (st->az_sel > 0) { st->az_sel--; return DIRTY_AZ_PAIR; }
            return DIRTY_NONE;
        case KEY_CTRL_RIGHT:
            if (st->az_sel < 25) { st->az_sel++; return DIRTY_AZ_PAIR; }
            return DIRTY_NONE;
        case KEY_CTRL_UP:
            if (st->az_sel >= 7) { st->az_sel -= 7; return DIRTY_AZ_PAIR; }
            return DIRTY_NONE;
        case KEY_CTRL_DOWN:
            if (st->az_sel + 7 < 26) { st->az_sel += 7; return DIRTY_AZ_PAIR; }
            return DIRTY_NONE;
        case KEY_CTRL_EXE:
        case KEY_CTRL_F1:
            st->query[0] = (char)('a' + st->az_sel);
            st->query[1] = '\0';
            st->query_len = 1;
            st->query_cursor = 1;
            refresh_search(st);
            st->view = VIEW_SEARCH;
            return DIRTY_ALL;
        case KEY_CTRL_F6:
        case KEY_CTRL_EXIT:
            st->view = VIEW_SEARCH;
            return DIRTY_ALL;
    }
    return DIRTY_NONE;
}

static DirtyMode handle_bookmarks_key(AppState *st, int key, uint32_t *out_prev_sel) {
    *out_prev_sel = (uint32_t)st->bm_sel;
    int old_top = st->bm_scroll;
    switch (key) {
        case KEY_CTRL_UP:
            if (st->bm_sel <= 0) return DIRTY_NONE;
            st->bm_sel--;
            {
                uint32_t s = (uint32_t)st->bm_scroll;
                ensure_list_scroll((uint32_t)st->bm_sel, &s, (uint32_t)st->bm_count, LIST_ROWS);
                st->bm_scroll = (int)s;
            }
            return (st->bm_scroll == old_top) ? DIRTY_ROW_PAIR : DIRTY_ALL;
        case KEY_CTRL_DOWN:
            if (st->bm_sel + 1 >= st->bm_count) return DIRTY_NONE;
            st->bm_sel++;
            {
                uint32_t s = (uint32_t)st->bm_scroll;
                ensure_list_scroll((uint32_t)st->bm_sel, &s, (uint32_t)st->bm_count, LIST_ROWS);
                st->bm_scroll = (int)s;
            }
            return (st->bm_scroll == old_top) ? DIRTY_ROW_PAIR : DIRTY_ALL;
        case KEY_CTRL_EXE:
        case KEY_CTRL_F1:
            if (st->bm_count > 0) {
                uint32_t idx = 0;
                if (dict_find_exact(st->bookmarks[st->bm_sel], &idx)) {
                    open_detail(st, idx, VIEW_BOOKMARKS);
                    return DIRTY_ALL;
                }
            }
            return DIRTY_NONE;
        case KEY_CTRL_F2:
        case KEY_CTRL_DEL:
            if (st->bm_count > 0) {
                toggle_bookmark(st, st->bookmarks[st->bm_sel]);
                uint32_t s = (uint32_t)st->bm_scroll;
                ensure_list_scroll((uint32_t)st->bm_sel, &s, (uint32_t)st->bm_count, LIST_ROWS);
                st->bm_scroll = (int)s;
                return DIRTY_ALL;
            }
            return DIRTY_NONE;
        case KEY_CTRL_F6:
        case KEY_CTRL_EXIT:
            st->view = VIEW_SEARCH;
            return DIRTY_ALL;
    }
    return DIRTY_NONE;
}

static DirtyMode handle_history_key(AppState *st, int key, uint32_t *out_prev_sel) {
    *out_prev_sel = (uint32_t)st->hist_sel;
    int old_top = st->hist_scroll;
    switch (key) {
        case KEY_CTRL_UP:
            if (st->hist_sel <= 0) return DIRTY_NONE;
            st->hist_sel--;
            {
                uint32_t s = (uint32_t)st->hist_scroll;
                ensure_list_scroll((uint32_t)st->hist_sel, &s, (uint32_t)st->hist_count, LIST_ROWS);
                st->hist_scroll = (int)s;
            }
            return (st->hist_scroll == old_top) ? DIRTY_ROW_PAIR : DIRTY_ALL;
        case KEY_CTRL_DOWN:
            if (st->hist_sel + 1 >= st->hist_count) return DIRTY_NONE;
            st->hist_sel++;
            {
                uint32_t s = (uint32_t)st->hist_scroll;
                ensure_list_scroll((uint32_t)st->hist_sel, &s, (uint32_t)st->hist_count, LIST_ROWS);
                st->hist_scroll = (int)s;
            }
            return (st->hist_scroll == old_top) ? DIRTY_ROW_PAIR : DIRTY_ALL;
        case KEY_CTRL_EXE:
        case KEY_CTRL_F1:
            if (st->hist_count > 0) {
                uint32_t idx = 0;
                if (dict_find_exact(st->history[st->hist_sel], &idx)) {
                    open_detail(st, idx, VIEW_HISTORY);
                    return DIRTY_ALL;
                }
            }
            return DIRTY_NONE;
        case KEY_CTRL_F2:
        case KEY_CTRL_DEL:
            if (st->hist_count == 0) return DIRTY_NONE;
            st->hist_count = 0;
            st->hist_sel = 0;
            st->hist_scroll = 0;
            ui_invalidate_row_cache();
            return DIRTY_ALL;
        case KEY_CTRL_F6:
        case KEY_CTRL_EXIT:
            st->view = VIEW_SEARCH;
            return DIRTY_ALL;
    }
    return DIRTY_NONE;
}

int main(void) {
    Bdisp_EnableColor(1);
    suppress_os_status_area();
    SetQuitHandler(quit_handler);

    memset(&g_state, 0, sizeof(g_state));
    g_state.view = VIEW_SEARCH;
    g_state.prev_view = VIEW_SEARCH;
    g_state.search_mode = SEARCH_EN;
    g_state.alpha_lock = 1;
    g_state.fuzzy_py = 1;

    dict_init();
    bookmarks_load(&g_state);
    refresh_search(&g_state);

    int key;
    DirtyMode dirty = DIRTY_ALL;
    uint32_t prev_sel = 0;

    while (1) {
        if (dirty != DIRTY_NONE) {
            suppress_os_status_area();
            ui_render_dirty(&g_state, dirty, prev_sel);
        }
        apply_alpha_mode(&g_state);
        GetKey(&key);
        suppress_os_status_area();

        if (key == KEY_CTRL_QUIT) {
            do_power_off(&g_state);
            dirty = DIRTY_ALL;
            continue;
        }

        prev_sel = g_state.sel_idx;
        switch (g_state.view) {
            case VIEW_SEARCH:    dirty = handle_search_key(&g_state, key, &prev_sel);    break;
            case VIEW_DETAIL:    dirty = handle_detail_key(&g_state, key);               break;
            case VIEW_AZ_JUMP:   dirty = handle_az_key(&g_state, key, &prev_sel);        break;
            case VIEW_BOOKMARKS: dirty = handle_bookmarks_key(&g_state, key, &prev_sel); break;
            case VIEW_HISTORY:   dirty = handle_history_key(&g_state, key, &prev_sel);   break;
        }
    }
    return 0;
}
