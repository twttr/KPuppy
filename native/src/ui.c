#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "log.h"
#include "words.h"

struct Ui U;

/* ---- words ---- */

typedef struct {
    Tex *t;
    Font *f;
    int px, max, w, h;
    float dense, tw, th; /* how many of the screen's pixels it has for one of ours; as large as it's drawn */
    Uint32 used; /* when: those nobody draws any more go */
    char *s;
} Word;
static Word words[160];
static int made; /* in this frame: each takes milliseconds */

/* A TV has a pixel for each of ours. A phone has more, and is held close. */
static float dense(void) { return PHONE ? fmaxf(1, r_density()) : 1; }

static int has_word(Font *f, int px, const char *s, int max)
{
    for (unsigned i = 0; i < sizeof words / sizeof *words; i++)
        if (words[i].s && words[i].f == f && words[i].px == px && words[i].max == max && words[i].dense == dense() && !strcmp(words[i].s, s)) return 1;
    return 0;
}

/* A text's texture, made once and kept while it's in use. */
static Word *word(Font *f, int px, const char *s, int max)
{
    Word *old = &words[0];
    float k = dense();
    if (!s || !*s) return NULL;
    for (unsigned i = 0; i < sizeof words / sizeof *words; i++) {
        Word *w = &words[i];
        if (w->s && w->f == f && w->px == px && w->max == max && w->dense == k && !strcmp(w->s, s)) {
            w->used = SDL_GetTicks();
            return w;
        }
        if (w->used < old->used) old = w;
    }
    made++;
    r_tex_free(&old->t);
    free(old->s);
    *old = (Word){ .f = f, .px = px, .max = max, .dense = k, .used = SDL_GetTicks(), .s = strdup(s) };
    old->t = text_render(f, (float)px * k, s, k > 1 && max > 0 ? (int)((float)max * k) + 2 : max, &old->w, &old->h);
    old->tw = (float)old->w / k, old->th = (float)old->h / k;
    old->w = (int)ceilf(old->tw), old->h = (int)ceilf(old->th);
    return old;
}

/* Draws it from x (align 0), about x (1) or up to x (2), its middle at y. Returns its width. */
int put(Font *f, int px, const char *s, float x, float y, int max, int align, float alpha)
{
    return put_grey(f, px, s, x, y, max, align, alpha, 255);
}

int text_w(Font *f, int px, const char *s)
{
    Word *w = word(f, px, s, 0);
    return w ? w->w : 0;
}

int px_for(Font *f, int px, const char *s, int max)
{
    while (px > 20 && text_w(f, px, s) > max) px--;
    return px;
}

int put_grey(Font *f, int px, const char *s, float x, float y, int max, int align, float alpha, int grey)
{
    if (made >= 2 && alpha < 0.35f && s && *s && !has_word(f, px, s, max)) { /* words that only begin to show may come over a few frames */
        moving = 1;
        return 0;
    }
    Word *w = alpha > 0.004f ? word(f, px, s, max) : NULL;
    if (!w || !w->t) return 0;
    float k = w->dense; /* (on whole pixels) */
    r_image(w->t, roundf((x - align * w->tw / 2.0f) * k) / k, roundf((y - w->th / 2.0f) * k) / k, w->tw, w->th, (Uint8)grey, (Uint8)grey, (Uint8)grey, (Uint8)(alpha * 255), 0);
    return w->w;
}

/* Wrapped texts, as finding where the lines break takes milliseconds. */
typedef struct {
    Font *f;
    int px, max, lines, n;
    Uint32 used;
    char *s, *line[16];
} Wrapped;
static Wrapped wrapped[64]; /* more than a screen draws at once (the channels have 28): else each is broken anew every frame */

static const Wrapped *wrap(Font *f, int px, const char *s, int max, int lines)
{
    Wrapped *old = &wrapped[0];
    for (unsigned i = 0; i < sizeof wrapped / sizeof *wrapped; i++) {
        Wrapped *w = &wrapped[i];
        if (w->s && w->f == f && w->px == px && w->max == max && w->lines == lines && !strcmp(w->s, s)) {
            w->used = SDL_GetTicks();
            return w;
        }
        if (w->used < old->used) old = w;
    }
    free(old->s);
    for (int i = 0; i < old->n; i++) free(old->line[i]);
    *old = (Wrapped){ .f = f, .px = px, .max = max, .lines = lines, .used = SDL_GetTicks(), .s = strdup(s) };
    while (*s && old->n < lines && old->n < 16) {
        char line[600];
        s = text_wrap(f, (float)px, max, s, line, sizeof line, old->n == lines - 1);
        old->line[old->n++] = strdup(line);
    }
    return old;
}

int put_lines(Font *f, int px, const char *s, float x, float y, int max, int lines, float step, float alpha, int measure)
{
    if (!s || !*s) return 0;
    const Wrapped *w = wrap(f, px, s, max, lines);
    for (int i = 0; !measure && i < w->n; i++) put(f, px, w->line[i], x, y + i * step, max, 0, alpha);
    return w->n;
}

float put_middle(Font *f, int px, const char *s, float y, int max, float alpha)
{
    if (!TALL) return put(f, px, s, W / 2.0f, y, max, 1, alpha), 0;
    if (!s || !*s) return 0;
    const Wrapped *w = wrap(f, px, s, ROOM, 4);
    float step = (float)px * 1.35f;
    for (int i = 0; i < w->n; i++) put(f, px, w->line[i], W / 2.0f, y + (float)i * step, ROOM, 1, alpha);
    return (float)(w->n - 1) * step;
}

/* Lets go of the words nobody draws any more. */
void ui_words_clean(void)
{
    made = 0;
    for (unsigned i = 0; i < sizeof words / sizeof *words; i++) {
        if (!words[i].s || SDL_GetTicks() - words[i].used < 3000) continue;
        r_tex_free(&words[i].t);
        free(words[i].s);
        words[i] = (Word){ 0 };
    }
}

/* ---- what a frame costs ---- */

static struct { const char *name; double own, all; } parts[16];
static int parts_n;
static Uint64 part_at;

void part(const char *name)
{
    if (!U.measure) return;
    double ms = 1000.0 / SDL_GetPerformanceFrequency(), own = (double)(SDL_GetPerformanceCounter() - part_at) * ms;
    r_finish();
    Uint64 now = SDL_GetPerformanceCounter();
    int i = 0;
    while (name && i < parts_n && strcmp(parts[i].name, name)) i++;
    if (name && i < (int)(sizeof parts / sizeof *parts)) {
        if (i == parts_n) parts[parts_n++].name = name;
        parts[i].own += own;
        parts[i].all += (double)(now - part_at) * ms;
    }
    part_at = SDL_GetPerformanceCounter();
}

void parts_say(int frames)
{
    char s[400] = "";
    double all = 0;
    for (int i = 0; i < parts_n; i++) {
        size_t n = strlen(s);
        snprintf(s + n, sizeof s - n, "%s%s %.1f (%.1f)", n ? ", " : "", parts[i].name, parts[i].all / frames, parts[i].own / frames);
        all += parts[i].all / frames;
    }
    say("a frame's parts, ms until the GPU is done (before it's asked to be): %s; all %.1f", s, all);
    memset(parts, 0, sizeof parts);
    parts_n = 0;
}

/* ---- motion ---- */

int moving;
Uint32 focus_moved;

void spring(float *x, float *v, float to, float response, float damping, float dt)
{
    if ((*x == to && *v == 0) || x == U.held) return;
    float k = 2 * (float)M_PI / response, c = 2 * damping * k;
    k *= k;
    int n = (int)ceilf(dt * 240);
    for (int i = 0; i < n; i++) {
        *v += (-k * (*x - to) - c * *v) * dt / n;
        *x += *v * dt / n;
    }
    if (fabsf(*x - to) < 0.0005f && fabsf(*v) < 0.005f) {
        *x = to;
        *v = 0;
    } else {
        moving = 1;
    }
}

void fade(float *x, float to, float seconds, float dt)
{
    if (*x == to) return;
    float step = dt / seconds;
    *x = *x < to ? fminf(to, *x + step) : fmaxf(to, *x - step);
    if (*x != to) moving = 1;
}

/* ---- pieces ---- */

void keep_picture(Card *c, const char *url, int near, int tag, int a, int b, int w, int h, int rank)
{
    /* (one that waits with the same rank stays where it is: taking each out and putting it back, every frame, is work for nothing) */
    if (c->asked && !c->poster && !(near && c->rank == rank) && job_drop(tag, a, b)) c->asked = 0;
    if (near && !c->asked && !c->failed && *url) {
        c->asked = 1;
        c->rank = rank;
        job_image(url, tag, a, b, (int)((float)w * dense()), (int)((float)h * dense()), rank);
    } else if (!near && c->poster) {
        r_tex_free(&c->poster);
        c->asked = 0;
        c->in = 0;
    }
}

int drag(float *x, float *v, float by, int end, int most)
{
    moving = 1;
    if (!end && (*x < 0 || *x > most)) by *= 0.35f; /* past its end it comes unwillingly */
    U.held = end ? NULL : x;
    *v = end ? by : 0;
    if (!end) *x += by;
    int to = (int)lroundf(*x + (end ? by * 0.25f : 0));
    return to < 0 ? 0 : to > most ? most : to;
}

void roll(int *first, int *focus, int n, int seen, float by)
{
    static float left;
    int most = n > seen ? n - seen : 0;
    left = by * left < 0 ? by : left + by;
    int whole = (int)left;
    left -= (float)whole;
    *first += whole;
    if (*first > most) *first = most;
    if (*first < 0) *first = 0;
    if (*focus < *first) *focus = *first;
    if (*focus >= *first + seen) *focus = *first + seen - 1;
}

void draw_back(float alpha)
{
    r_shape(16, 48, 64, 64, 32, 40, 40, 46, (Uint8)(190 * alpha), 0, 1, 1);
    put(U.bold, 46, "‹", 47, 77, 0, 1, alpha);
}

int strip_move(int n, int *focus, int *first, int seen, int dx)
{
    int f = *focus + dx, most = n > seen ? n - seen : 0;
    if (f < 0 || f >= n) return 0;
    *focus = f;
    /* one more card stays in sight on the side it moves to */
    if (f <= *first) *first = f > 0 ? f - 1 : 0;
    if (f >= *first + seen - 1) *first = f - seen + 2;
    if (*first > most) *first = most;
    return 1;
}

float strip_x(float x, int n, int seen, int pitch, int w)
{
    float more = (float)(ROOM + pitch - w) / (float)pitch - (float)seen, last = (float)(n - seen - 1); /* the last step is so much shorter */
    return PHONE && n > seen && more > 0 && x > last ? last + (x - last) * fmaxf(0, 1 - more) : x;
}

void glass(float x, float y, float w, float h, float radius, float legible, float alpha)
{
    Glass g = { .x = x, .y = y, .w = w, .h = h, .radius = radius, .legible = legible, .lens = 1, .light_x = -0.6f, .light_y = -0.8f, .alpha = alpha, .blurred = U.blurred };
    r_glass(&g);
}

void draw_spinner(float x, float y, float size, float alpha)
{
    for (int i = 0; i < 10; i++) {
        float a = i * 2 * (float)M_PI / 10, lit = fmodf(U.spin * 10 + 10 - i, 10) / 10;
        r_shape(x + cosf(a) * size - 4, y + sinf(a) * size - 4, 8, 8, 4, 255, 255, 255, (Uint8)(255 * alpha * (1 - 0.85f * lit)), 0, 1, 1);
    }
    moving = 1;
}

void clock_text(char *s, size_t cap, int ms)
{
    int t = ms / 1000;
    if (t >= 3600) snprintf(s, cap, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
    else snprintf(s, cap, "%d:%02d", t / 60, t % 60);
}

/* A line doesn't break inside it. */
static void keep_together(char *s, size_t cap)
{
    for (char *c = s; (c = strchr(c, ' ')) && strlen(s) + 1 < cap; c += 2) memmove(c + 2, c + 1, strlen(c)), memcpy(c, "\u00a0", 2);
}

void draw_about(const Item *it, float foot, int tight, float a)
{
    char meta[420] = "", part[60];
#define ADD(...) do { snprintf(part, sizeof part, __VA_ARGS__); if (TALL) keep_together(part, sizeof part); if (*part) { size_t n = strlen(meta); snprintf(meta + n, sizeof meta - n, "%s%s", n ? "  ·  " : "", part); } } while (0)
    if (it->year) ADD("%d", it->year);
    /* before what can be long: the end of a long line is cut */
    if (it->likes + it->dislikes > 0) ADD(T("Кинопаб %d%%"), (int)(100LL * it->likes / (it->likes + it->dislikes)));
    if (it->kinopoisk > 0) ADD(T("КП %.1f"), it->kinopoisk);
    if (it->imdb > 0) ADD("IMDb %.1f", it->imdb);
    if (it->minutes >= 60) ADD(T("%d ч %02d мин"), it->minutes / 60, it->minutes % 60);
    else if (it->minutes) ADD(T("%d мин"), it->minutes);
    size_t n = strlen(meta);
    if (it->genres[0]) snprintf(meta + n, sizeof meta - n, "%s%s", n ? "  ·  " : "", it->genres);
    n = strlen(meta);
    if (it->countries[0]) snprintf(meta + n, sizeof meta - n, "%s%s", n ? "  ·  " : "", it->countries);
#undef ADD
    /* from the bottom up, so its foot stays where it is */
    int plot = put_lines(U.medium, 27, it->plot, 0, 0, FIT(1000), PLOT_LINES, 0, 0, 1);
    float y = foot - (plot - 1) * 38;
    if (plot) put_lines(U.medium, 27, it->plot, LEFT, y, FIT(1000), PLOT_LINES, 38, a * 0.86f, 0);
    else y += 38;
    int more = TALL ? put_lines(U.semi, 28, meta, 0, 0, ROOM, 2, 0, 0, 1) - 1 : 0;
    if (more > 0) y -= (float)more * 38, put_lines(U.semi, 28, meta, LEFT, y - 52, ROOM, 2, 38, a, 0);
    else put(U.semi, 28, meta, LEFT, y - 52, TALL ? ROOM : W - 320, 0, a);
    int most = tight ? 1 : 2, px = TALL ? 54 : 68, step = TALL ? 62 : 78;
    int lines = put_lines(U.bold, px, it->title, 0, 0, FIT(1150), most, 0, 0, 1), original = it->original[0] && !tight;
    float top = y - 122 - (original ? 48 : 0) - (lines - 1) * step;
    if (original) put(U.medium, 29, it->original, LEFT, y - 104, FIT(1100), 0, a * 0.66f);
    put_lines(U.bold, px, it->title, LEFT, top, FIT(1150), most, step, a, 0);
}

void draw_picture(const Tex *t, const char *title, float x, float y, float cw, float ch, float most, float s, float in, float alpha)
{
    float grow = 1 + most * s, w = cw * grow, h = ch * grow, radius = 16 * grow;
    x -= (w - cw) / 2;
    y -= (h - ch) / 2;
    if (s > 0.01f) r_shadow_under(x, y, w, h, radius, 44, 20, 0.55f * s * alpha);
    if (!t || in < 1) {
        r_shape(x, y, w, h, radius, 58, 58, 66, (Uint8)(150 * alpha), 0, 1, 1);
        if (title) put_lines(U.semi, 24, title, x + 16, y + 40, (int)cw - 32, 5, 31, alpha, 0);
    }
    if (t) r_cover(t, x, y, w, h, (Uint8)(255 * alpha * in), radius);
    if (s > 0.01f) {
        r_sheen(x, y, w, h, radius, -0.6f, -0.8f, s * alpha);
        r_rim(x, y, w, h, radius, 2, (Uint8)(190 * s * alpha), -0.6f, -0.8f);
    }
}
