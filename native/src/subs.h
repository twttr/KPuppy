/* Subtitles: an SRT or WebVTT file into cues. */
#ifndef KP_SUBS_H
#define KP_SUBS_H
#include <stddef.h>

typedef struct { int from, to; char *text; } Cue; /* ms; lines divided by \n */

Cue *subs_read(const char *file, int *n); /* malloc'd, in order of time */
void subs_free(Cue *c, int n);
/* What's said at ms, "" for nothing; speeches at once lie one under another. */
void subs_at(const Cue *c, int n, int ms, char *out, size_t cap);
#endif
