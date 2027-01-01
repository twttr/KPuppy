/* See login.h. The signing in itself is app.c's. */
#include "login.h"
#include "app.h"
#include "shared.h"
#include "title.h"
#include "ui.h"
#include "words.h"

#include <stdio.h>
#include <string.h>

/* The cinemas are at the top, side by side, and after them the code of another device, if the app knows a server for that. */
#define TABS (2 + shared_there())
#define TAB_W (FIT(900) / 3)
enum { TAB_H = 72, KEY_W = 150, KEY_H = 72, KEYS = 12, DIGITS = 8 };
#define LOWER (DOWN < 0 ? -125 : TALL ? DOWN / 2 : DOWN)
#define TAB_Y (150 + LOWER) /* (what's here is in the middle then) */
#define KEYS_X (W / 2 - 3 * KEY_W / 2)
#define KEYS_Y (560 + LOWER)
static const Cinema *const cinemas[] = { &kinopub, &vokino };
static const char pad[KEYS + 1] = "123456789 0<";

static struct {
    int on;      /* the keys are there, not a cinema's code */
    int key;     /* in focus; -1: the tabs are */
    int asked;   /* whether the code is right */
    char typed[DIGITS + 1];
} P = { .key = -1 };

static int tab(void) { return P.on ? 2 : cinema == cinemas[1]; }

static void to_tab(int i)
{
    if (i < 0 || i >= TABS) return;
    P.on = i == 2;
    P.key = -1;
    P.typed[0] = 0;
    if (i < 2) app_to_cinema(cinemas[i]);
}

static void press(char c)
{
    size_t n = strlen(P.typed);
    if (P.asked || c == ' ') return;
    if (c == '<') {
        if (n) P.typed[n - 1] = 0;
        return;
    }
    if (n == DIGITS) return;
    P.typed[n] = c;
    P.typed[n + 1] = 0;
    if (n + 1 < DIGITS) return;
    P.asked = 1;
    app_join(P.typed);
}

void login_joined(int status)
{
    P.asked = 0;
    P.typed[0] = 0;
    if (status == 200) P.on = 0, P.key = -1;
    else message(status ? T("Код не подошёл. Попроси на том устройстве новый.") : T("Сервер общего входа не отвечает"), 6000);
}

int login_digit(SDL_Keycode k)
{
    if (!P.on || k < SDLK_0 || k > SDLK_9) return 0;
    press((char)('0' + k - SDLK_0));
    return 1;
}

int login_key(SDL_Keycode k)
{
    int dx = (k == SDLK_RIGHT) - (k == SDLK_LEFT);
    if (k == SDLK_ESCAPE) {
        if (!P.on) return 0;
        to_tab(cinema == cinemas[1]);
    } else if (P.key < 0) {
        if (dx) to_tab(tab() + dx);
        else if (P.on && (k == SDLK_DOWN || k == SDLK_RETURN)) P.key = 1;
    } else if (k == SDLK_RETURN) press(pad[P.key]);
    else if (k == SDLK_UP) P.key -= 3, P.key = P.key < 0 ? -1 : P.key;
    else if (k == SDLK_DOWN && P.key + 3 < KEYS) P.key += 3;
    else if (dx && P.key % 3 + dx >= 0 && P.key % 3 + dx < 3) P.key += dx;
    if (P.key == 9) P.key = 10; /* (there's none at the left of the 0) */
    return 1;
}

void login_point(int x, int y)
{
    float from = W / 2.0f - TABS * TAB_W / 2.0f;
    if (y >= TAB_Y && y < TAB_Y + TAB_H && x >= from && x < from + TABS * TAB_W) to_tab((int)((x - from) / TAB_W));
    if (P.on && x >= KEYS_X && x < KEYS_X + 3 * KEY_W && y >= KEYS_Y && y < KEYS_Y + KEYS / 3 * KEY_H) press(pad[(y - KEYS_Y) / KEY_H * 3 + (x - KEYS_X) / KEY_W]);
}

static void draw_pad(void)
{
    char shown[2 * DIGITS + 2] = "";
    for (int i = 0; i < DIGITS; i++) sprintf(shown + strlen(shown), "%s%c", i == DIGITS / 2 ? "  " : "", P.typed[i] && (int)strlen(P.typed) > i ? P.typed[i] : '-');
    put(U.bold, px_for(U.bold, 60, T("Код с другого устройства"), ROOM), T("Код с другого устройства"), W / 2.0f, 325 + LOWER, 0, 1, 1);
    put_middle(U.medium, 28, T("Там он в настройках: «Войти на другом устройстве»"), 385 + LOWER, 0, 0.75f);
    if (P.asked) draw_spinner(W / 2.0f, 485 + LOWER, 30, 1);
    else put(U.bold, 72, shown, W / 2.0f, 490 + LOWER, 0, 1, 1);
    glass(KEYS_X, KEYS_Y, 3 * KEY_W, KEYS / 3 * KEY_H, 36, 0.6f, 1);
    for (int i = 0; i < KEYS; i++) {
        float x = KEYS_X + i % 3 * KEY_W, y = KEYS_Y + (float)(i / 3) * KEY_H;
        int on = i == P.key && !U.finger;
        if (pad[i] == ' ') continue;
        if (on) r_shape(x + 6, y + 4, KEY_W - 12, KEY_H - 8, 24, 255, 255, 255, 245, 0, 1, 1);
        put_grey(U.semi, 38, pad[i] == '<' ? "←" : (char[2]){ pad[i] }, x + KEY_W / 2.0f, y + KEY_H / 2.0f, 0, 1, 1, on ? 20 : 255);
    }
}

void login_draw(void)
{
    float from = W / 2.0f - TABS * TAB_W / 2.0f;
    if (DOWN >= 0) put(U.medium, 32, T("Выбери кинотеатр"), W / 2.0f, 105 + LOWER, 0, 1, 0.75f);
    glass(from, TAB_Y, TABS * TAB_W, TAB_H, TAB_H / 2.0f, 1, 1);
    for (int i = 0; i < TABS; i++) {
        float x = from + (float)i * TAB_W;
        int on = i == tab();
        if (on) r_shape(x, TAB_Y, TAB_W, TAB_H, TAB_H / 2.0f, 255, 255, 255, P.key < 0 ? 245 : 150, 0, 1, 1);
        put_grey(U.semi, 30, i < 2 ? T(cinemas[i]->name) : T("По коду"), x + TAB_W / 2.0f, TAB_Y + TAB_H / 2.0f, 0, 1, on ? 1 : 0.8f, on ? 20 : 255);
    }
    if (P.on) {
        draw_pad();
        return;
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
