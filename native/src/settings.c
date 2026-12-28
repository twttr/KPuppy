/* See settings.h. */
#include "settings.h"
#include "cJSON.h"
#include "cinema.h"
#include "log.h"
#include "platform.h"
#include "title.h"
#include "ui.h"
#include "words.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

enum { TAG_DEVICE = TAG_SETTINGS, TAG_USER, TAG_SAVED };
enum { QUALITY, STREAM, VOICE, SUBS, SKIPPING, SERVER, UHD, HDR, HEVC, SSL_ON, MIXED, WATCHING, VIEW, LANGUAGE, LEAVE, ROWS };
enum { MOST = 12 };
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

static const struct { const char *name, *key, *about; } rows[ROWS] = {
    { "Качество видео", NULL, "С каким качеством начинать фильм. Если такого у фильма нет, берётся ближайшее. В плеере можно выбрать другое, и для этого фильма оно запомнится." },
    { "Поток", NULL, "Фиксированный сразу идёт в выбранном качестве. Адаптивный начинает с худшего и подстраивается под скорость сети: пригодится, если фильмы останавливаются." },
    { "Язык озвучки", NULL, "С какой озвучкой начинать фильм или сериал. В плеере можно выбрать другую, и для этого названия она запомнится." },
    { "Язык субтитров", NULL, "На каком языке сразу включать субтитры. В плеере их можно выключить или сменить, и для этого названия выбор запомнится." },
    { "Пропуск заставок и титров", NULL, "Кнопка в плеере, которая перематывает заставку сериала, а на титрах включает следующую серию. Где они, знает introdb.app: он получает номер сериала на IMDb, сезон и серию. Если кинотеатр не знает номера, его находит по названию Cinemeta." },
    { "Сервер", "serverLocation", "Откуда Кинопаб отдаёт видео. Попробуй другой, если фильмы грузятся медленно." },
    { "4K", "support4k", "Показывать качество 2160p у фильмов, где оно есть." },
    { "HDR", "supportHdr", "Расширенный диапазон яркости и цвета в фильмах 4K." },
    { "HEVC", "supportHevc", "Более экономный формат видео. Нужен для большинства фильмов в 4K." },
    { "Защищённое соединение", "supportSsl", "Загружать видео по HTTPS." },
    { "Смешанный плейлист", "mixedPlaylist", "Собирать в одном потоке варианты HEVC и H.264." },
    { "«Продолжить просмотр» на главной", NULL, "Ряды с начатыми фильмами и твоими сериалами на главном экране." },
    { "Вид", NULL, "Для ТВ: выбранное подсвечено, и по экрану ходят стрелками. Для касаний: списки едут за пальцем, нажатие сразу открывает, есть кнопка «Назад»." },
    { "Язык", NULL, "Язык приложения. Названия и описания остаются на русском." },
    { "Выйти из аккаунта", NULL, "Чтобы войти снова, понадобится новый код." },
};
static const struct { const char *id, *name; } qualities[] = { { "2160p", "4K (2160p)" }, { "1080p", "Full HD (1080p)" }, { "720p", "HD (720p)" }, { "480p", "SD (480p)" } };
static const struct { const char *id, *name; } languages[] = { { "ru", "Русский" }, { "en", "English" }, { "de", "Deutsch" } };
static const char *const views[] = { "Авто", "Для ТВ", "Для касаний" };
static const char *const streams[] = { "Фиксированный", "Адаптивный" };

static const char *const spoken[] = { "", "rus", "ukr", "eng", "ger", "fre", "spa", "ita", "pol", "jpn", "kor" };
enum { SPOKEN = sizeof spoken / sizeof *spoken, CHANNELS = sizeof settings.channel / sizeof *settings.channel };

Settings settings = { .quality = "1080p", .watching = 1, .skips = 1, .subs_size = 1 };

/* What KinoPub keeps, or alone has. */
static int there(int row) { return row == VIEW ? platform_touch() >= 0 : cinema->ask_device || !(rows[row].key || row == STREAM); }

static struct {
    char file[600];
    int device, failed;                     /* its id at KinoPub; 0: not known yet */
    int on[ROWS];                           /* the switches KinoPub keeps */
    struct { int id; char name[80]; } server[MOST];
    int servers, server_now;
    char user[80], until[120];
    int row, open, option, first, sure;     /* open: the options of the row; sure: leaving was pressed once */
    int top; float y, yv;                   /* the first of the rows in sight, where they don't all fit */
    float open_in;
} P;

void settings_save(void)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "quality", settings.quality);
    cJSON_AddBoolToObject(o, "adaptive", settings.adaptive);
    cJSON_AddBoolToObject(o, "watching", settings.watching);
    cJSON_AddBoolToObject(o, "skips", settings.skips);
    cJSON_AddStringToObject(o, "voice", settings.voice);
    cJSON_AddStringToObject(o, "subs", settings.subs);
    cJSON_AddNumberToObject(o, "subs_size", settings.subs_size);
    cJSON_AddNumberToObject(o, "subs_place", settings.subs_place);
    cJSON_AddNumberToObject(o, "subs_back", settings.subs_back);
    cJSON_AddNumberToObject(o, "view", settings.view);
    cJSON_AddNumberToObject(o, "reminded", settings.reminded);
    cJSON_AddItemToObject(o, "channels", cJSON_CreateIntArray(settings.channel, CHANNELS));
    cJSON_AddStringToObject(o, "language", languages[words_language].id);
    cJSON_AddStringToObject(o, "cinema", cinema->key);
    char *text = cJSON_PrintUnformatted(o);
    keep_file(P.file, text); /* whole even when the TV's power goes just then */
    free(text);
    cJSON_Delete(o);
}

void settings_channel(int id)
{
    int k = 0;
    if (settings.channel[0] == id) return;
    while (k < CHANNELS - 1 && settings.channel[k] != id) k++;
    memmove(settings.channel + 1, settings.channel, (size_t)k * sizeof *settings.channel);
    settings.channel[0] = id;
    settings_save();
}

/* That of the system's menu, till another is chosen. */
static int menu_language(void)
{
    char its[40];
    platform_locale(its, sizeof its);
    say("the system's menu: %s", *its ? its : "language unknown");
    return words_of_locale(its);
}

static void take_view(void) { U.touch = settings.view ? settings.view == 2 : platform_touch() == 1; U.finger &= U.touch; }

static int saved_number(const cJSON *o, const char *key, int most, int other)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(v) && v->valuedouble >= 0 && v->valuedouble <= most ? (int)v->valuedouble : other;
}

void settings_init(const char *data_dir)
{
    char text[2000] = "";
    snprintf(P.file, sizeof P.file, "%s/settings.json", data_dir);
    FILE *f = fopen(P.file, "r");
    if (f) {
        text[fread(text, 1, sizeof text - 1, f)] = 0;
        fclose(f);
    }
    cJSON *o = cJSON_Parse(text);
    const cJSON *q = cJSON_GetObjectItemCaseSensitive(o, "quality");
    for (int i = 0; i < 4; i++) if (cJSON_IsString(q) && !strcmp(q->valuestring, qualities[i].id)) strcpy(settings.quality, qualities[i].id);
    const cJSON *l = cJSON_GetObjectItemCaseSensitive(o, "language");
    if (!cJSON_IsString(l)) words_language = menu_language();
    for (int i = 0; i < 3; i++) if (cJSON_IsString(l) && !strcmp(l->valuestring, languages[i].id)) words_language = i;
    settings.adaptive = kp_adaptive = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "adaptive"));
    settings.watching = !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(o, "watching"));
    settings.skips = !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(o, "skips"));
    const cJSON *voice = cJSON_GetObjectItemCaseSensitive(o, "voice"), *subs = cJSON_GetObjectItemCaseSensitive(o, "subs");
    for (int i = 0; i < SPOKEN; i++) {
        if (cJSON_IsString(voice) && !strcmp(voice->valuestring, spoken[i])) strcpy(settings.voice, spoken[i]);
        if (cJSON_IsString(subs) && !strcmp(subs->valuestring, spoken[i])) strcpy(settings.subs, spoken[i]);
    }
    settings.subs_size = saved_number(o, "subs_size", 3, 1);
    settings.subs_place = saved_number(o, "subs_place", 3, 0);
    settings.subs_back = saved_number(o, "subs_back", 2, 0);
    settings.view = saved_number(o, "view", 2, 0);
    take_view();
    U.finger = U.touch;
    settings.reminded = saved_number(o, "reminded", 1000000, 0);
    const cJSON *channels = cJSON_GetObjectItemCaseSensitive(o, "channels");
    for (int i = 0; i < CHANNELS; i++) {
        const cJSON *c = cJSON_GetArrayItem(channels, i);
        settings.channel[i] = cJSON_IsNumber(c) ? (int)c->valuedouble : 0;
    }
    const cJSON *c = cJSON_GetObjectItemCaseSensitive(o, "cinema");
    if (cJSON_IsString(c) && !strcmp(c->valuestring, vokino.key)) cinema = &vokino;
    cJSON_Delete(o);
}

void settings_open(void)
{
    P.row = P.open = P.sure = P.failed = 0;
    P.user[0] = 0;
    cinema->ask_user(TAG_USER, 0, 0);
    if (cinema->ask_device) cinema->ask_device(TAG_DEVICE, 0, 0);
}

void settings_remind(void) { cinema->ask_user(TAG_USER, 1, 0); }

static int number(const cJSON *v) { return cJSON_IsNumber(v) ? (int)v->valuedouble : cJSON_IsString(v) ? atoi(v->valuestring) : cJSON_IsTrue(v); }

static void take_device(const char *json)
{
    cJSON *o = cJSON_Parse(json);
    const cJSON *d = cJSON_GetObjectItemCaseSensitive(o, "device"), *s = cJSON_GetObjectItemCaseSensitive(d, "settings"), *v;
    P.device = number(cJSON_GetObjectItemCaseSensitive(d, "id"));
    P.failed = !P.device;
    for (int i = 0; i < ROWS; i++)
        if (rows[i].key && i != SERVER) P.on[i] = number(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(s, rows[i].key), "value")) != 0;
    P.servers = P.server_now = 0;
    cJSON_ArrayForEach(v, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(s, "serverLocation"), "value")) {
        const cJSON *name = cJSON_GetObjectItemCaseSensitive(v, "label");
        if (P.servers == MOST || !cJSON_IsString(name)) continue;
        P.server[P.servers].id = number(cJSON_GetObjectItemCaseSensitive(v, "id"));
        snprintf(P.server[P.servers].name, sizeof P.server->name, "%s", name->valuestring);
        if (number(cJSON_GetObjectItemCaseSensitive(v, "selected"))) P.server_now = P.servers;
        P.servers++;
    }
    say("settings: 4K %d, HDR %d, HEVC %d, HTTPS %d, mixed %d, %d servers", P.on[UHD], P.on[HDR], P.on[HEVC], P.on[SSL_ON], P.on[MIXED], P.servers);
    cJSON_Delete(o);
}

static void take_user(const char *json, int remind)
{
    static const char *const months[] = { "января", "февраля", "марта", "апреля", "мая", "июня", "июля", "августа", "сентября", "октября", "ноября", "декабря" };
    cJSON *o = cJSON_Parse(json);
    const cJSON *u = cJSON_GetObjectItemCaseSensitive(o, "user"), *s = cJSON_GetObjectItemCaseSensitive(u, "subscription"), *name = cJSON_GetObjectItemCaseSensitive(u, "username"),
                *end = cJSON_GetObjectItemCaseSensitive(s, "end_time");
    time_t t = cJSON_IsNumber(end) ? (time_t)end->valuedouble : 0;
    struct tm tm;
    if (cJSON_IsString(name)) snprintf(P.user, sizeof P.user, "%s", name->valuestring);
    if (!number(cJSON_GetObjectItemCaseSensitive(s, "active"))) snprintf(P.until, sizeof P.until, T("Подписка неактивна"));
    else if (t > 0 && localtime_r(&t, &tm)) snprintf(P.until, sizeof P.until, T("Подписка до %d %s %d"), tm.tm_mday, T(months[tm.tm_mon]), tm.tm_year + 1900);
    else snprintf(P.until, sizeof P.until, T("Подписка активна"));
    time_t now = time(NULL);
    if (remind && t > now && t - now < 7 * 86400 && settings.reminded != (int)(now / 86400) && localtime_r(&t, &tm)) {
        char s[160];
        snprintf(s, sizeof s, T("Подписка на Кинопаб закончится %d %s"), tm.tm_mday, T(months[tm.tm_mon]));
        message(s, 8000);
        say("the subscription ends in %d days", (int)((t - now) / 86400));
        settings.reminded = (int)(now / 86400);
        settings_save();
    }
    cJSON_Delete(o);
}

void settings_take(Result *r)
{
    if (r->tag == TAG_USER) {
        if (r->status == 200) take_user(r->body, r->a);
    } else if (r->tag == TAG_DEVICE) {
        if (r->status == 200) take_device(r->body);
        else P.failed = 1;
    } else if (r->status != 200) {
        message(T("Кинопаб не сохранил настройку"), 4000);
        cinema->ask_device(TAG_DEVICE, 0, 0);
    }
}

/* ---- options ---- */

static int options(int row) { return row == QUALITY ? 4 : row == STREAM ? 2 : row == VOICE || row == SUBS ? SPOKEN : row == LANGUAGE || row == VIEW ? 3 : row == SERVER ? P.servers : 0; }

static int option_now(void)
{
    if (P.row == STREAM) return settings.adaptive;
    if (P.row == SERVER) return P.server_now;
    for (int i = 0; i < SPOKEN; i++) if ((P.row == VOICE || P.row == SUBS) && !strcmp(spoken[i], P.row == VOICE ? settings.voice : settings.subs)) return i;
    if (P.row == VIEW) return settings.view;
    if (P.row == LANGUAGE) return words_language;
    for (int i = 0; i < 4; i++) if (!strcmp(settings.quality, qualities[i].id)) return i;
    return 1;
}

static const char *option_name(int row, int k)
{
    if (row == VOICE || row == SUBS) return k ? kp_language(spoken[k]) : row == VOICE ? T("первая в списке") : T("не включать");
    return row == QUALITY ? qualities[k].name : row == STREAM ? T(streams[k]) : row == VIEW ? T(views[k]) : row == LANGUAGE ? languages[k].name : P.server[k].name;
}

static void choose(void)
{
    P.open = 0;
    if (P.option == option_now()) return;
    if (P.row == SERVER) {
        P.server_now = P.option;
        cinema->tell_setting(P.device, rows[SERVER].key, P.server[P.option].id, TAG_SAVED, 0, 0);
        return;
    }
    if (P.row == QUALITY) strcpy(settings.quality, qualities[P.option].id);
    else if (P.row == VOICE) strcpy(settings.voice, spoken[P.option]);
    else if (P.row == SUBS) strcpy(settings.subs, spoken[P.option]);
    else if (P.row == VIEW) settings.view = P.option, take_view();
    else if (P.row == STREAM) settings.adaptive = kp_adaptive = P.option;
    else {
        words_language = P.option;
        cinema->ask_user(TAG_USER, 0, 0); /* how long the subscription lasts is said in words */
    }
    settings_save();
}

static void press(void)
{
    if (rows[P.row].key && !P.device) {
        message(P.failed ? T("Кинопаб не ответил, спрашиваю ещё раз") : T("Жду ответа Кинопаба"), 3000);
        if (P.failed) settings_open();
        return;
    }
    if (options(P.row)) {
        P.open = 1;
        P.option = option_now();
        P.first = P.option > 6 ? P.option - 6 : 0;
    } else if (P.row == WATCHING || P.row == SKIPPING) {
        if (P.row == WATCHING) settings.watching = !settings.watching;
        else settings.skips = !settings.skips;
        settings_save();
    } else if (P.row == LEAVE) {
        if (P.sure) sign_out();
        else message(U.touch ? T("Нажми ещё раз, чтобы выйти") : T("Нажми OK ещё раз, чтобы выйти"), 4000);
        P.sure = !P.sure;
    } else if (rows[P.row].key && P.row != SERVER) {
        P.on[P.row] = !P.on[P.row];
        cinema->tell_setting(P.device, rows[P.row].key, P.on[P.row], TAG_SAVED, 0, 0);
    }
}

int settings_key(SDL_Keycode k)
{
    if (P.open) {
        if (k == SDLK_RETURN) choose();
        else if (k == SDLK_ESCAPE || k == SDLK_LEFT) P.open = 0;
        else strip_move(options(P.row), &P.option, &P.first, OPTIONS, (k == SDLK_DOWN) - (k == SDLK_UP));
        return 1;
    }
    if (k == SDLK_RETURN) {
        press();
        return 1;
    }
    P.sure = 0;
    if (k == SDLK_ESCAPE || (k == SDLK_UP && !P.row)) return 0;
    if (k == SDLK_UP) do P.row--; while (!there(P.row));
    if (k == SDLK_DOWN && P.row < ROWS - 1) do P.row++; while (!there(P.row));
    if (k == SDLK_RIGHT && options(P.row)) press();
    return 1;
}

/* How many of the rows are above that one; ROWS: how many there are. */
static int above(int row) { int n = 0; for (int i = 0; i < row; i++) n += there(i); return n; }
/* As many rows as are out of sight at the foot of the screen. */
static int hidden(void) { int over = TOP + above(ROWS) * ROW_H + 30 + USER_H - (PHONE ? TABS_Y : H); return over > 0 ? (over + ROW_H - 1) / ROW_H : 0; }

void settings_drag(const Drag *d)
{
    if (!d->tall) return;
    if (!P.open) P.top = drag(&P.y, &P.yv, -d->by / ROW_H, d->end, hidden());
    else if (!d->end) roll(&P.first, &P.option, options(P.row), OPTIONS, -d->by / OPTION_H);
}

int settings_point(int x, int y)
{
    if (P.open && x >= SIDE_X && y >= TOP) {
        int k = P.first + (y - OPTIONS_Y) / OPTION_H;
        if (y < OPTIONS_Y || k >= options(P.row) || k >= P.first + OPTIONS) {
            if (TALL && y > OPTIONS_Y) P.open = 0; /* a tap beside them */
            return 0;
        }
        P.option = k;
        return 1;
    }
    int k = -1, n = (int)(((float)(y - TOP)) / ROW_H + P.y);
    if (P.open && U.finger) P.open = 0; /* a tap beside it */
    if (P.open || x < LEFT || x >= LEFT + LIST_W || y < TOP) return 0;
    while (n >= 0 && ++k < ROWS) n -= there(k);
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
        if (!there(i)) continue;
        float d = (float)above(i) - P.y, y = TOP + d * ROW_H, mid = y + ROW_H / 2.0f;
        if (d < -0.5f || y > H) continue; /* under the menu, or below the screen */
        int lit = focused && i == P.row && (!U.finger || P.open), ink = lit ? 20 : 255;
        if (lit) r_shape(LEFT + 12, y + 2, LIST_W - 24, ROW_H - 4, 26, 255, 255, 255, P.open ? 150 : 245, 0, 1, 1);
        const float x = LEFT + INNER, right = LEFT + LIST_W - INNER;
        float taken = 0; /* by what it's set to */
        if (i == LEAVE) {
        } else if (rows[i].key && !P.device) {
            put_grey(U.medium, 28, "…", right, mid, 0, 2, 0.6f, ink);
        } else if (i == WATCHING || i == SKIPPING || (rows[i].key && i != SERVER)) {
            taken = 82;
            draw_switch(right - 62, mid, i == WATCHING ? settings.watching : i == SKIPPING ? settings.skips : P.on[i], lit);
        } else {
            int row = P.row;
            P.row = i; /* (option_now() is about it) */
            taken = 20 + (float)put_grey(U.medium, 28, i == SERVER && !P.servers ? T("не указан") : option_name(i, option_now()), right, mid, PHONE ? 270 : 330, 2, 0.75f, ink);
            P.row = row;
        }
        int most = PHONE ? (int)(right - x - taken) : 620, px = PHONE ? px_for(U.semi, 28, T(rows[i].name), most) : 30;
        put_grey(U.semi, px, T(rows[i].name), x, mid, most, 0, 1, ink);
    }
    if (P.user[0]) {
        float x = PHONE ? LEFT : SIDE_X, y = PHONE ? TOP + ((float)above(ROWS) - P.y) * ROW_H + 60 : 890;
        put(U.bold, 36, P.user, x, y, SIDE_W, 0, 1);
        put(U.medium, 28, P.until, x, y + 48, SIDE_W, 0, 0.7f);
    }
    float a = P.open_in;
    if (a < 1 && focused && !TALL) put_lines(U.medium, PHONE ? 28 : 30, T(rows[P.row].about), SIDE_X, TOP + 30, SIDE_W, PHONE ? 12 : 10, PHONE ? 40 : 44, (1 - a) * 0.8f, 0);
    int n = options(P.row), shown = n < OPTIONS ? n : OPTIONS;
    if (a > 0 && n) {
        float h = (float)(OPTIONS_Y - TOP + shown * OPTION_H + 20);
        if (TALL) r_shape(SIDE_X, TOP, SIDE_W, h, 36, 30, 30, 36, (Uint8)(250 * a), 0, 1, 1), put(U.bold, 30, T(rows[P.row].name), SIDE_X + 44, TOP + 46, SIDE_W - 88, 0, a);
        r_shape(SIDE_X, TOP, SIDE_W, h, 36, 255, 255, 255, (Uint8)(24 * a), 0, 1, 1);
        for (int k = P.first; k < n && k < P.first + shown; k++) {
            float y = OPTIONS_Y + (k - P.first) * OPTION_H, mid = y + OPTION_H / 2.0f;
            int ink = k == P.option ? 20 : 255;
            if (k == P.option) r_shape(SIDE_X + 14, y + 2, SIDE_W - 28, OPTION_H - 4, 22, 255, 255, 255, (Uint8)(245 * a), 0, 1, 1);
            if (k == option_now()) put_grey(U.bold, 28, "✓", SIDE_X + 48, mid, 0, 1, a, ink);
            put_grey(U.semi, 28, option_name(P.row, k), SIDE_X + 78, mid, SIDE_W - 120, 0, a, ink);
        }
    }
}
