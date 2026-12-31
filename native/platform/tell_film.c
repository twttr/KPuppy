/* The film that plays as a part of tell.c's text, and what's pressed over it. Apart from the rest, as film.h's lists and the filters have names in common. */
#include "tell.h"
#include "app.h"
#include "film.h"
#include "platform.h"
#include "words.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

static void word(cJSON *in, const char *s) { cJSON_AddItemToArray(in, cJSON_CreateString(s)); }
static void number(cJSON *in, int n) { cJSON_AddItemToArray(in, cJSON_CreateNumber(n)); }

/* [on, name, more] each; without subtitles' last row, whose list lies under it here. */
static void rows_of(cJSON *in, const char *name, int list)
{
    cJSON *all = cJSON_AddArrayToObject(in, name);
    char its[200], more[200];
    for (int k = 0, n = list == SUBS ? F.p.subs + 1 : film_rows(list), now = list == STYLE ? -1 : film_row(list); k < n; k++) {
        cJSON *one = cJSON_CreateArray();
        film_row_says(list, k, its, more, sizeof its);
        number(one, k == now);
        word(one, its);
        word(one, more);
        cJSON_AddItemToArray(all, one);
    }
}

/* What there is to choose from: [list, name, what's chosen], and the rows of the one that's open. also: another list that lies under it, the look of the subtitles or the servers. */
static void lists(cJSON *in)
{
    cJSON *all = cJSON_AddArrayToObject(in, "lists");
    static const int order[] = { VOICE, SUBS, QUALITY, SOURCE, EPISODES };
    char s[300];
    int open = player_list(), also = open == SUBS && F.subs >= 0 ? STYLE : open == QUALITY && film_has(SOURCE) ? SOURCE : -1;
    for (unsigned i = 0; i < sizeof order / sizeof *order; i++) {
        if (!film_has(order[i]) || (order[i] == SOURCE && film_has(QUALITY))) continue;
        film_says(order[i], s, sizeof s);
        char *now = strstr(s, ": ");
        if (now) *now = 0;
        cJSON *one = cJSON_CreateArray();
        number(one, order[i]);
        word(one, s);
        word(one, now ? now + 2 : "");
        cJSON_AddItemToArray(all, one);
    }
    cJSON_AddNumberToObject(in, "open", open);
    if (open < 0) return;
    rows_of(in, "rows", open);
    if (also < 0) return;
    cJSON *under = cJSON_AddObjectToObject(in, "also");
    film_says(SOURCE, s, sizeof s);
    s[strcspn(s, ":")] = 0;
    cJSON_AddNumberToObject(under, "list", also);
    cJSON_AddStringToObject(under, "name", also == STYLE ? T("Вид и задержка") : s);
    rows_of(under, "rows", also);
}

static const char *picture(void)
{
    for (int k = 0; k < F.t.n; k++) if (F.t.ep[k].season == F.season && F.t.ep[k].number == F.video && *F.t.ep[k].thumb) return F.t.ep[k].thumb;
    const Item *it = &F.t.it;
    return *it->wide ? it->wide : *it->big ? it->big : it->poster;
}

void tell_film(cJSON *in)
{
    static int at; /* it stays as it was while nobody sees it, and there's nothing to tell anew */
    static char ends[40];
    VideoInfo v = video_info();
    char head[300], note[300];
    int says = player_says(&v, head, note, sizeof head), away = *v.cast != 0;
    cJSON *o = cJSON_AddObjectToObject(in, "film");
    if (player_up() || says) {
        time_t end = time(NULL) + (F.length - film_at(&v)) / 1000;
        struct tm tm;
        at = F.live ? 0 : film_at(&v) / 1000;
        *ends = 0;
        if (!F.live && F.length > 0 && localtime_r(&end, &tm)) snprintf(ends, sizeof ends, T("до %d:%02d"), tm.tm_hour, tm.tm_min);
    }
    cJSON_AddStringToObject(o, "title", F.title);
    cJSON_AddStringToObject(o, "label", F.p.label);
    cJSON_AddStringToObject(o, "picture", picture());
    cJSON_AddBoolToObject(o, "up", player_up());
    cJSON_AddNumberToObject(o, "at", at);
    cJSON_AddNumberToObject(o, "length", F.live ? 0 : F.length / 1000);
    cJSON_AddStringToObject(o, "ends", ends);
    cJSON_AddBoolToObject(o, "paused", v.state == VIDEO_PAUSED);
    cJSON_AddBoolToObject(o, "waits", !v.shown || v.buffering || F.asked || says == SAYS_WAITS);
    cJSON_AddNumberToObject(o, "says", says);
    cJSON_AddStringToObject(o, "head", head);
    cJSON_AddStringToObject(o, "note", *note ? note : away && F.subs >= 0 ? T("Субтитры видны только здесь") : "");
    cJSON_AddStringToObject(o, "cast", v.cast);
    cJSON_AddNumberToObject(o, "loud", away && video_casts() == CASTS_BY_GOOGLE ? (int)(platform_level(1, -1) * 100 + 0.5f) : -1); /* (AirPlay's TVs needn't follow it) */
    cJSON_AddStringToObject(o, "subs", away ? F.said : "");
    cJSON_AddStringToObject(o, "offer", !says && player_list() < 0 && film_offers() ? film_offer_says() : "");
    cJSON_AddBoolToObject(o, "next", film_has(NEXT));
    lists(o);
}

/* ---- what's pressed; another screen may have come since ---- */

static int there(void) { return A.screen == PLAYER && scene_native(); }

void tell_player(int what) { if (there()) player_do(what); else if (what == DO_CAST) video_cast(); } /* (a TV can be chosen before the film, too) */
void tell_list(int list) { if (there()) player_open(list); }
void tell_row(int list, int k) { if (there()) player_choose(list, k); }
void tell_seek(int s) { if (there()) player_seek(s); }

void tell_loud(int part)
{
    if (!there() || !*video_info().cast) return;
    platform_level(1, (float)SDL_max(0, SDL_min(part, 100)) / 100);
    player_do(DO_STAY);
}
