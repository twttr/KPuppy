/* KinoPub: signing in, the tokens, and what its answers say. */
#ifndef KP_KINOPUB_H
#define KP_KINOPUB_H
#include "net.h"

typedef struct {
    int id, year, minutes, serial, detailed;
    float kinopoisk, imdb;
    char title[160], original[160]; /* "Русское / Original" in one field of theirs */
    char genres[120], countries[80];
    char *plot;              /* malloc'd */
    char poster[300], big[300], wide[300];
} Item;

/* What OK on a title plays. */
typedef struct {
    struct { char kind[24], url[2048]; } from_where[8]; /* the same video's addresses, in the order to try them */
    int n;
    char label[200];      /* "Сезон 1, серия 3: ..." or "" */
    int video, season;    /* as marktime wants them; season 0: a film */
    int from;             /* seconds */
} Play;

void kp_init(const char *data_dir);
int kp_signed_in(void);
void kp_sign_out(void);

/* Blocking, on a worker. kp_get renews the token when it has run out. */
Reply kp_get(const char *path);

/* Signing in with a code: ask for one, show it, then poll until it's entered. */
typedef struct {
    char code[128], user_code[32], address[128];
    int interval;
} DeviceCode;
extern DeviceCode kp_code;          /* written by the worker before its result is taken */
void kp_ask_code(Result *r);        /* status 200: kp_code is set */
void kp_poll_code(Result *r);       /* status 200: signed in; 202: not yet; else: a new code is needed */

/* Items of a list (malloc'd array, *n of them). */
Item *kp_items(const char *json, int *n);
/* Fills in what the list left out. 0 when it isn't an item. */
int kp_details(const char *json, Item *it);
int kp_play(const char *json, Play *p);
void kp_item_free(Item *it);
#endif
