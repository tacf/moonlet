#ifndef TSTRING_H
#define TSTRING_H

/* ==================== CONFIGURATION ==================== */

#ifndef TSTRING_API
#define TSTRING_API extern
#endif

#include <stdbool.h>
#include <stddef.h>

/* ==================== PUBLIC API ======================= */

/* Returns the position of the first occurrence of sub in text, or -1 if not found.
 * An empty sub always matches at position 0. 
*/
TSTRING_API long tstr_find(const char *text, size_t text_len, const char *sub, size_t sub_len, bool icase);

/* True when text contains sub. Both must be NUL-terminated. */
TSTRING_API bool tstr_contains(const char *text, const char *sub, bool icase);

#endif /* TSTRING_H */

/* ==================== IMPLEMENTATION =================== */

#ifdef TSTRING_IMPLEMENTATION
#ifndef TSTRING_IMPLEMENTED
#define TSTRING_IMPLEMENTED

#include <ctype.h>
#include <string.h>

/* Private functions */

static int tstr_fold(char c, bool icase) { return icase ? tolower((unsigned char) c) : (unsigned char) c; }

/* Public functions */

TSTRING_API long tstr_find(const char *text, size_t text_len, const char *sub, size_t sub_len, bool icase) {
    size_t i, j;

    if (sub_len > text_len) return -1;

    for (i = 0; i + sub_len <= text_len; i++) {
        for (j = 0; j < sub_len; j++)
            if (tstr_fold(text[i + j], icase) != tstr_fold(sub[j], icase)) break;

        if (j == sub_len) return (long) i;
    }

    return -1;
}

TSTRING_API bool tstr_contains(const char *text, const char *sub, bool icase) {
    return tstr_find(text, strlen(text), sub, strlen(sub), icase) >= 0;
}

#endif /* TSTRING_IMPLEMENTED */
#endif /* TSTRING_IMPLEMENTATION */
