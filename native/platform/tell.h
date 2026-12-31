/* What views.h has to show as one text (JSON), for the systems whose views are written in another language; and what's done on a title's page and in the menu of a held one. */
#ifndef KP_TELL_H
#define KP_TELL_H
#include "cJSON.h"
#include "scene.h"

const char *tell(const Scene *s, int bar, const char *said, int busy); /* as views_show() has it; NULL: it's as it was. Good till the next call */

void tell_hold(int row, int k, int id); /* its menu is a part of the text till it's let go, or the screen is another */
void tell_let_go(void);
void tell_do(int what);      /* one of its lines; or, with no such menu, what the page that's open can do */
void tell_folder(int k);     /* into that folder, or out of it */

/* tell_my.c's: what's kept on the device, and the settings. */
void tell_downloads(cJSON *in);
void tell_settings(cJSON *in);
void tell_kept(int serial, int remove); /* played, or its download paused or gone on with; or removed, for good */
void tell_setting(int row, int k); /* as settings_press() */

/* tell_film.c's: the film that plays. */
void tell_film(cJSON *in);
void tell_player(int what);  /* DO_... of player.h */
void tell_list(int list);    /* of film.h; -1: none is open */
void tell_row(int list, int k);
void tell_seek(int s);
void tell_loud(int part);    /* the TV it's on, of 100 */

/* Where there are titles in a grid. */
void tell_filter(int f, int option);
void tell_search(const char *s); /* the words that are typed now */
void tell_more(void);        /* the end is near; or once more after a failure */

/* On the page that's open. */
void tell_back_to(int page); /* it's closed; page: the one that's seen then, by its number, below 0 a list of titles; 0: none */
void tell_person(int k);     /* their titles in place of the similar ones, 0: these again */
void tell_like(int k, int id);
void tell_episode(int k, int what);
void tell_offer(int k);      /* what there is to choose from to have that episode here, -1: the next */
void tell_choose(int k);     /* one of its lines */
void tell_no_offer(void);
#endif
