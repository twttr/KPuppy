/* See settings.h and settings_rows.h. */
#include "settings_rows.h"
#include "app.h"
#include "cJSON.h"
#include "cinema.h"
#include "log.h"
#include "platform.h"
#include "shared.h"
#include "title.h"
#include "video.h"
#include "words.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { TAG_DEVICE = TAG_SETTINGS, TAG_USER, TAG_SAVED };
enum { MOST = 12 };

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
    { "Загрузка в несколько соединений", NULL, "Бета-функция. Может помочь, если фильмы останавливаются при быстром интернете. Если они перестали загружаться, выключи." },
    { "Общий вход (бета)", NULL, "Войди в кинотеатры один раз. Здесь появится код: введи его на другом устройстве на экране входа, в разделе «По коду», и там откроются оба кинотеатра. Настройки Кинопаба тоже станут общими. Вход хранится на сервере KPuppy зашифрованным, ключ есть только у твоих устройств. Подробнее: github.com/twttr/KPuppy, docs/privacy.md." },
    { "Выйти из аккаунта", NULL, "Чтобы войти снова, понадобится новый код." },
};
static const struct { const char *id, *name; } qualities[] = { { "2160p", "4K (2160p)" }, { "1080p", "Full HD (1080p)" }, { "720p", "HD (720p)" }, { "480p", "SD (480p)" } };
static const struct { const char *id, *name; } languages[] = { { "ru", "Русский" }, { "en", "English" }, { "de", "Deutsch" } };
static const char *const views[] = { "Авто", "Для ТВ", "Для касаний" };
static const char *const streams[] = { "Фиксированный", "Адаптивный" };

static const char *const spoken[] = { "", "rus", "ukr", "eng", "ger", "fre", "spa", "ita", "pol", "jpn", "kor" };
enum { SPOKEN = sizeof spoken / sizeof *spoken, CHANNELS = sizeof settings.channel / sizeof *settings.channel, SEARCHED = sizeof settings.searched / sizeof *settings.searched };

Settings settings = { .quality = "1080p", .watching = 1, .skips = 1, .subs_size = 1 };

static struct {
    char file[600];
    int device;                             /* its id at KinoPub; 0: not known yet */
    int on[ROWS];                           /* the switches KinoPub keeps */
    struct { int id; char name[80]; } server[MOST];
    int servers, server_now;
} P;
Account account;

/* What KinoPub keeps, or alone has. */
int setting_there(int row)
{
    return row == AHEAD ? video_alone : row == VIEW ? platform_touch() >= 0 : row == SHARED ? shared_there() : cinema->ask_device || !(rows[row].key || row == STREAM);
}

void settings_save(void)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "quality", settings.quality);
    cJSON_AddBoolToObject(o, "adaptive", settings.adaptive);
    cJSON_AddBoolToObject(o, "watching", settings.watching);
    cJSON_AddBoolToObject(o, "skips", settings.skips);
    cJSON_AddBoolToObject(o, "ahead", settings.ahead);
    cJSON_AddStringToObject(o, "voice", settings.voice);
    cJSON_AddStringToObject(o, "subs", settings.subs);
    cJSON_AddNumberToObject(o, "subs_size", settings.subs_size);
    cJSON_AddNumberToObject(o, "subs_place", settings.subs_place);
    cJSON_AddNumberToObject(o, "subs_back", settings.subs_back);
    cJSON_AddNumberToObject(o, "view", settings.view);
    cJSON_AddNumberToObject(o, "reminded", settings.reminded);
    cJSON_AddItemToObject(o, "channels", cJSON_CreateIntArray(settings.channel, CHANNELS));
    cJSON *searched = cJSON_AddArrayToObject(o, "searched");
    for (int i = 0; i < SEARCHED && *settings.searched[i]; i++) cJSON_AddItemToArray(searched, cJSON_CreateString(settings.searched[i]));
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

void settings_searched(const char *words)
{
    if (!words) {
        memset(settings.searched, 0, sizeof settings.searched);
        settings_save();
        return;
    }
    int k = 0;
    if (!*words || !strcmp(settings.searched[0], words)) return;
    while (k < SEARCHED - 1 && strcmp(settings.searched[k], words)) k++;
    memmove(settings.searched + 1, settings.searched, (size_t)k * sizeof *settings.searched);
    snprintf(settings.searched[0], sizeof *settings.searched, "%s", words);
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

int settings_touch(void) { return settings.view ? settings.view == 2 : platform_touch() == 1; }

static int saved_number(const cJSON *o, const char *key, int most, int other)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(v) && v->valuedouble >= 0 && v->valuedouble <= most ? (int)v->valuedouble : other;
}

void settings_init(const char *data_dir)
{
    char text[4000] = "";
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
    settings.ahead = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "ahead"));
    const cJSON *voice = cJSON_GetObjectItemCaseSensitive(o, "voice"), *subs = cJSON_GetObjectItemCaseSensitive(o, "subs");
    for (int i = 0; i < SPOKEN; i++) {
        if (cJSON_IsString(voice) && !strcmp(voice->valuestring, spoken[i])) strcpy(settings.voice, spoken[i]);
        if (cJSON_IsString(subs) && !strcmp(subs->valuestring, spoken[i])) strcpy(settings.subs, spoken[i]);
    }
    settings.subs_size = saved_number(o, "subs_size", 3, 1);
    settings.subs_place = saved_number(o, "subs_place", 3, 0);
    settings.subs_back = saved_number(o, "subs_back", 2, 0);
    settings.view = saved_number(o, "view", 2, 0);
    settings.reminded = saved_number(o, "reminded", 1000000, 0);
    const cJSON *channels = cJSON_GetObjectItemCaseSensitive(o, "channels");
    for (int i = 0; i < CHANNELS; i++) {
        const cJSON *c = cJSON_GetArrayItem(channels, i);
        settings.channel[i] = cJSON_IsNumber(c) ? (int)c->valuedouble : 0;
    }
    const cJSON *searched = cJSON_GetObjectItemCaseSensitive(o, "searched");
    for (int i = 0; i < SEARCHED; i++) {
        const cJSON *c = cJSON_GetArrayItem(searched, i);
        snprintf(settings.searched[i], sizeof *settings.searched, "%s", cJSON_IsString(c) ? c->valuestring : "");
    }
    const cJSON *c = cJSON_GetObjectItemCaseSensitive(o, "cinema");
    if (cJSON_IsString(c) && !strcmp(c->valuestring, vokino.key)) cinema = &vokino;
    cJSON_Delete(o);
}

void settings_ask(void)
{
    account.failed = 0;
    account.user[0] = 0;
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
    account.failed = !P.device;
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
    if (cJSON_IsString(name)) snprintf(account.user, sizeof account.user, "%s", name->valuestring);
    if (!number(cJSON_GetObjectItemCaseSensitive(s, "active"))) snprintf(account.until, sizeof account.until, T("Подписка неактивна"));
    else if (t > 0 && localtime_r(&t, &tm)) snprintf(account.until, sizeof account.until, T("Подписка до %d %s %d"), tm.tm_mday, T(months[tm.tm_mon]), tm.tm_year + 1900);
    else snprintf(account.until, sizeof account.until, T("Подписка активна"));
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
        else account.failed = 1;
    } else if (r->status != 200) {
        message(T("Кинопаб не сохранил настройку"), 4000);
        cinema->ask_device(TAG_DEVICE, 0, 0);
    }
}

/* ---- rows ---- */

const char *setting_name(int row) { return T(rows[row].name); }
const char *setting_about(int row)
{
    static char s[300];
    if (row == LEAVE && shared_on()) return T("Вход общий, поэтому выйдешь из обоих кинотеатров. Другие устройства останутся.");
    if (row != SHARED || !setting_on(SHARED)) return T(rows[row].about);
    if (!A.code[0]) return T("Сейчас здесь появится код для другого устройства.");
    snprintf(s, sizeof s, T("Код %s. Введи его на другом устройстве: на экране входа, в разделе «По коду». Код меняется каждые 5 минут."), A.code);
    return s;
}
int setting_waits(int row) { return rows[row].key && !P.device; }
int setting_options(int row) { return row == QUALITY ? 4 : row == STREAM ? 2 : row == VOICE || row == SUBS ? SPOKEN : row == LANGUAGE || row == VIEW ? 3 : row == SERVER ? P.servers : 0; }

int setting_now(int row)
{
    if (row == STREAM) return settings.adaptive;
    if (row == SERVER) return P.server_now;
    for (int i = 0; i < SPOKEN; i++) if ((row == VOICE || row == SUBS) && !strcmp(spoken[i], row == VOICE ? settings.voice : settings.subs)) return i;
    if (row == VIEW) return settings.view;
    if (row == LANGUAGE) return words_language;
    for (int i = 0; i < 4; i++) if (!strcmp(settings.quality, qualities[i].id)) return i;
    return 1;
}

const char *setting_option(int row, int k)
{
    if (row == VOICE || row == SUBS) return k ? kp_language(spoken[k]) : row == VOICE ? T("первая в списке") : T("не включать");
    return row == QUALITY ? qualities[k].name : row == STREAM ? T(streams[k]) : row == VIEW ? T(views[k]) : row == LANGUAGE ? languages[k].name : P.server[k].name;
}

void setting_choose(int row, int k)
{
    if (k == setting_now(row)) return;
    if (row == SERVER) {
        P.server_now = k;
        cinema->tell_setting(P.device, rows[SERVER].key, P.server[k].id, TAG_SAVED, 0, 0);
        return;
    }
    if (row == QUALITY) strcpy(settings.quality, qualities[k].id);
    else if (row == VOICE) strcpy(settings.voice, spoken[k]);
    else if (row == SUBS) strcpy(settings.subs, spoken[k]);
    else if (row == VIEW) settings.view = k;
    else if (row == STREAM) settings.adaptive = kp_adaptive = k;
    else {
        words_language = k;
        cinema->ask_user(TAG_USER, 0, 0); /* how long the subscription lasts is said in words */
    }
    settings_save();
}

/* The switches the app keeps itself; NULL: it's not one. */
static int *own(int row) { return row == WATCHING ? &settings.watching : row == SKIPPING ? &settings.skips : row == AHEAD ? &settings.ahead : NULL; }

int setting_is_switch(int row) { return row == SHARED || own(row) || (rows[row].key && row != SERVER); }
int setting_on(int row) { return row == SHARED ? A.sharing == BEGINS || (shared_on() && A.sharing != ENDS) : own(row) ? *own(row) : P.on[row]; }

const char *setting_ends(int row, const char **about)
{
    *about = row == LEAVE ? setting_about(LEAVE) : T("Вход сотрётся с сервера KPuppy. Это устройство останется в кинотеатрах, а остальные выйдут, как только свяжутся с сервером.");
    return row == LEAVE ? setting_name(LEAVE) : row == SHARED && setting_on(SHARED) ? T("Выключить общий вход") : NULL;
}

void setting_switch(int row)
{
    if (row == SHARED) {
        if (setting_on(SHARED)) share_no_more();
        else share();
        return;
    }
    if (own(row)) {
        *own(row) = !*own(row);
        settings_save();
        return;
    }
    P.on[row] = !P.on[row];
    cinema->tell_setting(P.device, rows[row].key, P.on[row], TAG_SAVED, 0, 0);
}
