/* See picture.h. */
#include "picture.h"
#include "app.h"
#include "grid.h"
#include "home.h"
#include "title.h"
#include "ui.h"

#include <math.h>
#include <stdlib.h>

static struct {
    Tex *glow;
    Tex *now, *old;           /* the picture, and the one it covers */
    int soft, old_soft, id, asked, stood_in; /* soft: it's a poster, shown blurred */
    float in;
} P;

/* A title without a picture: better none than the one before it. */
static void no_picture(int id)
{
    r_tex_free(&P.now);
    r_tex_free(&P.old);
    P.soft = P.old_soft = 0;
    P.id = id;
    A.dirty = 1;
}

/* The next picture is late: the one of the title before goes out rather than pass for it. */
static int picture_late(Uint32 now)
{
    const Item *it = A.screen == HOME || A.screen == TITLE ? app_about() : NULL;
    return it && it->id != P.id && now - focus_moved > 400;
}

/* 0 to 1 with no visible edge where it begins or ends. */
static float soft_step(float t)
{
    t = fmaxf(0, fminf(1, t));
    return t * t * (3 - 2 * t);
}

/* The picture behind everything: it goes to the screen's edges, under the camera too. */
#define PIC_W (W + 2 * U.side)
#define PIC_H (TALL ? W * 4 / 5 + U.over : H)

/* How much of the picture is kept at a place in it: less where the words go, from the left, the foot and the top. */
static float kept(float x, float y)
{
    if (TALL) return 0.75f * (1 - soft_step((y - 0.3f * PIC_H) / (0.7f * PIC_H))) * (1 - 0.4f * soft_step(1 - y / 200)); /* it ends before the screen does */
    return (1 - 0.9f * soft_step(1 - x / 1750)) * (1 - 0.82f * soft_step((y - 330) / (H - 330))) * (1 - 0.4f * soft_step(1 - y / 200));
}

/* The same as a layer of black, for a card's poster, which is on the GPU already. */
static const Tex *veil(void)
{
    static Tex *both[2];
    static unsigned char px[96 * 54 * 4];
    Tex **t = &both[TALL];
    if (*t) return *t;
    float sx = TALL ? PIC_W / 96.0f : 20, sy = TALL ? PIC_H / 54.0f : 20;
    for (int y = 0; y < 54; y++)
        for (int x = 0; x < 96; x++) px[(y * 96 + x) * 4 + 3] = (unsigned char)(255 * (1 - kept((x + 0.5f) * sx, (y + 0.5f) * sy)) + 0.5f);
    return *t = r_tex(px, 96, 54);
}

/* It comes in over the one that's there. soft: a poster, shown blurred. */
static void show_picture(Tex *t, int soft, int id)
{
    if (P.in < 0.5f) { /* hardly there, or going out */
        r_tex_free(&P.now);
    } else {
        r_tex_free(&P.old);
        P.old = P.now;
        P.old_soft = P.soft;
    }
    P.now = t;
    P.soft = soft;
    P.id = id;
    P.in = 0;
    A.dirty = 1;
}

/* The wide frame, else the poster, blurred. */
void picture_want(Uint32 now)
{
    const Item *it = app_about();
    if (!it || (A.screen != HOME && A.screen != TITLE) || now - focus_moved < 280) return;
    if (P.asked > 0 && P.asked != it->id && job_drop(TAG_PICTURE, P.asked, 0)) P.asked = 0; /* passed by before its turn came */
    Tex *card = title_item() ? NULL : home_poster();
    if (card && it->id != P.id) show_picture(r_tex_bake(card, veil(), 480, TALL ? 480 * PIC_H / PIC_W : 270), 1, it->id); /* till the wide one is here */
    if (picture_late(now)) {
        if (P.now && P.in > 0) A.dirty = 1;
        if (it->poster[0] && P.stood_in != it->id) { /* the poster, blurred, till the wide one is here */
            P.stood_in = it->id;
            job_image(it->poster, TAG_PICTURE, it->id, 1, 480, 270, 1);
        }
    } else P.stood_in = 0;
    if (it->id < 0) return;
    if (!it->detailed && (!it->wide[0] || !it->plot)) {
        if (A.screen == HOME && home_details()) A.dirty = 1; /* (a title's page asks by itself) */
    } else if ((P.id != it->id || (P.soft && it->wide[0])) && P.asked != it->id) {
        const char *url = it->wide[0] ? it->wide : it->big[0] ? it->big : it->poster;
        P.asked = it->id;
        if (*url) job_image(url, TAG_PICTURE, it->id, !it->wide[0], it->wide[0] ? 1280 : 480, it->wide[0] ? 720 : 270, 1);
        else no_picture(it->id);
    }
}

void picture_take(Result *r)
{
    const Item *it = app_about();
    if (!it || it->id != r->a) {
        if (P.asked == r->a) P.asked = 0; /* to be asked for again when the focus is back */
        return;
    }
    if (r->b && P.id == r->a && P.now) return; /* the wide one was faster */
    if (!r->rgba) {
        if (!r->b) ((Item *)it)->wide[0] = 0, P.asked = 0; /* the poster will do */
        else no_picture(r->a);
        return;
    }
    show_picture(r_tex(r->rgba, r->w, r->h), r->b, r->a);
}

void picture_forget(void) { P.asked = P.stood_in = 0; }

void picture_turned(void)
{
    if (!P.id) return;
    no_picture(0); /* its shade is of the other form */
    picture_forget();
}

/* ---- drawing ---- */

/* Darkens the picture behind everything. Done to the picture itself, on
 * the worker, as a layer over the whole screen takes the TV's GPU 4 ms of a frame's 16. */
static void darken(Result *r)
{
    if (r->tag != TAG_PICTURE) return;
    float s = fmaxf((float)PIC_W / r->w, (float)PIC_H / r->h); /* where r_cover() puts it */
    float x0 = (r->w - PIC_W / s) / 2, y0 = (r->h - PIC_H / s) / 4;
    float *left = malloc((size_t)r->w * sizeof *left);
    if (!left) return;
    for (int x = 0; x < r->w; x++) left[x] = kept((x - x0) * s, 200) / kept(PIC_W, 200);
    for (int y = 0; y < r->h; y++) {
        float keep = kept(PIC_W, (y - y0) * s);
        unsigned char *p = r->rgba + (size_t)y * r->w * 4;
        for (int x = 0; x < r->w; x++, p += 4)
            for (int k = 0; k < 3; k++) p[k] = (unsigned char)(p[k] * keep * left[x] + (TALL ? (1 - keep) * (k == 2 ? 15 : 12) : 0) + 0.5f);
    }
    free(left);
}

void picture_start(void)
{
    P.glow = gfx_glow(256, 256);
    net_decoded = darken;
}

void picture_behind(float in)
{
    int plain = A.screen == LOGIN || A.screen == SETTINGS || A.screen == KEPT || (A.screen == GRID && !grid_asks_name());
    if (!P.now || plain || TALL || (!P.old && in < 1)) r_fill(12, 12, 15, 255);
    if (plain || !P.now) {
        r_image(P.glow, -500, -700, 1700, 1500, 176, 34, 46, 120, 0);
        r_image(P.glow, TALL ? -100 : 900, TALL ? H - 1000 : 300, 1500, 1300, 40, 60, 150, 110, 0);
    }
    if (plain) return;
    if (P.old) r_cover_shaded(P.old, -U.side, -U.over, PIC_W, PIC_H, 255, 255);
    if (P.now) r_cover_shaded(P.now, -U.side, -U.over, PIC_W, PIC_H, 255, (Uint8)(255 * in));
}

/* How blurred the screen's picture is: between a blurred one and a sharp one, a third of the fade is spent on it, and the
 * rest is seen in the backdrop, as glass sees it. */
float picture_blurred(void)
{
    if (!P.now) return 0;
    if (P.soft) return P.old && !P.old_soft ? fminf(1, 3 * P.in) : 1;
    return P.old && P.old_soft ? fminf(1, 3 * (1 - P.in)) : 0;
}

/* In two layers at most: each is 4 ms of the TV's GPU. */
void picture_draw(float shade)
{
    Uint8 lit = (Uint8)(255 * shade), dim = (Uint8)(255 - lit);
    float blurred = picture_blurred();
    if (!P.now || blurred >= 1) {
        r_backdrop_image(P.now != NULL, 255, dim);
        return;
    }
    if (P.old && !P.old_soft) r_cover_shaded(P.old, -U.side, -U.over, PIC_W, PIC_H, lit, 255);
    if (!P.old) r_cover_shaded(P.now, -U.side, -U.over, PIC_W, PIC_H, lit, (Uint8)(255 * P.in)); /* over the same dark as in the backdrop */
    else if (!P.soft) r_cover_shaded(P.now, -U.side, -U.over, PIC_W, PIC_H, lit, P.old_soft ? 255 : (Uint8)(255 * P.in));
    r_backdrop_image(1, (Uint8)(255 * blurred), dim);
}

void picture_update(float dt)
{
    int late = picture_late(SDL_GetTicks());
    if (late) r_tex_free(&P.old);
    if (P.now) fade(&P.in, late ? 0 : 1, late ? 0.3f : 0.45f, dt);
    if (P.in >= 1) r_tex_free(&P.old);
}

int picture_fades(void) { return P.in > 0 && P.in < 1; }

float picture_in(void)
{
    /* under glass a picture comes in in four steps: a new backdrop each time costs 5 ms. A blurred one is seen whole: in more */
    float steps = P.soft || P.old_soft ? 14 : 4;
    return floorf(P.in * steps) / steps;
}
