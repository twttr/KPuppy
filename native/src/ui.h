/* What the screens share: words, motion, and the pieces they're drawn from. The space is 1920 x 1080. */
#ifndef KP_UI_H
#define KP_UI_H
#include "gfx.h"
#include "kinopub.h"

enum { W = 1920, H = 1080, LEFT = 92 };
enum { CARD_W = 212, CARD_H = 318, PITCH = CARD_W + 42 };

extern struct Ui {
    Font *medium, *semi, *bold;
    float spin; /* the spinners' turn, 0 to 1 */
    float blurred; /* how blurred the picture under the glass is shown */
    int measure; /* part() counts */
} U;
extern int moving; /* set by whatever isn't at rest yet: there will be another frame */

/* Draws a line from x (align 0), about x (1) or up to x (2), its middle at y; max > 0 cuts it. Returns its width. */
int put(Font *f, int px, const char *s, float x, float y, int max, int align, float alpha);
/* The same in a grey, 0 to 255. */
int put_grey(Font *f, int px, const char *s, float x, float y, int max, int align, float alpha, int grey);
int text_w(Font *f, int px, const char *s);
/* Up to that many lines, step apart. measure: only counts them. */
int put_lines(Font *f, int px, const char *s, float x, float y, int max, int lines, float step, float alpha, int measure);
void ui_words_clean(void);

/* Named, the end of a part of the frame (NULL: only a beginning): with U.measure the GPU is waited for there. */
void part(const char *name);
void parts_say(int frames); /* to the log */

void spring(float *x, float *v, float to, float response, float damping, float dt);
void fade(float *x, float to, float seconds, float dt);

typedef struct {
    Tex *poster;
    int asked, failed;
    float s, sv, in; /* grown when focused; faded in */
} Card;

/* Moves the focus along a row of n of which `seen` fit, and which is its first in sight. 0: it can't. */
int strip_move(int n, int *focus, int *first, int seen, int dx);
void glass(float x, float y, float w, float h, float radius, float legible, float alpha);
void draw_spinner(float x, float y, float size, float alpha);
int this_year(void); /* grid.c */
void clock_text(char *s, size_t cap, int ms);
/* A title's name, facts and plot, the last line at foot. */
void draw_about(const Item *it, float foot, float alpha);
/* A poster or a frame, grown by most when its focus s is 1; title: said while there's no picture. */
void draw_picture(const Tex *t, const char *title, float x, float y, float w, float h, float most, float s, float in, float alpha);
#endif
