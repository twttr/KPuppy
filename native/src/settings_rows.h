/* The settings as rows: what each is about, what can be chosen and what is. What the cinema keeps for this device, what the app keeps itself, and the account.
 * How they're shown, moved and pointed at is settings_screen.c's. */
#ifndef KP_SETTINGS_ROWS_H
#define KP_SETTINGS_ROWS_H
#include "settings.h"

enum { QUALITY, STREAM, VOICE, SUBS, SKIPPING, SERVER, UHD, HDR, HEVC, SSL_ON, MIXED, WATCHING, VIEW, LANGUAGE, AHEAD, SHARED, LEAVE, ROWS };

typedef struct {
    char user[80], until[120]; /* "": not known yet */
    int failed;                /* the cinema didn't say what it keeps */
} Account;
extern Account account;

void settings_ask(void);           /* the cinema, anew */
int setting_there(int row);        /* this cinema or this device has it */
const char *setting_name(int row);
const char *setting_about(int row);
int setting_waits(int row);        /* the cinema keeps it and hasn't answered yet */
int setting_options(int row);      /* how many there are to choose from; 0: it's a switch, or LEAVE */
const char *setting_option(int row, int k);
int setting_now(int row);
void setting_choose(int row, int k);
int setting_is_switch(int row);
const char *setting_ends(int row, const char **about); /* what a press then does that's to be asked about first: LEAVE, and SHARED once it's on; NULL: nothing */
int setting_on(int row);
void setting_switch(int row);
#endif
