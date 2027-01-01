/* What the app keeps itself. settings_rows.h has it as rows to choose in, with what the cinema keeps. */
#ifndef KP_SETTINGS_H
#define KP_SETTINGS_H
#include "net.h"

enum { TAG_SETTINGS = 80 }; /* its answers' tags begin here, and end before title.h's */

typedef struct {
    char quality[8]; /* of a film nothing else was chosen for; the next lower where it lacks it */
    int adaptive;    /* streams that follow the network's speed */
    int watching;    /* what's being watched is on the home screen */
    int skips;       /* introdb.app is asked where an episode's intro and credits are */
    int ahead;       /* a film comes over several connections, see ahead.h; on the TV only */
    char voice[8], subs[8]; /* the languages for titles nothing was chosen for; "": the first voice, no subtitles */
    int subs_size, subs_place, subs_back; /* how subtitles look, see player.c */
    int view;        /* 0 as the device is, 1 for a TV, 2 for fingers */
    int reminded;    /* the day (since 1970) it last said that the subscription ends */
    int channel[12]; /* the ones watched last, the latest first; 0: no more */
    char searched[5][160]; /* the words that led to a title, the latest first; "": no more */
} Settings;
extern Settings settings;

void settings_init(const char *data_dir);
void settings_save(void);
void settings_channel(int id); /* it's being watched */
void settings_searched(const char *words); /* NULL: none of them are kept any more */
int settings_touch(void);       /* the view is the one for fingers */
void settings_remind(void); /* says so when the subscription is about to end, once a day */
void settings_take(Result *r);
void sign_out(void); /* app.c's */
void share(void);         /* the same: shares the sign-in, and shows a code for another device */
void share_no_more(void); /* the same: deletes what's shared */
#endif
