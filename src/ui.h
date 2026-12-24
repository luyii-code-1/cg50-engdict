#ifndef UI_H
#define UI_H

#include <stdint.h>
#include "dict_data.h"

#define MAX_QUERY     28
#define MAX_BOOKMARKS 64
#define MAX_HISTORY   24
#define LIST_ROWS     7 /* Larger 14px AA font -> 7 spacious rows */

typedef enum {
    VIEW_SEARCH = 0,
    VIEW_DETAIL,
    VIEW_AZ_JUMP,
    VIEW_BOOKMARKS,
    VIEW_HISTORY,
    VIEW_QUIZ
} AppView;

typedef enum {
    SEARCH_EN = 0,
    SEARCH_PY = 1
} SearchMode;

typedef struct {
    AppView    view;
    AppView    prev_view;
    SearchMode search_mode;
    int        dark_mode;
    int        alpha_lock;

    /* Search state (index refers to dict word idx in EN mode, or py idx in PY mode) */
    char       query[MAX_QUERY + 1];
    int        query_len;
    uint32_t   sel_idx;
    uint32_t   scroll_top;

    /* Detail card state */
    DictEntry  cur_entry;
    uint32_t   cur_idx;
    int        detail_scroll;

    /* A-Z quick jump state */
    int        az_sel;

    /* Bookmarks & History */
    char       bookmarks[MAX_BOOKMARKS][DICT_MAX_WORD];
    int        bm_count;
    int        bm_sel;
    int        bm_scroll;

    char       history[MAX_HISTORY][DICT_MAX_WORD];
    int        hist_count;
    int        hist_sel;
    int        hist_scroll;

    /* Quiz state */
    DictEntry  quiz_entry;
    uint32_t   quiz_idx;
    int        quiz_revealed;
    int        quiz_starred_only;
    uint32_t   quiz_rng;

    /* Toast status message */
    char       status_msg[40];
} AppState;

void ui_render(const AppState *st);
int  ui_is_bookmarked(const AppState *st, const char *word);

#endif /* UI_H */
