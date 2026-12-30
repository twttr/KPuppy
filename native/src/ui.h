/* What the screens share: words, motion, and the pieces they're drawn from. The space is 1920 wide and 1080 high, or
 * wider or higher where the screen is; on a phone it's 780 high, so all is larger there, or 660 wide when it's held upright. */
#ifndef KP_UI_H
#define KP_UI_H
#include "gfx.h"
#include "cinema.h"

#define W U.w
#define H U.h
#define TALL (H > W) /* a phone held upright */
#define LEFT (TALL ? 28 : 92)
#define ROOM (W - 2 * LEFT)
#define FIT(w) (ROOM < (w) ? ROOM : (w))
#define DOWN (H - U.foot - 1080) /* how much lower the foot of the screen is than a TV's; below 0 on a phone held sideways */
enum { CARD_W = 212, CARD_H = 318 };
#define PITCH (CARD_W + (TALL ? 24 : 42))
#define PHONE (DOWN < 0 || TALL)
/* The bar at the foot of a phone's screen, which has the parts of the menu. */
#define TABS_H (TALL ? 102 : 76)
#define TABS_Y (H - (U.beside ? 0 : TABS_H + (U.foot ? 36 : 20)))
#define CARDS_ACROSS ((W - LEFT - 20 + PITCH - CARD_W) / PITCH) /* 7 on a TV */
#define PLOT_LINES (DOWN < 0 ? 2 : 4) /* of draw_about()'s */

extern struct Ui {
    Font *medium, *semi, *bold;
    float spin; /* the spinners' turn, 0 to 1 */
    float blurred; /* how blurred the picture under the glass is shown */
    int measure; /* part() counts */
    int w, h;
    int beside;    /* the menu is the system's own and lies beside what's drawn */
    int top, foot; /* upright: how high what's left free over it is (the camera's), and what's under the system's line at its foot */
    int side, over; /* the picture behind everything goes so far past the space that's drawn in: at either side, or upright at the top */
    int touch;  /* the view for fingers: there are buttons for what a remote has keys for */
    int finger; /* in it, the last to be used was a finger, not a key: nothing is lit as in focus, and what's in sight doesn't follow the focus */
    const float *held; /* what a finger is moving now, which spring() leaves alone */
} U;
extern Uint32 focus_moved; /* its last move, for what waits till it rests */
extern int moving; /* set by whatever isn't at rest yet: there will be another frame */

/* Draws a line from x (align 0), about x (1) or up to x (2), its middle at y; max > 0 cuts it. Returns its width. */
int put(Font *f, int px, const char *s, float x, float y, int max, int align, float alpha);
/* The same in a grey, 0 to 255. */
int put_grey(Font *f, int px, const char *s, float x, float y, int max, int align, float alpha, int grey);
int text_w(Font *f, int px, const char *s);
/* The size, px or less, at which a line has room in so much. */
int px_for(Font *f, int px, const char *s, int max);
/* About the screen's middle, in more lines when it's upright and there's no room for one, the first at y. Returns how much lower the last is. */
float put_middle(Font *f, int px, const char *s, float y, int max, float alpha);
/* Up to that many lines, step apart. measure: only counts them. */
int put_lines(Font *f, int px, const char *s, float x, float y, int max, int lines, float step, float alpha, int measure);
void ui_words_clean(void);

/* Named, the end of a part of the frame (NULL: only a beginning): with U.measure the GPU is waited for there. */
void part(const char *name);
void parts_say(int frames); /* to the log */

void spring(float *x, float *v, float to, float response, float damping, float dt);
/* A finger moves what a spring moves otherwise: by so much, in its units; at the end, when it's let go, by is units a second. Returns where
 * it's to rest, 0 to most, which is where the spring has to go. */
int drag(float *x, float *v, float by, int end, int most);
/* The same for a list, a line at a time: by lines. The one in focus stays in sight. */
void roll(int *first, int *focus, int n, int seen, float by);
/* A drag as main.c tells the screens of it: where it began, up and down or sideways, how far since the last time, or how fast (a second) at the end. */
typedef struct { int x, y, tall, end; float by; } Drag;
/* The button that leads back, in the corner. Its place is main.c's to know when it's pressed: BACK_W x BACK_H. */
enum { BACK_W = 100, BACK_H = 130 };
void draw_back(float alpha);
void fade(float *x, float to, float seconds, float dt);

typedef struct {
    Tex *poster;
    int asked, failed, rank; /* rank: what it waits with */
    float s, sv, in; /* grown when focused; faded in */
} Card;

/* A card's picture is asked for when it's near the focus, and let go when it isn't; rank: the lowest goes first. What still waits is asked for anew
 * each time, as the ranks have changed. w, h: what it's to cover. */
void keep_picture(Card *c, const char *url, int near, int tag, int a, int b, int w, int h, int rank);
/* Moves the focus along a row of n of which `seen` fit, and which is its first in sight. 0: it can't. */
int strip_move(int n, int *focus, int *first, int seen, int dx);
/* Where a row is drawn that's at x, in cards: on a phone, which shows a part of one more, its end is the screen's. */
float strip_x(float x, int n, int seen, int pitch, int w);
void glass(float x, float y, float w, float h, float radius, float legible, float alpha);
void draw_spinner(float x, float y, float size, float alpha);
/* Its year, ratings, length, genres and countries, in one line. */
void about_facts(const Item *it, char *s, size_t cap);
/* A title's name, facts and plot, the last line at foot. tight: there's room for one line of the name. */
void draw_about(const Item *it, float foot, int tight, float alpha);
/* A poster or a frame, grown by most when its focus s is 1; title: said while there's no picture. */
void draw_picture(const Tex *t, const char *title, float x, float y, float w, float h, float most, float s, float in, float alpha);
#endif
