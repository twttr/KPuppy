/* Pictures by libwebp and libjpeg-turbo, which are found while the app runs: for the systems that have them. See platform.h. */
#include <SDL.h>
#include <dlfcn.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "log.h"
#include "platform.h"

/* libwebp's WebPDecoderConfig, the same in all versions of libwebp.so.7: the TV has the library, not its header. */
typedef struct {
    int input[10]; /* width, height... */
    struct {
        int colorspace, width, height, external;
        union { struct { unsigned char *px; int stride; size_t size; } rgba; struct { void *px[4]; int stride[4]; size_t size[4]; } yuva; } as;
        unsigned pad[4];
        void *own;
    } out;
    struct { int bypass_filtering, no_fancy_upsampling, use_cropping, crop[4], use_scaling, width, height, use_threads, room[8]; } how;
    size_t more[16]; /* room to spare */
} WebpSettings;

/* WebP, by the TV's own library (webOS 4.5 has it): more than half of KinoPub's wide pictures are in it, 3840 x 2160 most of them. It averages
   them down to the size wanted while it reads, on two cores, so the 33 MB of the whole are never written. */
static unsigned char *webp(const unsigned char *file, size_t len, int *w, int *h, int fit_w, int fit_h)
{
    typedef int (*Info)(const unsigned char *, size_t, int *, int *);
    typedef int (*Init)(WebpSettings *, int);
    typedef int (*Decode)(const unsigned char *, size_t, WebpSettings *);
    void *lib = dlopen("libwebp.so.7", RTLD_NOW);
    Info info = NULL;
    Init init = NULL;
    Decode decode_it = NULL;
    if (lib) {
        *(void **)&info = dlsym(lib, "WebPGetInfo");
        *(void **)&init = dlsym(lib, "WebPInitDecoderConfigInternal");
        *(void **)&decode_it = dlsym(lib, "WebPDecode");
    }
    WebpSettings set;
    if (!info || !init || !decode_it || !info(file, len, w, h) || (long long)*w * *h > MOST_PIXELS || !init(&set, 0x0200)) return NULL;
    float s = fmaxf((float)fit_w / *w, (float)fit_h / *h);
    if (s < 1) {
        *w = (int)ceilf(*w * s);
        *h = (int)ceilf(*h * s);
        set.how.use_scaling = 1;
        set.how.width = *w;
        set.how.height = *h;
    }
    set.how.use_threads = 1;
    set.out.colorspace = 1; /* RGBA */
    set.out.external = 1;
    set.out.as.rgba.stride = *w * 4;
    set.out.as.rgba.size = (size_t)*w * *h * 4;
    unsigned char *rgba = set.out.as.rgba.px = malloc(set.out.as.rgba.size);
    if (rgba && decode_it(file, len, &set)) { /* 0: well */
        free(rgba);
        rgba = NULL;
    }
    return rgba;
}

/* JPEG, by the libjpeg-turbo that comes with the app: several times faster than stb_image, and it reads a picture at 1/2, 1/4 or 1/8 size
   at once. KinoPub has wide ones of 3840 x 2160 and 5 MB. NULL: stb_image does it. */
static unsigned char *jpeg(const unsigned char *file, size_t len, int *w, int *h, int fit_w, int fit_h)
{
    typedef void *(*Init)(void);
    typedef int (*Header)(void *, unsigned char *, unsigned long, int *, int *, int *);
    typedef int (*Read)(void *, unsigned char *, unsigned long, unsigned char *, int, int, int, int, int);
    typedef int (*Destroy)(void *);
    void *lib = dlopen("libturbojpeg.so.0", RTLD_NOW);
    Init init = NULL;
    Header header = NULL;
    Read read_it = NULL;
    Destroy destroy = NULL;
    if (lib) {
        *(void **)&init = dlsym(lib, "tjInitDecompress");
        *(void **)&header = dlsym(lib, "tjDecompressHeader2");
        *(void **)&read_it = dlsym(lib, "tjDecompress2");
        *(void **)&destroy = dlsym(lib, "tjDestroy");
    }
    void *tj = init && header && read_it && destroy ? init() : NULL;
    static SDL_atomic_t told;
    if (!SDL_AtomicSet(&told, 1)) say("pictures: JPEG by %s", tj ? "libjpeg-turbo" : "stb_image");
    if (!tj) return NULL;
    int fw, fh, sub, d = 8;
    unsigned char *in = (unsigned char *)file, *rgba = NULL;
    if (!header(tj, in, len, &fw, &fh, &sub) && fw > 0 && fh > 0 && (long long)fw * fh <= MOST_PIXELS) {
        while (d > 1 && ((fw + d - 1) / d < fit_w || (fh + d - 1) / d < fit_h)) d /= 2;
        *w = (fw + d - 1) / d;
        *h = (fh + d - 1) / d;
        rgba = malloc((size_t)*w * *h * 4);
        if (rgba && read_it(tj, in, len, rgba, *w, *w * 4, *h, 7 /* RGBA */, 0)) {
            free(rgba);
            rgba = NULL;
        }
    }
    destroy(tj);
    return rgba;
}

unsigned char *platform_picture(const unsigned char *file, size_t len, int *w, int *h, int fit_w, int fit_h)
{
    return file[0] == 0xff ? jpeg(file, len, w, h, fit_w, fit_h) : webp(file, len, w, h, fit_w, fit_h);
}

char *platform_jpeg(const unsigned char *rgba, int w, int h, size_t *len)
{
    typedef void *(*Init)(void);
    typedef int (*Write)(void *, const unsigned char *, int, int, int, int, unsigned char **, unsigned long *, int, int, int);
    typedef int (*Destroy)(void *);
    typedef void (*Free)(unsigned char *);
    void *lib = dlopen("libturbojpeg.so.0", RTLD_NOW);
    Init init = NULL;
    Write write_it = NULL;
    Destroy destroy = NULL;
    Free let_go = NULL;
    if (lib) {
        *(void **)&init = dlsym(lib, "tjInitCompress");
        *(void **)&write_it = dlsym(lib, "tjCompress2");
        *(void **)&destroy = dlsym(lib, "tjDestroy");
        *(void **)&let_go = dlsym(lib, "tjFree");
    }
    void *tj = init && write_it && destroy && let_go ? init() : NULL;
    if (!tj) return NULL;
    unsigned char *out = NULL;
    char *body = NULL;
    unsigned long n = 0;
    if (!write_it(tj, rgba, w, w * 4, h, 7 /* RGBA */, &out, &n, 0 /* 4:4:4 */, 95, 0) && n && (body = malloc(n + 1))) {
        memcpy(body, out, n);
        body[n] = 0;
        *len = n;
    }
    if (out) let_go(out);
    destroy(tj);
    return body;
}
