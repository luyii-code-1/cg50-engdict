#ifndef UI_H
#define UI_H

#include <stdint.h>
#include "dict_data.h"

#define MAX_QUERY     28
#define MAX_BOOKMARKS 64
#define MAX_HISTORY   24
#define LIST_ROWS     9

typedef enum {
    VIEW_SEARCH = 0,
    VIEW_DETAIL,
    VIEW_AZ_JUMP,
    VIEW_BOOKMARKS,
    VIEW_HISTORY,
    VIEW_QUIZ
} AppView;

typedef struct {
    AppView  view;
    AppView  prev_view;
    int      dark_mode;
    int      alpha_lock;

    /* Search state */
    char     query[MAX_QUERY + 1];
    int      query_len;
    uint32_t match_start;   /* lower_bound index */
    uint32_t sel_idx;       /* selected dictionary index */
    uint32_t scroll_top;    /* first visible row index */

    /* Detail card state */
    DictEntry cur_entry;
    uint32_t  cur_idx;
    int       detail_scroll;
    int       detail_total_lines;

    /* A-Z quick jump state */
    int      az_sel;        /* 0..25 */

    /* Bookmarks & History */
    char     bookmarks[MAX_BOOKMARKS][DICT_MAX_WORD];
    int      bm_count;
    int      bm_sel;
    int      bm_scroll;

    char     history[MAX_HISTORY][DICT_MAX_WORD];
    int      hist_count;
    int      hist_sel;
    int      hist_scroll;

    /* Quiz / Flashcard state */
    DictEntry quiz_entry;
    uint32_t  quiz_idx;
    int       quiz_revealed;
    int       quiz_starred_only;
    uint32_t  quiz_rng;

    /* Brief toast status text */
    char     status_msg[40];
} AppState;

void ui_render(const AppState *st);
int  ui_is_bookmarked(const AppState *st, const char *word);

#endif /* UI_H */
