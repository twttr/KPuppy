/* See app.h. */
#include "app.h"
#include "disk.h"
#include "downloads.h"
#include "downloads_screen.h"
#include "grid.h"
#include "home.h"
#include "log.h"
#include "menu.h"
#include "net.h"
#include "picture.h"
#include "platform.h"
#include "player.h"
#include "settings_screen.h"
#include "settings.h"
#include "title.h"
#include "rows.h"
#include "scene.h"
#include "ui.h"
#include "views.h"
#include "words.h"

#include <stdio.h>
#include <string.h>

enum { TAG_CODE = TAG_PICTURE + 1, TAG_POLL, TAG_NOTIFY }; /* (the screens have their own) */

static const struct { const char *name; int rows; } parts[] = {
    { "Поиск", NO_ROWS }, { "Главная", HOME_ROWS }, { "Фильмы", MOVIE_ROWS }, { "Сериалы", SERIAL_ROWS }, { "Ещё", MORE_ROWS },
    { "Эфир", NO_ROWS }, { "Моё", MY_ROWS }, { "Загрузки", NO_ROWS }, { "Настройки", NO_ROWS }, { "", NO_ROWS },
};
struct App A;
static Uint32 poll_at; /* when the cinema is asked about the code again, or for one */

int part_there(int i) { return i == KEPT_PART ? downloads_there() : (i != LIVE_PART && i != MY_PART) || cinema->list_address(&(List){ i == MY_PART ? KP_HISTORY : KP_CHANNELS }, 0); }

const char *part_name(int i)
{
    static char s[60];
    if (i != OTHER_PART) return T(parts[i].name);
    snprintf(s, sizeof s, "↔ %s", T(other_cinema()->name));
    return s;
}

const Item *app_about(void)
{
    const Item *it = title_item();
    return it ? it : home_item();
}

void message(const char *s, Uint32 ms)
{
    snprintf(A.message, sizeof A.message, "%s", s);
    A.message_until = SDL_GetTicks() + ms;
    A.dirty = 1;
}

/* The rows' screen opens once those it starts with are known; a system's own views have places for what's still to come, and more than the rows. */
static void first_screen(void)
{
    int native = scene_native();
    if (A.screen != LOADING && !(native && A.screen == HOME)) return;
    int known = home_known();
    int mine = native && A.part == MY_PART; /* what's downloaded and the settings are there without the cinema */
    A.screen = known > 0 || mine || (native && known != -1) ? HOME : LOADING;
    if (known == -1 && mine) message(named("%s не отвечает"), 5000);
    else if (known < 0) message(known == -2 ? T("Здесь пока пусто") : named(U.touch ? "%s не отвечает. Коснись экрана, чтобы попробовать ещё раз." : "%s не отвечает. Нажми OK, чтобы попробовать ещё раз."), 7 * 86400000);
}

static void to_other_cinema(void);

void app_open(int part)
{
    if (part == OTHER_PART) {
        to_other_cinema();
        return;
    }
    A.part = part;
    menu_let_go();
    A.message[0] = 0;
    title_close();
    grid_close();
    kept_close();
    rows_places_too = scene_native();
    int native = scene_native(), titles = native && (part == MOVIE_PART || part == SERIAL_PART);
    home_open(titles ? NO_ROWS : native && part == SEARCH_PART ? SEARCH_ROWS : parts[part].rows, T(parts[native && part == SEARCH_PART ? MOVIE_PART : part].name));
    if (part == SEARCH_PART || part == LIVE_PART || titles) {
        A.screen = GRID;
        if (part == SEARCH_PART) grid_search();
        else if (titles) grid_part(part == MOVIE_PART ? "movie" : "serial", T(parts[part].name));
        else grid_channels();
    } else if (part == SETTINGS_PART) {
        A.screen = SETTINGS;
        settings_open();
    } else if (part == KEPT_PART) {
        A.screen = KEPT;
        kept_open();
    } else {
        A.touched = 0;
        A.screen = LOADING;
        first_screen();
    }
}

static void ask_code(void);

/* What this device is called among the account's: "LG webOS TV", "webOS 05.30.25", "KPuppy 1.0.0". */
static void tell_name(void)
{
    char version[60];
    platform_version(version, sizeof version);
    if (cinema->tell_name) cinema->tell_name(version, TAG_NOTIFY, 0, 0);
}

void sign_out(void)
{
    player_leave();
    cinema->sign_out();
    if (cinema == &kinopub) downloads_forget_places(); /* they're of the account that was here */
    job_call(cinema->leave, NULL, TAG_NOTIFY, 0);
    disk_clear(); /* it's of the account that was here */
    settings_searched(NULL);
    ask_code();
}

void app_enter(void)
{
    if (cinema->signed_in()) {
        tell_name(); /* each time, as the version may be a new one */
        settings_remind();
        app_open(HOME_PART);
    } else ask_code();
}

static void to_other_cinema(void)
{
    player_leave(); /* (it may be in a small window, and its next episode is this cinema's) */
    cinema = other_cinema();
    say("cinema: %s", cinema->name);
    settings_save();
    picture_forget();
    poll_at = 0;
    home_forget();
    A.message[0] = 0;
    app_enter();
}

void app_to_cinema(const Cinema *c)
{
    if (c != cinema) to_other_cinema();
}

static void ask_code(void)
{
    home_forget();
    menu_let_go();
    title_close();
    grid_close();
    A.screen = LOGIN;
    A.code_shown = A.code_failed = 0;
    poll_at = 0;
    job_call(cinema->ask_code, NULL, TAG_CODE, 0);
}

Screen app_under(void) { return title_item() ? TITLE : grid_is_open() ? GRID : A.part == KEPT_PART ? KEPT : HOME; }

void player_screen(int on, int told)
{
    A.screen = on ? PLAYER : app_under();
    if (!on && !told) title_refresh(); /* (else once the cinema has it) */
    A.dirty = 1;
}

/* The app is started and there's no network: what can be watched all the same. */
static void without_network(const Result *r)
{
    static int done;
    if (done || r->tag != TAG_ROW) return;
    done = r->status || A.touched;
    if (r->status || A.touched || A.part != HOME_PART || (A.screen != HOME && A.screen != LOADING) || !downloads_any()) return;
    done = 1;
    app_open(KEPT_PART);
    message(named("%s не отвечает. Вот что скачано."), 5000);
}

void app_take(Result *r)
{
    if (r->tag == TAG_VIEWS) {
        views_take(r);
        return;
    }
    A.dirty = 1;
    if (r->tag >= TAG_DOWNLOADS && r->tag < TAG_TITLE) {
        if (r->tag == TAG_OFFER) title_offer(r);
        else if (r->tag == TAG_KEPT_POSTER) kept_take(r);
        else downloads_take(r);
        return;
    }
    /* what the cinema left behind answers is of no use, but for the places that are being saved */
    if (r->from != cinema && !(r->tag >= TAG_PLAYER && r->tag < TAG_GRID)) return;
    if (r->status == 401 && (rows_asked(r) || player_mine(r) || title_asked(r) || grid_asked(r) || (A.screen == SETTINGS && r->tag >= TAG_SETTINGS && r->tag < TAG_TITLE))) {
        cinema->sign_out();
        player_forget();
        player_leave();
        disk_clear();
        ask_code();
        return;
    }
    if (r->tag >= TAG_SETTINGS && r->tag < TAG_TITLE) {
        settings_take(r);
        return;
    }
    if (r->tag >= TAG_TITLE) {
        title_take(r);
        return;
    }
    if (r->tag >= TAG_GRID) {
        grid_take(r);
        if (A.screen == GRID && !grid_is_open()) A.screen = HOME; /* the new folder is there */
        return;
    }
    if (r->tag >= TAG_PLAYER) {
        player_take(r);
        return;
    }
    if (r->tag >= TAG_HOME) {
        home_take(r, A.touched);
        without_network(r);
        first_screen();
        return;
    }
    switch (r->tag) {
    case TAG_PICTURE: picture_take(r); break;
    case TAG_CODE:
        A.code_shown = r->status == 200 && r->body;
        if (A.code_shown) memcpy(&kp_code, r->body, sizeof kp_code);
        A.code_failed = !A.code_shown;
        poll_at = SDL_GetTicks() + (Uint32)(A.code_shown ? kp_code.interval : 10) * 1000;
        break;
    case TAG_POLL:
        if (r->status == 200) {
            tell_name();
            app_open(HOME_PART);
        }
        else if (r->status == 202) poll_at = SDL_GetTicks() + (Uint32)kp_code.interval * 1000;
        else ask_code();
        break;
    }
}

void app_tick(Uint32 now)
{
    if (!poll_at || A.screen != LOGIN || (Sint32)(now - poll_at) < 0) return;
    poll_at = 0;
    if (A.code_shown) job_call(cinema->poll_code, NULL, TAG_POLL, 0);
    else ask_code();
}
