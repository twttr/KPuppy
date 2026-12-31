/* See downloads.h. A film has a folder: title.json, KinoPub's answer about the title; poster.jpg; sub0.srt...; film.m3u8, the stream's list with the pieces
 * under names of their own; pieces, their addresses, for the loader, which puts 0.ts... beside them. */
#include "downloads.h"
#include "film.h"
#include "json.h"
#include "loader.h"
#include "log.h"
#include "title.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

Download *downloads;
int downloads_n;
static char films[560]; /* the folder of them all; "": there's none */
static int serials;
static struct {
    int asked;              /* the one whose addresses are asked for, by its serial; ask_at: when that may be done again */
    Uint32 ask_at, look_at, stopped_at;
    int place;              /* the same for where one was left */
    Uint32 place_at;
} P;

int downloads_there(void) { return films[0] && loader_there() && cinema == &kinopub; }

int downloads_any(void)
{
    for (int i = 0; i < downloads_n; i++) if (downloads[i].state == D_THERE) return downloads_there();
    return 0;
}

Download *downloads_find(int id, int season, int video)
{
    for (int i = 0; i < downloads_n; i++) if (downloads[i].id == id && downloads[i].season == season && downloads[i].video == video) return &downloads[i];
    return NULL;
}

static Download *of_serial(int serial)
{
    for (int i = 0; i < downloads_n; i++) if (downloads[i].serial == serial) return &downloads[i];
    return NULL;
}

const char *download_file(const Download *d, const char *name)
{
    static char path[700];
    snprintf(path, sizeof path, "%s/%d-%d-%d%s%s", films, d->id, d->season, d->video, *name ? "/" : "", name);
    return path;
}

long long download_size(const Download *d) { return d->state == D_THERE ? d->bytes : d->got > 2 ? d->bytes / d->got * d->pieces : 0; }

/* ---- the list ---- */

static void save(void)
{
    char path[600];
    cJSON *all = cJSON_CreateArray();
    for (int i = 0; i < downloads_n; i++) {
        const Download *d = &downloads[i];
        cJSON *o = cJSON_CreateObject();
        const struct { const char *key; double is; } numbers[] = { { "id", d->id }, { "season", d->season }, { "video", d->video }, { "state", d->state }, { "pieces", d->pieces },
            { "bytes", (double)d->bytes }, { "seconds", d->seconds }, { "place", d->place }, { "known", d->known }, { "unsent", d->unsent }, { "paused", d->paused } };
        for (size_t k = 0; k < sizeof numbers / sizeof *numbers; k++) cJSON_AddNumberToObject(o, numbers[k].key, numbers[k].is);
        cJSON_AddStringToObject(o, "title", d->title);
        cJSON_AddStringToObject(o, "label", d->label);
        cJSON_AddStringToObject(o, "quality", d->quality);
        cJSON_AddStringToObject(o, "voice", d->voice);
        cJSON_AddItemToArray(all, o);
    }
    char *text = cJSON_PrintUnformatted(all);
    snprintf(path, sizeof path, "%s/list.json", films);
    if (!text || !keep_file(path, text)) say("downloads: the list isn't kept");
    free(text);
    cJSON_Delete(all);
}

static Download *add(const Download *d)
{
    Download *more = realloc(downloads, (size_t)(downloads_n + 1) * sizeof *more);
    if (!more) return NULL;
    downloads = more;
    downloads[downloads_n] = *d;
    downloads[downloads_n].serial = ++serials;
    return &downloads[downloads_n++];
}

/* Its files go; pieces: only those. */
static void clear(const char *folder, int pieces)
{
    DIR *d = opendir(folder);
    if (!d) return;
    for (struct dirent *e; (e = readdir(d));) {
        const char *end = strrchr(e->d_name, '.');
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && (!pieces || (end && !strcmp(end, ".ts")))) unlinkat(dirfd(d), e->d_name, 0);
    }
    closedir(d);
    if (!pieces) rmdir(folder);
}

/* Folders of films that aren't in the list. */
static void sweep(void)
{
    DIR *d = opendir(films);
    if (!d) return;
    for (struct dirent *e; (e = readdir(d));) {
        int id, season, video, end = 0;
        char path[900];
        if (sscanf(e->d_name, "%d-%d-%d%n", &id, &season, &video, &end) != 3 || e->d_name[end] || downloads_find(id, season, video)) continue;
        snprintf(path, sizeof path, "%s/%s", films, e->d_name);
        loader_drop(path);
        clear(path, 0);
    }
    closedir(d);
}

void downloads_init(const char *data_dir)
{
    char path[600];
    if (!loader_there() || !strcmp(data_dir, "/tmp")) return;
    snprintf(films, sizeof films, "%s/films", data_dir);
    mkdir(films, 0700);
    snprintf(path, sizeof path, "%s/list.json", films);
    Reply r = http(path, NULL, NULL);
    cJSON *all = r.body ? cJSON_Parse(r.body) : NULL;
    const cJSON *o;
    cJSON_ArrayForEach(o, all) {
        Download d = { .id = (int)num(o, "id"), .season = (int)num(o, "season"), .video = (int)num(o, "video"), .state = (int)num(o, "state"), .pieces = (int)num(o, "pieces"),
                       .bytes = (long long)num(o, "bytes"), .seconds = (int)num(o, "seconds"), .place = (int)num(o, "place"), .known = (int)num(o, "known"), .unsent = (int)num(o, "unsent"), .paused = (int)num(o, "paused") };
        snprintf(d.title, sizeof d.title, "%s", str(o, "title"));
        snprintf(d.label, sizeof d.label, "%s", str(o, "label"));
        snprintf(d.quality, sizeof d.quality, "%s", str(o, "quality"));
        snprintf(d.voice, sizeof d.voice, "%s", str(o, "voice"));
        if (d.id && add(&d) && d.state == D_COMES && !d.paused) loader_go(download_file(&d, ""));
    }
    if (all || r.status == 404) sweep(); /* (a list that can't be read costs nobody their films) */
    cJSON_Delete(all);
    free(r.body);
    if (downloads_n) say("downloads: %d", downloads_n);
}

void downloads_add(const Download *d)
{
    if (!downloads_there() || downloads_find(d->id, d->season, d->video)) return;
    Download *its = add(d);
    if (!its) return;
    its->state = D_WAITS;
    its->known = its->place;
    mkdir(download_file(its, ""), 0700);
    P.ask_at = 0;
    say("downloads: title %d, season %d, video %d in %s", d->id, d->season, d->video, d->quality);
    save();
}

void downloads_remove(Download *d)
{
    say("downloads: title %d, season %d, video %d goes", d->id, d->season, d->video);
    loader_drop(download_file(d, ""));
    clear(download_file(d, ""), 0);
    if (P.asked == d->serial) P.asked = 0;
    if (P.place == d->serial) P.place = 0;
    memmove(d, d + 1, (size_t)(&downloads[--downloads_n] - d) * sizeof *d);
    save();
}

void downloads_pause(Download *d, int on)
{
    say("downloads: title %d, season %d, video %d %s", d->id, d->season, d->video, on ? "is paused" : "goes on");
    d->paused = on;
    if (on) loader_drop(download_file(d, ""));
    else if (d->state == D_COMES) loader_go(download_file(d, ""));
    save();
}

/* ---- where the pieces are ---- */

/* On a worker. r->body: lines: the folder, the stream, the poster and the subtitles. r->a: how many pieces there are. */
static void list_pieces(Result *r)
{
    char *line[70] = { 0 }, path[900], url[2048], next[2048];
    int lines = 0;
    for (char *s = r->body; s && lines < 70;) line[lines++] = strsep(&s, "\n");
    if (lines < 3) return;
    snprintf(url, sizeof url, "%s", line[1]);
    Reply list = { 0 };
    for (int hop = 0; hop < 2; hop++) { /* the list of streams, and the first of them */
        free(list.body);
        list = http(url, NULL, NULL);
        r->status = list.status;
        if (list.status != 200) break;
        if (strncmp(list.body, "#EXTM3U", 7) || strstr(list.body, "#EXT-X-BYTERANGE")) r->status = 500; /* shortcut: pieces that are parts of one file aren't taken, KinoPub has none; ask for ranges if it ever does */
        if (r->status != 200 || !strstr(list.body, "#EXT-X-STREAM-INF")) break;
        const char *s = list.body;
        while (*s == '#' || *s == '\r' || *s == '\n') s += strcspn(s, "\n"), s += *s == '\n';
        net_beside(url, s, strcspn(s, "\r\n"), next, sizeof next);
        strcpy(url, next);
    }
    if (r->status != 200) {
        say("downloads: the list of pieces: status %d", r->status);
        free(list.body);
        return;
    }
    char *own = NULL, *pieces = NULL;
    size_t own_n = 0, pieces_n = 0;
    FILE *to = open_memstream(&pieces, &pieces_n), *film = open_memstream(&own, &own_n);
    for (const char *s = list.body; to && film && *s;) {
        size_t n = strcspn(s, "\r\n");
        const char *key = *s == '#' ? strstr(s, "URI=\"") : NULL; /* a key, or the head of all pieces */
        if (key && key < s + n) {
            size_t name = strcspn(key += 5, "\"");
            net_beside(url, key, name, next, sizeof next);
            fprintf(film, "%.*s%d.ts%.*s\n", (int)(key - s), s, r->a, (int)(s + n - key - (long)name), key + name);
            fprintf(to, "%s\n", next);
            r->a++;
        } else if (n && *s != '#') {
            net_beside(url, s, n, next, sizeof next);
            fprintf(film, "%d.ts\n", r->a++);
            fprintf(to, "%s\n", next);
        } else if (n) fprintf(film, "%.*s\n", (int)n, s);
        s += n;
        s += strspn(s, "\r\n");
    }
    if (to) fclose(to);
    if (film) fclose(film);
    snprintf(path, sizeof path, "%s/film.m3u8", line[0]);
    int ok = own && pieces && r->a;
    if (ok) {
        Reply was = http(path, NULL, NULL); /* asked for once more, the stream should be the same: else what's there is of no use */
        if (was.body && strcmp(was.body, own)) clear(line[0], 1);
        free(was.body);
        ok = keep_file(path, own);
        snprintf(path, sizeof path, "%s/pieces", line[0]);
        ok = ok && keep_file(path, pieces);
    }
    for (int k = 2; ok && k < lines; k++) {
        if (k > 2) snprintf(path, sizeof path, "%s/sub%d.srt", line[0], k - 3);
        else snprintf(path, sizeof path, "%s/poster.jpg", line[0]);
        if (!*line[k] || !access(path, R_OK)) continue;
        Reply a = http(line[k], NULL, NULL);
        FILE *f = a.status == 200 && a.len ? fopen(path, "wb") : NULL;
        if (f && (fwrite(a.body, 1, a.len, f) != a.len) + fclose(f)) unlink(path); /* the film goes without it */
        if (!f) say("downloads: %s: status %d", k > 2 ? "subtitles" : "the poster", a.status);
        free(a.body);
    }
    if (!ok) r->status = 507;
    free(own);
    free(pieces);
    free(list.body);
}

static void take_files(Download *d, const Result *r)
{
    static Play p; /* (large) */
    if (r->status != 200) return; /* once more, later */
    char url[2100] = "";
    Title t = { 0 };
    if (kp_play(r->body, d->season, d->video, &p) && kp_title(r->body, &t))
        for (int i = 0; i < p.n; i++) {
            size_t n = strlen(d->quality);
            if (strncmp(p.from_where[i].kind, d->quality, n) || strcmp(p.from_where[i].kind + n, " hls")) continue;
            kp_voice_address(p.from_where[i].url, film_voice(d->id, d->voice, &p), url, sizeof url);
            break;
        }
    if (*url && keep_file(download_file(d, "title.json"), r->body)) {
        char *about = NULL;
        size_t n;
        FILE *f = open_memstream(&about, &n);
        if (f) {
            fprintf(f, "%s\n%s\n%s", download_file(d, ""), url, t.it.big[0] ? t.it.big : t.it.poster);
            for (int k = 0; k < p.subs; k++) fprintf(f, "\n%s", p.sub[k].url);
            fclose(f);
            P.asked = d->serial; /* till that's done */
            job_call(list_pieces, about, TAG_LISTED, d->serial);
        }
        free(about);
    } else if (!*url) {
        say("downloads: title %d isn't there in %s", d->id, d->quality);
        d->state = D_GONE;
        save();
    }
    kp_item_free(&t.it);
    free(t.ep);
}

/* ---- where it was left ---- */

static const Episode *episode_of(const Title *t, int season, int video)
{
    for (int k = 0; k < t->n; k++) if (t->ep[k].season == season && t->ep[k].number == video) return &t->ep[k];
    return NULL;
}

/* KinoPub's place: if it's still what it had when ours was newer, or ours is further, ours goes there; else it was watched elsewhere since. */
static void take_place(Download *d, const Result *r)
{
    Title t = { 0 };
    const Episode *e = r->status == 200 && kp_title(r->body, &t) ? episode_of(&t, d->season, d->video) : NULL;
    if (e && d->unsent) {
        int its = e->seen ? d->seconds : e->time;
        if (its == d->known || d->place > its) {
            P.place = d->serial;
            cinema->tell_time(d->id, d->season, d->video, d->place, d->seconds, TAG_PLACE_TOLD, d->place, d->serial);
        } else {
            d->place = d->known = its;
            d->unsent = 0;
            save();
        }
    }
    kp_item_free(&t.it);
    free(t.ep);
}

void downloads_place(int id, int season, int video, int seconds, int length)
{
    Download *d = downloads_find(id, season, video);
    if (!d || cinema != &kinopub) return;
    if (length > 0) d->seconds = length;
    d->place = seconds < d->seconds ? seconds : d->seconds;
    d->unsent = 1;
    save();
}

void downloads_told(int id, int season, int video, int seconds)
{
    Download *d = downloads_find(id, season, video);
    if (!d || !d->unsent || d->place != seconds) return;
    d->known = d->place;
    d->unsent = 0;
    rows_stale();
    save();
}

void downloads_forget_places(void)
{
    for (int i = 0; i < downloads_n; i++) downloads[i].unsent = 0;
    if (downloads_n) save();
}

Reply downloads_title(int id)
{
    for (int i = 0; i < downloads_n && downloads_there(); i++) if (downloads[i].id == id && downloads[i].state == D_THERE) return http(download_file(&downloads[i], "title.json"), NULL, NULL);
    return (Reply){ .status = 404 };
}

void downloads_learn(Title *t, int fresh)
{
    if (cinema != &kinopub) return;
    int changed = 0;
    for (int i = 0; i < downloads_n; i++) {
        Download *d = &downloads[i];
        Episode *e = d->id == t->it.id ? (Episode *)episode_of(t, d->season, d->video) : NULL;
        if (!e) continue;
        if (fresh && !d->unsent) {
            int its = e->seen ? d->seconds : e->time;
            changed |= d->place != its;
            d->place = d->known = its;
            continue;
        }
        e->seen = d->seconds > 0 && d->place >= d->seconds;
        e->time = e->seen ? 0 : d->place;
    }
    if (changed) save();
}

void downloads_play(int id, Play *p)
{
    const Download *d = downloads_find(id, p->season, p->video);
    if (!d) return;
    int voice = film_voice(d->id, d->voice, p), subs = 0;
    p->n = 1;
    snprintf(p->from_where[0].kind, sizeof p->from_where->kind, "%s kept", d->quality);
    p->from_where[0].codec[0] = 0;
    snprintf(p->from_where[0].url, sizeof p->from_where->url, "%s", download_file(d, "film.m3u8"));
    if (p->voices) p->voice[0] = p->voice[voice], p->voices = 1;
    for (int k = 0; k < p->subs; k++) {
        char name[20];
        snprintf(name, sizeof name, "sub%d.srt", k);
        if (access(download_file(d, name), R_OK)) continue;
        p->sub[subs] = p->sub[k];
        snprintf(p->sub[subs++].url, sizeof p->sub->url, "%s", download_file(d, name));
    }
    p->subs = subs;
    p->from = !d->seconds || d->place < d->seconds - 30 ? d->place : 0;
}

/* ---- time ---- */

/* What the loader has put there. */
static int look(Download *d)
{
    int got = 0;
    long long bytes = 0;
    DIR *all = opendir(download_file(d, ""));
    for (struct dirent *e; all && (e = readdir(all));) {
        const char *end = strrchr(e->d_name, '.');
        struct stat st;
        if (!end || strcmp(end, ".ts") || fstatat(dirfd(all), e->d_name, &st, 0)) continue;
        got++;
        bytes += st.st_size;
    }
    if (all) closedir(all);
    int changed = got != d->got;
    d->got = got;
    d->bytes = bytes;
    Reply why = http(download_file(d, "stopped"), NULL, NULL);
    if (d->pieces && got >= d->pieces) {
        say("downloads: title %d is there, %lld MB", d->id, bytes >> 20);
        d->state = D_THERE;
        d->full = 0;
        loader_drop(download_file(d, ""));
        unlink(download_file(d, "pieces"));
        save();
        changed = 1;
    } else if (why.status == 200) {
        int status = why.body ? atoi(why.body) : 0, room = !status && loader_room(films) > LOADER_SPARE * 3 / 2;
        changed |= d->full != (!status && !room);
        d->full = !status && !room;
        if (status || room) {
            unlink(download_file(d, "stopped"));
            say("downloads: title %d stopped, status %d", d->id, status);
        }
        if (status) { /* too old, or refused for another reason: then it's not asked again and again */
            Uint32 now = SDL_GetTicks();
            P.ask_at = (now + (P.stopped_at && now - P.stopped_at < 300000 ? 60000 : 3000)) | 1;
            P.stopped_at = now;
            d->state = D_WAITS;
            save();
        }
        else if (room && !d->paused) loader_go(download_file(d, ""));
    }
    free(why.body);
    return changed;
}

int downloads_tick(Uint32 now, int watching)
{
    int changed = 0;
    if (!downloads_n || !downloads_there()) return 0;
    if (now - P.look_at >= 1000) {
        P.look_at = now;
        for (int i = 0; i < downloads_n; i++) if (downloads[i].state == D_COMES) changed |= look(&downloads[i]);
    }
    for (int i = 0; i < downloads_n && !P.asked && (!P.ask_at || (Sint32)(now - P.ask_at) >= 0); i++) {
        if (downloads[i].state != D_WAITS || downloads[i].paused) continue;
        P.asked = downloads[i].serial;
        cinema->ask_files(downloads[i].id, "", "", TAG_FILES, downloads[i].id, P.asked);
    }
    for (int i = 0; i < downloads_n && !watching && !P.place && (!P.place_at || (Sint32)(now - P.place_at) >= 0); i++) {
        if (!downloads[i].unsent) continue;
        P.place = downloads[i].serial;
        cinema->ask_about(downloads[i].id, TAG_PLACE, 0, P.place);
    }
    return changed;
}

void downloads_take(const Result *r)
{
    Download *d = of_serial(r->b);
    Uint32 later = (SDL_GetTicks() + 20000) | 1;
    if (r->tag == TAG_FILES || r->tag == TAG_LISTED) {
        if (P.asked == r->b) P.asked = 0;
        P.ask_at = r->status == 200 ? 0 : later;
    }
    if (r->tag == TAG_PLACE || r->tag == TAG_PLACE_TOLD) {
        if (P.place == r->b) P.place = 0;
        P.place_at = r->status == 200 ? 0 : later;
    }
    if (!d) {
        if (r->tag == TAG_LISTED) sweep(); /* it was removed meanwhile, and the folder was filled all the same */
        return;
    }
    switch (r->tag) {
    case TAG_FILES: if (d->state == D_WAITS) take_files(d, r); break;
    case TAG_LISTED:
        if (r->status != 200) break;
        d->pieces = r->a;
        d->state = D_COMES;
        save();
        if (!d->paused) loader_go(download_file(d, ""));
        break;
    case TAG_PLACE: take_place(d, r); break;
    case TAG_PLACE_TOLD: if (r->status == 200) downloads_told(d->id, d->season, d->video, r->a); break;
    }
}
