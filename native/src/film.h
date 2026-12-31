/* What plays, and all that's known of it: the stream and what's done when it breaks off, voices, subtitles, quality, the parts to pass over and the next episode.
 * How it's shown, moved and pointed at is player.c's: nothing here knows of a focus, a finger or a place on the screen. player.h's play_...() and what the app
 * asks of the player are here too. */
#ifndef KP_FILM_H
#define KP_FILM_H
#include "cinema.h"
#include "player.h"
#include "subs.h"

enum { TAG_PLAY = TAG_PLAYER, TAG_MARK, TAG_SUBS, TAG_LOOK, TAG_SKIPS, TAG_AHEAD, TAG_NAMES, TAG_NUMBER }; /* its answers' */
enum { VOICE, SUBS, QUALITY, SOURCE, EPISODES, NEXT, PILLS, STYLE }; /* what there's a list of, NEXT but does it at once; STYLE: how subtitles look, a list of its own at the end of theirs */
enum { CHANNEL_FOR = 70000 }; /* ms: a channel, which KinoPub may start only when asked, is waited for that long */

/* What was chosen for a title, kept for its next episodes and evenings. */
typedef struct { char voice[250], subs[250], quality[8], source[40]; int delay; } Choice; /* subs "-": none; "": as the settings say; delay: theirs, ms */
typedef struct {
    char title[160], file[600];
    char source[40]; /* the one the video is asked from: the one chosen, till it gives none */
    int id, asked, season, video; /* the title; asked: its id while the cinema is waited for */
    int on, live; /* live: a TV channel, which has no length and no seeking */
    Play p;
    Title t; /* its episodes */
    Choice c;
    int voice, subs, address; /* subs -1: off */
    int inside; /* the cinema told of no voices, and these were found in the stream by the TV */
    int seek_to, mark_at, length;
    int anew; /* asked for from its start, wherever it was left */
    int other; /* ms: the place offered at the start in place of the one it began at (0, or where it was left); -1: none */
    Uint32 seek_at, sought_at, next_at, tried_at, again_at; /* seek_at: when that was asked for, sought_at: when the player was told; tried_at: when the first address was; again_at: when a channel is */
    int marks; /* on their way to the cinema */
    int looked, look_serial, look_status; /* looked: at why it doesn't play */
    /* after a break */
    int breaks, again, place, failed; /* how many in a row; again: what's asked for goes on from place, in s; failed: given up */
    Uint32 slow_at;                   /* when it last stood still, or began */
    int slow;                         /* for how long it did so, ms */
    Uint32 back_at, moved_at;         /* when to go on; when the film's position last changed */
    int by_choice;                    /* again, as another source or voice was chosen */
    char *names;                      /* the file's own for its voices, a line for each (mkv.h) */
    int names_serial;
    int below;                        /* the best of the qualities that may still be tried, after what broke off; 0: all */
    int first_address;                /* tried of those there are */
    unsigned gone;                    /* the sources that gave no video, a bit for each */
    int position, steady, searched, search; /* searched: another server was looked for; search: its number */
    int searching, skips_asked;
    char *ahead; /* the title as the cinema has it now, asked for in the credits, so that the next episode doesn't wait for it */
    int ahead_asked; /* the title's id; 0: not yet */
    Uint32 ahead_at;
    Skip skip[SKIPS];
    char imdb[16]; /* the series' number, found by its name for all its episodes; imdb_of: whose it is */
    int imdb_of;
    int offer; /* the part it's in, or -1 */
    Uint32 offer_at;
    int cast; /* it's on another screen */
    int aside; /* it's in a small window, with the app's other screens in front */
    int kept, stream; /* kept: it's on the disk (downloads.h); stream: it's to come from the cinema all the same */
    Cue *cue;
    int cues, subs_serial;
    char said[600];
    /* what the screen is to follow, counted */
    int starts;               /* a stream began */
    int closes;               /* what's open over the film is out of date */
    int seeks;                /* it was sent to another place */
    int times;                /* something else to be seen changed: the words of the subtitles, what's offered */
} Film;
extern Film F; /* to be read; it's changed by what follows */

void film_key(const Track *t, char *out, size_t cap); /* what a voice or subtitles are kept as */
int film_voice(int id, const char *key, const Play *p); /* the one of that key, or the nearest to it; NULL: the one the title would be played with */

void film_take(Result *r);
void film_tick(Uint32 now, const VideoInfo *v);
int film_at(const VideoInfo *v);  /* ms: where it is, or is to be in a moment */

/* What there is to choose from. */
int film_has(int list);
int film_rows(int list);
int film_row(int list);           /* the one that's chosen, or -1 */
void film_says(int list, char *s, size_t cap); /* the list's name with what's chosen */
void film_row_says(int list, int k, char *name, char *more, size_t cap); /* more: beside it */
void film_choose(int list, int k); /* all but STYLE's, and SUBS' last row, which leads there */
void film_style(int k, int way, int round); /* round: from the last on to the first */

void film_episode(int season, int video);
void film_next(void);
void film_jump(const VideoInfo *v, int by); /* ms; it goes there once no more jumps come */
void film_seek(int to, int at_once);
void film_pause_or_go(const VideoInfo *v);
void film_pause(int on);
void film_retry(void);            /* once more, after it was given up */
int film_offers(void);            /* a part can be passed over, or it can begin at another place */
const char *film_offer_says(void);
void film_pass_over(void);
void film_offer_goes(void);       /* it isn't wanted; but the next episode's stays */
void film_aside(int on);
#endif
