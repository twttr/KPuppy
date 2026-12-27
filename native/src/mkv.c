/* See mkv.h. An element is its number, its size and what's in it, which may be other elements. */
#include "mkv.h"
#include "log.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SEGMENT = 0x18538067, TRACKS = 0x1654AE6B, TRACK = 0xAE, KIND = 0x83, NAME = 0x536E, CODEC = 0x86, HEAD = 65536 };

typedef struct { uint32_t id; const unsigned char *in; size_t n; } Element;

/* The one at *at, which goes on to the next. What's cut off, or of unknown size, goes to the end. 0: there's none. */
static int element(const unsigned char **at, const unsigned char *end, Element *e)
{
    const unsigned char *b = *at;
    int k = 1;
    if (b >= end || !*b) return 0;
    while (!(*b & 0x80 >> (k - 1))) k++;
    if (k > 4 || end - b <= k) return 0;
    for (e->id = 0; k; k--) e->id = e->id << 8 | *b++;
    if (!*b) return 0;
    for (k = 1; !(*b & 0x80 >> (k - 1));) k++;
    if (end - b < k) return 0;
    uint64_t n = *b++ & (0xFF >> k), all = ((uint64_t)1 << 7 * k) - 1;
    for (int i = 1; i < k; i++) n = n << 8 | *b++;
    e->in = b;
    e->n = n == all || n > (uint64_t)(end - b) ? (size_t)(end - b) : (size_t)n;
    *at = b + e->n;
    return 1;
}

static void text(const Element *e, char *out, size_t cap)
{
    size_t n = e->n < cap ? e->n : cap - 1;
    while (n && n < e->n && (e->in[n] & 0xC0) == 0x80) n--; /* not in the middle of a letter */
    memcpy(out, e->in, n);
    out[n] = 0;
    for (char *c = out; *c; c++) if ((unsigned char)*c < ' ') *c = ' ';
}

int mkv_voices(const unsigned char *b, size_t n, MkvVoice *v, int most)
{
    const unsigned char *at = b, *end = b + n, *in, *inside;
    Element e = { 0 }, t = { 0 }, f = { 0 };
    int voices = 0;
    if (n < 4 || memcmp(b, "\x1A\x45\xDF\xA3", 4)) return 0;
    while (element(&at, end, &e) && e.id != TRACKS) if (e.id == SEGMENT) at = e.in;
    if (e.id != TRACKS || e.in + e.n >= end) return 0; /* (cut off: some would be missing) */
    for (in = e.in; element(&in, e.in + e.n, &t);) {
        MkvVoice one = { "", "" };
        int kind = 0;
        if (t.id != TRACK) continue;
        for (inside = t.in; element(&inside, t.in + t.n, &f);) {
            if (f.id == KIND && f.n) kind = f.in[f.n - 1];
            if (f.id == NAME) text(&f, one.name, sizeof one.name);
            if (f.id == CODEC) text(&f, one.codec, sizeof one.codec);
        }
        if (kind == 2 && voices < most) v[voices++] = one;
    }
    return voices;
}

void mkv_look(Result *r)
{
    static const char *const known[][2] = { { "A_AAC", "AAC" }, { "A_EAC3", "E-AC3" }, { "A_AC3", "AC3" }, { "A_TRUEHD", "TrueHD" }, { "A_DTS", "DTS" }, { "A_FLAC", "FLAC" }, { "A_OPUS", "Opus" } };
    MkvVoice v[24];
    Reply a = http_piece(r->body, HEAD);
    int n = a.body ? mkv_voices((unsigned char *)a.body, a.len, v, 24) : 0;
    say("mkv: status %d, %zu bytes, %d voices", a.status, a.len, n);
    free(a.body);
    free(r->body);
    r->body = calloc(1, sizeof v + 48);
    r->status = n && r->body ? 200 : 0;
    for (int i = 0, at = 0; i < n && r->body; i++) {
        const char *codec = "";
        for (unsigned k = 0; k < sizeof known / sizeof *known; k++) if (!strncmp(v[i].codec, known[k][0], strlen(known[k][0]))) codec = known[k][1];
        at += sprintf(r->body + at, "%s\t%s\n", v[i].name, codec);
    }
}
