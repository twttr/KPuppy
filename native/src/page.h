/* What a title's page holds: the title with its seasons and episodes, what's similar or a person's, the folders it's in, and what can be done with it.
 * How it's shown, moved and pointed at is title.c's: nothing here knows of a focus, a finger or a place on the screen. */
#ifndef KP_PAGE_H
#define KP_PAGE_H
#include "cinema.h"
#include "title.h"

enum { TAG_PAGE = TAG_TITLE, TAG_LIKE, TAG_FOLLOWED, TAG_IN_FOLDERS, TAG_FOLDERS, TAG_SEEN, TAG_FOLLOW, TAG_FOLDER, TAG_VOTE, TAG_REMOVED, PAGE_TAGS }; /* its answers'; title.c's own begin at the last */
enum { PLAY, ANEW, LOAD, FOLDERS, FOLLOW, SEEN, TRAILER, PEOPLE, GOOD, BAD, BUTTON_KINDS, REMOVE = BUTTON_KINDS, PAGE_ACTIONS }; /* what can be done with the title */
enum { EPISODE_PLAY, EPISODE_LOAD, EPISODE_SEEN, EPISODE_SEASON, EPISODE_ACTIONS }; /* and with an episode */

typedef struct Page {
    struct Page *next;     /* the others that are open */
    int serial;            /* tells its answers from another page's */
    int answers;           /* how often the cinema has told of the title */
    Title t;
    int seasons[100], season_at[101], seasons_n; /* their numbers, and where their episodes begin */
    int episodes_times;    /* how often the episodes became others */
    Item *like;            /* what's similar, or a person's titles */
    int like_n;
    int like_times;        /* how often they became others */
    int like_asked;        /* the question whose answer is awaited: 0 the first, else a count of them * 100 + the person */
    char who[120];         /* whose they are; empty: similar ones */
    struct { char name[120]; int directs; } person[34]; /* the first has no name: back to what's similar */
    int people;
    Folder *folders;
    int folders_n, folders_times; /* times: how often they were asked for and have come */
    int followed, follow_known, in_folder;
    int vote; /* 1 or -1. shortcut: only while the page is open, as KinoPub doesn't tell one's own vote; keep a file of them if it's missed */
    int busy;              /* an answer to what was done is awaited: nothing more can be, till it comes */
    int removed;           /* it was taken out of the history */
} Page;

Page *page_open(const Item *it, int similar); /* similar: what's like it is wanted too */
void page_close(Page *p);
void page_refresh(const Page *p); /* what's watched may have changed */
Page *page_asked(const Result *r); /* the page an API answer is for, or NULL */
void page_take(const Result *r);

int page_episodic(const Page *p);  /* it has episodes, or parts, to choose from */
int page_can(const Page *p, int what);
void page_says(const Page *p, int what, char *s, size_t cap); /* what's on that button */
int page_short(const Page *p, int what, char *s, size_t cap); /* the same as a word or two under an icon. 1: it's on */
void page_do(Page *p, int what);   /* all but PEOPLE and LOAD, whose list is to be shown: page_load() has it asked for */
void page_load(Page *p, int k);    /* what there is to choose from to fetch that episode, -1: the next to be watched (offer.h) */

/* The same as a menu over another screen; none till the cinema has told of the title. */
int page_menu(const Page *p, int what[PAGE_ACTIONS]);
void page_menu_says(const Page *p, int what, char *s, size_t cap);

/* k: the episode, among all of them. */
int page_episode_menu(const Page *p, int what[EPISODE_ACTIONS]);
void page_episode_says(const Page *p, int k, int what, char *s, size_t cap);
void page_episode_name(const Episode *e, char *s, size_t cap); /* "3. Тот, кто ждёт на берегу", "Серия 4" */
void page_episode_do(Page *p, int k, int what); /* all but EPISODE_LOAD */

void page_folder(Page *p, int k);  /* puts it into the folder, or takes it out */
void page_person(Page *p, int k);  /* asks for the person's titles; 0: for the similar ones */
#endif
