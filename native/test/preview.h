/* KPUPPY_SCRIPT="1500 Right;2500 shot home.ppm;3000 quit": what happens when (ms after the start). */
static int preview(Uint32 now)
{
    static char *at;
    static int read_it;
    if (!read_it) {
        const char *s = getenv("KPUPPY_SCRIPT");
        read_it = 1;
        at = s ? strdup(s) : NULL;
    }
    while (at && *at) {
        unsigned when;
        char what[20], arg[200] = "";
        if (sscanf(at, "%u %19[^ ;] %199[^;]", &when, what, arg) < 2 || now < when) return 1;
        at = strchr(at, ';');
        at = at ? at + 1 : NULL;
        if (!strcmp(what, "quit")) return 0;
        if (strcmp(what, "shot")) {
            if (!key(SDL_GetKeyFromName(what), 0)) return 0;
            continue;
        }
        VideoInfo v = video_info();
        int w, h;
        unsigned char *px = malloc(W * H * 4 * 4);
        render(1 / 60.0f, &v);
        r_read_pixels(px, &w, &h);
        FILE *f = fopen(arg, "wb");
        fprintf(f, "P6 %d %d 255\n", w, h);
        for (int i = 0; i < w * h; i++) fwrite(px + i * 4, 1, 3, f);
        fclose(f);
        free(px);
    }
    return 1;
}
