/* What's asked before a film or an episode is fetched to the device: its quality and its voice. Or, if it's there, whether it's to go.
 * Lines to choose from, which title.c shows as it does its other lists. */
#ifndef KP_OFFER_H
#define KP_OFFER_H
#include "cinema.h"

void offer_ask(const Item *it, const Episode *e); /* KinoPub is asked for what there is to choose from */
void offer_take(const Result *r);  /* TAG_OFFER */
const char *offer_head(void);
int offer_lines(void);             /* 0: not known yet, or */
int offer_waits(void);             /* 0: there's nothing to wait for */
void offer_says(int k, char *s, size_t cap);
int offer_now(int k);              /* it's what's chosen */
int offer_press(int k);            /* 0: there's nothing more to choose */
int offer_back(void);              /* the same: from a list of qualities or voices it leads to the first lines */
int offer_got(int id, const Episode *e); /* of 100, 100: it's there; -1: it isn't fetched */
void offer_state(int id, const Episode *e, char *s, size_t cap); /* what a button or a line for it says */
#endif
