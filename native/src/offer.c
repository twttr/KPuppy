/* See offer.h. */
#include "offer.h"
#include "downloads.h"
#include "film.h"
#include "title.h"
#include "words.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const qualities[] = { "1080p", "720p", "480p" }; /* shortcut: no 4K, a screen in the hand doesn't show it and platform/loader.c can't hold its pieces */
enum { QUALITIES = sizeof qualities / sizeof *qualities };
static struct {
    Item it;                  /* (its plot isn't its own) */
    Episode e;
    int serial;
    enum { NOTHING, CHOICE, OF_QUALITIES, OF_VOICES, IT_IS_THERE, FAILED } list;
    Play p;                   /* (large) */
    int quality, voice;       /* of qualities[] */
} O;
enum { GO, QUALITY_LINE, VOICE_LINE };

static int is_there(int q)
{
    for (int i = 0; i < O.p.n; i++) {
        size_t n = strlen(qualities[q]);
        if (!strncmp(O.p.from_where[i].kind, qualities[q], n) && !strcmp(O.p.from_where[i].kind + n, " hls")) return 1;
    }
    return 0;
}

/* The k-th of those there are. */
static int quality_at(int k)
{
    for (int q = 0; q < QUALITIES; q++) if (is_there(q) && !k--) return q;
    return -1;
}

void offer_ask(const Item *it, const Episode *e)
{
    O.it = *it;
    O.it.plot = NULL;
    O.e = *e;
    O.serial++;
    O.list = downloads_find(it->id, e->season, e->number) ? IT_IS_THERE : NOTHING;
    if (O.list == NOTHING) cinema->ask_files(it->id, "", "", TAG_OFFER, it->id, O.serial);
}

void offer_take(const Result *r)
{
    if (r->b != O.serial || O.list != NOTHING) return;
    O.quality = -1;
    if (kp_play(r->status == 200 ? r->body : NULL, O.e.season, O.e.number, &O.p)) {
        O.quality = is_there(1) ? 1 : quality_at(0);
        O.voice = film_voice(O.it.id, NULL, &O.p);
    }
    O.list = O.quality >= 0 ? CHOICE : FAILED;
    if (O.list == FAILED) message(r->status == 200 ? T("Это видео скачать нельзя") : named("%s не отвечает"), 5000);
}

const char *offer_head(void)
{
    static char s[300];
    if (O.list == OF_QUALITIES) return T("Качество");
    if (O.list == OF_VOICES) return T("Озвучка");
    if (!O.e.season) return O.it.title;
    snprintf(s, sizeof s, T("Сезон %d, серия %d%s%.120s"), O.e.season, O.e.number, *O.e.title ? ": " : "", O.e.title);
    return s;
}

int offer_lines(void)
{
    int n = 0;
    switch (O.list) {
    case CHOICE: return O.p.voices > 1 ? 3 : 2;
    case OF_QUALITIES:
        for (int q = 0; q < QUALITIES; q++) n += is_there(q);
        return n;
    case OF_VOICES: return O.p.voices;
    case IT_IS_THERE: return 1;
    default: return 0;
    }
}

int offer_waits(void) { return O.list == NOTHING; }

void offer_says(int k, char *s, size_t cap)
{
    const Track *t = &O.p.voice[O.list == OF_VOICES ? k : O.voice];
    if (O.list == IT_IS_THERE) snprintf(s, cap, "%s", T("Удалить с устройства"));
    else if (O.list == OF_QUALITIES) snprintf(s, cap, "%s", qualities[quality_at(k)]);
    else if (O.list == OF_VOICES) snprintf(s, cap, *t->more ? "%s, %s" : "%s", t->name, t->more);
    else if (k == GO) snprintf(s, cap, "%s", T("Скачать"));
    else if (k == QUALITY_LINE) snprintf(s, cap, T("Качество: %.*s"), 8, qualities[O.quality]);
    else snprintf(s, cap, T("Озвучка: %s"), t->name);
}

int offer_now(int k) { return O.list == OF_QUALITIES ? quality_at(k) == O.quality : O.list == OF_VOICES && k == O.voice; }

static void go(void)
{
    Download d = { .id = O.it.id, .season = O.p.season, .video = O.p.video, .seconds = O.e.seconds, .place = O.e.seen ? O.e.seconds : O.e.time };
    snprintf(d.title, sizeof d.title, "%s", O.it.title);
    snprintf(d.label, sizeof d.label, "%s", O.p.label);
    snprintf(d.quality, sizeof d.quality, "%s", qualities[O.quality]);
    if (O.p.voices) film_key(&O.p.voice[O.voice], d.voice, sizeof d.voice);
    downloads_add(&d);
    message(T("Скачивается. Смотреть можно будет в разделе «Загрузки»."), 5000);
}

int offer_press(int k)
{
    Download *d = O.list == IT_IS_THERE ? downloads_find(O.it.id, O.e.season, O.e.number) : NULL;
    if (O.list == OF_QUALITIES) O.quality = quality_at(k), O.list = CHOICE;
    else if (O.list == OF_VOICES) O.voice = k, O.list = CHOICE;
    else if (O.list == CHOICE && k == QUALITY_LINE) O.list = OF_QUALITIES;
    else if (O.list == CHOICE && k == VOICE_LINE) O.list = OF_VOICES;
    else {
        if (O.list == CHOICE) go();
        if (d) downloads_remove(d);
        return 0;
    }
    return 1;
}

int offer_back(void)
{
    if (O.list != OF_QUALITIES && O.list != OF_VOICES) return 0;
    O.list = CHOICE;
    return 1;
}

int offer_got(int id, const Episode *e)
{
    const Download *d = downloads_find(id, e->season, e->number);
    return !d ? -1 : d->state == D_THERE ? 100 : d->pieces ? SDL_min(99, d->got * 100 / d->pieces) : 0;
}

void offer_state(int id, const Episode *e, char *s, size_t cap)
{
    const Download *d = downloads_find(id, e->season, e->number);
    if (d && d->state == D_THERE) snprintf(s, cap, "%s", T("✓  Скачано"));
    else if (d && d->pieces) snprintf(s, cap, T("Скачивается: %d %%"), d->got * 100 / d->pieces);
    else if (d) snprintf(s, cap, "%s", T("Скачивается"));
    else if (e->season) snprintf(s, cap, T("Скачать серию %d"), e->number);
    else snprintf(s, cap, "%s", T("Скачать"));
}
