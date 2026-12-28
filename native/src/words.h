/* The app's own words in the language that's chosen. They're written in Russian where they're used, and words.c has the rest. */
#ifndef KP_WORDS_H
#define KP_WORDS_H
#include <stddef.h>
extern int words_language; /* 0 Russian, 1 English, 2 German */
int words_of_locale(const char *locale); /* "de-AT": 2 */
#ifdef __GNUC__
__attribute__((format_arg(1)))
#endif
const char *T(const char *russian); /* itself, where there's no other */
void clock_text(char *s, size_t cap, int ms); /* "1:02:03" */
#endif
