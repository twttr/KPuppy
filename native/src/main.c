/* KPuppy: the window, the keys and fingers, a frame of what's on it.
 * Drawn by Home+'s renderer (homeplus/), in a space of 1920 x 1080. */
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "app.h"
#include "disk.h"
#include "downloads.h"
#include "downloads_screen.h"
#include "gfx.h"
#include "grid.h"
#include "home.h"
#include "cinema.h"
#include "log.h"
#include "login.h"
#include "menu.h"
#include "net.h"
#include "picture.h"
#include "platform.h"
#include "player.h"
#include "shared.h"
#include "settings_screen.h"
#include "settings.h"
#include "title.h"
#include "ui.h"
#include "video.h"
#include "views.h"
#include "words.h"

static struct {
    SDL_Window *win;
    Uint32 ok_at;             /* OK went down on a card, and hasn't come up; 0: it isn't down */
    Uint32 ok_seen;           /* the last sign of it from the remote, the first or a repeat */
    int ok_done;              /* it was held long enough, and what follows of it means nothing */
    int side, wide, high; /* as SDL counts: what's left free at the left and at the right, or upright at the top; how wide and high what's drawn is */
    int fits; /* the view the size was found for; -1: to be found anew */
    int pressed, pressed_x, pressed_y; /* a finger rests there */
    Uint32 pressed_at;
    int hidden, diagnostics;
} S;

/* ---- drawing ---- */

static void draw_clock(void)
{
    if (TALL) return; /* there's no room */
    char s[8];
    time_t t = time(NULL);
    struct tm tm;
    if (!localtime_r(&t, &tm)) return;
    strftime(s, sizeof s, "%H:%M", &tm);
    glass(W - 48 - 130, 52, 130, 57, 28.5f, 1, 1);
    put(U.semi, 28, s, W - 48 - 65, 80, 0, 1, 1);
}

static struct Pace {
    unsigned frames, late;
    float work, worst; /* ms of the app's own work per frame: an average, the most */
} pace[SCREENS]; /* by screen */

/* What the frames that had more to do than draw took, on the home screen: which of these makes them late. */
static struct { unsigned frames, late; double work; } costs[8];
static const char *const cost_names[] = { "none", "backdrop", "fading picture", "backdrop + fading", "new textures", "backdrop + textures", "fading + textures", "all" };

static void costs_say(void)
{
    for (int i = 0; i < 8; i++)
        if (costs[i].frames) say("  %s: %u frames, %u late, %.1f ms", cost_names[i], costs[i].frames, costs[i].late, costs[i].work / costs[i].frames);
}

static int resident_mb(void)
{
    long pages = 0;
    FILE *f = fopen("/proc/self/statm", "r");
    if (f) {
        if (fscanf(f, "%*d %ld", &pages) != 1) pages = 0;
        fclose(f);
    }
    return (int)(pages * (sysconf(_SC_PAGESIZE) / 1024) / 1024);
}

static void draw_diagnostics(void)
{
    char s[240];
    const struct Pace P = pace[A.screen];
    r_shape(40, 40, W - 80, H - 80, 30, 0, 0, 0, 243, 0, 1, 1);
    snprintf(s, sizeof s, T("Кадров: %u, опоздало: %u, работа на кадр: %.1f мс, худший: %.1f мс, память: %d МБ, картинки: %d МБ"), P.frames, P.late,
             P.work, P.worst, resident_mb(), (int)(r_texture_bytes(NULL) >> 20));
    put(U.semi, 27, s, 80, 90, W - 160, 0, 1);
    for (int i = 0; log_line(i, s, sizeof s); i++) put(U.medium, 23, s, 80, 145 + i * 36, W - 160, 0, 0.85f);
}

static void update(float dt, const VideoInfo *v)
{
    U.spin = fmodf(U.spin + dt, 1);
    menu_update(dt);
    home_update(dt, !M.on);
    if (A.screen == TITLE || title_menu()) title_update(dt);
    if (A.screen == SETTINGS) settings_update(dt);
    if (A.screen == KEPT) kept_update(dt);
    if (A.screen == GRID) grid_update(dt);
    picture_update(dt);
    if (A.screen == PLAYER) player_update(dt, v);
}

static void render(float dt, const VideoInfo *v)
{
    moving = 0;
    update(dt, v);
    if (A.screen == PLAYER && v->shown) {
        r_frame_begin_clear();
        player_draw(v);
    } else {
        r_use_backdrop(0);
        r_backdrop_note();
        float in = picture_in();
        picture_behind(in);
        if (!r_backdrop_unchanged(0) || U.measure) {
            r_backdrop_begin(0);
            picture_behind(in);
            r_backdrop_end();
        }
        part("backdrop (only when it changes)");
        r_frame_begin(12, 12, 15);
        /* a poster in place of a wide frame is shown blurred */
        int asks = A.screen == GRID && grid_asks_name(); /* over the home screen */
        U.blurred = A.screen == HOME || A.screen == TITLE || asks ? picture_blurred() : 0;
        if (A.screen == PLAYER) {
            r_backdrop_image(1, 255, 90);
            player_draw(v);
        } else if (A.screen == HOME || A.screen == TITLE || asks) {
            /* a title's page has more to read over the picture, and more yet further down */
            float shade = A.screen == TITLE ? 0.72f - 0.32f * title_down() : 1;
            picture_draw(shade);
            part("behind");
            draw_clock();
            if (A.screen == TITLE) {
                title_draw();
                if (U.finger) draw_back(1);
            } else {
                if (!PHONE && !scene_native()) menu_draw();
                part("menu");
                home_draw();
            }
            if (player_asked()) {
                glass(W / 2.0f - 70, 330, 140, 140, 40, 1, 1);
                draw_spinner(W / 2.0f, 400, 34, 1);
            }
        } else {
            r_backdrop_image(0, 255, 0); /* the glows, in one layer */
            part("behind");
            if (A.screen == GRID) grid_draw(!M.on);
            if (A.screen == GRID && U.finger && !grid_is_part()) draw_back(1);
            if (A.screen != LOGIN) draw_clock();
            if (A.screen != LOGIN && !PHONE && !scene_native() && (!grid_is_open() || grid_is_part())) menu_draw();
            if (A.screen == LOGIN) login_draw();
            else if (A.screen == GRID) part("the rest of the catalogue");
            else if (A.screen == SETTINGS) settings_draw(!M.on);
            else if (A.screen == KEPT) kept_draw(!M.on);
            else if (!A.message[0]) draw_spinner(W / 2.0f, 540, 34, 1);
        }
    }
    if (menu_has_tabs()) menu_draw_tabs();
    if (A.screen == GRID && grid_asks_name()) grid_draw(1);
    if (title_menu()) title_menu_draw();
    if (A.message[0] && !(A.screen == PLAYER && scene_native())) {
        if ((Sint32)(A.message_until - SDL_GetTicks()) <= 0) {
            A.message[0] = 0;
        } else {
            float half = fminf((float)W - 420, (float)text_w(U.semi, 30, A.message)) / 2 + 40;
            float y = title_menu() ? H - 120 : 505; /* (the menu is in the middle) */
            if (TALL) {
                float more = put_middle(U.semi, 28, A.message, 0, 0, 0);
                r_shape(16, y, W - 32, 74 + more, 37, 20, 20, 24, 235, 0, 1, 1);
                put_middle(U.semi, 28, A.message, y + 37, 0, 1);
            } else r_shape(W / 2.0f - half, y, 2 * half, 74, 37, 20, 20, 24, 235, 0, 1, 1);
            if (!TALL) put(U.semi, 30, A.message, W / 2.0f, y + 37, W - 420, 1, 1);
        }
    }
    if (S.diagnostics) draw_diagnostics();
    ui_words_clean();
}

/* ---- keys ---- */

static int is_back(SDL_Keycode k) { return k == SDLK_ESCAPE || k == SDLK_AC_BACK || k == SDLK_BACKSPACE; }

/* LG's SDL puts the scancode where the key's code should be. */
/* A key as the screens know it. The system's own keys come from platform_key() by the names in platform.h; the rest is SDL's, the same everywhere. */
static SDL_Keycode remote_key(SDL_Keycode k)
{
    switch (k = platform_key(k)) {
    case SDLK_KP_ENTER: case SDLK_SELECT: return SDLK_RETURN; /* (the middle of Android's remote) */
    case SDLK_AUDIOREWIND: return SDLK_AUDIOPREV;
    case SDLK_AUDIOFASTFORWARD: return SDLK_AUDIONEXT;
    default: return k;
    }
}

/* While the TV's keyboard is up: 1, if the key is about the text. A letter comes as SDL_TEXTINPUT too. */
static int typing_key(SDL_Keycode k)
{
    int to = remote_key(k), erase = to == SDLK_BACKSPACE;
    if (to == SDLK_CLEAR) { /* its "Clear all" */
        say("the TV's keyboard: cleared");
        grid_type("");
        return 1;
    }
    say("the TV's keyboard: a key%s", erase ? ", backspace" : is_back(to) ? ", back" : to == SDLK_RETURN ? ", return" : "");
    if (erase) grid_type(NULL);
    return erase || !(is_back(to) || to == SDLK_RETURN || to == SDLK_LEFT || to == SDLK_RIGHT || to == SDLK_UP || to == SDLK_DOWN);
}

/* Keys that move a focus: it has to be seen then. */
static int by_keys(SDL_Keycode k) { return k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_UP || k == SDLK_DOWN || k == SDLK_RETURN; }

/* The title in focus, when OK held on it opens its menu. */
static const Item *to_hold(void)
{
    if (M.on || S.diagnostics || player_asked() || title_menu()) return NULL;
    const Item *it = A.screen == HOME ? home_item() : A.screen == GRID ? grid_item() : A.screen == TITLE ? title_like() : NULL;
    return it && it->id > 0 ? it : NULL;
}

static int holdable(void) { return to_hold() || (A.screen == TITLE && !M.on && !S.diagnostics && !player_asked() && title_on_episode()); }

static void hold(void)
{
    const Item *it = to_hold();
    S.ok_at = 0;
    A.dirty = A.touched = 1;
    if (it) title_menu_open(it);
    else title_hold();
    A.message[0] = 0;
}

/* Back on the first screen. 0: the app ends. In the hand Back is a swipe from the screen's edge, made before one thinks: there it takes two. */
static int leave_home(void)
{
    static Uint32 asked;
    if (!U.touch || (asked && SDL_GetTicks() - asked < 3000)) return 0;
    asked = SDL_GetTicks() | 1;
    message(T("Ещё раз «Назад», чтобы выйти"), 3000);
    return 1;
}

/* 0: the app ends. */
static int key(SDL_Keycode sym, int scancode)
{
    SDL_Keycode k = remote_key(sym);
    A.dirty = A.touched = 1;
    if (A.screen == GRID && grid_typing() && typing_key(sym)) return 1;
    if (k == SDLK_y && A.screen == PLAYER && !S.diagnostics) { /* the qualities */
        player_key(k);
        return 1;
    }
    if (A.screen == LOGIN && login_digit(k)) return 1;
    if (k == SDLK_0 || k == SDLK_b || (k == SDLK_y && !(A.screen == TITLE && !S.diagnostics && title_yellow()))) {
        S.diagnostics = !S.diagnostics;
        return 1;
    }
    if (k == SDLK_y) return 1;
    if (S.diagnostics && is_back(k)) {
        S.diagnostics = 0;
        return 1;
    }
    if (A.screen == PLAYER && (k == SDLK_v || k == SDLK_s || player_media_key(k))) {
        player_key(k);
        return 1;
    }
    if (k == SDLK_v) {
        if (M.on || S.diagnostics || player_asked() || title_menu()) return 1;
        if (A.screen == HOME) home_red();
        if (A.screen == GRID) grid_red();
        return 1;
    }
    if (M.more) { /* a tap has chosen from it, or Back closes it */
        M.more = 0;
        if (is_back(k)) return 1;
    }
    if (scene_covers() && !is_back(k)) return 1; /* its focus isn't seen */
    int arrow = k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_UP || k == SDLK_DOWN;
    if (!arrow && k != SDLK_RETURN && !is_back(k)) {
        say("key %d (scancode %d) does nothing", (int)sym, scancode);
        return 1;
    }
    if (title_menu()) {
        title_key(is_back(k) ? SDLK_ESCAPE : k);
        return 1;
    }
    if (A.screen == PLAYER) {
        player_key(is_back(k) ? SDLK_ESCAPE : k);
        return 1;
    }
    if (player_asked()) {
        if (is_back(k)) player_forget();
        return 1;
    }
    if (A.screen == TITLE) {
        title_key(is_back(k) ? SDLK_ESCAPE : k);
        if (!title_item()) A.screen = app_under();
        return 1;
    }
    if (A.screen == LOGIN) {
        return login_key(is_back(k) ? SDLK_ESCAPE : k);
    }
    if (M.on) {
        if (is_back(k) && A.part == HOME_PART) return leave_home();
        if (is_back(k)) app_open(HOME_PART);
        else if (k == SDLK_RETURN && M.pill != A.part) app_open(M.pill);
        else menu_key(k);
        return 1;
    }
    if (A.screen == SETTINGS || A.screen == KEPT) {
        if (scene_covers()) {
            scene_back();
            return 1;
        }
        if ((A.screen == KEPT ? kept_key : settings_key)(is_back(k) ? SDLK_ESCAPE : k)) return 1;
        if (k == SDLK_UP) M.on = 1;
        else app_open(HOME_PART);
        return 1;
    }
    if (A.screen == GRID) {
        focus_moved = SDL_GetTicks();
        if (scene_covers()) scene_back();
        else if (grid_key(is_back(k) ? SDLK_ESCAPE : k)) {
            if (title_item()) A.screen = TITLE;
        } else if (k == SDLK_UP) {
            M.on = 1;
        } else if (grid_is_part()) {
            app_open(HOME_PART);
        } else {
            grid_close();
            A.screen = HOME;
        }
        return 1;
    }
    if (is_back(k)) {
        if (A.part == HOME_PART) return leave_home();
        app_open(HOME_PART);
        return 1;
    }
    if (A.screen == LOADING && k == SDLK_UP) M.on = 1;
    if (A.screen == LOADING && k == SDLK_RETURN && A.message[0]) app_open(A.part);
    if (A.screen != HOME) return 1;
    if (!home_key(k)) M.on = 1;
    A.screen = app_under();
    return 1;
}

/* The pointer: the card under it takes the focus. */
static int point(int x, int y)
{
    A.touched = 1;
    if (title_menu()) {
        A.dirty = 1;
        return title_point(x, y);
    }
    if (A.screen == PLAYER) {
        A.dirty = 1;
        return player_point(x, y);
    }
    if (A.screen == TITLE && !player_asked()) {
        A.dirty = 1;
        return title_point(x, y);
    }
    if (A.screen == GRID && grid_asks_name()) {
        grid_point(x, y);
        if (!grid_is_open()) A.screen = HOME;
        A.dirty = 1;
        return 0;
    }
    int menu = player_asked() ? -1 : menu_point(x, y);
    if (menu >= 0) return menu;
    if ((A.screen != SETTINGS && A.screen != KEPT && A.screen != GRID && A.screen != HOME) || (A.screen == HOME && player_asked())) return 0;
    if (!(A.screen == GRID ? grid_point(x, y) : A.screen == SETTINGS ? settings_point(x, y) : A.screen == KEPT ? kept_point(x, y) : home_point(x, y))) return 0;
    M.on = 0;
    A.dirty = 1;
    return 1;
}

static void hide(int hidden)
{
    if (S.hidden == hidden) return;
    say(hidden ? "in the background" : "back in front");
    S.hidden = hidden;
    A.dirty = 1;
    S.ok_at = 0;
    int away = video_info().cast[0] || video_floats(); /* the TV goes on with it, or a small window */
    if (hidden && !video_alone && (A.screen == PLAYER || player_aside()) && (away || !player_asked())) {
        if (!away) player_pause();
    } else if (hidden) player_forget(), player_leave();
}

/* ---- start ---- */

static int kept_in(const char *dir)
{
    static const char *const files[] = { "tokens.json", "vokino.json", "shared.json", "settings.json", "choices.json" };
    char path[600];
    for (unsigned i = 0; i < sizeof files / sizeof *files; i++) {
        snprintf(path, sizeof path, "%s/%s", dir, files[i]);
        if (access(path, R_OK) == 0) return 1;
    }
    return 0;
}

/* Where the sign-in is kept: of these, where it was written last, else the first that can be written. A TV may open one of them later: webOS in developer mode does, as it starts. */
static const char *data_dir(const char *base)
{
    static char dir[500];
    const char *home = getenv("HOME"), *set = getenv("KPUPPY_DATA");
    char *pref = SDL_GetPrefPath("KPuppy", KPUPPY_ID);
    char list[5][500] = { "" };
    snprintf(list[0], sizeof list[0], "%s", set ? set : "");
    snprintf(list[1], sizeof list[1], "%s", pref ? pref : "");
    if (home) snprintf(list[2], sizeof list[2], "%s/." KPUPPY_ID, home);
    snprintf(list[3], sizeof list[3], "%sdata", base);
    if (platform_data) strcpy(list[4], platform_data);
    SDL_free(pref);
    dir[0] = 0;
    time_t newest = 0;
    for (int i = 0; i < 5; i++) {
        struct stat st;
        if (!list[i][0]) continue;
        if (!dir[0]) mkdir(list[i], 0700);
        if (lstat(list[i], &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == geteuid() && access(list[i], W_OK) == 0) {
            time_t at = kept_in(list[i]) ? st.st_mtime : 0;
            if (!dir[0] || at > newest) strcpy(dir, list[i]), newest = at;
            if (!i) break; /* (it was asked for) */
        }
    }
    if (dir[0]) {
        chmod(dir, 0700); /* (that developer mode opens it to all, too) */
        say("data in %s", dir);
        return dir;
    }
    say("nowhere to keep the sign-in");
    return "/tmp";
}

static Font *font(const char *base, const char *name)
{
    char path[600];
    snprintf(path, sizeof path, "%sassets/fonts/Inter-%s.ttf", base, name);
    return font_load(path);
}

/* The form of the screen: a tablet's is higher than a TV's, a phone's wider, and small, so there all is drawn larger: words as large as
 * other apps have them. What's under a phone's camera stays free, and held sideways as much on the other side. */
static void fit(void)
{
    int w = 0, h = 0, high = U.touch && platform_small() ? 780 : 1080, wide = high * 16 / 9;
    SDL_GetWindowSize(S.win, &w, &h);
    int upright = h > w;
    if (upright) high = platform_small() ? 1173 : 1440, wide = platform_small() ? 660 : 1080;
    S.side = platform_side();
    if (upright) h -= S.side;
    else w -= 2 * S.side;
    if (w <= 0 || h <= 0) w = wide, h = high;
    int was = TALL;
    U.top = upright ? S.side * wide / w : 0;
    U.foot = U.top * 34 / 47; /* the line's place on an iPhone, which has both or none */
    U.side = upright || !S.side ? 0 : S.side * high / h + 1; /* (rounded up) */
    U.over = U.top ? U.top + 1 : 0;
    W = upright || h * wide > w * high ? wide : w * high / h;
    H = upright || h * wide > w * high ? h * wide / w : high;
    if (was != TALL) picture_turned();
    S.high = h;
    S.fits = U.touch;
    S.wide = w;
    say("the screen: %d x %d, drawn as %d x %d, %d free at the %s", w, h, W, H, S.side, upright ? "top" : "sides");
}

/* Where the pointer or a finger is, in the space that's drawn in. */
static float across(float x) { return (x - (float)(TALL ? 0 : S.side)) * W / S.wide; }
static float below(float y) { return (y - (float)(TALL ? S.side : 0)) * W / S.wide; }
/* The window's size. */
static float whole_w(void) { return (float)(S.wide + (TALL ? 0 : 2 * S.side)); }
static float whole_h(void) { return (float)(S.high + (TALL ? S.side : 0)); }
/* What's left free, as a part of the longer side. */
static float free_part(void) { return (float)S.side / (TALL ? whole_h() : whole_w()); }

#include "script.h"

/* A tap: what's there is pressed at once. 0: the app ends. */
static int tap(int x, int y)
{
    if (A.screen == LOGIN) return login_point(x, y), 1;
    int leads_back = A.screen == TITLE || (A.screen == GRID && !grid_is_part() && !grid_asks_name());
    if (leads_back && !title_menu() && x < BACK_W && y < BACK_H) return key(SDLK_ESCAPE, 0);
    return point(x, y) || (A.screen == LOADING && A.message[0]) ? key(SDLK_RETURN, 0) : 1;
}

/* In the view for fingers what's under one moves with it; in the TV's a drag moves the focus against it, a step at a time. 0: the app ends. */
static int finger(const SDL_TouchFingerEvent *f)
{
    enum { STEP = 130, SLACK = 22 };
    static SDL_FingerID id;
    static float x, y, speed; /* where it was told of last, or the last step was made */
    static Uint32 at;
    static int down, dragged;
    static Drag d;
    float to_x = across(f->x * whole_w()), to_y = below(f->y * whole_h());
    A.dirty = A.touched = 1;
    if (f->type == SDL_FINGERDOWN) {
        if (down) return 1; /* a second finger */
        id = f->fingerId;
        down = 1;
        dragged = S.ok_done = 0;
        x = to_x, y = to_y;
        speed = 0;
        at = f->timestamp;
        d = (Drag){ .x = (int)x, .y = (int)y };
        U.finger = U.touch;
    } else if (!down || f->fingerId != id) {
        return 1;
    }
    int up = f->type == SDL_FINGERUP;
    if (up) down = 0;
    S.pressed = !up && !dragged && !S.ok_done && A.screen != PLAYER; /* (a finger never lies still: held once, it isn't again) */
    if (f->type == SDL_FINGERDOWN) S.pressed_x = d.x, S.pressed_y = d.y, S.pressed_at = SDL_GetTicks();
    if (A.screen == PLAYER && !title_menu()) {
        player_finger(f->type, (int)to_x, (int)to_y);
        return 1;
    }
    if (S.ok_done) return 1; /* it was held */
    float dx = to_x - x, dy = to_y - y;
    if (!dragged) {
        if (fmaxf(fabsf(dx), fabsf(dy)) < SLACK) return up ? tap(d.x, d.y) : 1;
        dragged = 1;
        S.pressed = 0;
        d.tall = fabsf(dy) > fabsf(dx);
        if (A.screen == GRID && grid_typing()) grid_key(SDLK_ESCAPE); /* its keyboard goes */
    }
    if (U.finger) {
        Uint32 gone = f->timestamp - at;
        d.end = up;
        d.by = d.tall ? dy : dx;
        x = to_x, y = to_y;
        at = f->timestamp;
        if (gone) speed += (d.by * 1000 / (float)gone - speed) * fminf(1, (float)gone / 40);
        if (up) d.by = speed;
        M.more = 0;
        if (title_menu() || A.screen == TITLE) title_drag(&d);
        else if (A.screen == HOME) home_drag(&d);
        else if (A.screen == GRID) grid_drag(&d);
        else if (A.screen == SETTINGS) settings_drag(&d);
        else if (A.screen == KEPT) kept_drag(&d);
        if (up) U.held = NULL;
        return 1;
    }
    for (; dx = to_x - x, dy = to_y - y, fmaxf(fabsf(dx), fabsf(dy)) >= STEP;) {
        int wide = fabsf(dx) > fabsf(dy);
        if (wide) x += copysignf(STEP, dx), y = to_y;
        else y += copysignf(STEP, dy), x = to_x;
        if (!key(wide ? dx < 0 ? SDLK_RIGHT : SDLK_LEFT : dy < 0 ? SDLK_DOWN : SDLK_UP, 0)) return 0;
    }
    return 1;
}

/* A finger that rests on a title opens its menu, as OK held does; an episode has one of its own. */
static void finger_rests(void)
{
    S.pressed = 0;
    if ((A.screen != HOME && A.screen != GRID && A.screen != TITLE) || title_menu() || M.more || (A.screen == GRID && grid_asks_name()) || (PHONE && menu_has_tabs() && S.pressed_y >= TABS_Y) || !point(S.pressed_x, S.pressed_y)) return;
    if (holdable()) hold(), S.ok_done = 1;
}

int main(int argc, char *argv[])
{
    SDL_SetHint("SDL_WEBOS_ACCESS_POLICY_KEYS_BACK", "true"); /* Back comes to the app */
    SDL_SetHint("SDL_WEBOS_ACCESS_POLICY_KEYS_EXIT", "true");
    SDL_SetHint("SDL_WEBOS_CURSOR_SLEEP_TIME", "5000");
    SDL_SetHint("SDL_ANDROID_TRAP_BACK_BUTTON", "1");
    SDL_SetHint("SDL_TOUCH_MOUSE_EVENTS", "0"); /* finger() has them */
    SDL_SetHint("SDL_MOUSE_TOUCH_EVENTS", "0"); /* else Android's mouse is a finger as well */
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        say("SDL: %s", SDL_GetError());
        return 1;
    }
    SDL_version sdl;
    SDL_GetVersion(&sdl);
    say("KPuppy " KPUPPY_VERSION "; SDL %d.%d.%d", sdl.major, sdl.minor, sdl.patch);
    r_gl_attributes();
    S.win = SDL_CreateWindow("KPuppy", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, getenv("KPUPPY_W") ? atoi(getenv("KPUPPY_W")) : 1920, getenv("KPUPPY_H") ? atoi(getenv("KPUPPY_H")) : 1080,
                             SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | platform_window | (platform_touch() == 1 ? SDL_WINDOW_RESIZABLE : 0) | (getenv("KPUPPY_SCRIPT") ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP)); /* (that's what lets it be turned) */
    if (S.win) fit();
    if (!S.win || !r_init(S.win, W, H, free_part())) {
        say("window or OpenGL ES: %s", SDL_GetError());
        return 1;
    }
    int alpha = 0;
    SDL_GL_GetAttribute(SDL_GL_ALPHA_SIZE, &alpha);
    say("%s, alpha %d bits", r_gl_info(0), alpha);
    char base[400], ca[460];
    platform_start(base, sizeof base);
    U.medium = font(base, "Medium");
    U.semi = font(base, "SemiBold");
    U.bold = font(base, "Bold");
    if (!U.medium || !U.semi || !U.bold) {
        say("fonts are missing");
        return 1;
    }
    picture_start();
    snprintf(ca, sizeof ca, "%sassets/cacert.pem", base);
    const char *data = data_dir(base);
    kinopub.init(data);
    vokino.init(data);
    shared_init(data);
    disk_init(data);
    player_init(data);
    settings_init(data); /* (it knows which cinema it was) */
    U.touch = U.finger = settings_touch();
    U.beside = views_beside();
    net_start(ca);
    downloads_init(data);
    video_see_through(S.win);
    video_start();
    app_enter();

    Uint64 tick = SDL_GetPerformanceFrequency(), last = 0;
    Uint32 second = 0;
    int running = 1;
    while (running) {
        SDL_Event e;
        int wait = moving || A.dirty ? 0 : S.hidden ? 500 : A.screen == PLAYER ? 100 : 60;
        int views = scene_covers();
        views |= A.screen == PLAYER && scene_native(); /* theirs are over the film */
        if (views && wait) wait = S.hidden ? 500 : 30;
        if (scene_native()) views_wait(views ? wait : 0); /* (the menu is theirs over what's drawn, too) */
        int got = wait && !views ? SDL_WaitEventTimeout(&e, wait) : SDL_PollEvent(&e);
        for (; got; got = SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_QUIT: running = 0; break;
            case SDL_TEXTINPUT:
                if (A.screen != GRID || !grid_typing()) break; /* a computer's SDL sends it with every key */
                const char *letters = platform_typed(e.text.text);
                say("the TV's keyboard: %d bytes", (int)strlen(letters));
                if (*letters) grid_type(letters); /* (an empty one comes too, for its own bookkeeping) */
                A.dirty = 1;
                break;
            case SDL_KEYDOWN: {
                if (U.finger && !(A.screen == GRID && grid_typing()) && by_keys(remote_key(e.key.keysym.sym))) U.finger = 0;
                SDL_Keycode k = remote_key(e.key.keysym.sym);
                if (e.key.repeat && !(A.screen == GRID && grid_typing()) && (k == SDLK_RETURN || !(by_keys(k) || player_media_key(k)))) break; /* only moves go on while held */
                if (remote_key(e.key.keysym.sym) == SDLK_RETURN) {
                    int held = (S.ok_at || S.ok_done) && SDL_GetTicks() - S.ok_seen < 1000; /* (LG's SDL doesn't mark repeats as such) */
                    S.ok_seen = SDL_GetTicks();
                    if (held) break;
                    S.ok_done = 0;
                    if (holdable()) { /* its own work is done once it comes up */
                        S.ok_at = SDL_GetTicks() | 1;
                        break;
                    }
                }
                if (!key(e.key.keysym.sym, (int)e.key.keysym.scancode)) running = 0;
                break;
            }
            case SDL_KEYUP:
                if (remote_key(e.key.keysym.sym) != SDLK_RETURN) break;
                if (S.ok_at) key(SDLK_RETURN, 0);
                S.ok_at = S.ok_done = 0;
                break;
            case SDL_MOUSEMOTION: if (e.motion.xrel || e.motion.yrel) point((int)across(e.motion.x), (int)below((float)e.motion.y)); break; /* (the first only tells where it is) */
            case SDL_MOUSEBUTTONDOWN:
                if (A.screen == LOGIN) login_point((int)across(e.button.x), (int)below((float)e.button.y));
                else if (point((int)across(e.button.x), (int)below((float)e.button.y)) || (A.screen == LOADING && A.message[0])) {
                    if (holdable()) S.ok_at = SDL_GetTicks() | 1;
                    else key(SDLK_RETURN, 0);
                }
                break;
            case SDL_MOUSEBUTTONUP:
                if (S.ok_at) key(SDLK_RETURN, 0);
                S.ok_at = 0;
                break;
            case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP: running &= finger(&e.tfinger); break;
            case SDL_MOUSEWHEEL: if ((A.screen == HOME || A.screen == TITLE || A.screen == SETTINGS || A.screen == KEPT || A.screen == GRID || A.screen == PLAYER) && e.wheel.y) key(e.wheel.y < 0 ? SDLK_DOWN : SDLK_UP, 0); break;
            case SDL_APP_DIDENTERBACKGROUND: hide(1); break;
            case SDL_APP_DIDENTERFOREGROUND: hide(0); break;
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_HIDDEN || e.window.event == SDL_WINDOWEVENT_MINIMIZED) hide(1);
                else if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED || e.window.event == SDL_WINDOWEVENT_SHOWN || e.window.event == SDL_WINDOWEVENT_RESTORED) hide(0);
                else if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) S.fits = -1;
                break;
            }
        }
        if (S.fits != U.touch || S.side != platform_side()) fit(), r_resize(W, H, free_part()), A.dirty = 1; /* (the view for fingers has another size on a phone) */
        Uint32 now = SDL_GetTicks();
        if (S.ok_at && (Sint32)(now - S.ok_at) > 500) hold(), S.ok_done = 1;
        if (S.pressed && now - S.pressed_at > 500) finger_rests();
        /* while something moves, one answer a frame: a picture takes milliseconds to hand to the GPU */
        for (Result *r; (r = net_poll());) {
            app_take(r);
            result_free(r);
            if (moving) break;
        }
        app_tick(now);
        if (downloads_tick(now, A.screen == PLAYER || player_aside())) A.dirty = 1;
        if (A.screen == HOME) rows_tick();
        if (!S.hidden && !scene_covers()) picture_want(now); /* (iOS lets nobody draw in the background) */
        if (A.screen == GRID && grid_tick(now)) A.dirty = 1;
        VideoInfo v = video_info();
        if (A.screen == PLAYER || player_aside()) {
            player_tick(now, &v);
            v = video_info();
        }
        static Uint32 with_us; /* the TV was switched off, and nobody sees the film: not at once, as the next episode takes a moment to get there */
        int floats = video_floats();
        if (!S.hidden || v.cast[0] || floats == 2) with_us = now;
        else if (A.screen == PLAYER && v.state == VIDEO_PLAYING && now - with_us > (floats ? 1500 : 5000)) player_pause(); /* (the small window didn't come, or was closed) */
        if (now - second > 1000) { /* the clock, the film's time */
            second = now;
            A.dirty = 1;
        }
        running &= script(now);
        if (scene_covers()) {
            if (A.dirty) scene_show();
            last = 0;
            moving = A.dirty = 0;
            continue;
        }
        if (S.hidden || !(moving || A.dirty)) {
            last = 0;
            if (!wait) SDL_Delay(10);
            if (S.hidden) A.dirty = 0;
            continue;
        }
        unsigned backdrops = r_backdrops_drawn(0);
        static unsigned textures_before; /* (a poster's is made before the frame) */
        int fading = picture_fades();
        Uint64 t0 = SDL_GetPerformanceCounter();
        double gap = last ? (double)(t0 - last) / tick : 1 / 60.0;
        last = t0;
        A.dirty = 0;
        /* whole refreshes, so even motion is even however late the loop woke */
        render((float)fmin(0.1, fmax(1, floor(gap * 60 + 0.5)) / 60), &v);
        double work = (double)(SDL_GetPerformanceCounter() - t0) / tick * 1000;
        static const char *const name[] = { "signing in", "loading", "home", "catalogue", "settings", "downloads", "title", "player" };
        static int first;
        struct Pace *p = &pace[A.screen];
        p->frames++;
        p->late += gap > 0.025;
        p->work += ((float)work - p->work) / (p->frames < 200 ? p->frames : 200);
        if (p->frames > 30 && work > p->worst) p->worst = (float)work;
        if (!first++) say("first frame %.2f s after SDL's start", SDL_GetTicks() / 1000.0);
        if (p->frames % 300 == 0) say("%s: frames %u, late %u, work %.1f ms, worst %.1f ms, memory %d MB", name[A.screen], p->frames, p->late, p->work, p->worst, resident_mb());
        if (A.screen == HOME && p->frames % 300 == 0) costs_say();
        r_present();
        scene_show(); /* (now, so that what they lay over is there) */
        static int cost; /* of the frame before: it's what makes this one late */
        if (A.screen == HOME) {
            if (gap > 0.025) costs[cost].late++;
            cost = (r_backdrops_drawn(0) != backdrops) + 2 * fading + 4 * (r_textures_made() != textures_before);
            costs[cost].frames++;
            costs[cost].work += work;
        }
        textures_before = r_textures_made();
        if (!moving) last = 0;
    }
    player_leave();
    for (Uint32 since = SDL_GetTicks(); player_saving() && SDL_GetTicks() - since < 2000; SDL_Delay(10)) {
        Result *r = net_poll();
        if (r) app_take(r), result_free(r);
    }
    video_quit();
    say("the end; memory %d MB", resident_mb());
    SDL_Quit();
    _exit(0); /* the workers may be in the middle of a request */
}
