/* The films and episodes that are kept on the device, to be watched without a network: which there are, how far they've come, where each was left.
 * The pieces are fetched by loader.h; how it looks is downloads_screen.c's, and what's chosen before is offer.h's. Of KinoPub alone. */
#ifndef KP_DOWNLOADS_H
#define KP_DOWNLOADS_H
#include "cinema.h"

enum { TAG_DOWNLOADS = 90, TAG_FILES = TAG_DOWNLOADS, TAG_LISTED, TAG_PLACE, TAG_PLACE_TOLD, TAG_OFFER, TAG_KEPT_POSTER }; /* its answers', and offer.c's and the screen's */

typedef struct {
    int id, season, video;            /* as Play has them */
    int serial;                       /* tells its answers from another's */
    char title[160], label[200];
    char quality[8], voice[250];      /* what's to be asked for again when the addresses are too old; voice: film_key()'s */
    enum { D_WAITS, D_COMES, D_THERE, D_GONE } state; /* its addresses are to be asked for; its pieces come; all are there; KinoPub hasn't got it (any more) */
    int paused;                       /* by hand */
    int full;                         /* there was no room for more */
    int pieces, got;
    long long bytes;                  /* of those it has got */
    int seconds, place;               /* its length, and where it was left; place == seconds: watched */
    int known, unsent;                /* the place as KinoPub had it last; unsent: ours is a newer one */
} Download;
extern Download *downloads;
extern int downloads_n;

void downloads_init(const char *data_dir);
int downloads_there(void);            /* this device and this cinema have them */
int downloads_any(void);              /* there's one to be watched */
Download *downloads_find(int id, int season, int video); /* or NULL */
void downloads_add(const Download *d); /* id to voice, and its length and place */
void downloads_remove(Download *d);
void downloads_pause(Download *d, int on);
int downloads_tick(Uint32 now, int watching); /* 1: something is to be seen. watching: a film plays, which tells its place itself */
void downloads_take(const Result *r);
const char *download_file(const Download *d, const char *name); /* the path of a file of its own, good till the next call */
long long download_size(const Download *d); /* in the end, as far as it can be told; 0: it can't */

/* For the film's screen. */
void downloads_play(int id, Play *p); /* from the disk: p, as the kept answer has it, is changed so */
void downloads_place(int id, int season, int video, int seconds, int length); /* it's there now */
void downloads_told(int id, int season, int video, int seconds); /* and KinoPub knows it */
void downloads_forget_places(void);   /* another account is to come */
Reply downloads_title(int id);         /* KinoPub's answer about the title, if something of it is kept, or status 404 */
/* For a title's page. The later of the places here and there goes to both; fresh: t is what KinoPub says now. */
void downloads_learn(Title *t, int fresh);
#endif
