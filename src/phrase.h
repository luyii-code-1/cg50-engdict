#ifndef PHRASE_H
#define PHRASE_H

#include <stdint.h>

extern const uint32_t g_phrase_count;
extern const uint32_t g_phrase_offsets[];
extern const uint8_t  g_phrase_blob[];

typedef struct {
    char phrase[32];
    char zh[60];
} PhraseEntry;

/* Retrieve phrase entry at index (0 bytes RAM, O(1) ROM read). */
int phrase_get(uint32_t idx, PhraseEntry *out);

/* Binary search lower bound for lowercase prefix (e.g., "look ", "take o"). */
uint32_t phrase_lower_bound(const char *prefix);

/*
 * Find up to `max_hits` phrases that start with "<word> " (automatic phrase
 * recognition inside the Detail Card!). Returns hit count (0..max_hits).
 */
int phrase_find_for_word(const char *word, PhraseEntry *out, int max_hits);

/* Returns 1 if `prefix` matches at least one phrase prefix in the table. */
int phrase_has_prefix(const char *prefix);

#endif /* PHRASE_H */
