/* A film's stream fetched ahead of the TV's player, in several pieces at once, in as many as the server allows and as make it faster: where a server gives each connection only so much, that's faster than
 * the player's single one. The player gets the stream from this app, on 127.0.0.1. What's ahead is kept in memory only. */
#ifndef KP_AHEAD_H
#define KP_AHEAD_H
/* The address to play in place of a film's, HLS or a file; the same one, if this can't be done. Good till the next call. */
const char *ahead_url(const char *url);
/* How much of the film is there after that place, ms; -1: that's not known, or the film doesn't go through here. Of a file it's told by its average speed, and
 * without what the TV's player has taken. */
int ahead_of(int at, int length);
void ahead_stop(void); /* nothing more is fetched, and the memory is given back */
#endif
