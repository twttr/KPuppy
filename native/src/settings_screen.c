/* See settings_screen.h. What the rows are and what they do is settings_rows.h's. */
#include "settings_screen.h"
#include "settings_rows.h"
#include "app.h"
#include "title.h"
#include "words.h"

#include <math.h>

#define TOP (PHONE ? 146 : 176)
#define ROW_H (PHONE ? 84 : 58)
#define OPTION_H (TALL ? 76 : 66)
#define OPTIONS (DOWN < 0 ? 7 : 8) /* at once */
#define INNER (TALL ? 28 : 44) /* from a row's edge to its words */
/* What's at the side: the options, what the row is about, the account. Upright the options lie over the rows */
#define SIDE_W (TALL ? ROOM : PHONE ? 440 : 648)
#define LIST_W (TALL ? ROOM : PHONE ? ROOM - 60 - SIDE_W : 1000)
#define SIDE_X (TALL ? LEFT : LEFT + LIST_W + (PHONE ? 60 : 88))
#define OPTIONS_Y (TOP + (TALL ? 84 : 20)) /* upright there's the row's name over them */
#define USER_H (PHONE ? 130 : 0) /* on a phone the account is below the rows */

static struct {
    int row, open, option, first, sure;     /* open: the options of the row; sure: leaving was pressed once */
    int top; float y, yv;                   /* the first of the rows in sight, where they don't all fit */
    float open_in;
} P;

void settings_open(void)
{
    P.row = P.open = P.sure = 0;
    settings_ask();
}

static void choose(void)
{
    P.open = 0;
    setting_choose(P.row, P.option);
    U.touch = settings_touch(); /* (it may have been the view) */
    U.finger &= U.touch;
}

static int waits(void)
{
    if (!setting_waits(P.row)) return 0;
    message(account.failed ? T("Кинопаб не ответил, спрашиваю ещё раз") : T("Жду ответа Кинопаба"), 3000);
    if (account.failed) settings_open();
    return 1;
}

void settings_press(int row, int k)
{
    P.row = row;
    if (waits()) return;
    if (row == LEAVE) sign_out();
    else if (setting_is_switch(row)) setting_switch(row);
    else if (k >= 0 && k < setting_options(row)) {
        P.option = k;
        choose();
    }
}

static void press(void)
{
    if (waits()) return;
    if (setting_options(P.row)) {
        P.open = 1;
        P.option = setting_now(P.row);
        P.first = P.option > 6 ? P.option - 6 : 0;
    } else if (setting_ends(P.row, &(const char *){ 0 })) {
        if (P.sure && P.row == SHARED) setting_switch(SHARED);
        else if (P.sure) sign_out();
        else if (P.row == SHARED) message(U.touch ? T("Нажми ещё раз, чтобы выключить. Другие устройства выйдут из кинотеатров.") : T("Нажми OK ещё раз, чтобы выключить. Другие устройства выйдут из кинотеатров."), 6000);
        else message(U.touch ? T("Нажми ещё раз, чтобы выйти") : T("Нажми OK ещё раз, чтобы выйти"), 4000);
        P.sure = !P.sure;
    } else if (setting_is_switch(P.row)) {
        setting_switch(P.row);
    }
}

int settings_key(SDL_Keycode k)
{
    if (P.open) {
        if (k == SDLK_RETURN) choose();
        else if (k == SDLK_ESCAPE || k == SDLK_LEFT) P.open = 0;
        else strip_move(setting_options(P.row), &P.option, &P.first, OPTIONS, (k == SDLK_DOWN) - (k == SDLK_UP));
        return 1;
    }
    if (k == SDLK_RETURN) {
        press();
        return 1;
    }
    P.sure = 0;
    if (k == SDLK_ESCAPE || (k == SDLK_UP && !P.row)) return 0;
    if (k == SDLK_UP) do P.row--; while (!setting_there(P.row));
    if (k == SDLK_DOWN && P.row < ROWS - 1) do P.row++; while (!setting_there(P.row));
    if (k == SDLK_RIGHT && setting_options(P.row)) press();
    return 1;
}

/* How many of the rows are above that one; ROWS: how many there are. */
static int above(int row) { int n = 0; for (int i = 0; i < row; i++) n += setting_there(i); return n; }
/* As many rows as are out of sight at the foot of the screen. */
static int hidden(void) { int over = TOP + above(ROWS) * ROW_H + 30 + USER_H - (PHONE ? TABS_Y : H); return over > 0 ? (over + ROW_H - 1) / ROW_H : 0; }

void settings_drag(const Drag *d)
{
    if (!d->tall) return;
    if (!P.open) P.top = drag(&P.y, &P.yv, -d->by / ROW_H, d->end, hidden());
    else if (!d->end) roll(&P.first, &P.option, setting_options(P.row), OPTIONS, -d->by / OPTION_H);
}

int settings_point(int x, int y)
{
    if (P.open && x >= SIDE_X && y >= TOP) {
        int k = P.first + (y - OPTIONS_Y) / OPTION_H;
        if (y < OPTIONS_Y || k >= setting_options(P.row) || k >= P.first + OPTIONS) {
            if (TALL && y > OPTIONS_Y) P.open = 0; /* a tap beside them */
            return 0;
        }
        P.option = k;
        return 1;
    }
    int k = -1, n = (int)(((float)(y - TOP)) / ROW_H + P.y);
    if (P.open && U.finger) P.open = 0; /* a tap beside it */
    if (P.open || x < LEFT || x >= LEFT + LIST_W || y < TOP) return 0;
    while (n >= 0 && ++k < ROWS) n -= setting_there(k);
    if (k >= ROWS) return 0;
    if (k != P.row) P.sure = 0;
    P.row = k;
    return 1;
}

void settings_update(float dt)
{
    int at = above(P.row), most = hidden(), seen = above(ROWS) - most;
    if (!U.finger) P.top = at < P.top ? at : at >= P.top + seen ? at - seen + 1 : P.top;
    if (P.top > most) P.top = most;
    spring(&P.y, &P.yv, (float)P.top, 0.45f, 1, dt);
    fade(&P.open_in, (float)P.open, 0.15f, dt);
}

/* ---- drawing ---- */

static void draw_switch(float x, float y, int on, int lit)
{
    if (on) r_shape(x, y - 17, 62, 34, 17, 52, 199, 89, 255, 0, 1, 1);
    else r_shape(x, y - 17, 62, 34, 17, lit ? 0 : 255, lit ? 0 : 255, lit ? 0 : 255, 60, 0, 1, 1);
    r_shape(x + (on ? 31 : 3), y - 14, 28, 28, 14, 255, 255, 255, 255, 0, 1, 1);
}

void settings_draw(int focused)
{
    r_shape(LEFT, TOP - 12, LIST_W, fminf(((float)above(ROWS) - P.y) * ROW_H + 24, (float)(H - TOP + 60)), 36, 255, 255, 255, 20, 0, 1, 1);
    for (int i = 0; i < ROWS; i++) {
        if (!setting_there(i)) continue;
        float d = (float)above(i) - P.y, y = TOP + d * ROW_H, mid = y + ROW_H / 2.0f;
        if (d < -0.5f || y > H) continue; /* under the menu, or below the screen */
        int lit = focused && i == P.row && (!U.finger || P.open), ink = lit ? 20 : 255;
        if (lit) r_shape(LEFT + 12, y + 2, LIST_W - 24, ROW_H - 4, 26, 255, 255, 255, P.open ? 150 : 245, 0, 1, 1);
        const float x = LEFT + INNER, right = LEFT + LIST_W - INNER;
        float taken = 0; /* by what it's set to */
        if (i == LEAVE) {
        } else if (setting_waits(i)) {
            put_grey(U.medium, 28, "…", right, mid, 0, 2, 0.6f, ink);
        } else if (setting_is_switch(i)) {
            taken = 82;
            if (i == SHARED && A.code[0]) taken += 20 + (float)put_grey(U.bold, PHONE ? 32 : 36, A.code, right - 82, mid, 0, 2, 1, ink);
            draw_switch(right - 62, mid, setting_on(i), lit);
        } else {
            taken = 20 + (float)put_grey(U.medium, 28, !setting_options(i) ? T("не указан") : setting_option(i, setting_now(i)), right, mid, PHONE ? 270 : 330, 2, 0.75f, ink);
        }
        int most = PHONE ? (int)(right - x - taken) : 620, px = PHONE ? px_for(U.semi, 28, setting_name(i), most) : 30;
        put_grey(U.semi, px, setting_name(i), x, mid, most, 0, 1, ink);
    }
    if (account.user[0]) {
        float x = PHONE ? LEFT : SIDE_X, y = PHONE ? TOP + ((float)above(ROWS) - P.y) * ROW_H + 60 : 890;
        put(U.bold, 36, account.user, x, y, SIDE_W, 0, 1);
        put(U.medium, 28, account.until, x, y + 48, SIDE_W, 0, 0.7f);
    }
    float a = P.open_in;
    if (a < 1 && focused && !TALL) put_lines(U.medium, PHONE ? 28 : 30, setting_about(P.row), SIDE_X, TOP + 30, SIDE_W, PHONE ? 12 : 10, PHONE ? 40 : 44, (1 - a) * 0.8f, 0);
    int n = setting_options(P.row), shown = n < OPTIONS ? n : OPTIONS;
    if (a > 0 && n) {
        float h = (float)(OPTIONS_Y - TOP + shown * OPTION_H + 20);
        if (TALL) r_shape(SIDE_X, TOP, SIDE_W, h, 36, 30, 30, 36, (Uint8)(250 * a), 0, 1, 1), put(U.bold, 30, setting_name(P.row), SIDE_X + 44, TOP + 46, SIDE_W - 88, 0, a);
        r_shape(SIDE_X, TOP, SIDE_W, h, 36, 255, 255, 255, (Uint8)(24 * a), 0, 1, 1);
        for (int k = P.first; k < n && k < P.first + shown; k++) {
            float y = OPTIONS_Y + (k - P.first) * OPTION_H, mid = y + OPTION_H / 2.0f;
            int ink = k == P.option ? 20 : 255;
            if (k == P.option) r_shape(SIDE_X + 14, y + 2, SIDE_W - 28, OPTION_H - 4, 22, 255, 255, 255, (Uint8)(245 * a), 0, 1, 1);
            if (k == setting_now(P.row)) put_grey(U.bold, 28, "✓", SIDE_X + 48, mid, 0, 1, a, ink);
            put_grey(U.semi, 28, setting_option(P.row, k), SIDE_X + 78, mid, SIDE_W - 120, 0, a, ink);
        }
    }
}
