/* A film's stream fetched ahead of the TV's player, in several pieces at once: where a server gives each connection only so much, that's faster than
 * the player's single one. The player gets the stream from this app, on 127.0.0.1. What's ahead is kept in memory only. */
#ifndef KP_AHEAD_H
#define KP_AHEAD_H
/* The address to play in place of a stream's; the same one, if it's no HLS or this can't be done. Good till the next call. */
const char *ahead_url(const char *url);
int ahead_till(void); /* to where in the film it's there without a gap, ms; -1: that's not known, or the film doesn't go through here */
void ahead_stop(void); /* nothing more is fetched, and the memory is given back */
#endif
