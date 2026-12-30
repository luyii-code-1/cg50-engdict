#ifndef UI_H
#define UI_H

#include <stdint.h>
#include "dict_data.h"
#include "fuzzy_py.h"
#include "lemma.h"
#include "phrase.h"

#define MAX_QUERY       28
#define MAX_BOOKMARKS   64
#define MAX_HISTORY     24
#define LIST_ROWS       7
#define MAX_DETAIL_PHR  6

typedef enum {
    VIEW_SEARCH = 0,
    VIEW_DETAIL,
    VIEW_AZ_JUMP,
    VIEW_BOOKMARKS,
    VIEW_HISTORY
} AppView;

typedef enum {
    SEARCH_EN = 0,
    SEARCH_PY = 1,
    SEARCH_PHRASE = 2
} SearchMode;

typedef enum {
    DIRTY_NONE = 0,
    DIRTY_ALL,
    DIRTY_INPUT,       /* Only search input box text + caret */
    DIRTY_LIST,        /* Search input pos + candidate list + scrollbar */
    DIRTY_ROW_PAIR,    /* Only old & new selected row + pos indicator */
    DIRTY_DETAIL_BODY, /* Only scrollable definition body + scrollbar */
    DIRTY_AZ_PAIR,     /* Only old & new A-Z tile */
    DIRTY_HEADER       /* Refresh custom y=0..23 header stripe if OS touched it */
} DirtyMode;

typedef struct {
    AppView     view;
    AppView     prev_view;
    SearchMode  search_mode;
    int         alpha_lock;

    /* Search state (word idx in EN, py idx in PY, phrase idx in PHRASE) */
    char        query[MAX_QUERY + 1];
    int         query_len;
    int         query_cursor;
    uint32_t    sel_idx;
    uint32_t    scroll_top;

    /* Fuzzy pinyin state (SEARCH_PY mode) */
    int         fuzzy_py;
    FuzzyHit    fuzzy_hits[MAX_FUZZY_HITS];
    int         fuzzy_count;
    int         fuzzy_active;

    /* Lemma / inflection suggestion state (EN search mode) */
    LemmaResult lemma;
    char        lemma_zh[64];
    int         lemma_focused;

    /* Detail card state (cached line counts + auto-recognized phrases!) */
    DictEntry   cur_entry;
    uint32_t    cur_idx;
    int         cur_is_phrase;
    int         detail_scroll;
    int         detail_zh_lines;
    int         detail_en_lines;
    int         detail_total_lines;
    PhraseEntry detail_phrases[MAX_DETAIL_PHR];
    int         detail_phrase_cnt;

    /* A-Z quick jump state */
    int         az_sel;

    /* Bookmarks & History */
    char        bookmarks[MAX_BOOKMARKS][DICT_MAX_WORD];
    int         bm_count;
    int         bm_sel;
    int         bm_scroll;

    char        history[MAX_HISTORY][DICT_MAX_WORD];
    int         hist_count;
    int         hist_sel;
    int         hist_scroll;

    /* Toast status message & power-off confirm state */
    char        status_msg[40];
    int         power_confirm;
} AppState;

void ui_invalidate_row_cache(void);
void ui_compute_detail_metrics(AppState *st);
void ui_render_dirty(const AppState *st, DirtyMode mode, uint32_t prev_sel);
void ui_render(const AppState *st);
int  ui_is_bookmarked(const AppState *st, const char *word);

#endif /* UI_H */
