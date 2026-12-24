#include <fxcg/display.h>
#include <fxcg/file.h>
#include <fxcg/keyboard.h>
#include <fxcg/rtc.h>
#include <fxcg/system.h>
#include <string.h>
#include "dict_data.h"
#include "ui.h"

#define MCS_DIR  "ENGDICT"
#define MCS_ITEM "MARKS"

static AppState g_state;

/* Persistent bookmark format in Casio MCS Main Memory (4-byte aligned size) */
typedef struct {
    uint32_t magic;
    uint32_t count;
    char     words[MAX_BOOKMARKS][DICT_MAX_WORD];
} BookmarkStore;

static BookmarkStore g_bm_store;
#define BM_STORE_MAGIC 0x45444D4Bu /* "EDMK" */

static void bookmarks_load(AppState *st) {
    int dlen = 0;
    unsigned char dir[]  = MCS_DIR;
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
    unsigned char dir[]  = MCS_DIR;
    unsigned char item[] = MCS_ITEM;
    MCS_CreateDirectory(dir);
    g_bm_store.magic = BM_STORE_MAGIC;
    g_bm_store.count = (uint32_t)st->bm_count;
    memcpy(g_bm_store.words, st->bookmarks, sizeof(st->bookmarks));
    MCSPutVar2(dir, item, (int)sizeof(BookmarkStore), &g_bm_store);
}

static void toggle_bookmark(AppState *st, const char *word) {
    if (!word || !word[0]) return;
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
        strcpy(st->status_msg, "已加入收藏 ★");
    } else {
        strcpy(st->status_msg, "收藏夹已满");
    }
}

static void push_history(AppState *st, const char *word) {
    if (!word || !word[0]) return;
    for (int i = 0; i < st->hist_count; i++) {
        if (strcmp(st->history[i], word) == 0) {
            /* Move to front */
            char tmp[DICT_MAX_WORD];
            memcpy(tmp, st->history[i], DICT_MAX_WORD);
            for (int j = i; j > 0; j--) {
                memcpy(st->history[j], st->history[j - 1], DICT_MAX_WORD);
            }
            memcpy(st->history[0], tmp, DICT_MAX_WORD);
            return;
        }
    }
    int limit = st->hist_count < MAX_HISTORY ? st->hist_count : MAX_HISTORY - 1;
    for (int j = limit; j > 0; j--) {
        memcpy(st->history[j], st->history[j - 1], DICT_MAX_WORD);
    }
    strncpy(st->history[0], word, DICT_MAX_WORD - 1);
    st->history[0][DICT_MAX_WORD - 1] = '\0';
    if (st->hist_count < MAX_HISTORY) st->hist_count++;
}

static uint32_t rng_next(AppState *st) {
    uint32_t x = st->quiz_rng;
    if (x == 0) x = 0x12345678u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    st->quiz_rng = x;
    return x;
}

static void ensure_list_scroll(uint32_t sel, uint32_t *scroll_top, uint32_t total, uint32_t vis) {
    if (sel < *scroll_top) {
        *scroll_top = sel;
    } else if (sel >= *scroll_top + vis) {
        *scroll_top = sel - vis + 1;
    }
    if (total > vis && *scroll_top > total - vis) {
        *scroll_top = total - vis;
    }
    if (total <= vis) *scroll_top = 0;
}

static void refresh_search(AppState *st) {
    uint32_t total = dict_count();
    if (total == 0) {
        st->match_start = 0;
        st->sel_idx = 0;
        st->scroll_top = 0;
        return;
    }
    uint32_t idx = dict_lower_bound(st->query);
    if (idx >= total) idx = total - 1;
    st->match_start = idx;
    st->sel_idx = idx;
    st->scroll_top = idx;
    if (total > LIST_ROWS && st->scroll_top > total - LIST_ROWS) {
        st->scroll_top = total - LIST_ROWS;
    }
}

static void open_detail(AppState *st, uint32_t idx, AppView from_view) {
    if (idx >= dict_count()) return;
    st->prev_view = from_view;
    st->cur_idx = idx;
    st->detail_scroll = 0;
    st->status_msg[0] = '\0';
    dict_get_entry(idx, &st->cur_entry);
    push_history(st, st->cur_entry.word);
    st->view = VIEW_DETAIL;
}

static void pick_quiz_word(AppState *st) {
    st->quiz_revealed = 0;
    memset(&st->quiz_entry, 0, sizeof(st->quiz_entry));

    if (st->quiz_starred_only) {
        if (st->bm_count <= 0) return;
        int bi = (int)(rng_next(st) % (uint32_t)st->bm_count);
        uint32_t idx = 0;
        if (dict_find_exact(st->bookmarks[bi], &idx)) {
            st->quiz_idx = idx;
            dict_get_entry(idx, &st->quiz_entry);
        }
        return;
    }

    uint32_t total = dict_count();
    if (total == 0) return;
    uint32_t idx = rng_next(st) % total;
    st->quiz_idx = idx;
    dict_get_entry(idx, &st->quiz_entry);
}

static void apply_alpha_mode(const AppState *st) {
    if (st->view == VIEW_SEARCH && st->alpha_lock) {
        SetSetupSetting((unsigned int)0x14, 0x88); /* lowercase alpha lock */
    } else {
        SetSetupSetting((unsigned int)0x14, 0x00);
    }
}

static void quit_handler(void) {
    SetSetupSetting((unsigned int)0x14, 0x00);
    EnableStatusArea(0);
    dict_close();
}

static int key_to_search_char(int key) {
    if (key >= KEY_CHAR_A && key <= KEY_CHAR_Z) return key + 32;
    if (key >= KEY_CHAR_LOWER_A && key <= KEY_CHAR_LOWER_Z) return key;
    if (key == KEY_CHAR_MINUS || key == KEY_CHAR_PMINUS || key == KEY_ALPHA_MINUS) return '-';
    if (key == KEY_CHAR_DP) return '.';
    return 0;
}

static void handle_search_key(AppState *st, int key) {
    uint32_t total = dict_count();
    int ch = key_to_search_char(key);
    if (ch) {
        if (st->query_len < MAX_QUERY) {
            st->query[st->query_len++] = (char)ch;
            st->query[st->query_len] = '\0';
            refresh_search(st);
        }
        return;
    }

    switch (key) {
        case KEY_CTRL_DEL:
            if (st->query_len > 0) {
                st->query[--st->query_len] = '\0';
                refresh_search(st);
            }
            break;
        case KEY_CTRL_AC:
        case KEY_CTRL_F1:
            st->query_len = 0;
            st->query[0] = '\0';
            refresh_search(st);
            break;
        case KEY_CTRL_UP:
            if (st->sel_idx > 0) {
                st->sel_idx--;
                ensure_list_scroll(st->sel_idx, &st->scroll_top, total, LIST_ROWS);
            }
            break;
        case KEY_CTRL_DOWN:
            if (total > 0 && st->sel_idx + 1 < total) {
                st->sel_idx++;
                ensure_list_scroll(st->sel_idx, &st->scroll_top, total, LIST_ROWS);
            }
            break;
        case KEY_CTRL_PAGEUP:
        case KEY_CTRL_LEFT:
            if (st->sel_idx >= LIST_ROWS) st->sel_idx -= LIST_ROWS;
            else st->sel_idx = 0;
            ensure_list_scroll(st->sel_idx, &st->scroll_top, total, LIST_ROWS);
            break;
        case KEY_CTRL_PAGEDOWN:
        case KEY_CTRL_RIGHT:
            if (total > 0) {
                if (st->sel_idx + LIST_ROWS < total) st->sel_idx += LIST_ROWS;
                else st->sel_idx = total - 1;
                ensure_list_scroll(st->sel_idx, &st->scroll_top, total, LIST_ROWS);
            }
            break;
        case KEY_CTRL_EXE:
            open_detail(st, st->sel_idx, VIEW_SEARCH);
            break;
        case KEY_CTRL_F2:
            if (st->query_len > 0) {
                int c = st->query[0];
                if (c >= 'a' && c <= 'z') st->az_sel = c - 'a';
            }
            st->view = VIEW_AZ_JUMP;
            break;
        case KEY_CTRL_F3:
            st->bm_sel = 0;
            st->bm_scroll = 0;
            st->view = VIEW_BOOKMARKS;
            break;
        case KEY_CTRL_F4:
            st->hist_sel = 0;
            st->hist_scroll = 0;
            st->view = VIEW_HISTORY;
            break;
        case KEY_CTRL_F5:
            st->dark_mode = !st->dark_mode;
            break;
        case KEY_CTRL_F6:
            st->quiz_starred_only = 0;
            pick_quiz_word(st);
            st->view = VIEW_QUIZ;
            break;
        case KEY_CTRL_OPTN:
            /* Toggle CORE <-> EXT dictionary when DICT.DAT is present */
            if (dict_toggle_source()) {
                refresh_search(st);
            }
            break;
        case KEY_CTRL_SHIFT:
            /* Toggle quick A-Z lock */
            st->alpha_lock = !st->alpha_lock;
            break;
    }
}

static void handle_detail_key(AppState *st, int key) {
    uint32_t total = dict_count();
    st->status_msg[0] = '\0';

    switch (key) {
        case KEY_CTRL_UP:
            if (st->detail_scroll > 0) st->detail_scroll--;
            break;
        case KEY_CTRL_DOWN:
            st->detail_scroll++;
            if (st->detail_scroll > 24) st->detail_scroll = 24;
            break;
        case KEY_CTRL_LEFT:
        case KEY_CTRL_F1:
            if (st->cur_idx > 0) {
                open_detail(st, st->cur_idx - 1, st->prev_view);
            }
            break;
        case KEY_CTRL_RIGHT:
        case KEY_CTRL_F2:
            if (total > 0 && st->cur_idx + 1 < total) {
                open_detail(st, st->cur_idx + 1, st->prev_view);
            }
            break;
        case KEY_CTRL_F3:
            toggle_bookmark(st, st->cur_entry.word);
            break;
        case KEY_CTRL_F4:
            if (total > 0) {
                open_detail(st, rng_next(st) % total, st->prev_view);
            }
            break;
        case KEY_CTRL_F5:
            st->dark_mode = !st->dark_mode;
            break;
        case KEY_CTRL_F6:
        case KEY_CTRL_EXIT:
        case KEY_CTRL_AC:
            st->view = st->prev_view;
            break;
    }
}

static void handle_az_key(AppState *st, int key) {
    switch (key) {
        case KEY_CTRL_LEFT:
            if (st->az_sel > 0) st->az_sel--;
            break;
        case KEY_CTRL_RIGHT:
            if (st->az_sel < 25) st->az_sel++;
            break;
        case KEY_CTRL_UP:
            if (st->az_sel >= 7) st->az_sel -= 7;
            break;
        case KEY_CTRL_DOWN:
            if (st->az_sel + 7 < 26) st->az_sel += 7;
            break;
        case KEY_CTRL_EXE:
        case KEY_CTRL_F1:
            st->query[0] = (char)('a' + st->az_sel);
            st->query[1] = '\0';
            st->query_len = 1;
            refresh_search(st);
            st->view = VIEW_SEARCH;
            break;
        case KEY_CTRL_F5:
            st->dark_mode = !st->dark_mode;
            break;
        case KEY_CTRL_F6:
        case KEY_CTRL_EXIT:
            st->view = VIEW_SEARCH;
            break;
    }
}

static void handle_bookmarks_key(AppState *st, int key) {
    switch (key) {
        case KEY_CTRL_UP:
            if (st->bm_sel > 0) {
                st->bm_sel--;
                uint32_t s = (uint32_t)st->bm_scroll;
                ensure_list_scroll((uint32_t)st->bm_sel, &s, (uint32_t)st->bm_count, 9);
                st->bm_scroll = (int)s;
            }
            break;
        case KEY_CTRL_DOWN:
            if (st->bm_sel + 1 < st->bm_count) {
                st->bm_sel++;
                uint32_t s = (uint32_t)st->bm_scroll;
                ensure_list_scroll((uint32_t)st->bm_sel, &s, (uint32_t)st->bm_count, 9);
                st->bm_scroll = (int)s;
            }
            break;
        case KEY_CTRL_EXE:
        case KEY_CTRL_F1:
            if (st->bm_count > 0) {
                uint32_t idx = 0;
                if (dict_find_exact(st->bookmarks[st->bm_sel], &idx)) {
                    open_detail(st, idx, VIEW_BOOKMARKS);
                }
            }
            break;
        case KEY_CTRL_F2:
        case KEY_CTRL_DEL:
            if (st->bm_count > 0) {
                toggle_bookmark(st, st->bookmarks[st->bm_sel]);
                uint32_t s = (uint32_t)st->bm_scroll;
                ensure_list_scroll((uint32_t)st->bm_sel, &s, (uint32_t)st->bm_count, 9);
                st->bm_scroll = (int)s;
            }
            break;
        case KEY_CTRL_F5:
            st->dark_mode = !st->dark_mode;
            break;
        case KEY_CTRL_F6:
        case KEY_CTRL_EXIT:
            st->view = VIEW_SEARCH;
            break;
    }
}

static void handle_history_key(AppState *st, int key) {
    switch (key) {
        case KEY_CTRL_UP:
            if (st->hist_sel > 0) {
                st->hist_sel--;
                uint32_t s = (uint32_t)st->hist_scroll;
                ensure_list_scroll((uint32_t)st->hist_sel, &s, (uint32_t)st->hist_count, 9);
                st->hist_scroll = (int)s;
            }
            break;
        case KEY_CTRL_DOWN:
            if (st->hist_sel + 1 < st->hist_count) {
                st->hist_sel++;
                uint32_t s = (uint32_t)st->hist_scroll;
                ensure_list_scroll((uint32_t)st->hist_sel, &s, (uint32_t)st->hist_count, 9);
                st->hist_scroll = (int)s;
            }
            break;
        case KEY_CTRL_EXE:
        case KEY_CTRL_F1:
            if (st->hist_count > 0) {
                uint32_t idx = 0;
                if (dict_find_exact(st->history[st->hist_sel], &idx)) {
                    open_detail(st, idx, VIEW_HISTORY);
                }
            }
            break;
        case KEY_CTRL_F2:
        case KEY_CTRL_DEL:
            st->hist_count = 0;
            st->hist_sel = 0;
            st->hist_scroll = 0;
            break;
        case KEY_CTRL_F5:
            st->dark_mode = !st->dark_mode;
            break;
        case KEY_CTRL_F6:
        case KEY_CTRL_EXIT:
            st->view = VIEW_SEARCH;
            break;
    }
}

static void handle_quiz_key(AppState *st, int key) {
    switch (key) {
        case KEY_CTRL_EXE:
        case KEY_CTRL_F1:
            st->quiz_revealed = !st->quiz_revealed;
            break;
        case KEY_CTRL_RIGHT:
        case KEY_CTRL_F2:
            pick_quiz_word(st);
            break;
        case KEY_CTRL_F3:
            if (st->quiz_entry.word[0]) {
                toggle_bookmark(st, st->quiz_entry.word);
            }
            break;
        case KEY_CTRL_F4:
            st->quiz_starred_only = !st->quiz_starred_only;
            pick_quiz_word(st);
            break;
        case KEY_CTRL_F5:
            st->dark_mode = !st->dark_mode;
            break;
        case KEY_CTRL_F6:
        case KEY_CTRL_EXIT:
            st->view = VIEW_SEARCH;
            break;
    }
}

void main(void) {
    Bdisp_EnableColor(1);
    EnableStatusArea(3);
    SetQuitHandler(quit_handler);

    memset(&g_state, 0, sizeof(g_state));
    g_state.view = VIEW_SEARCH;
    g_state.prev_view = VIEW_SEARCH;
    g_state.alpha_lock = 1;
    g_state.quiz_rng = (uint32_t)RTC_GetTicks() ^ 0xA5A55A5Au;

    dict_init();
    bookmarks_load(&g_state);
    refresh_search(&g_state);

    int key;
    while (1) {
        ui_render(&g_state);
        apply_alpha_mode(&g_state);
        GetKey(&key);

        switch (g_state.view) {
            case VIEW_SEARCH:    handle_search_key(&g_state, key);    break;
            case VIEW_DETAIL:    handle_detail_key(&g_state, key);    break;
            case VIEW_AZ_JUMP:   handle_az_key(&g_state, key);        break;
            case VIEW_BOOKMARKS: handle_bookmarks_key(&g_state, key); break;
            case VIEW_HISTORY:   handle_history_key(&g_state, key);   break;
            case VIEW_QUIZ:      handle_quiz_key(&g_state, key);      break;
        }
    }
}
