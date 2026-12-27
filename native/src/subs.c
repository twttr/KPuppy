#include "subs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* "01:02:03,456" or "02:03.456"; -1: neither. */
static int moment(const char *s)
{
    int h = 0, m, sec, ms;
    if (sscanf(s, "%d:%d:%d%*[.,]%d", &h, &m, &sec, &ms) != 4) {
        h = 0;
        if (sscanf(s, "%d:%d%*[.,]%d", &m, &sec, &ms) != 3) return -1;
    }
    if (h < 0 || h > 99 || m < 0 || m > 59 || sec < 0 || sec > 59 || ms < 0 || ms > 999) return -1;
    return ((h * 60 + m) * 60 + sec) * 1000 + ms;
}

/* Adds a line without <i>, {\an8} and &amp;. */
static size_t clean(char *out, size_t at, const char *s, size_t n)
{
    static const struct { const char *code; char is; } codes[] = { { "&nbsp;", ' ' }, { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' } };
    size_t begin = at;
    for (size_t i = 0; i < n; i++) {
        const char *end = s[i] == '<' ? memchr(s + i, '>', n - i) : s[i] == '{' ? memchr(s + i, '}', n - i) : NULL;
        if (end) {
            i = (size_t)(end - s);
            continue;
        }
        char c = s[i];
        for (int k = 0; c == '&' && k < 4; k++) {
            size_t len = strlen(codes[k].code);
            if (n - i >= len && !strncmp(s + i, codes[k].code, len)) {
                c = codes[k].is;
                i += len - 1;
                break;
            }
        }
        if (at > begin || (c != ' ' && c != '\t')) out[at++] = c;
    }
    while (at > begin && (out[at - 1] == ' ' || out[at - 1] == '\t' || out[at - 1] == '\r')) at--;
    return at;
}

static int by_time(const void *a, const void *b)
{
    const Cue *x = a, *y = b;
    return (x->from > y->from) - (x->from < y->from);
}

Cue *subs_read(const char *s, int *n)
{
    Cue *all = NULL;
    int room = 0;
    *n = 0;
    while (s && *s) {
        size_t len = strcspn(s, "\n");
        const char *arrow = strstr(s, "-->"), *next = s + len + (s[len] == '\n');
        if (!arrow) break;
        if (arrow >= s + len) {
            s = next;
            continue;
        }
        Cue c = { .from = moment(s), .to = moment(arrow + 3) };
        char *text = NULL;
        size_t at = 0;
        for (s = next; *s; s = next) {
            len = strcspn(s, "\n");
            next = s + len + (s[len] == '\n');
            const char *a = strstr(s, "-->");
            if (strspn(s, " \t\r") >= len || (a && a < s + len)) break; /* (a line of spaces ends a cue too: else the next one's number is shown) */
            char *more = realloc(text, at + len + 2);
            if (!more) break;
            text = more;
            size_t was = at;
            if (at) text[at++] = '\n';
            size_t begin = at;
            at = clean(text, at, s, len);
            if (at == begin) at = was;
        }
        if (text) text[at] = 0;
        if (!at || c.from < 0 || c.to <= c.from) {
            free(text);
            continue;
        }
        if (*n == room) {
            Cue *more = realloc(all, (size_t)(room = room * 2 + 256) * sizeof *all);
            if (!more) {
                free(text);
                break;
            }
            all = more;
        }
        c.text = text;
        all[(*n)++] = c;
    }
    if (*n) qsort(all, (size_t)*n, sizeof *all, by_time);
    return all;
}

void subs_free(Cue *c, int n)
{
    for (int i = 0; i < n; i++) free(c[i].text);
    free(c);
}

void subs_at(const Cue *c, int n, int ms, char *out, size_t cap)
{
    size_t at = 0;
    out[0] = 0;
    for (int i = 0; i < n && c[i].from <= ms; i++) {
        if (c[i].to <= ms) continue;
        size_t len = strlen(c[i].text);
        if (at + len + 2 > cap) return;
        if (at) out[at++] = '\n';
        memcpy(out + at, c[i].text, len + 1);
        at += len;
    }
}
