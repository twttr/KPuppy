/* See downloads_screen.h. */
#include "downloads_screen.h"
#include "downloads.h"
#include "loader.h"
#include "player.h"
#include "title.h"
#include "words.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define TOP (PHONE ? 146 : 176)
enum { ROW_H = 158, THUMB_W = 88, THUMB_H = 132, CROSS = 100, POSTERS = 60 };
#define WIDE FIT(1300)
#define FOOT (PHONE ? TABS_Y : H)

static struct {
    int row, cross;         /* in focus; cross: the one at its end */
    int sure;               /* the serial of the one whose cross was pressed once */
    int top; float y, yv;
    struct { int serial; Card c; } poster[POSTERS]; /* shortcut: of the first so many */
} P;

void kept_open(void) { P.row = P.cross = P.sure = P.top = 0; }

void kept_close(void)
{
    for (int i = 0; i < POSTERS; i++) {
        if (P.poster[i].c.asked && !P.poster[i].c.poster) job_drop(TAG_KEPT_POSTER, 0, P.poster[i].serial);
        r_tex_free(&P.poster[i].c.poster);
    }
    memset(P.poster, 0, sizeof P.poster);
}

void kept_take(Result *r)
{
    for (int i = 0; i < POSTERS; i++) {
        Card *c = &P.poster[i].c;
        if (P.poster[i].serial != r->b || !c->asked || c->poster) continue;
        if (r->rgba) c->poster = r_tex(r->rgba, r->w, r->h);
        else c->failed = 1;
    }
}

/* One that has gone leaves its picture's place to the next. */
static Card *poster_of(const Download *d)
{
    int is_free = -1;
    for (int i = 0; i < POSTERS; i++) {
        int there = 0;
        if (P.poster[i].serial == d->serial) return &P.poster[i].c;
        for (int k = 0; k < downloads_n; k++) there |= downloads[k].serial == P.poster[i].serial;
        if (!there && is_free < 0) is_free = i;
    }
    if (is_free < 0) return NULL;
    r_tex_free(&P.poster[is_free].c.poster);
    P.poster[is_free].c = (Card){ 0 };
    P.poster[is_free].serial = d->serial;
    return &P.poster[is_free].c;
}

static int hidden(void)
{
    int over = TOP + downloads_n * ROW_H + 90 - FOOT;
    return over > 0 ? (over + ROW_H - 1) / ROW_H : 0;
}

void kept_play(Download *d)
{
    if (d->state == D_WAITS || d->state == D_COMES) {
        downloads_pause(d, !d->paused);
        return;
    }
    if (d->state != D_THERE) {
        message(T("Ещё не скачано"), 3000);
        return;
    }
    Item it = { .id = d->id, .serial = d->season > 0 };
    snprintf(it.title, sizeof it.title, "%s", d->title);
    play_title(&it, d->season, d->video);
}

static void press(void)
{
    if (P.row >= downloads_n) return;
    Download *d = &downloads[P.row];
    if (P.cross) {
        if (P.sure == d->serial) {
            P.sure = 0;
            message("", 0);
            downloads_remove(d);
            if (P.row >= downloads_n) P.row = downloads_n ? downloads_n - 1 : 0;
        } else {
            P.sure = d->serial;
            message(U.touch ? T("Удалить с устройства? Нажми ещё раз.") : T("Удалить с устройства? Нажми OK ещё раз."), 4000);
        }
        return;
    }
    P.sure = 0;
    kept_play(d);
}

int kept_key(SDL_Keycode k)
{
    if (k == SDLK_RETURN) {
        press();
        return 1;
    }
    P.sure = 0;
    if (k == SDLK_ESCAPE || (k == SDLK_UP && !P.row)) return 0;
    if (k == SDLK_UP) P.row--;
    if (k == SDLK_DOWN && P.row < downloads_n - 1) P.row++;
    if (k == SDLK_LEFT || k == SDLK_RIGHT) P.cross = k == SDLK_RIGHT;
    return 1;
}

void kept_drag(const Drag *d) { if (d->tall) P.top = drag(&P.y, &P.yv, -d->by / ROW_H, d->end, hidden()); }

int kept_point(int x, int y)
{
    int k = (int)floorf((float)(y - TOP) / ROW_H + P.y);
    if (x < LEFT || x >= LEFT + WIDE || y < TOP || k < 0 || k >= downloads_n) return 0;
    P.row = k;
    P.cross = x >= LEFT + WIDE - CROSS;
    return 1;
}

void kept_update(float dt)
{
    int most = hidden(), seen = downloads_n - most;
    if (!U.finger) P.top = P.row < P.top ? P.row : P.row >= P.top + seen ? P.row - seen + 1 : P.top;
    if (P.top > most) P.top = most;
    spring(&P.y, &P.yv, (float)P.top, 0.45f, 1, dt);
}

/* ---- drawing ---- */

static const char *size(long long bytes)
{
    static char s[2][30];
    static int k;
    k = !k;
    if (bytes >= 1000000000) snprintf(s[k], sizeof *s, T("%.1f ГБ"), (double)bytes / 1e9);
    else snprintf(s[k], sizeof *s, T("%d МБ"), (int)(bytes / 1000000));
    return s[k];
}

void kept_state(const Download *d, char *s, size_t cap)
{
    if (d->state == D_THERE) {
        char at[24];
        clock_text(at, sizeof at, d->place * 1000);
        if (d->seconds && d->place >= d->seconds - 30) snprintf(s, cap, T("%s, просмотрено"), size(d->bytes));
        else if (d->place) snprintf(s, cap, T("%s, остановка на %s"), size(d->bytes), at);
        else snprintf(s, cap, "%s", size(d->bytes));
    } else if (d->state == D_GONE) snprintf(s, cap, "%s", T("Кинопаб больше не отдаёт это видео"));
    else if (d->paused) snprintf(s, cap, T("На паузе: %d %%"), d->pieces ? d->got * 100 / d->pieces : 0);
    else if (d->full) snprintf(s, cap, "%s", T("На устройстве не хватает места"));
    else if (loader_waits()) snprintf(s, cap, T("Ждёт Wi-Fi: %d %%"), d->pieces ? d->got * 100 / d->pieces : 0);
    else if (d->state == D_WAITS || !d->got) snprintf(s, cap, "%s", T("Готовится"));
    else if (download_size(d)) snprintf(s, cap, T("%d %%, %s из %s"), d->got * 100 / d->pieces, size(d->bytes), size(download_size(d)));
    else snprintf(s, cap, "%d %%", d->got * 100 / d->pieces);
}

void kept_about(const Download *d, char *s, size_t cap)
{
    const char *voice = d->voice;
    snprintf(s, cap, *d->label ? "%s · %s" : "%s%s", d->label, d->quality);
    if (*voice != '|' && *voice) snprintf(s + strlen(s), cap - strlen(s), " · %.*s", (int)kp_key_name(voice), voice);
}

int kept_part(const Download *d)
{
    float part = d->state == D_THERE ? d->seconds ? (float)d->place / (float)d->seconds : 0 : d->pieces ? (float)d->got / (float)d->pieces : 0;
    return (int)(100 * fminf(1, part));
}

void kept_room(char *s, size_t cap)
{
    long long all = 0;
    for (int i = 0; i < downloads_n; i++) all += downloads[i].bytes;
    if (downloads_n) snprintf(s, cap, T("Занято %s, свободно %s"), size(all), size(loader_room(download_file(downloads, ""))));
    else snprintf(s, cap, "%s", T("Здесь появятся фильмы и серии, которые можно смотреть без сети. Кнопка «Скачать» есть на странице фильма, а у серии она в меню: задержи на ней палец."));
}

void kept_draw(int focused)
{
    char s[400];
    if (!downloads_n) {
        kept_room(s, sizeof s);
        put_lines(U.medium, 30, s, LEFT, TOP + 40, FIT(1100), 8, 44, 0.8f, 0);
        return;
    }
    for (int i = 0; i < downloads_n; i++) {
        const Download *d = &downloads[i];
        float y = TOP + ((float)i - P.y) * ROW_H, a = fminf(1, fmaxf(0, 1 + (y - TOP) / (ROW_H / 2.0f))), mid = y + THUMB_H / 2.0f;
        int near = y > -2 * ROW_H && y < H + ROW_H, lit = focused && !U.finger && i == P.row;
        Card *c = near ? poster_of(d) : NULL;
        if (c) {
            keep_picture(c, download_file(d, "poster.jpg"), d->state == D_COMES || d->state == D_THERE, TAG_KEPT_POSTER, 0, d->serial, THUMB_W, THUMB_H, 2 + i);
            if (c->poster) fade(&c->in, 1, 0.2f, 1 / 60.0f);
        }
        if (a <= 0 || y > H) continue;
        if (lit && !P.cross) r_shape(LEFT - 14, y - 12, WIDE - CROSS, ROW_H - 2, 26, 255, 255, 255, 46, 0, 1, 1);
        draw_picture(c ? c->poster : NULL, NULL, LEFT, y, THUMB_W, THUMB_H, 0, 0, c ? c->in : 0, a);
        float x = LEFT + THUMB_W + 28;
        int room = WIDE - CROSS - THUMB_W - 48;
        put(U.semi, 30, d->title, x, y + 26, room, 0, a);
        kept_about(d, s, sizeof s);
        put(U.medium, 24, s, x, y + 64, room, 0, a * 0.66f);
        kept_state(d, s, sizeof s);
        put(U.medium, 24, s, x, y + 98, room, 0, a * 0.66f);
        float part = d->state == D_THERE ? d->seconds ? (float)d->place / (float)d->seconds : 0 : d->pieces ? (float)d->got / (float)d->pieces : 0;
        if (d->state != D_THERE || (part > 0 && part < 1)) {
            r_shape(x, y + 122, (float)room, 7, 3.5f, 255, 255, 255, (Uint8)(50 * a), 0, 1, 1);
            if (part > 0) r_shape(x, y + 122, fmaxf(7, (float)room * fminf(1, part)), 7, 3.5f, 255, 255, 255, (Uint8)(235 * a), 0, 1, 1);
        }
        int on = lit && P.cross;
        x = (float)(LEFT + WIDE - CROSS / 2);
        r_shape(x - 32, mid - 32, 64, 64, 32, 255, 255, 255, (Uint8)((on ? 245 : 28) * a), 0, 1, 1);
        put_grey(U.semi, 44, "×", x, mid - 2, 0, 1, a, on ? 20 : 255);
    }
    kept_room(s, sizeof s);
    put(U.medium, 24, s, LEFT, TOP + ((float)downloads_n - P.y) * ROW_H + 30, 0, 0, 0.6f);
}
