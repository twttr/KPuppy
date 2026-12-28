#include "title.h"
#include "player.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cinema.h"
#include "log.h"
#include "ui.h"
#include "words.h"

enum { TAG_THUMB = TAG_TITLE, TAG_LIKE_POSTER, TAG_PAGE, TAG_LIKE, TAG_FOLLOWED, TAG_IN_FOLDERS, TAG_FOLDERS, TAG_SEEN, TAG_FOLLOW, TAG_FOLDER, TAG_VOTE, TAG_REMOVED };
typedef enum { BUTTONS, SEASONS, EPISODES, LIKE, ZONES } Zone;
typedef enum { PLAY, ANEW, FOLDERS, FOLLOW, SEEN, TRAILER, PEOPLE, GOOD, BAD, BUTTON_KINDS } Button;
enum { EP_W = 370, EP_H = 208, EP_PITCH = EP_W + 34, CHIP_W = 152, CHIP_PITCH = CHIP_W + 14 };
#define EP_SEEN ((W - LEFT + EP_PITCH - EP_W) / EP_PITCH) /* on a TV 4, */
#define LIKE_SEEN CARDS_ACROSS
#define CHIPS_SEEN (PHONE ? (ROOM + CHIP_PITCH - CHIP_W) / CHIP_PITCH : (W - LEFT - 150) / CHIP_PITCH) /* and 10 */
enum { MENU_PLAY, MENU_ANEW, MENU_FOLDERS, MENU_FOLLOW, MENU_SEEN, MENU_REMOVE, MENU_LINES };
#define UP (DOWN < 0 ? 130 : 0) /* a phone held sideways is low */
#define BUTTON_Y (652 - UP)
enum { BUTTON_H = 72, LINES_SEEN = 7, LINE_H = 72 };

typedef struct {
    int n, focus, first;
    float x, xv;
} Strip;

typedef struct Page {
    struct Page *under;
    int menu; /* it's only a list of what can be done with the title, over another screen */
    int serial; /* tells its answers from another page's */
    Title t;
    Card *ep_cards;
    int seasons[100], season_at[101]; /* their numbers, and where their episodes begin */
    Item *like;            /* what's similar, or a person's titles */
    Card *like_cards;
    int like_times;        /* how often they were changed under it */
    int like_asked;        /* the question whose answer is awaited: 0 the first, else a count of them * 100 + the person */
    char who[120];         /* whose they are; empty: similar ones */
    Strip season, episode, likes;
    Zone zone;
    Button button;
    float lit[BUTTON_KINDS], litv[BUTTON_KINDS], chip[100], chipv[100];
    int low;               /* a finger has moved it below the buttons */
    float in, y, yv; /* y: 0 at the buttons, 1 below them */
    int touched; /* by the keys, so the page no longer chooses the focus */
    int followed, follow_known, in_folder, busy;
    int vote; /* 1 or -1. shortcut: only while the page is open, as KinoPub doesn't tell one's own vote; keep a file of them if it's missed */
    Folder *folders;
    int folders_n;
    struct { char name[120]; int directs; } person[34]; /* the first has no name: back to what's similar */
    int people;
    enum { NO_LIST, FOLDER_LIST, PEOPLE_LIST, MENU_LIST, EPISODE_LIST, PLOT } list, drawn; /* over the page; drawn: goes on while it fades out */
    int line, line_first;
    float list_in;
    Uint32 sure_at;        /* the yellow key on a season is to be pressed once more */
    int sure;              /* on this one + 1 */
} Page;

static Page *top;
static Page *shown(void) { return top && top->menu ? top->under : top; }

/* What's drawn that the pointer can take. */
static struct { float x, y, w, h; int zone, k; } hits[80]; /* zone ZONES: a line of the list */
static int hits_n;

static void hit(float x, float y, float w, float h, int zone, int k)
{
    if (hits_n < (int)(sizeof hits / sizeof *hits)) {
        hits[hits_n].x = x, hits[hits_n].y = y, hits[hits_n].w = w, hits[hits_n].h = h;
        hits[hits_n].zone = zone, hits[hits_n++].k = k;
    }
}

static int button_rows(const Page *p);
static float next_y(const Page *p) { return 800 - UP + (float)(button_rows(p) - 1) * (BUTTON_H + 16); } /* what comes below the buttons */
static int episodic(const Page *p) { return p->t.n > 1 || (p->t.n && p->t.ep[0].season); }
/* Where the page stops once the focus is below the buttons. */
static float rest_y(const Page *p)
{
    if (!U.finger) return episodic(p) ? 560 : 230;
    float foot = next_y(p) + (episodic(p) ? p->likes.n ? 440 : 360 : 0) + (p->likes.n ? 44 + CARD_H + 60 : 0); /* as far as there's something to see */
    return fmaxf(0, foot - H);
}
static int season_begin(const Page *p) { return p->season_at[p->season.focus]; }

static int has_zone(const Page *p, int z)
{
    return z == BUTTONS || (z == SEASONS && p->season.n && p->t.ep[0].season) || (z == EPISODES && episodic(p)) || (z == LIKE && p->likes.n);
}

/* The one that's next, when it was left midway: -1 if it wasn't. */
static int begun(const Page *p)
{
    int k = kp_next(&p->t);
    return k >= 0 && p->t.ep[k].time > 0 && !p->t.ep[k].seen ? k : -1;
}

static void play_anew(const Page *p)
{
    int k = begun(p);
    if (k >= 0) play_title_anew(&p->t.it, p->t.ep[k].season, p->t.ep[k].number);
}

static int has_button(const Page *p, int b)
{
    switch (b) {
    case ANEW: return begun(p) >= 0;
    case FOLDERS: return cinema->ask_folders_of != NULL;
    case FOLLOW: return cinema->tell_follow && p->t.it.serial;
    case SEEN: return cinema->tell_seen && p->t.n == 1 && !p->t.ep[0].season;
    case GOOD: case BAD: return cinema->tell_vote != NULL;
    case TRAILER: return p->t.trailer[0] != 0;
    case PEOPLE: return p->people > 1;
    default: return 1;
    }
}

/* ---- asking ---- */

static void ask_page(const Page *p) { cinema->ask_about(p->t.it.id, TAG_PAGE, 0, p->serial); }

/* None on a page another covers. */
static void keep(Page *p, Card *cards, int base, int begin, int from, int to, int n, int focus, int tag, int w, int h)
{
    for (int k = 0; k < n; k++)
        keep_picture(&cards[k], tag == TAG_THUMB ? p->t.ep[k].thumb : p->like[k].poster, p == shown() && k >= begin + from && k < begin + to, tag, base + k, p->serial, w * 11 / 10, h * 11 / 10, 2 + abs(k - focus));
}

static void keep_pictures(Page *p)
{
    int begin = season_begin(p), end = begin + p->episode.n, last = begin + p->episode.first + EP_SEEN + 3;
    if (episodic(p)) keep(p, p->ep_cards, 0, begin, p->episode.first > 2 ? p->episode.first - 2 : 0, (last < end ? last : end) - begin, p->t.n, begin + p->episode.focus, TAG_THUMB, EP_W, EP_H);
    if (p->like) keep(p, p->like_cards, p->like_times * 1000, 0, p->likes.first - 3, p->likes.first + LIKE_SEEN + 4, p->likes.n, p->likes.focus, TAG_LIKE_POSTER, CARD_W, CARD_H);
}

/* What the last strip shows: a person's titles, or what's similar. */
static void ask_like(const Page *p, int person)
{
    if (person) cinema->ask_person(p->person[person].name, p->person[person].directs, TAG_LIKE, p->like_asked, p->serial);
    else cinema->ask_similar(p->t.it.id, TAG_LIKE, p->like_asked, p->serial);
}

static Page *open_page(const Item *it, int menu)
{
    static int serial;
    Page *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->menu = menu;
    p->t.it = *it;
    if (it->plot) p->t.it.plot = strdup(it->plot);
    p->t.it.detailed = 0;
    p->serial = ++serial;
    p->under = top;
    top = p;
    if (p->under) keep_pictures(p->under);
    say(menu ? "menu of title %d" : "page of title %d", it->id);
    /* the last asked goes first (net.c) */
    if (!menu) ask_like(p, 0);
    if (cinema->ask_folders_of) cinema->ask_folders_of(it->id, TAG_IN_FOLDERS, 0, p->serial);
    if (cinema->tell_follow && it->serial) cinema->ask_list(&(List){ KP_FOLLOWED }, 0, TAG_FOLLOWED, 0, p->serial);
    else p->follow_known = 1; /* nothing to wait for */
    ask_page(p);
    return p;
}

void title_open(const Item *it) { open_page(it, 0); }

static void drop_likes(Page *p)
{
    for (int k = 0; k < p->likes.n; k++) {
        if (p->like_cards[k].asked && !p->like_cards[k].poster) job_drop(TAG_LIKE_POSTER, p->like_times * 1000 + k, p->serial);
        r_tex_free(&p->like_cards[k].poster);
        kp_item_free(&p->like[k]);
    }
    free(p->like);
    free(p->like_cards);
    p->like = NULL;
    p->like_cards = NULL;
    p->likes = (Strip){ 0 };
    p->like_times++;
}

static void close_page(void)
{
    Page *p = top;
    top = p->under;
    for (int k = 0; p->ep_cards && k < p->t.n; k++) {
        if (p->ep_cards[k].asked && !p->ep_cards[k].poster) job_drop(TAG_THUMB, k, p->serial); /* nobody waits for it now */
        r_tex_free(&p->ep_cards[k].poster);
    }
    drop_likes(p);
    kp_item_free(&p->t.it);
    free(p->t.ep);
    free(p->ep_cards);
    free(p->folders);
    free(p);
    if (top) keep_pictures(top);
}

void title_close(void) { while (top) close_page(); }
const Item *title_item(void) { return shown() ? &shown()->t.it : NULL; }
/* After a film: the page chooses the focus again, so it's on what's next now. */
void title_refresh(void)
{
    Page *p = shown();
    if (!p) return;
    p->touched = 0;
    ask_page(p);
}
int title_menu(void) { return top && top->menu; }

/* ---- answers ---- */

static Page *page_of(int serial)
{
    Page *p = top;
    while (p && p->serial != serial) p = p->under;
    return p;
}

int title_asked(const Result *r) { return r->tag >= TAG_PAGE && page_of(r->b); }

/* The focus on the next episode to watch. */
static void go_to_next(Page *p)
{
    int k = kp_next(&p->t);
    if (k < 0) return;
    p->season.focus = p->season.first = 0;
    while (p->season.focus < p->season.n - 1 && p->season_at[p->season.focus + 1] <= k) p->season.focus++;
    if (p->season.focus >= CHIPS_SEEN) p->season.first = p->season.focus - CHIPS_SEEN + 1;
    p->episode.n = p->season_at[p->season.focus + 1] - season_begin(p);
    p->episode.focus = k - season_begin(p);
    p->episode.first = p->episode.focus > 0 ? p->episode.focus - 1 : 0;
    if (p->episode.first > p->episode.n - EP_SEEN) p->episode.first = p->episode.n > EP_SEEN ? p->episode.n - EP_SEEN : 0;
    p->season.x = (float)p->season.first;
    p->episode.x = (float)p->episode.first;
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

static int menu_lines(const Page *p, int *line);

/* The menu's focus stays on its line when one above it comes or goes. */
static void menu_stay(Page *p, int what)
{
    int line[MENU_LINES];
    for (int k = 0, n = what < 0 ? 0 : menu_lines(p, line); k < n; k++)
        if (line[k] == what) p->line = k;
}

static void take_page(Page *p, const Result *r)
{
    int before = p->t.n, line[MENU_LINES], on = p->list == MENU_LIST && p->line < menu_lines(p, line) ? line[p->line] : -1;
    if (!kp_title(r->body, &p->t)) {
        p->t.it.detailed = 1; /* what the list said will do */
        if (!before) message(named("%s не отвечает"), 4000);
        return;
    }
    menu_stay(p, on);
    if (p->t.n != before || !p->ep_cards) {
        for (int k = 0; p->ep_cards && k < before; k++) r_tex_free(&p->ep_cards[k].poster);
        free(p->ep_cards);
        p->ep_cards = calloc((size_t)p->t.n + 1, sizeof *p->ep_cards);
        p->season = p->episode = (Strip){ 0 };
        for (int k = 0; k < p->t.n; k++) {
            int s = p->season.n;
            if (s && p->seasons[s - 1] == p->t.ep[k].season) continue;
            if (s == (int)(sizeof p->seasons / sizeof *p->seasons)) break;
            p->seasons[s] = p->t.ep[k].season;
            p->season_at[s] = k;
            p->season.n++;
        }
        p->season_at[p->season.n] = p->t.n;
        p->touched = 0;
    }
    p->people = 1;
    people(p, p->t.director, 1);
    people(p, p->t.cast, 0);
    if (!has_zone(p, p->zone)) p->zone = BUTTONS;
    if (!has_button(p, p->button)) p->button = PLAY;
    if (!p->touched) go_to_next(p);
    keep_pictures(p);
}

static void open_list(Page *p, int list)
{
    p->list = p->drawn = list;
    p->line = p->line_first = 0;
}

void title_menu_open(const Item *it)
{
    if (title_menu()) return;
    Page *p = open_page(it, 1);
    if (p) open_list(p, MENU_LIST);
}

const Item *title_like(void) { return top && !top->menu && !top->list && top->zone == LIKE ? &top->like[top->likes.focus] : NULL; }

void title_take(Result *r)
{
    Page *p = page_of(r->b);
    int failed = r->status != 200;
    if (!failed && (r->tag == TAG_SEEN || r->tag == TAG_FOLLOW || r->tag == TAG_FOLDER || r->tag == TAG_REMOVED)) rows_stale();
    if (!p) return;
    switch (r->tag) {
    case TAG_THUMB: case TAG_LIKE_POSTER: {
        int like = r->tag == TAG_LIKE_POSTER, n = like ? p->likes.n : p->t.n, k = like ? r->a - p->like_times * 1000 : r->a;
        Card *c = k >= 0 && k < n ? &(like ? p->like_cards : p->ep_cards)[k] : NULL;
        if (!c || !c->asked) return;
        if (!r->rgba) c->failed = 1;
        else if (!c->poster) c->poster = r_tex(r->rgba, r->w, r->h);
        keep_pictures(p); /* (the focus may have left it) */
        break;
    }
    case TAG_PAGE: take_page(p, r); break;
    case TAG_LIKE:
        if (r->a != p->like_asked) return;
        if (failed && p->like) {
            message(named("%s не отвечает"), 4000);
            break;
        }
        drop_likes(p);
        p->like = kp_items(r->body, &p->likes.n);
        for (int k = 0; k < p->likes.n; k++) { /* a person's titles have this one among them */
            if (p->like[k].id != p->t.it.id) continue;
            kp_item_free(&p->like[k]);
            memmove(&p->like[k], &p->like[k + 1], (size_t)(--p->likes.n - k) * sizeof *p->like);
            break;
        }
        strcpy(p->who, r->a ? p->person[r->a % 100].name : "");
        if (p->like_asked) p->zone = p->likes.n ? LIKE : BUTTONS;
        if (p->like_asked && !p->likes.n) message(T("Ничего не нашлось"), 4000);
        p->like_cards = calloc((size_t)p->likes.n + 1, sizeof *p->like_cards);
        keep_pictures(p);
        break;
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
            else if (p == top) open_list(p, FOLDER_LIST);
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
        else ask_page(p); /* the cinema knows best what's been watched now, and where it was left */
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
        else if (p == top) close_page();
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

/* ---- keys ---- */

static void toggle_seen(Page *p, int k)
{
    if (p->busy || k < 0 || k >= p->t.n) return;
    Episode *e = &p->t.ep[k];
    e->seen ^= 1;
    p->busy = 1;
    cinema->tell_seen(p->t.it.id, e->season, e->number, e->seen, TAG_SEEN, k, p->serial);
}

static void toggle_season(Page *p)
{
    char s[160];
    int season = p->seasons[p->season.focus];
    if (p->busy) return;
    if (p->sure != season + 1 || SDL_GetTicks() - p->sure_at > 5000) {
        p->sure = season + 1;
        p->sure_at = SDL_GetTicks();
        snprintf(s, sizeof s, T("Изменить отметку у всего сезона %d? Нажми жёлтую ещё раз."), season);
        message(s, 5000);
        return;
    }
    p->sure = 0;
    p->busy = 1;
    message("", 0);
    cinema->tell_season(p->t.it.id, season, TAG_SEEN, -1, p->serial);
}

static void toggle_folder(Page *p)
{
    Folder *f = &p->folders[p->line];
    if (p->busy) return;
    cinema->tell_folder(f->id, p->t.it.id, !f->has, TAG_FOLDER, p->line, p->serial);
    f->has ^= 1;
    f->count += f->has ? 1 : -1;
    p->busy = 1;
}

static void play(const Page *p)
{
    int k = kp_next(&p->t);
    play_title(&p->t.it, k < 0 ? 0 : p->t.ep[k].season, k < 0 ? 0 : p->t.ep[k].number);
}

/* Shows them; or puts the title in the bookmarks or out, where there are no folders. */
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

/* It can't be taken back, so OK is pressed twice. */
static void remove_from_history(Page *p)
{
    if (p->busy) return;
    if (!p->sure || SDL_GetTicks() - p->sure_at > 5000) {
        p->sure = 1;
        p->sure_at = SDL_GetTicks();
        message(U.touch ? T("Отметки о просмотре тоже пропадут. Нажми ещё раз.") : T("Отметки о просмотре тоже пропадут. Нажми OK ещё раз."), 5000);
        return;
    }
    p->sure = 0;
    p->busy = 1;
    message("", 0);
    cinema->tell_forget(p->t.it.id, TAG_REMOVED, 0, p->serial);
}

/* The menu's lines, once the cinema has told of the title. */
static int menu_lines(const Page *p, int *line)
{
    int n = 0, k = kp_next(&p->t), film = p->t.n == 1 && !p->t.ep[0].season;
    if (!p->t.it.detailed) return 0;
    if (k >= 0) line[n++] = MENU_PLAY;
    if (begun(p) >= 0) line[n++] = MENU_ANEW; /* (the line above goes on from where it was left) */
    if (cinema->ask_folders_of) line[n++] = MENU_FOLDERS;
    if (cinema->tell_follow && p->t.it.serial) line[n++] = MENU_FOLLOW;
    if (cinema->tell_seen && (film || (k >= 0 && !p->t.ep[k].seen))) line[n++] = MENU_SEEN;
    if (cinema->tell_forget && film && (p->t.ep[0].seen || p->t.ep[0].time)) line[n++] = MENU_REMOVE;
    return n;
}

static void menu_press(Page *p)
{
    int line[MENU_LINES], n = menu_lines(p, line);
    if (p->line >= n) return;
    int what = line[p->line];
    if (what != MENU_REMOVE) p->sure = 0;
    if (what == MENU_PLAY || what == MENU_ANEW) {
        if (what == MENU_ANEW) play_anew(p);
        else play(p);
        close_page();
    }
    else if (what == MENU_FOLDERS) ask_folders(p);
    else if (what == MENU_FOLLOW) toggle_follow(p);
    else if (what == MENU_SEEN) toggle_seen(p, kp_next(&p->t)), menu_stay(p, MENU_SEEN);
    else remove_from_history(p);
}

static void press(Page *p)
{
    if (p->zone == LIKE) {
        title_open(&p->like[p->likes.focus]);
        return;
    }
    if (p->zone == EPISODES || p->zone == SEASONS) {
        const Episode *e = &p->t.ep[season_begin(p) + p->episode.focus];
        play_title(&p->t.it, e->season, e->number);
        return;
    }
    switch (p->button) {
    case PLAY: play(p); break;
    case ANEW: play_anew(p); break;
    case FOLDERS: ask_folders(p); break;
    case FOLLOW: toggle_follow(p); break;
    case SEEN: toggle_seen(p, 0); break;
    case TRAILER: play_trailer(&p->t.it, p->t.trailer); break;
    case PEOPLE: open_list(p, PEOPLE_LIST); break;
    case GOOD: case BAD:
        if (p->busy) return;
        p->busy = 1;
        cinema->tell_vote(p->t.it.id, p->button == GOOD, TAG_VOTE, p->button == GOOD ? 1 : -1, p->serial);
        break;
    default: break;
    }
}

enum { EPISODE_PLAY, EPISODE_SEEN, EPISODE_SEASON };
/* What can be done with the episode in focus; k: the line's. Returns how many there are. */
static int episode_lines(const Page *p, int k, int *what)
{
    int line[3], n = 0;
    line[n++] = EPISODE_PLAY;
    if (cinema->tell_seen) line[n++] = EPISODE_SEEN;
    if (cinema->tell_season && p->t.ep[0].season) line[n++] = EPISODE_SEASON;
    if (what && k < n) *what = line[k];
    return n;
}

static void episode_press(Page *p)
{
    int what = EPISODE_PLAY;
    episode_lines(p, p->line, &what);
    p->list = NO_LIST;
    if (what == EPISODE_PLAY) press(p);
    else if (what == EPISODE_SEEN) toggle_seen(p, season_begin(p) + p->episode.focus);
    else {
        p->sure = p->seasons[p->season.focus] + 1; /* (it was chosen by its words) */
        p->sure_at = SDL_GetTicks();
        toggle_season(p);
    }
}

int title_on_episode(void) { return top && !top->list && top->zone == EPISODES; }

void title_hold(void)
{
    if (!title_on_episode()) return;
    open_list(top, EPISODE_LIST);
    say("menu of episode %d", top->t.ep[season_begin(top) + top->episode.focus].number);
}

int title_yellow(void)
{
    if (!top || top->list || !(top->zone == SEASONS ? cinema->tell_season != NULL : top->zone == EPISODES && cinema->tell_seen)) return 0;
    if (top->zone == SEASONS) toggle_season(top);
    else toggle_seen(top, season_begin(top) + top->episode.focus);
    return 1;
}

static int lines(const Page *p)
{
    int line[MENU_LINES];
    return p->drawn == FOLDER_LIST ? p->folders_n : p->drawn == PEOPLE_LIST ? p->people : p->drawn == MENU_LIST ? menu_lines(p, line) : p->drawn == EPISODE_LIST ? episode_lines(p, 0, NULL) : 0;
}

/* The page shows only the beginning of what it's about. */
static int long_plot(const Page *p) { return put_lines(U.medium, 27, p->t.it.plot, 0, 0, FIT(1000), PLOT_LINES + 1, 0, 0, 1) > PLOT_LINES; }

static void list_key(Page *p, SDL_Keycode k)
{
    if (k == SDLK_ESCAPE && p->menu && p->list == FOLDER_LIST) open_list(p, MENU_LIST);
    else if (k == SDLK_ESCAPE && p->menu) close_page();
    else if (k == SDLK_ESCAPE || p->list == PLOT) p->list = NO_LIST;
    else if (k == SDLK_RETURN && p->list == MENU_LIST) menu_press(p);
    else if (k == SDLK_RETURN && p->list == EPISODE_LIST) episode_press(p);
    else if (k == SDLK_RETURN && p->list == FOLDER_LIST) toggle_folder(p);
    else if (k == SDLK_RETURN) {
        p->list = NO_LIST;
        p->like_asked = (p->like_asked / 100 + 1) * 100 + p->line;
        ask_like(p, p->line);
    }
    else strip_move(lines(p), &p->line, &p->line_first, LINES_SEEN, (k == SDLK_DOWN) - (k == SDLK_UP));
}

void title_key(SDL_Keycode k)
{
    Page *p = top;
    if (!p) return;
    if (p->list) {
        list_key(p, k);
        return;
    }
    if (k == SDLK_ESCAPE) {
        close_page();
        return;
    }
    if (k == SDLK_RETURN) {
        press(p);
        return;
    }
    p->touched = 1;
    int dx = (k == SDLK_RIGHT) - (k == SDLK_LEFT), dy = (k == SDLK_DOWN) - (k == SDLK_UP), z = p->zone;
    if (z == BUTTONS && dy < 0 && long_plot(p)) {
        open_list(p, PLOT);
        return;
    }
    if (dy) {
        do z += dy; while (z >= 0 && z < ZONES && !has_zone(p, z));
        if (z == SEASONS && dy > 0 && p->season.n == 1) z = EPISODES; /* nothing to choose; the way up leads through it */
        if (z >= 0 && z < ZONES) p->zone = (Zone)z;
    } else if (z == BUTTONS) {
        int b = p->button;
        do b += dx; while (b >= 0 && b < BUTTON_KINDS && !has_button(p, b));
        if (b >= 0 && b < BUTTON_KINDS) p->button = (Button)b;
    } else if (z == SEASONS) {
        if (strip_move(p->season.n, &p->season.focus, &p->season.first, CHIPS_SEEN, dx))
            p->episode = (Strip){ .n = p->season_at[p->season.focus + 1] - season_begin(p) };
    } else if (z == EPISODES) {
        strip_move(p->episode.n, &p->episode.focus, &p->episode.first, EP_SEEN, dx);
    } else {
        strip_move(p->likes.n, &p->likes.focus, &p->likes.first, LIKE_SEEN, dx);
    }
    keep_pictures(p);
}

/* What a sideways drag that began at y moves. */
static Strip *strip_at(Page *p, int y, int *pitch, int *seen)
{
    float next = next_y(p) - p->y * rest_y(p);
    if (episodic(p)) {
        if (y >= next - 44 && y < next + 44) return *pitch = CHIP_PITCH, *seen = CHIPS_SEEN, &p->season;
        if (y >= next + 44 && y < next + 390) return *pitch = EP_PITCH, *seen = EP_SEEN, &p->episode;
        next += 440;
    }
    return *pitch = PITCH, *seen = LIKE_SEEN, y >= next - 20 ? &p->likes : NULL;
}

int title_drag(const Drag *d)
{
    static Strip *strip;
    static int pitch, seen;
    Page *p = top;
    if (!p) return 0;
    p->touched = 1;
    if (p->list) {
        if (d->tall && !d->end) roll(&p->line_first, &p->line, lines(p), LINES_SEEN, -d->by / LINE_H);
        return 1;
    }
    if (d->tall && rest_y(p) <= 0) return 1;
    if (d->tall) {
        p->low = drag(&p->y, &p->yv, -d->by / rest_y(p), d->end, 1);
        return 1;
    }
    if (!U.held && !d->end) strip = strip_at(p, d->y, &pitch, &seen);
    if (!strip || (d->end && !U.held)) return 1;
    int was = strip->first;
    strip->first = drag(&strip->x, &strip->xv, -d->by / (float)pitch, d->end, strip->n > seen ? strip->n - seen : 0);
    if (strip->first == was) return 1;
    if (strip != &p->season) { /* (that one's focus chooses the season) */
        if (strip->focus < strip->first) strip->focus = strip->first;
        if (strip->focus >= strip->first + seen) strip->focus = strip->first + seen - 1;
    }
    keep_pictures(p);
    return 1;
}

int title_point(int x, int y)
{
    Page *p = top;
    if (p && p->list == PLOT) return 1;
    for (int i = hits_n - 1; p && i >= 0; i--) { /* the last drawn is over the others */
        if (x < hits[i].x || y < hits[i].y || x >= hits[i].x + hits[i].w || y >= hits[i].y + hits[i].h) continue;
        int z = hits[i].zone, k = hits[i].k;
        if ((p->list != NO_LIST) != (z == ZONES)) break;
        if (z == BUTTONS && k == BUTTON_KINDS) { /* the words */
            open_list(p, PLOT);
            return 0;
        }
        /* (the answers since may have changed what's there) */
        if (z == ZONES) {
            if (k >= lines(p)) return 0;
            p->line = k;
            return 1;
        }
        if (!has_zone(p, z)) return 0;
        if (z == BUTTONS && has_button(p, k)) p->button = (Button)k;
        else if (z == SEASONS && k < p->season.n) {
            if (k != p->season.focus) {
                p->season.focus = k;
                p->episode = (Strip){ .n = p->season_at[k + 1] - season_begin(p) };
            }
        } else if (z == EPISODES && k < p->episode.n) p->episode.focus = k;
        else if (z == LIKE && k < p->likes.n) p->likes.focus = k;
        else return 0;
        p->zone = (Zone)z;
        p->touched = 1;
        keep_pictures(p);
        return 1;
    }
    if (p && p->list && U.finger) list_key(p, SDLK_ESCAPE); /* a tap beside it */
    return 0;
}

/* ---- drawing ---- */

static void grow(float *s, float *v, int on, float dt)
{
    spring(s, v, (float)on, on ? 0.4f : 0.35f, on ? 0.68f : 1, dt);
}

static void update_page(Page *p, float dt)
{
    if (!p) return;
    int begin = season_begin(p), rest = U.finger ? p->low : p->zone >= SEASONS, lit = !U.finger;
    if (!U.finger) p->low = rest;
    fade(&p->in, 1, 0.25f, dt);
    fade(&p->list_in, p->list != NO_LIST, 0.18f, dt);
    /* one step down shows the episodes and what's like it together; without episodes the step is shorter */
    spring(&p->y, &p->yv, (float)rest, 0.5f, 1, dt);
    spring(&p->season.x, &p->season.xv, (float)p->season.first, 0.45f, 1, dt);
    spring(&p->episode.x, &p->episode.xv, (float)p->episode.first, 0.45f, 1, dt);
    spring(&p->likes.x, &p->likes.xv, (float)p->likes.first, 0.45f, 1, dt);
    for (int b = 0; b < BUTTON_KINDS; b++) grow(&p->lit[b], &p->litv[b], lit ? p->zone == BUTTONS && p->button == (Button)b : b == PLAY, dt);
    for (int k = 0; k < p->season.n; k++) grow(&p->chip[k], &p->chipv[k], lit && p->zone == SEASONS && p->season.focus == k, dt);
    for (int k = 0; p->ep_cards && k < p->t.n; k++) {
        Card *c = &p->ep_cards[k];
        grow(&c->s, &c->sv, lit && p->zone == EPISODES && k == begin + p->episode.focus, dt);
        if (c->poster) fade(&c->in, 1, 0.25f, dt);
    }
    for (int k = 0; k < p->likes.n; k++) {
        Card *c = &p->like_cards[k];
        grow(&c->s, &c->sv, lit && p->zone == LIKE && k == p->likes.focus, dt);
        if (c->poster) fade(&c->in, 1, 0.25f, dt);
    }
}

void title_update(float dt)
{
    update_page(shown(), dt);
    if (title_menu()) update_page(top, dt);
}

/* Glass that turns white, its words dark, as the focus comes (s). */
static void pill(const char *s, int px, float x, float y, float w, float h, float lit, float alpha)
{
    float on = fmaxf(0, fminf(1, lit)), gw = w + 10 * lit, gh = h + 6 * lit;
    x -= (gw - w) / 2;
    y -= (gh - h) / 2;
    if (on < 1) glass(x, y, gw, gh, gh / 2, 0.8f, alpha);
    if (on > 0) r_shape(x, y, gw, gh, gh / 2, 255, 255, 255, (Uint8)(245 * on * alpha), 0, 1, 1);
    put_grey(U.semi, px, s, x + gw / 2, y + gh / 2, 0, 1, alpha, (int)(255 - 235 * on));
}

static void check(float x, float y, float size, float alpha)
{
    r_shape(x, y, size, size, size / 2, 255, 255, 255, (Uint8)(235 * alpha), 0, 1, 1);
    put_grey(U.bold, (int)(size * 0.62f), "✓", x + size / 2, y + size / 2, 0, 1, alpha, 20);
}

static void button_text(const Page *p, int b, char *s, size_t cap)
{
    int k = kp_next(&p->t);
    const Episode *e = k < 0 ? NULL : &p->t.ep[k];
    char at[24];
    *s = 0;
    switch (b) {
    case PLAY:
        if (e && e->season) snprintf(s, cap, T("%s: сезон %d, серия %d"), e->time > 0 ? T("Продолжить") : T("Смотреть"), e->season, e->number);
        else if (e && e->time > 0 && !e->seen) clock_text(at, sizeof at, e->time * 1000), snprintf(s, cap, T("Продолжить с %s"), at);
        else snprintf(s, cap, T("Смотреть"));
        break;
    case ANEW: snprintf(s, cap, T("Смотреть с начала")); break;
    case FOLDERS: snprintf(s, cap, p->in_folder ? T("✓  В закладках") : T("В закладки")); break;
    case FOLLOW: snprintf(s, cap, p->followed ? T("✓  Буду смотреть") : T("Буду смотреть")); break;
    case SEEN: snprintf(s, cap, e && e->seen ? T("✓  Просмотрено") : T("Отметить просмотренным")); break;
    case TRAILER: snprintf(s, cap, T("Трейлер")); break;
    case PEOPLE: snprintf(s, cap, T("Актёры")); break;
    case GOOD: case BAD: {
        int votes = b == GOOD ? p->t.it.likes : p->t.it.dislikes, n = snprintf(s, cap, p->vote == (b == GOOD ? 1 : -1) ? "✓  " : "");
        snprintf(s + n, cap - (size_t)n, votes >= 1000 ? "%d %03d" : "%.0d%d", votes / 1000, votes % 1000);
        break;
    }
    }
}

enum { THUMB = 34 };

/* What's on the buttons, how wide that is, and what's around it. */
static float button_sizes(const Page *p, char s[][100], float *w)
{
    float all = 0;
    int n = 0;
    for (int b = 0; b < BUTTON_KINDS; b++) {
        if (!has_button(p, b)) continue;
        button_text(p, b, s[b], 100);
        all += w[b] = (float)text_w(U.semi, 28, s[b]) + (b >= GOOD ? THUMB + 14 : 0);
        n++;
    }
    /* all in one row: what's around the words gives way. On a phone there may be more rows */
    float pad = fminf(72, (W - 2 * LEFT - all - (float)(n - 1) * 16) / (float)n);
    return PHONE && pad < 36 ? TALL ? 44 : 56 : pad;
}

static int past_the_end(float x, float w) { return PHONE && x > LEFT && x + w > W - LEFT + 1; }

static int button_rows(const Page *p)
{
    char s[BUTTON_KINDS][100];
    float w[BUTTON_KINDS], pad = button_sizes(p, s, w), x = LEFT;
    int rows = 1;
    for (int b = 0; b < BUTTON_KINDS; b++) {
        if (!has_button(p, b)) continue;
        if (past_the_end(x, w[b] + pad)) x = LEFT, rows++;
        x += w[b] + pad + 16;
    }
    return rows;
}

static void draw_buttons(const Page *p, float y, float a)
{
    static Tex *thumb[2];
    char s[BUTTON_KINDS][100];
    float w[BUTTON_KINDS], pad = button_sizes(p, s, w), x = LEFT;
    for (int b = 0; b < BUTTON_KINDS; b++) {
        if (!has_button(p, b)) continue;
        if (past_the_end(x, w[b] + pad)) x = LEFT, y += BUTTON_H + 16;
        pill(b < GOOD ? s[b] : "", 28, x, y, w[b] + pad, BUTTON_H, p->lit[b], a);
        if (b >= GOOD) {
            Tex **t = &thumb[b - GOOD];
            int grey = (int)(255 - 235 * fmaxf(0, fminf(1, p->lit[b])));
            if (!*t) *t = gfx_icon(b == GOOD ? ICON_LIKE : ICON_DISLIKE, THUMB);
            if (*t) r_image(*t, roundf(x + pad / 2), y + (BUTTON_H - THUMB) / 2.0f, THUMB, THUMB, (Uint8)grey, (Uint8)grey, (Uint8)grey, (Uint8)(255 * a), 0);
            put_grey(U.semi, 28, s[b], x + pad / 2 + THUMB + 14, y + BUTTON_H / 2.0f, 0, 0, a, grey);
        }
        hit(x, y, w[b] + pad, BUTTON_H, BUTTONS, b);
        x += w[b] + pad + 16;
    }
}

static void draw_episode(const Page *p, int k, float x, float y, float a)
{
    const Episode *e = &p->t.ep[k];
    const Card *c = &p->ep_cards[k];
    char s[220], left[60] = "";
    float g = 1 + 0.08f * c->s, w = EP_W * g, h = EP_H * g, px = x - (w - EP_W) / 2, py = y - (h - EP_H) / 2;
    draw_picture(c->poster, NULL, x, y, EP_W, EP_H, 0.08f, c->s, c->in, a);
    if (!c->poster) {
        snprintf(s, sizeof s, "%d", e->number);
        put(U.bold, 64, s, x + EP_W / 2.0f, y + EP_H / 2.0f, 0, 1, a * 0.35f);
    }
    if (e->seen) {
        r_shape(px, py, w, h, 16 * g, 0, 0, 0, (Uint8)(90 * a * (1 - 0.7f * fminf(1, fmaxf(0, c->s)))), 0, 1, 1);
        check(px + w - 50, py + 14, 36, a);
    } else if (e->time > 0 && e->seconds > 0) {
        float part = fminf(1, (float)e->time / e->seconds), bw = w - 36;
        r_shape(px + 18, py + h - 22, bw, 7, 3.5f, 0, 0, 0, (Uint8)(150 * a), 0, 1, 1);
        r_shape(px + 18, py + h - 22, fmaxf(7, bw * part), 7, 3.5f, 255, 255, 255, (Uint8)(255 * a), 0, 1, 1);
        snprintf(left, sizeof left, T("  ·  осталось %d мин"), (e->seconds - e->time + 59) / 60);
    }
    float focus = 0.72f + 0.28f * fminf(1, fmaxf(0, c->s));
    snprintf(s, sizeof s, e->title[0] ? "%d. %s" : T("Серия %d"), e->number, e->title);
    put(U.semi, 25, s, x, y + EP_H + 38, EP_W, 0, a * focus);
    if (e->seconds) {
        snprintf(s, sizeof s, T("%d мин%s"), (e->seconds + 30) / 60, left);
        put(U.medium, 22, s, x, y + EP_H + 72, EP_W, 0, a * 0.62f);
    }
}

static void menu_text(const Page *p, int what, char *s, size_t cap)
{
    static const int buttons[] = { PLAY, ANEW, FOLDERS, FOLLOW, SEEN }; /* as the menu's lines begin */
    int k = kp_next(&p->t);
    if (what == MENU_REMOVE) snprintf(s, cap, T("Убрать из «Продолжить» и истории"));
    else if (what == MENU_SEEN && p->t.ep[k].season) snprintf(s, cap, T("Отметить просмотренной: сезон %d, серия %d"), p->t.ep[k].season, p->t.ep[k].number);
    else button_text(p, buttons[what], s, cap);
}

/* All of what a title is about, and its people. */
static void draw_plot(const Page *p, float a)
{
    enum { STEP = 44, SMALL = 35 };
    const int PLOT_W = FIT(1400), INSIDE = PLOT_W - 112;
    char who[240], cast[700];
    snprintf(who, sizeof who, p->t.director[0] ? T("Режиссёр: %s") : "", p->t.director);
    snprintf(cast, sizeof cast, p->t.cast[0] ? T("В ролях: %s") : "", p->t.cast);
    int most = DOWN < 0 ? 10 : TALL ? 16 : 14, n = put_lines(U.medium, 29, p->t.it.plot, 0, 0, INSIDE, most, 0, 0, 1), by = put_lines(U.medium, 24, who, 0, 0, INSIDE, 1, 0, 0, 1), in = put_lines(U.medium, 24, cast, 0, 0, INSIDE, 4, 0, 0, 1);
    float h = 132 + n * STEP + (by + in ? 30 + (by + in) * SMALL : 0) + 20, x = (W - PLOT_W) / 2.0f, y = (H - h) / 2;
    r_fill(0, 0, 0, (Uint8)(170 * a));
    glass(x, y, PLOT_W, h, 48, 1, a);
    r_shape(x, y, PLOT_W, h, 48, 24, 24, 28, (Uint8)(150 * a), 0, 1, 1);
    put(U.bold, 38, p->t.it.title, x + 56, y + 66, INSIDE, 0, a);
    put_lines(U.medium, 29, p->t.it.plot, x + 56, y + 138, INSIDE, most, STEP, a * 0.9f, 0);
    y += 138 + n * STEP + 20;
    put_lines(U.medium, 24, who, x + 56, y, INSIDE, 1, SMALL, a * 0.66f, 0);
    put_lines(U.medium, 24, cast, x + 56, y + by * SMALL, INSIDE, 4, SMALL, a * 0.66f, 0);
}

static void draw_list(const Page *p, float a)
{
    if (p->drawn == PLOT) {
        draw_plot(p, a);
        return;
    }
    int n = lines(p), shown = n < LINES_SEEN ? n : LINES_SEEN, menu[MENU_LINES];
    if (p->drawn == MENU_LIST) menu_lines(p, menu);
    if (p->drawn == MENU_LIST && !n) shown = 3; /* about as many as there will be */
    const Episode *e = p->drawn == EPISODE_LIST ? &p->t.ep[season_begin(p) + p->episode.focus] : NULL;
    char name[220];
    if (e) snprintf(name, sizeof name, e->title[0] ? "%d. %s" : T("Серия %d"), e->number, e->title);
    float w = FIT(p->drawn == MENU_LIST || e ? 860 : 720), h = 150 + shown * LINE_H, x = (W - w) / 2, y = (H - h) / 2;
    r_fill(0, 0, 0, (Uint8)(170 * a));
    glass(x, y, w, h, 48, 1, a);
    r_shape(x, y, w, h, 48, 24, 24, 28, (Uint8)(150 * a), 0, 1, 1);
    const char *head = e ? name : p->drawn == MENU_LIST ? p->t.it.title : p->drawn == FOLDER_LIST ? T("Закладки") : T("Другие фильмы и сериалы");
    put(U.bold, p->drawn == PEOPLE_LIST ? px_for(U.bold, 38, head, (int)w - 96) : 38, head, x + 48, y + 62, (int)w - 96, 0, a);
    if ((p->drawn == MENU_LIST && !n) || (p->menu && p->busy)) draw_spinner(x + w / 2, n ? y + h - 40 : y + h / 2 + 40, n ? 12 : 26, a);
    for (int k = p->line_first; k < n && k < p->line_first + shown; k++) {
        float fy = y + 112 + (k - p->line_first) * LINE_H;
        int on = k == p->line && !U.finger;
        char s[160];
        if (on) r_shape(x + 24, fy, w - 48, LINE_H - 6, 24, 255, 255, 255, (Uint8)(245 * a), 0, 1, 1);
        hit(x + 24, fy, w - 48, LINE_H - 6, ZONES, k);
        if (p->drawn == MENU_LIST) {
            menu_text(p, menu[k], s, sizeof s);
            put_grey(U.semi, px_for(U.semi, 28, s, (int)w - 100), s, x + 50, fy + 33, (int)w - 100, 0, a, on ? 20 : 255);
            continue;
        }
        if (e) {
            int what = EPISODE_PLAY;
            episode_lines(p, k, &what);
            if (what == EPISODE_SEASON) snprintf(s, sizeof s, T("Изменить отметку у всего сезона %d"), p->seasons[p->season.focus]);
            else snprintf(s, sizeof s, "%s", what == EPISODE_SEEN ? e->seen ? T("Снять отметку о просмотре") : T("Отметить просмотренной") : e->time > 0 && !e->seen ? T("Продолжить") : T("Смотреть"));
            put_grey(U.semi, px_for(U.semi, 28, s, (int)w - 100), s, x + 50, fy + 33, (int)w - 100, 0, a, on ? 20 : 255);
            continue;
        }
        if (p->drawn == PEOPLE_LIST) {
            put_grey(U.semi, 28, k ? p->person[k].name : T("Похожие"), x + 50, fy + 33, (int)w - 260, 0, a, on ? 20 : 255);
            if (p->person[k].directs) put_grey(U.medium, 24, T("режиссёр"), x + w - 52, fy + 33, 0, 2, a * 0.7f, on ? 20 : 255);
            continue;
        }
        const Folder *f = &p->folders[k];
        put_grey(U.semi, 28, f->title, x + 50, fy + 33, (int)w - 240, 0, a, on ? 20 : 255);
        snprintf(s, sizeof s, "%d", f->count);
        put_grey(U.medium, 26, s, x + w - 52, fy + 33, 0, 2, a * 0.7f, on ? 20 : 255);
        if (f->has) put_grey(U.bold, 30, "✓", x + w - 130, fy + 33, 0, 1, a, on ? 20 : 255);
    }
}

float title_down(void) { return shown() ? fmaxf(0, fminf(1, shown()->y)) : 0; }

void title_menu_draw(void)
{
    if (!shown()) hits_n = 0; /* (else title_draw() has begun them) */
    draw_list(top, top->list_in);
}

void title_draw(void)
{
    Page *p = shown();
    hits_n = 0;
    if (!p) return;
    const Title *t = &p->t;
    float a = p->in, y = -p->y * rest_y(p), down = U.finger ? 0 : title_down(), hero = a * fmaxf(0, 1 - down * 2), small = a * fmaxf(0, down * 2 - 1);
    char s[500];
    if (hero > 0) {
        draw_about(&t->it, 500 - UP + y, 0, hero);
        if (U.finger && long_plot(p)) hit(LEFT, 330 - UP + y, FIT(1100), 290, BUTTONS, BUTTON_KINDS);
        if (!U.finger && p->zone == BUTTONS && long_plot(p)) {
            const char *hint = T("Вверх: описание целиком");
            r_shape(LEFT + 1030, 478 + y, (float)text_w(U.semi, 24, hint) + 44, 44, 22, 20, 20, 24, (Uint8)(170 * hero), 0, 1, 1); /* (the picture may be a bright one) */
            put(U.semi, 24, hint, LEFT + 1052, 500 + y, 0, 0, hero * 0.9f);
        }
        if (t->director[0]) snprintf(s, sizeof s, T("Режиссёр: %s"), t->director), put(U.medium, 24, s, LEFT, 556 - UP + y, FIT(1000), 0, hero * 0.66f);
        if (t->cast[0]) snprintf(s, sizeof s, T("В ролях: %s"), t->cast), put(U.medium, 24, s, LEFT, 594 - UP + y, FIT(1000), 0, hero * 0.66f);
        part("words");
        draw_buttons(p, BUTTON_Y + y, hero * (1 - p->list_in)); /* (a list lies over them) */
        part("buttons");
    }
    if (small > 0) {
        put(U.bold, 50, t->it.title, LEFT, 92, 1300, 0, small);
        if (!U.finger && cinema->tell_season && p->zone == SEASONS) put(U.medium, 24, T("Жёлтая кнопка меняет отметку у всего сезона"), LEFT, 146, 0, 0, small * 0.6f);
        if (!U.finger && cinema->tell_seen && p->zone == EPISODES) put(U.medium, 24, T("Жёлтая кнопка ставит отметку о просмотре"), LEFT, 146, 0, 0, small * 0.6f);
    }
    float next = next_y(p) + y;
    if (episodic(p)) {
        if (p->season.n && t->ep[0].season) {
            for (int k = 0; k < p->season.n; k++) {
                float x = LEFT + ((float)k - strip_x(p->season.x, p->season.n, CHIPS_SEEN, CHIP_PITCH, CHIP_W)) * CHIP_PITCH;
                if (x < -CHIP_W - U.side || x > W + U.side) continue;
                snprintf(s, sizeof s, T("Сезон %d"), p->seasons[k]);
                float chosen = k == p->season.focus ? 1 : 0.55f;
                if (k == p->season.focus && p->chip[k] < 0.99f) r_shape(x, next - 28, CHIP_W, 56, 28, 255, 255, 255, (Uint8)(60 * a), 0, 1, 1);
                pill(s, 25, x, next - 28, CHIP_W, 56, p->chip[k], a * fmaxf(chosen, fminf(1, p->chip[k])));
                hit(x, next - 28, CHIP_W, 56, SEASONS, k);
            }
        } else {
            put(U.semi, 30, T("Части"), LEFT, next, 0, 0, a);
        }
        for (int pass = 0; pass < 2; pass++)
            for (int k = 0; k < p->episode.n; k++) {
                float x = LEFT + ((float)k - strip_x(p->episode.x, p->episode.n, EP_SEEN, EP_PITCH, EP_W)) * EP_PITCH;
                if (x < -EP_W - 30 - U.side || x > W + U.side || (k == p->episode.focus) != pass) continue;
                draw_episode(p, season_begin(p) + k, x, next + 56, a);
                hit(x, next + 56, EP_W, EP_H, EPISODES, k);
            }
        next += 440;
        part("episodes");
    }
    if (p->likes.n) {
        int after = put(U.semi, 30, p->who[0] ? p->who : T("Похожие"), LEFT, next, 0, 0, a);
        if (p->zone == LIKE && !U.finger) {
            const Item *it = &p->like[p->likes.focus];
            snprintf(s, sizeof s, it->year ? "%s, %d" : "%s", it->title, it->year);
            put(U.medium, 28, s, LEFT + after + 28, next, 1300, 0, a * 0.7f);
        }
        for (int pass = 0; pass < 2; pass++)
            for (int k = 0; k < p->likes.n; k++) {
                float x = LEFT + ((float)k - strip_x(p->likes.x, p->likes.n, LIKE_SEEN, PITCH, CARD_W)) * PITCH;
                const Card *c = &p->like_cards[k];
                if (x < -CARD_W - 30 - U.side || x > W + U.side || (k == p->likes.focus) != pass || next > H) continue;
                draw_picture(c->poster, c->failed || !p->like[k].poster[0] ? p->like[k].title : NULL, x, next + 44, CARD_W, CARD_H, 0.12f, c->s, c->in, a);
                hit(x, next + 44, CARD_W, CARD_H, LIKE, k);
            }
    }
    part("similar");
    if (p->busy && !p->list && p->zone == BUTTONS && p->button == FOLDERS) draw_spinner(W / 2.0f, 400, 30, a);
    if (p->list_in > 0) draw_list(p, p->list_in * a);
}
