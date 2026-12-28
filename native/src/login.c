/* See login.h. The signing in itself is app.c's. */
#include "login.h"
#include "app.h"
#include "ui.h"
#include "words.h"

/* The cinemas are at the top, side by side. */
enum { TAB_W = 300, TAB_H = 72 };
#define LOWER (DOWN < 0 ? -125 : TALL ? DOWN / 2 : DOWN)
#define TAB_Y (150 + LOWER) /* (what's here is in the middle then) */
static const Cinema *const cinemas[] = { &kinopub, &vokino };

void login_key(SDL_Keycode k)
{
    if (k == SDLK_LEFT || k == SDLK_RIGHT) app_to_cinema(cinemas[k == SDLK_RIGHT]);
}

void login_point(int x, int y)
{
    if (y >= TAB_Y && y < TAB_Y + TAB_H && x >= W / 2 - TAB_W && x < W / 2 + TAB_W) app_to_cinema(cinemas[x >= W / 2]);
}

void login_draw(void)
{
    if (DOWN >= 0) put(U.medium, 32, T("Выбери кинотеатр"), W / 2.0f, 105 + LOWER, 0, 1, 0.75f);
    glass(W / 2.0f - TAB_W, TAB_Y, 2 * TAB_W, TAB_H, TAB_H / 2.0f, 1, 1);
    for (int i = 0; i < 2; i++) {
        float x = W / 2.0f - TAB_W * (1 - i);
        int on = cinemas[i] == cinema;
        if (on) r_shape(x, TAB_Y, TAB_W, TAB_H, TAB_H / 2.0f, 255, 255, 255, 245, 0, 1, 1);
        put_grey(U.semi, 30, T(cinemas[i]->name), x + TAB_W / 2.0f, TAB_Y + TAB_H / 2.0f, 0, 1, on ? 1 : 0.8f, on ? 20 : 255);
    }
    put(U.bold, px_for(U.bold, 60, named("Вход в %s"), ROOM), named("Вход в %s"), W / 2.0f, 325 + LOWER, 0, 1, 1);
    if (A.code_failed) {
        put_middle(U.medium, 32, named("%s не отвечает. Пробую ещё раз."), 580 + LOWER, 0, 0.8f);
        return;
    }
    if (!A.code_shown) {
        draw_spinner(W / 2.0f, 600 + LOWER, 30, 1);
        return;
    }
    put(U.medium, 32, T("Открой на телефоне или компьютере"), W / 2.0f, 425 + LOWER, 0, 1, 0.75f);
    put(U.semi, 40, kp_code.address, W / 2.0f, 485 + LOWER, FIT(1600), 1, 1);
    glass(W / 2.0f - FIT(840) / 2.0f, 565 + LOWER, FIT(840), 230, 60, 0.6f, 1);
    put(U.bold, 120, kp_code.user_code, W / 2.0f, 680 + LOWER, FIT(780), 1, 1);
    put_middle(U.medium, 32, T("и введи этот код. Дальше всё произойдёт само."), 875 + LOWER, 0, 0.75f);
}
