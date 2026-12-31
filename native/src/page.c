#include "page.h"
#include "downloads.h"
#include "log.h"
#include "offer.h"
#include "player.h"
#include "words.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Page *pages;

int page_episodic(const Page *p) { return p->t.n > 1 || (p->t.n && p->t.ep[0].season); }
static int is_film(const Page *p) { return p->t.n == 1 && !p->t.ep[0].season; }

/* The one that's next, when it was left midway: -1 if it wasn't. */
static int begun(const Page *p)
{
    int k = kp_next(&p->t);
    return k >= 0 && p->t.ep[k].time > 0 && !p->t.ep[k].seen ? k : -1;
}

/* ---- asking ---- */

void page_refresh(const Page *p) { cinema->ask_about(p->t.it.id, TAG_PAGE, 0, p->serial); }

/* A person's titles, or what's similar. */
static void ask_like(const Page *p, int person)
{
    if (person) cinema->ask_person(p->person[person].name, p->person[person].directs, TAG_LIKE, p->like_asked, p->serial);
    else cinema->ask_similar(p->t.it.id, TAG_LIKE, p->like_asked, p->serial);
}

void page_person(Page *p, int k)
{
    p->like_asked = (p->like_asked / 100 + 1) * 100 + k;
    ask_like(p, k);
}

Page *page_open(const Item *it, int similar)
{
    static int serial;
    Page *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->t.it = *it;
    if (it->plot) p->t.it.plot = strdup(it->plot);
    p->t.it.detailed = 0;
    p->serial = ++serial;
    p->next = pages;
    pages = p;
    /* the last asked goes first (net.c) */
    if (similar) ask_like(p, 0);
    if (cinema->ask_folders_of) cinema->ask_folders_of(it->id, TAG_IN_FOLDERS, 0, p->serial);
    if (cinema->tell_follow && it->serial) cinema->ask_list(&(List){ KP_FOLLOWED }, 0, TAG_FOLLOWED, 0, p->serial);
    else p->follow_known = 1; /* nothing to wait for */
    page_refresh(p);
    return p;
}

static void drop_likes(Page *p)
{
    for (int k = 0; k < p->like_n; k++) kp_item_free(&p->like[k]);
    free(p->like);
    p->like = NULL;
    p->like_n = 0;
    p->like_times++;
}

void page_close(Page *p)
{
    Page **at = &pages;
    while (*at != p) at = &(*at)->next;
    *at = p->next;
    drop_likes(p);
    kp_item_free(&p->t.it);
    free(p->t.ep);
    free(p->folders);
    free(p);
}

/* ---- answers ---- */

Page *page_asked(const Result *r)
{
    Page *p = r->tag >= TAG_PAGE && r->tag < PAGE_TAGS ? pages : NULL;
    while (p && p->serial != r->b) p = p->next;
    return p;
}

/* The names in a list of them, with commas between. */
static void people(Page *p, const char *names, int directs)
{
    while (*names && p->people < (int)(sizeof p->person / sizeof *p->person)) {
        names += strspn(names, " ,");
        int n = (int)strcspn(names, ",");
        if (!names[n] && strlen(names) && !directs && strlen(p->t.cast) >= sizeof p->t.cast - 4) return; /* cut short */
        if (n && n < (int)sizeof p->person->name) {
            snprintf(p->person[p->people].name, sizeof p->person->name, "%.*s", n, names);
            p->person[p->people++].directs = directs;
        }
        names += n;
    }
}

static void take_title(Page *p, const Result *r)
{
    int before = p->t.n, fresh = kp_title(r->body, &p->t);
    if (!fresh && !before) { /* what's kept here can be watched all the same */
        Reply kept = downloads_title(p->t.it.id);
        kp_title(kept.body, &p->t);
        free(kept.body);
    }
    downloads_learn(&p->t, fresh);
    if (!fresh && !p->t.n) {
        p->t.it.detailed = 1; /* what the list said will do */
        message(named("%s не отвечает"), 4000);
        return;
    }
    p->answers++;
    if (p->t.n != before || !p->episodes_times) {
        p->episodes_times++;
        p->seasons_n = 0;
        for (int k = 0; k < p->t.n; k++) {
            int s = p->seasons_n;
            if (s && p->seasons[s - 1] == p->t.ep[k].season) continue;
            if (s == (int)(sizeof p->seasons / sizeof *p->seasons)) break;
            p->seasons[s] = p->t.ep[k].season;
            p->season_at[s] = k;
            p->seasons_n++;
        }
        p->season_at[p->seasons_n] = p->t.n;
    }
    p->people = 1;
    people(p, p->t.director, 1);
    people(p, p->t.cast, 0);
}

static void take_like(Page *p, const Result *r)
{
    if (r->a != p->like_asked) return;
    if (r->status != 200 && p->like) {
        message(named("%s не отвечает"), 4000);
        return;
    }
    drop_likes(p);
    p->like = kp_items(r->body, &p->like_n);
    for (int k = 0; k < p->like_n; k++) { /* a person's titles have this one among them */
        if (p->like[k].id != p->t.it.id) continue;
        kp_item_free(&p->like[k]);
        memmove(&p->like[k], &p->like[k + 1], (size_t)(--p->like_n - k) * sizeof *p->like);
        break;
    }
    strcpy(p->who, r->a ? p->person[r->a % 100].name : "");
    if (p->like_asked && !p->like_n) message(T("Ничего не нашлось"), 4000);
}

void page_take(const Result *r)
{
    Page *p = page_asked(r);
    int failed = r->status != 200;
    if (!failed && (r->tag == TAG_SEEN || r->tag == TAG_FOLLOW || r->tag == TAG_FOLDER || r->tag == TAG_REMOVED)) rows_stale();
    if (!failed && r->tag == TAG_FOLDER) catalogue_stale();
    if (!p) return;
    switch (r->tag) {
    case TAG_PAGE: take_title(p, r); break;
    case TAG_LIKE: take_like(p, r); break;
    case TAG_FOLLOWED: {
        int n;
        p->follow_known = 1;
        Item *l = kp_items(r->body, &n);
        for (int i = 0; i < n; i++) {
            if (l[i].id == p->t.it.id) p->followed = 1;
            kp_item_free(&l[i]);
        }
        free(l);
        break;
    }
    case TAG_IN_FOLDERS: {
        int n;
        Folder *f = kp_folders(r->body, "folders", &n);
        if (!failed) p->in_folder = n > 0;
        for (int i = 0; i < n; i++)
            for (int k = 0; k < p->folders_n; k++) if (p->folders[k].id == f[i].id) p->folders[k].has = 1;
        free(f);
        /* asked again for the list of folders, which is shown once both are there */
        if (r->a) {
            p->busy = 0;
            if (failed) message(named("%s не отвечает"), 4000);
            else p->folders_times++;
        }
        break;
    }
    case TAG_FOLDERS: {
        free(p->folders);
        p->folders = kp_folders(r->body, "items", &p->folders_n);
        if (p->folders_n) {
            cinema->ask_folders_of(p->t.it.id, TAG_IN_FOLDERS, 1, p->serial);
        } else {
            p->busy = 0;
            message(failed ? named("%s не отвечает") : T("Папок закладок ещё нет. Создать первую можно в разделе «Моё»."), 4000);
        }
        break;
    }
    /* what was shown as done at once, and wasn't */
    case TAG_SEEN:
        p->busy = 0;
        if (failed) message(T("Не получилось отметить"), 4000);
        if (failed && r->a >= 0 && r->a < p->t.n) p->t.ep[r->a].seen ^= 1;
        else page_refresh(p); /* the cinema knows best what's been watched now, and where it was left */
        break;
    case TAG_FOLLOW:
        p->busy = 0;
        if (failed) message(T("Не получилось изменить список"), 4000), p->followed ^= 1;
        break;
    case TAG_VOTE:
        p->busy = 0;
        say("vote %d: %.200s", r->a, r->body ? r->body : "");
        if (failed) message(T("Не получилось проголосовать"), 4000);
        else if (kp_vote(r->body, &p->t.it)) p->vote = r->a;
        else message(T("Ты уже голосовал, а поменять голос Кинопаб не даёт"), 5000);
        break;
    case TAG_REMOVED:
        p->busy = 0;
        if (failed) message(T("Не получилось удалить"), 4000);
        else p->removed = 1;
        break;
    case TAG_FOLDER:
        p->busy = 0;
        if (failed) message(T("Не получилось изменить закладки"), 4000);
        if (!cinema->tell_new_folder) {
            p->in_folder ^= failed;
            break;
        }
        if (failed && r->a < p->folders_n) {
            Folder *f = &p->folders[r->a];
            f->has ^= 1;
            f->count += f->has ? 1 : -1;
        }
        p->in_folder = 0;
        for (int k = 0; k < p->folders_n; k++) p->in_folder |= p->folders[k].has;
        break;
    }
}

/* ---- what can be done ---- */

static void toggle_seen(Page *p, int k)
{
    if (p->busy || k < 0 || k >= p->t.n) return;
    Episode *e = &p->t.ep[k];
    e->seen ^= 1;
    p->busy = 1;
    cinema->tell_seen(p->t.it.id, e->season, e->number, e->seen, TAG_SEEN, k, p->serial);
}

void page_folder(Page *p, int k)
{
    Folder *f = &p->folders[k];
    if (p->busy) return;
    cinema->tell_folder(f->id, p->t.it.id, !f->has, TAG_FOLDER, k, p->serial);
    f->has ^= 1;
    f->count += f->has ? 1 : -1;
    p->busy = 1;
}

/* Asks for them; or puts the title in the bookmarks or out, where there are no folders. */
static void ask_folders(Page *p)
{
    if (p->busy) return;
    p->busy = 1;
    if (!cinema->tell_new_folder) {
        p->in_folder ^= 1;
        cinema->tell_folder(0, p->t.it.id, p->in_folder, TAG_FOLDER, 0, p->serial);
        return;
    }
    cinema->ask_list(&(List){ KP_FOLDERS }, 0, TAG_FOLDERS, 0, p->serial);
}

static void toggle_follow(Page *p)
{
    if (p->busy || !p->follow_known) return; /* (before the list has come it would be turned the wrong way) */
    p->busy = 1;
    p->followed ^= 1;
    cinema->tell_follow(p->t.it.id, TAG_FOLLOW, 0, p->serial);
}

int page_can(const Page *p, int what)
{
    switch (what) {
    case ANEW: return begun(p) >= 0;
    case LOAD: return downloads_there() && kp_next(&p->t) >= 0;
    case FOLDERS: return cinema->ask_folders_of != NULL;
    case FOLLOW: return cinema->tell_follow && p->t.it.serial;
    case SEEN: return cinema->tell_seen && is_film(p);
    case GOOD: case BAD: return cinema->tell_vote != NULL;
    case TRAILER: return p->t.trailer[0] != 0;
    case PEOPLE: return p->people > 1;
    case REMOVE: return cinema->tell_forget && is_film(p) && (p->t.ep[0].seen || p->t.ep[0].time);
    default: return 1;
    }
}

void page_load(Page *p, int k)
{
    if (k < 0) k = kp_next(&p->t);
    if (k >= 0) offer_ask(&p->t.it, &p->t.ep[k]);
}

void page_do(Page *p, int what)
{
    int k = kp_next(&p->t);
    switch (what) {
    case PLAY: play_title(&p->t.it, k < 0 ? 0 : p->t.ep[k].season, k < 0 ? 0 : p->t.ep[k].number); break;
    case ANEW: if (begun(p) >= 0) play_title_anew(&p->t.it, p->t.ep[k].season, p->t.ep[k].number); break;
    case FOLDERS: ask_folders(p); break;
    case FOLLOW: toggle_follow(p); break;
    case SEEN: toggle_seen(p, k); break;
    case TRAILER: play_trailer(&p->t.it, p->t.trailer); break;
    case GOOD: case BAD:
        if (p->busy) return;
        p->busy = 1;
        cinema->tell_vote(p->t.it.id, what == GOOD, TAG_VOTE, what == GOOD ? 1 : -1, p->serial);
        break;
    case REMOVE:
        if (p->busy) return;
        p->busy = 1;
        cinema->tell_forget(p->t.it.id, TAG_REMOVED, 0, p->serial);
        break;
    default: break;
    }
}

void page_says(const Page *p, int what, char *s, size_t cap)
{
    int k = kp_next(&p->t);
    const Episode *e = k < 0 ? NULL : &p->t.ep[k];
    char at[24];
    *s = 0;
    switch (what) {
    case PLAY:
        if (e && e->season) snprintf(s, cap, T("%s: сезон %d, серия %d"), e->time > 0 ? T("Продолжить") : T("Смотреть"), e->season, e->number);
        else if (e && e->time > 0 && !e->seen) clock_text(at, sizeof at, e->time * 1000), snprintf(s, cap, T("Продолжить с %s"), at);
        else snprintf(s, cap, T("Смотреть"));
        break;
    case ANEW: snprintf(s, cap, T("Смотреть с начала")); break;
    case LOAD: if (e) offer_state(p->t.it.id, e, s, cap); break;
    case FOLDERS: snprintf(s, cap, p->in_folder ? T("✓  В закладках") : T("В закладки")); break;
    case FOLLOW: snprintf(s, cap, p->followed ? T("✓  Буду смотреть") : T("Буду смотреть")); break;
    case SEEN: snprintf(s, cap, e && e->seen ? T("✓  Просмотрено") : T("Отметить просмотренным")); break;
    case TRAILER: snprintf(s, cap, T("Трейлер")); break;
    case PEOPLE: snprintf(s, cap, T("Актёры")); break;
    case GOOD: case BAD: {
        int votes = what == GOOD ? p->t.it.likes : p->t.it.dislikes, n = snprintf(s, cap, p->vote == (what == GOOD ? 1 : -1) ? "✓  " : "");
        snprintf(s + n, cap - (size_t)n, votes >= 1000 ? "%d %03d" : "%.0d%d", votes / 1000, votes % 1000);
        break;
    }
    case REMOVE: snprintf(s, cap, T("Убрать из «Продолжить» и истории")); break;
    }
}

/* Without the tick: an icon says that. */
static const char *bare(const char *s) { return strncmp(s, "✓  ", strlen("✓  ")) ? s : s + strlen("✓  "); }

int page_short(const Page *p, int what, char *s, size_t cap)
{
    int k = kp_next(&p->t), got = what == LOAD && k >= 0 ? offer_got(p->t.it.id, &p->t.ep[k]) : -1;
    switch (what) {
    case PLAY:
        if (k >= 0 && p->t.ep[k].season) snprintf(s, cap, T("%s: серия %d"), p->t.ep[k].time > 0 ? T("Продолжить") : T("Смотреть"), p->t.ep[k].number);
        else page_says(p, what, s, cap);
        return 1;
    case LOAD: snprintf(s, cap, "%s", got == 100 ? bare(T("✓  Скачано")) : got >= 0 ? T("Скачивается") : T("Скачать")); return got >= 0;
    case FOLDERS: snprintf(s, cap, "%s", p->in_folder ? bare(T("✓  В закладках")) : T("В закладки")); return p->in_folder;
    case FOLLOW: snprintf(s, cap, "%s", T("Буду смотреть")); return p->followed;
    case SEEN: snprintf(s, cap, "%s", bare(T("✓  Просмотрено"))); return k >= 0 && p->t.ep[k].seen;
    default: page_says(p, what, s, cap); return 0;
    }
}

int page_menu(const Page *p, int what[PAGE_ACTIONS])
{
    int n = 0, k = kp_next(&p->t);
    if (!p->t.it.detailed) return 0;
    if (k >= 0) what[n++] = PLAY;
    if (page_can(p, ANEW)) what[n++] = ANEW; /* (the line above goes on from where it was left) */
    if (page_can(p, FOLDERS)) what[n++] = FOLDERS;
    if (page_can(p, FOLLOW)) what[n++] = FOLLOW;
    if (page_can(p, SEEN) || (cinema->tell_seen && k >= 0 && !p->t.ep[k].seen)) what[n++] = SEEN; /* (of a series: the next episode) */
    if (page_can(p, REMOVE)) what[n++] = REMOVE;
    return n;
}

void page_menu_says(const Page *p, int what, char *s, size_t cap)
{
    int k = kp_next(&p->t);
    if (what == SEEN && p->t.ep[k].season) snprintf(s, cap, T("Отметить просмотренной: сезон %d, серия %d"), p->t.ep[k].season, p->t.ep[k].number);
    else page_says(p, what, s, cap);
}

int page_episode_menu(const Page *p, int what[EPISODE_ACTIONS])
{
    int n = 0;
    what[n++] = EPISODE_PLAY;
    if (downloads_there()) what[n++] = EPISODE_LOAD;
    if (cinema->tell_seen) what[n++] = EPISODE_SEEN;
    if (cinema->tell_season && p->t.ep[0].season) what[n++] = EPISODE_SEASON;
    return n;
}

void page_episode_says(const Page *p, int k, int what, char *s, size_t cap)
{
    const Episode *e = &p->t.ep[k];
    if (what == EPISODE_LOAD) offer_state(p->t.it.id, e, s, cap);
    else if (what == EPISODE_SEASON) snprintf(s, cap, T("Изменить отметку у всего сезона %d"), e->season);
    else snprintf(s, cap, "%s", what == EPISODE_SEEN ? e->seen ? T("Снять отметку о просмотре") : T("Отметить просмотренной") : e->time > 0 && !e->seen ? T("Продолжить") : T("Смотреть"));
}

void page_episode_name(const Episode *e, char *s, size_t cap)
{
    if (e->title[0]) snprintf(s, cap, "%d. %s", e->number, e->title);
    else snprintf(s, cap, T("Серия %d"), e->number);
}

void page_episode_do(Page *p, int k, int what)
{
    const Episode *e = &p->t.ep[k];
    if (what == EPISODE_PLAY) play_title(&p->t.it, e->season, e->number);
    else if (what == EPISODE_SEEN) toggle_seen(p, k);
    else if (!p->busy) {
        p->busy = 1;
        cinema->tell_season(p->t.it.id, e->season, TAG_SEEN, -1, p->serial);
    }
}
