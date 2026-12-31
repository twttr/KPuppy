/* Keys and pictures of the screen by a script, for a look at the app from a computer: KPUPPY_SCRIPT, or on the TV the file
 * /tmp/<the app's id>.do (in the app's sandbox), taken once it's there. "1500 Right;2000 measure;2500 shot /tmp/home.ppm;3000 quit": what
 * happens when, ms from then. "hold" is OK held down for 0.7 s, its repeats not marked as such; "click 300,400" and "hold 300,400" are the pointer's, "tap 300,400" and "drag 300,400,500,400" a finger's, "down", "move" and "up" its parts. "press 3,0" is the first card of the fourth row and "tab 1" the menu's second part where the system's own views show them; "does 1" is what the title's page can do, by page.h; "film 1" is a button over the film, by player.h, and "seek 60" its bar, in s. "type" is a text from the TV's keyboard. "turn" is a phone turned on its side or back. "said" waits till the log has its words. "measure" puts what each part of a frame costs into the log. A picture has the interface only, not the film under it. */
/* A place in the space that's drawn in, as a finger tells it: a part of the window. */
static float part_x(float x) { return (x * (float)S.wide / W + (float)(TALL ? 0 : S.side)) / whole_w(); }
static float part_y(float y) { return (y * (float)S.wide / W + (float)(TALL ? S.side : 0)) / whole_h(); }

static void shot(const char *to)
{
    VideoInfo v = video_info();
    int w, h;
    r_read_pixels(NULL, &w, &h);
    unsigned char *px = malloc((size_t)w * h * 4);
    FILE *f = px ? fopen(to, "wb") : NULL;
    if (f) {
        render(1 / 60.0f, &v);
        r_read_pixels(px, &w, &h);
        for (int i = 0; i < w * h; i++) memmove(px + i * 3, px + i * 4, 3);
        fprintf(f, "P6 %d %d 255\n", w, h);
        fwrite(px, 3, (size_t)w * h, f);
        fclose(f);
    }
    free(px);
    say("picture of the screen: %s", f ? to : "failed");
}

/* What each part of this screen's frame costs. */
static void measure(void)
{
    VideoInfo v = video_info();
    r_finish();
    U.measure = 1;
    part(NULL);
    for (int i = 0; i < 40; i++) {
        render(0, &v);
        part("the rest");
    }
    U.measure = 0;
    parts_say(40);
    /* the parts' sum has a flush for each; this is what a frame really takes, one that has nothing new under the glass */
    Uint64 t = SDL_GetPerformanceCounter();
    for (int i = 0; i < 40; i++) {
        render(0, &v);
        r_finish();
    }
    say("a whole frame: %.1f ms", (double)(SDL_GetPerformanceCounter() - t) * 1000 / SDL_GetPerformanceFrequency() / 40);
}

static int script(Uint32 now)
{
    static char text[2000], *at;
    static Uint32 from, looked, before;
    if (now - before > 150) from += now - before - 150; /* a slow computer gets its time: keys don't run ahead of the screens */
    before = now;
    if (!looked || (!at && now - looked > 500)) {
        const char *s = looked ? NULL : getenv("KPUPPY_SCRIPT");
        char file[300], taken[300];
        snprintf(file, sizeof file, "%s/" KPUPPY_ID ".do", platform_tmp ? platform_tmp : "");
        snprintf(taken, sizeof taken, "%s/" KPUPPY_ID ".done", platform_tmp ? platform_tmp : "");
        FILE *f = s || !platform_tmp ? NULL : fopen(file, "r");
        looked = now ? now : 1;
        if (s) snprintf(text, sizeof text, "%s", s);
        if (f) {
            text[fread(text, 1, sizeof text - 1, f)] = 0;
            fclose(f);
            if (rename(file, taken)) *text = 0; /* (or it would run forever) */
        }
        if (s || f) {
            at = text;
            from = s ? 0 : now;
        }
    }
    static Uint32 held;
    static int x, y;
    if (held) {
        int up = now - held >= 700;
        SDL_Event e = { .type = x ? SDL_MOUSEBUTTONUP : up ? SDL_KEYUP : SDL_KEYDOWN };
        if (!x) e.key.keysym.sym = SDLK_RETURN;
        if (!x || up) SDL_PushEvent(&e);
        if (up) held = 0;
        return 1;
    }
    while (at) {
        unsigned when;
        char what[20], arg[200] = "";
        if (sscanf(at, "%u %19[^ ;\n] %199[^;\n]", &when, what, arg) < 2) {
            at = NULL;
            return 1;
        }
        if (now - from < when) return 1;
        if (!strcmp(what, "shot")) { /* once all is at rest, so that two runs' pictures are the same; a spinner never is */
            if (moving && now - from < when + 1500) return 1;
            from = now - when;
        }
        if (!strcmp(what, "said")) { /* a simulator's network can take a minute */
            char line[200] = "";
            for (int i = 0; log_line(i, line, sizeof line) && !strstr(line, arg); i++) line[0] = 0;
            if (!*line) return 1;
            from = now - when;
        }
        at = strchr(at, ';');
        if (at) at++;
        if (!strcmp(what, "quit")) return 0;
        if (!strcmp(what, "shot")) shot(arg);
        else if (!strcmp(what, "measure")) measure();
        else if (!strcmp(what, "said")) continue;
        else if (!strcmp(what, "turn")) {
            int w, h;
            SDL_GetWindowSize(S.win, &w, &h);
            SDL_SetWindowSize(S.win, h, w);
        }
        else if (!strcmp(what, "hold") || !strcmp(what, "click")) {
            x = 0;
            if (sscanf(arg, "%d,%d", &x, &y) == 2) {
                SDL_Event move = { .motion = { .type = SDL_MOUSEMOTION, .x = x, .y = y } }, down = { .button = { .type = SDL_MOUSEBUTTONDOWN, .x = x, .y = y } };
                SDL_PushEvent(&move);
                SDL_PushEvent(&down);
            }
            held = *what == 'h' ? now : now - 700;
            return 1;
        }
        else if (!strcmp(what, "tap") || !strcmp(what, "drag")) {
            int to_x, to_y, n = (to_x = to_y = 0, sscanf(arg, "%d,%d,%d,%d", &x, &y, &to_x, &to_y));
            for (int i = 0; n >= 2 && i <= 10; i++) {
                float part = n == 4 ? i / 10.0f : 0;
                SDL_Event e = { .tfinger = { .type = !i ? SDL_FINGERDOWN : i < 10 ? SDL_FINGERMOTION : SDL_FINGERUP, .x = part_x(x + (to_x - x) * part), .y = part_y((y + (to_y - y) * part)) } };
                SDL_PushEvent(&e);
                if (n == 4) SDL_Delay(10);
            }
        } else if (!strcmp(what, "down") || !strcmp(what, "move") || !strcmp(what, "up")) {
            if (sscanf(arg, "%d,%d", &x, &y) != 2) continue;
            SDL_Event e = { .tfinger = { .type = *what == 'd' ? SDL_FINGERDOWN : *what == 'm' ? SDL_FINGERMOTION : SDL_FINGERUP, .x = part_x((float)x), .y = part_y((float)y) } };
            SDL_PushEvent(&e);
        } else if (!strcmp(what, "press")) { /* a card of the system's own views, and below one of its tabs */
            if (sscanf(arg, "%d,%d", &x, &y) == 2 && x >= 0 && x < rows_n && y >= 0 && y < rows[x].n) scene_press(x, y, rows[x].items[y].id);
        } else if (!strcmp(what, "tab")) {
            scene_to_tab(atoi(arg));
        } else if (!strcmp(what, "does")) {
            Page *p[1];
            if (title_pages(p, 1)) page_do(p[0], atoi(arg));
        } else if (!strcmp(what, "film")) {
            if (A.screen == PLAYER) player_do(atoi(arg));
        } else if (!strcmp(what, "seek")) {
            if (A.screen == PLAYER) player_seek(atoi(arg));
        } else if (!strcmp(what, "type")) {
            SDL_Event e = { .type = SDL_TEXTINPUT };
            snprintf((char *)platform_typed(e.text.text), sizeof e.text.text - 4, "%s", arg);
            SDL_PushEvent(&e);
        } else if (!key(SDL_GetKeyFromName(what), 0)) return 0;
    }
    return 1;
}
