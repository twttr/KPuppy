/* What views.h has to show as one text (JSON), for the systems whose views are written in another language; and the menu of a held title. */
#ifndef KP_TELL_H
#define KP_TELL_H
#include "scene.h"

const char *tell(const Scene *s, int bar, const char *said, int busy); /* as views_show() has it; NULL: it's as it was. Good till the next call */

void tell_hold(int row, int k, int id); /* its menu is a part of the text till it's let go, or the screen is another */
void tell_let_go(void);
void tell_do(int what);      /* one of its lines */
void tell_folder(int k);     /* into that folder, or out of it */
#endif
