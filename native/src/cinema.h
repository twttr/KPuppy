/* The cinema the app is at: signing in, what it's asked for, and what its answers say. KinoPub is one (kinopub.c); another is a file with
 * a Cinema of its own, whose call() gives its answers in the form KinoPub's have, as that's the one cinema.c reads. */
#ifndef KP_CINEMA_H
#define KP_CINEMA_H
#include "net.h"

typedef struct {
    int id, year, minutes, serial, detailed;
    int fresh;               /* episodes out since the last one watched */
    float kinopoisk, imdb;
    int likes, dislikes;     /* KinoPub's own */
    char title[160], original[160]; /* "Русское / Original" in one field of theirs */
    char genres[120], countries[80];
    char *plot;              /* malloc'd */
    char poster[300], big[300], wide[300];
    /* Where it's to be gone on with, by kp_place(). */
    int placed;              /* 1: it's there; -1: all of it is watched; 0: it isn't known */
    int season, number;      /* the episode, season 0: a film or a part of it, number 0: a film of one */
    int time, seconds;       /* where it was left, and its length, 0: unknown */
    char thumb[300];         /* its frame */
} Item;

typedef struct {
    int number, season;      /* season 0: a part of a film */
    int seconds, time, seen; /* its length, where it was left, watched to the end */
    char title[160], thumb[300];
} Episode;

/* A title with all its page says. */
typedef struct {
    Item it;
    char director[160], cast[600], trailer[600];
    Episode *ep; /* the episodes of all seasons in their order, or a film's video or parts */
    int n;
} Title;

typedef struct { int id, count, has; char title[120]; } Folder; /* of bookmarks; has: the title is in it */

typedef struct {
    char name[120], more[120]; /* "LostFilm", "Многоголосый, русский, 5.1" */
    char url[1000];            /* subtitles only */
    int shift;                 /* ms, subtitles only */
    char lang[8];
    int forced;                /* subtitles: only the signs */
} Track;

/* What OK on a title plays. */
typedef struct {
    struct { char kind[24], codec[12], url[2048]; } from_where[16]; /* the same video's addresses ("1080p hls"), in the order to try them */
    int n;
    Track voice[40], sub[60];
    int voices, subs;
    int next_video, next_season; /* the episode after it; next_video 0: there's none */
    int before_video, before_season; /* the one before it, the same way */
    char label[200];      /* "Сезон 1, серия 3: ..." or "" */
    int video, season;    /* as marktime wants them; season 0: a film */
    int from;             /* seconds */
    char imdb[16];        /* "tt0944947", or "" */
    char source[16][40];  /* where the cinema can take the video from, when it has a choice */
    int sources, source_now;
    int apart, voice_now; /* apart: each voice is a video of its own, asked for with ask_files(); voice_now: whose these addresses are */
} Play;

/* The parts of an episode that may be passed over, ms; to 0: there's none. */
enum { RECAP, INTRO, CREDITS, SKIPS };
typedef struct { int from, to; } Skip;

extern int kp_adaptive; /* streams that follow the network's speed go first */
/* Signing in with a code: ask for one, show it, then poll until it's entered. */
typedef struct {
    char code[128], user_code[32], address[128];
    int interval;
} DeviceCode;
extern DeviceCode kp_code;          /* the one that's shown */
void code_given(Result *r, const DeviceCode *c); /* for ask_code() */

/* ---- what a cinema is asked for ---- */

/* A list of titles, or of what holds them. type, genre to finished: for those that take them, 0 or NULL: any. */
typedef struct {
    enum { KP_NEW = 1, KP_VIEWED, KP_LIKED, KP_BY_KINOPOISK, KP_BY_IMDB, KP_BY_YEAR,  /* all titles of a type, by that */
           KP_LATELY,                                   /* the most viewed of the last two years' */
           KP_HOT, KP_POPULAR, KP_GENRES, KP_COUNTRIES, KP_COLLECTIONS, KP_COLLECTION, KP_CHANNELS,
           KP_BEGUN, KP_FOLLOWED, KP_HISTORY, KP_FOLDERS, KP_FOLDER } what; /* from KP_BEGUN on it's the account's own */
    const char *type;             /* "movie", "serial", "documovie", "docuserial", "concert", "tvshow", "3D"; "multfilm", "multserial", "anime" */
    int many;                     /* on a page; 0: the cinema's own number */
    int id;                       /* a collection's or a folder's; 0: the bookmarks of a cinema that has no folders */
    int genre, country, from, to; /* from, to: years */
    int kinopoisk, imdb, uhd, finished; /* the least rating; only what's in 4K; only what has ended */
} List;
const char *named(const char *russian); /* the words with its name in place of their %s, good till the next call */
int this_year(void);
enum { IN_TITLES, IN_DIRECTORS, IN_CAST, PLACES };

struct Cinema {
    const char *name, *key;       /* as it's called; what tells its titles from another's among what's kept of them */
    int at_once;                  /* how many of its requests are made at the same time, 0: as many as there are workers. The others are for pictures */
    void (*init)(const char *data_dir);
    int (*signed_in)(void);
    void (*sign_out)(void);
    /* What it's signed in with, as a text for shared.h, malloc'd; NULL: it isn't. And such a text from another device. On any thread. */
    char *(*keep)(void);
    void (*take)(const char *text);
    /* These four block, on a worker. */
    void (*leave)(Result *r);     /* for job_call(), after sign_out(): the TV goes from the account's devices */
    void (*ask_code)(Result *r);  /* status 200: there's one, see code_given() */
    void (*poll_code)(Result *r); /* status 200: signed in; 202: not yet; else: a new code is needed */
    Reply (*call)(const char *path, const char *post); /* with the token, which it renews when it has run out */
    /* The list's address, page 0: without one. NULL: it has no such list, or can't filter it by that. It's also what the answer is kept under (disk.c). Good till the next call. */
    const char *(*list_address)(const List *l, int page);
    const char *(*about_address)(int id); /* the same, of all about a title but its files */

    /* Each asks, or tells, and comes back at once: the answer comes with tag, a and b (net.h's job_api). NULL, from ask_folders_of() on:
     * the cinema can't do that, and the screens don't offer it. */
    void (*ask_list)(const List *l, int page, int tag, int a, int b);
    void (*ask_search)(const char *words, int where, int many, int page, int tag, int a, int b);
    void (*ask_person)(const char *name, int directs, int tag, int a, int b); /* the titles they directed or played in */
    void (*ask_similar)(int id, int tag, int a, int b);
    void (*ask_about)(int id, int tag, int a, int b);
    /* All about a title, for kp_play(). From that source and with the voice of that key (kp_key_name), where it has them; "": as it likes. */
    void (*ask_files)(int id, const char *source, const char *voice, int tag, int a, int b);
    void (*ask_folders_of)(int id, int tag, int a, int b); /* those the title is in */
    void (*ask_user)(int tag, int a, int b);
    void (*ask_device)(int tag, int a, int b);
    void (*tell_time)(int id, int season, int video, int seconds, int length, int tag, int a, int b);
    void (*tell_seen)(int id, int season, int video, int seen, int tag, int a, int b);
    void (*tell_season)(int id, int season, int tag, int a, int b); /* seen or not, the other way round than it was */
    void (*tell_follow)(int id, int tag, int a, int b);             /* the same */
    void (*tell_vote)(int id, int good, int tag, int a, int b);
    void (*tell_forget)(int id, int tag, int a, int b);    /* out of the history, with its marks */
    void (*tell_folder)(int folder, int id, int in, int tag, int a, int b);
    void (*tell_new_folder)(const char *name, int tag, int a, int b); /* NULL: it has no folders, a title is in the bookmarks or not */
    void (*tell_no_folder)(int folder, int tag, int a, int b); /* it goes */
    void (*tell_setting)(int device, const char *key, int value, int tag, int a, int b);
    void (*tell_name)(const char *hardware, int tag, int a, int b); /* how the TV is called in the account */
    /* For job_call(), about "id season video": the title asked for anew, then the cinema told to send from its other servers, one after
     * another, till the film's file comes. b: its number, as kp_find_for() has it. status 200: it's in body, as ask_files() gives it, and
     * the cinema stays with that server; else with the one it had. */
    void (*find_server)(Result *r);
};
extern const Cinema *cinema, kinopub, vokino;
const Cinema *other_cinema(void);
/* A title's number in the app, for a cinema whose own are texts: always the same one. And back; "": it isn't known. Only on the main thread. */
int kp_id(const char *key);
const char *kp_key(int id);
int keep_file(const char *path, const char *text); /* whole or not at all, and only for the app; 0: it wasn't kept */

/* ---- what it answers ---- */

/* Items of a list (malloc'd array, *n of them); of the history each title once. */
Item *kp_items(const char *json, int *n);
int kp_more(const char *json); /* its pagination has a next page (no pagination: it's all there) */
/* TV channels: ids below 0, the logo for a poster, the stream's address in plot. */
Item *kp_channels(const char *json, int *n);
/* Fills in what the list left out. 0 when it isn't an item. */
int kp_details(const char *json, Item *it);
/* The same, and where it was left. */
int kp_place(const char *json, Item *it);
/* Keeps what t had when it isn't an item (0). */
int kp_title(const char *json, Title *t);
/* The first episode not watched yet; all are: the first. -1: there's none. */
int kp_next(const Title *t);
/* video 0: the one kp_next() gives. */
int kp_play(const char *json, int season, int video, Play *p);
size_t kp_key_name(const char *key); /* how much of a voice's key ("name|more|lang") is its name, which may have a "|" itself */
int kp_same_language(const char *a, const char *b); /* "ger" and "deu" */
const char *kp_language(const char *code);          /* its name */
/* What introdb.app knows of an episode. */
void kp_skips(const char *json, Skip skip[SKIPS]);
/* A series' IMDb number, for a cinema that doesn't tell it: where Cinemeta, Stremio's open catalogue, is asked for it by name, and
 * what that answered. A number is taken only with the same year and, unless it's written otherwise there, the same name; "": none. */
void kp_imdb_address(const Item *it, char *path, size_t cap);
void kp_imdb(const char *json, const Item *it, char out[16]);
void kp_find_for(int number);                   /* that search is waited for, any other gives up; 0: none is */
void kp_finding(char *server, size_t cap);      /* which one is tried; "": still the one it had */
/* What titles are filtered by. */
typedef struct { int id; char title[80]; } Option;
/* Genres or countries (malloc'd array, *n of them); type: the genres that titles of it have, NULL: all there are. */
Option *kp_options(const char *json, const char *type, int *n);
/* The folders at key (malloc'd array, *n of them). */
Folder *kp_folders(const char *json, const char *key, int *n);
/* hls' own address for the k-th voice (from 0). 0: this address has no voice in it, and is copied as it is. */
int kp_voice_address(const char *url, int k, char *out, size_t cap);
/* The answer to a vote: 1 when it was counted; it takes the new counts. */
int kp_vote(const char *json, Item *it);
void kp_item_free(Item *it);
#endif
