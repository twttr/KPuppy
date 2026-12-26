/* KinoPub: signing in, the tokens, and what its answers say. */
#ifndef KP_KINOPUB_H
#define KP_KINOPUB_H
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
} Play;

/* The parts of an episode that may be passed over, ms; to 0: there's none. */
enum { RECAP, INTRO, CREDITS, SKIPS };
typedef struct { int from, to; } Skip;

extern int kp_adaptive; /* streams that follow the network's speed go first */
void kp_init(const char *data_dir);
int kp_signed_in(void);
void kp_sign_out(void);
void kp_unlink(Result *r);          /* for job_call(), after kp_sign_out(): the TV goes from the account's devices */
void kp_encode(char *out, size_t cap, const char *s); /* for an address */

/* Blocking, on a worker. kp_call renews the token when it has run out. */
Reply kp_call(const char *path, const char *post);

/* Signing in with a code: ask for one, show it, then poll until it's entered. */
typedef struct {
    char code[128], user_code[32], address[128];
    int interval;
} DeviceCode;
extern DeviceCode kp_code;          /* written by the worker before its result is taken */
void kp_ask_code(Result *r);        /* status 200: kp_code is set */
void kp_poll_code(Result *r);       /* status 200: signed in; 202: not yet; else: a new code is needed */

/* Items of a list (malloc'd array, *n of them); of the history each title once. */
Item *kp_items(const char *json, int *n);
int kp_more(const char *json); /* its pagination has a next page (no pagination: it's all there) */
/* TV channels: ids below 0, the logo for a poster, the stream's address in plot. */
Item *kp_channels(const char *json, int *n);
/* Fills in what the list left out. 0 when it isn't an item. */
int kp_details(const char *json, Item *it);
/* Keeps what t had when it isn't an item (0). */
int kp_title(const char *json, Title *t);
/* The first episode not watched yet; all are: the first. -1: there's none. */
int kp_next(const Title *t);
/* video 0: the one kp_next() gives. */
int kp_play(const char *json, int season, int video, Play *p);
int kp_same_language(const char *a, const char *b); /* "ger" and "deu" */
const char *kp_language(const char *code);          /* its name */
/* What introdb.app knows of an episode. */
void kp_skips(const char *json, Skip skip[SKIPS]);
/* For job_call(), about "id season video": the title asked for anew, then KinoPub told to send from its other servers, one after another, till the
 * film's file comes. b: its number, as kp_find_for() has it. status 200: it's in body, as /v1/items/<id> gives it, and KinoPub stays with that server; else with the one it had. */
void kp_find_server(Result *r);
void kp_find_for(int number);                   /* that search is waited for, any other gives up; 0: none is */
void kp_finding(char *server, size_t cap);      /* which one is tried; "": still the one it had */
/* What titles are filtered by. */
typedef struct { int id; char title[80]; } Option;
/* Genres or countries (malloc'd array, *n of them); type: only those of it, NULL: all. */
Option *kp_options(const char *json, const char *type, int *n);
/* The folders at key (malloc'd array, *n of them). */
Folder *kp_folders(const char *json, const char *key, int *n);
/* hls' own address for the k-th voice (from 0). 0: this address has no voice in it, and is copied as it is. */
int kp_voice_address(const char *url, int k, char *out, size_t cap);
/* The answer to a vote: 1 when it was counted; it takes the new counts. */
int kp_vote(const char *json, Item *it);
void kp_item_free(Item *it);
#endif
