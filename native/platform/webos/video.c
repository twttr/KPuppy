/* See video.h. The order of libAcbAPI's calls and the pauses between them follow what others have measured on webOS 3
 * and 4 (docs/development.md, "Video"): one that comes too soon is lost, and the film has sound and no picture. */
#include "video.h"
#include "ahead.h"
#include "cJSON.h"
#include "log.h"
#include "words.h"

#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* ---- the system bus ---- */

typedef struct LSHandle LSHandle;
typedef struct LSMessage LSMessage;
typedef struct GMainContext GMainContext;
typedef struct {
    int error_code;
    char *message;
    const char *file;
    int line;
    const char *func;
    void *padding;
    unsigned long magic;
} LSError;
typedef int (*Heard)(LSHandle *, LSMessage *, void *);

static struct {
    LSHandle *sh;
    GMainContext *ctx;
    int (*ErrorInit)(LSError *);
    void (*ErrorFree)(LSError *);
    int (*Register)(const char *, LSHandle **, LSError *);
    int (*Attach)(LSHandle *, GMainContext *, LSError *);
    int (*Call)(LSHandle *, const char *, const char *, Heard, void *, unsigned long *, LSError *);
    int (*CallOneReply)(LSHandle *, const char *, const char *, Heard, void *, unsigned long *, LSError *);
    int (*CallCancel)(LSHandle *, unsigned long, LSError *);
    const char *(*Payload)(LSMessage *);
    GMainContext *(*ContextNew)(void);
    int (*Iteration)(GMainContext *, int);
} B;

/* ---- the video plane before webOS 5 ---- */

typedef void (*Answered)(long, long, long, long, long, const char *);
static struct {
    long id;
    long (*create)(void);
    unsigned char (*initialize)(long, int, const char *, Answered);
    unsigned char (*setSinkType)(long, int);
    unsigned char (*setMediaId)(long, const char *);
    int (*setState)(long, int, int, long *);
    int (*setDisplayWindow)(long, long, long, long, long, int, long *);
    int (*setMediaVideoData)(long, const char *, long *); /* (LG's header leaves out the last) */
    int (*finalize)(long);
    void (*destroy)(long);
    int (*connectDass)(long, int, long *);                /* not on webOS 2 */
    int (*setMediaAudioData)(long, const char *, long *); /* not before webOS 3.9 */
} A;
enum { FOREGROUND = 1, UNLOADED = 0, LOADED, PLAYING, PAUSED };

/* ---- from webOS 5 on: a window of the TV's own for the film, under the app's. The media server puts the picture there by
 * itself. SDL's calls are the main thread's, so it's made at the start and goes with the app. ---- */

static struct {
    char id[100]; /* empty: this TV has the plane instead */
    void (*destroy)(const char *);
} X;

static void own_window(void)
{
    const char *(*create)(int) = NULL;
    SDL_bool (*set)(const char *, SDL_Rect *, SDL_Rect *) = NULL;
    *(void **)&create = dlsym(RTLD_DEFAULT, "SDL_webOSCreateExportedWindow");
    *(void **)&set = dlsym(RTLD_DEFAULT, "SDL_webOSSetExportedWindow");
    *(void **)&X.destroy = dlsym(RTLD_DEFAULT, "SDL_webOSDestroyExportedWindow");
    if (!create || !set || !X.destroy) return;
    const char *id = create(0 /* video */);
    SDL_Rect from = { 0, 0, 1920, 1080 }, to = from;
    if (!id || !*id || strlen(id) >= sizeof X.id) {
        say("window: the TV gives none for the film");
        return;
    }
    strcpy(X.id, id);
    say("window: one for the film, placed %d", set(id, &from, &to));
}

/* ---- what goes on ---- */

typedef enum { DO_PLAY, DO_PAUSE, DO_RESUME, DO_SEEK, DO_VOICE, DO_STOP, DO_QUIT } Kind;
typedef struct Order {
    Kind kind;
    char *url;
    int ms, voice;
    struct Order *next;
} Order;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; /* orders and info */
static Order *orders;
static VideoInfo info;
static pthread_t thread;
static int started;
static volatile int registered_again; /* the TV says an earlier run still holds the plane */

/* the thread's own */
static struct {
    intptr_t number;      /* of the stream: an answer about an earlier one is dropped */
    char *url, media[128];
    char app[128];
    unsigned long subscription;
    int typed, tries, heard, from, land, voice, want_paused, step, retried, on_plane, silence_from, unsung;
    int plane_state;
    Uint32 due, asked, loaded, sought;
    cJSON *picture;
    long task;
} V;

/* Where a seek ends is told in the log (on_event). */
static void seek_to(int ms);

static void set_state(VideoState s)
{
    pthread_mutex_lock(&lock);
    info.state = s;
    pthread_mutex_unlock(&lock);
}

static void fail(const char *why)
{
    say("video: %s", why);
    pthread_mutex_lock(&lock);
    info.state = VIDEO_FAILED;
    snprintf(info.error, sizeof info.error, "%s", why);
    pthread_mutex_unlock(&lock);
}

static int open_bus(void)
{
    if (B.sh) return 1;
    void *ls = dlopen("libluna-service2.so.3", RTLD_NOW | RTLD_GLOBAL), *gl = dlopen("libglib-2.0.so.0", RTLD_NOW | RTLD_GLOBAL);
    if (!ls || !gl) return 0;
#define NEED(lib, field, name) if (!(*(void **)&B.field = dlsym(lib, name))) { say("video: no %s", name); return 0; }
    NEED(ls, ErrorInit, "LSErrorInit")
    NEED(ls, ErrorFree, "LSErrorFree")
    NEED(ls, Register, "LSRegister")
    NEED(ls, Attach, "LSGmainContextAttach")
    NEED(ls, Call, "LSCall")
    NEED(ls, CallOneReply, "LSCallOneReply")
    NEED(ls, CallCancel, "LSCallCancel")
    NEED(ls, Payload, "LSMessageGetPayload")
    NEED(gl, ContextNew, "g_main_context_new")
    NEED(gl, Iteration, "g_main_context_iteration")
#undef NEED
    /* clients of this name may use the media server, an unnamed one may not */
    char name[80];
    snprintf(name, sizeof name, "com.webos.media.client.kpuppy-%d", (int)getpid());
    const char *names[] = { name, NULL };
    for (int i = 0; i < 2; i++) {
        LSError e;
        B.ErrorInit(&e);
        if (B.Register(names[i], &B.sh, &e)) {
            B.ctx = B.ContextNew();
            if (B.Attach(B.sh, B.ctx, &e)) {
                say("video: on the bus%s", i ? ", unnamed" : "");
                return 1;
            }
        }
        say("video: the bus refuses %s: %s", names[i] ? "the client's name" : "an unnamed client", e.message ? e.message : "?");
        B.ErrorFree(&e);
        B.sh = NULL;
    }
    return 0;
}

static unsigned long call(const char *method, const char *payload, int subscribe, Heard heard)
{
    char uri[80];
    unsigned long token = 0;
    LSError e;
    B.ErrorInit(&e);
    snprintf(uri, sizeof uri, "luna://com.webos.media/%s", method);
    if (!(subscribe ? B.Call : B.CallOneReply)(B.sh, uri, payload, heard, (void *)V.number, &token, &e)) {
        say("video: %s was not sent: %s", method, e.message ? e.message : "?");
        B.ErrorFree(&e);
    }
    return token;
}

static int is_no(const cJSON *o)
{
    return cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(o, "returnValue"));
}

static int on_done(LSHandle *sh, LSMessage *m, void *of)
{
    (void)sh;
    (void)of;
    cJSON *o = cJSON_Parse(B.Payload(m));
    if (is_no(o)) say("video: the media server refuses a command: %.150s", B.Payload(m));
    cJSON_Delete(o);
    return 1;
}

static void command(const char *method, const char *more)
{
    char payload[240];
    if (!V.media[0]) return;
    snprintf(payload, sizeof payload, "{\"mediaId\":\"%s\"%s}", V.media, more);
    call(method, payload, 0, on_done);
}

static void seek_to(int ms)
{
    char more[40];
    snprintf(more, sizeof more, ",\"position\":%d", ms);
    V.land = ms;
    V.sought = SDL_GetTicks();
    command("seek", more);
}

/* ---- the plane ---- */

/* On a thread of the library's own. */
static void on_plane_answer(long id, long task, long event, long app, long play, const char *reply)
{
    (void)id;
    (void)task;
    if (!reply) reply = "";
    if (strstr(reply, "already registered")) registered_again = 1;
    if (strstr(reply, "\"returnValue\":false") || strstr(reply, "rror")) say("plane: event %ld, app %ld, play %ld: %.150s", event, app, play, reply);
}

static int plane_library(void)
{
    static int found = -1;
    if (found >= 0) return found;
    found = 0;
    void *lib = dlopen("libAcbAPI.so.1", RTLD_NOW);
    if (!lib) return 0;
#define SYM(field) *(void **)&A.field = dlsym(lib, "AcbAPI_" #field)
    SYM(create); SYM(initialize); SYM(setSinkType); SYM(setMediaId); SYM(setState); SYM(setDisplayWindow);
    SYM(setMediaVideoData); SYM(finalize); SYM(destroy); SYM(connectDass); SYM(setMediaAudioData);
#undef SYM
    found = A.create && A.initialize && A.setSinkType && A.setMediaId && A.setState && A.setDisplayWindow &&
            A.setMediaVideoData && A.finalize && A.destroy;
    return found;
}

static void plane_close(void)
{
    if (!A.id) return;
    long id = A.id;
    if (V.plane_state != UNLOADED) A.setState(id, FOREGROUND, UNLOADED, &V.task);
    V.plane_state = UNLOADED;
    A.id = 0;
    A.finalize(id);
    A.destroy(id);
}

static int plane_open(void)
{
    plane_close();
    registered_again = 0;
    A.id = A.create();
    if (!A.id) return 0;
    if (!A.initialize(A.id, 0, V.app, on_plane_answer)) {
        A.destroy(A.id);
        A.id = 0;
        return 0;
    }
    return A.setSinkType(A.id, 0) != 0;
}

static void on_crash(int sig)
{
    long id = A.id;
    A.id = 0;
    signal(sig, SIG_DFL);
    if (id && A.finalize) {
        signal(SIGALRM, SIG_DFL);
        alarm(2); /* the library may wait for a lock the crash left closed */
        A.finalize(id);
    }
    raise(sig);
}

/* A field anywhere in o. */
static const cJSON *deep(const cJSON *o, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key), *c;
    if (v) return v;
    cJSON_ArrayForEach(c, o)
        if ((cJSON_IsObject(c) || cJSON_IsArray(c)) && (v = deep(c, key))) return v;
    return NULL;
}

static double deep_num(const cJSON *o, const char *key, double other)
{
    const cJSON *v = deep(o, key);
    double d = cJSON_IsNumber(v) ? v->valuedouble : cJSON_IsString(v) ? atof(v->valuestring) : 0;
    return d > 0 ? d : other;
}

/* What the plane is told of the picture. With HDR go the light and colours the stream names. */
static int describe_as(const char *hdr)
{
    char text[2000];
    int light = strcmp(hdr, "none") != 0;
#define SEI(key) (light ? deep_num(V.picture, key, 0) : 0)
#define VUI(key) (light ? deep_num(V.picture, key, 2) : 2)
    const cJSON *scan = deep(V.picture, "scanType");
    int laced = cJSON_IsString(scan) && (strstr(scan->valuestring, "nterlaced") || strstr(scan->valuestring, "INTERLACED"));
    double w = deep_num(V.picture, "width", 1920), h = deep_num(V.picture, "height", 1080), fps = deep_num(V.picture, "frameRate", 25);
    snprintf(text, sizeof text,
             "{\"content\":\"movie\",\"context\":\"%s\",\"video\":{\"adaptive\":false,\"bitRate\":%.0f,"
             "\"data3D\":{\"currentPattern\":\"2d\",\"originalPattern\":\"2d\",\"typeLR\":\"LR\"},"
             "\"frameRate\":%.3f,\"hdrType\":\"%s\",\"height\":%.0f,\"width\":%.0f,\"hfr\":false,\"path\":\"network\","
             "\"pixelAspectRatio\":{\"height\":1,\"width\":1},\"rotation\":\"0\",\"scanType\":\"%s\",\"specificRendering\":\"none\","
             "\"mediaSei\":{\"displayPrimariesX0\":%.0f,\"displayPrimariesX1\":%.0f,\"displayPrimariesX2\":%.0f,\"displayPrimariesY0\":%.0f,"
             "\"displayPrimariesY1\":%.0f,\"displayPrimariesY2\":%.0f,\"maxContentLightLevel\":%.0f,\"maxDisplayMasteringLuminance\":%.0f,"
             "\"maxPicAverageLightLevel\":%.0f,\"minDisplayMasteringLuminance\":%.0f,\"whitePointX\":%.0f,\"whitePointY\":%.0f},"
             "\"mediaVui\":{\"colorPrimaries\":%.0f,\"matrixCoeffs\":%.0f,\"transferCharacteristics\":%.0f,\"videoFullRangeFlag\":false}}}",
             V.media, deep_num(V.picture, "bitRate", 0), fps, hdr, h, w, laced ? "VIDEO_INTERLACED" : "VIDEO_PROGRESSIVE",
             SEI("displayPrimariesX0"), SEI("displayPrimariesX1"), SEI("displayPrimariesX2"), SEI("displayPrimariesY0"), SEI("displayPrimariesY1"), SEI("displayPrimariesY2"),
             SEI("maxContentLightLevel"), SEI("maxDisplayMasteringLuminance"), SEI("maxPicAverageLightLevel"), SEI("minDisplayMasteringLuminance"),
             SEI("whitePointX"), SEI("whitePointY"), VUI("colorPrimaries"), VUI("matrixCoeffs"), VUI("transferCharacteristics"));
#undef SEI
#undef VUI
    int picture = A.setMediaVideoData(A.id, text, &V.task), sound = -1;
    if (A.setMediaAudioData) {
        snprintf(text, sizeof text, "{\"context\":\"%s\",\"audio\":{\"immersive\":\"none\"}}", V.media);
        sound = A.setMediaAudioData(A.id, text, &V.task);
    }
    say("plane: picture %.0fx%.0f %.2f fps, HDR %s -> %d, sound -> %d%s", w, h, fps, hdr, picture, sound, V.picture ? "" : " (the server told nothing)");
    return picture;
}

static void describe(void)
{
    const cJSON *v = deep(V.picture, "hdrType");
    const char *said = cJSON_IsString(v) ? v->valuestring : "none", *hdr = "none";
    if (!strcasecmp(said, "hdr10")) hdr = "HDR10";
    else if (!strcasecmp(said, "hlg")) hdr = "HLG";
    else if (!strcasecmp(said, "DolbyVision")) hdr = "DolbyVision"; /* without it some of these films are green and purple */
    else if (*said && strcasecmp(said, "none") && strcasecmp(said, "sdr")) say("video: HDR of the kind %.40s is shown without it", said);
    if (!describe_as(hdr) && strcmp(hdr, "none")) describe_as("none");
}

static void plane_state(int state)
{
    if (V.plane_state == state) return;
    V.plane_state = state;
    int r = A.setState(A.id, FOREGROUND, state, &V.task);
    say("plane: state %d -> %d", state, r);
}

static int plane_window(void) { return A.setDisplayWindow(A.id, 0, 0, 1920, 1080, 1, &V.task); }

/* The plane's steps, one when it's due; the pause counts from a call's return. */
static void plane_step(void)
{
    enum { NAME = 1, LOAD, CONNECT, DESCRIBE, SHOW };
    if (registered_again && !V.retried && A.id) {
        V.retried = 1;
        say("plane: an earlier run still holds it, once more");
        if (!plane_open()) {
            fail(T("Телевизор не отдаёт видеослой"));
            return;
        }
        if (V.step) V.step = NAME, V.on_plane = 0, V.due = SDL_GetTicks() + 200;
    }
    if (!V.step || (Sint32)(SDL_GetTicks() - V.due) < 0) return;
    int pause = 200;
    switch (V.step) {
    case NAME:
        say("plane: stream -> %d", A.setMediaId(A.id, V.media));
        break;
    case LOAD:
        plane_state(LOADED);
        break;
    case CONNECT:
        if (A.connectDass) say("plane: connect -> %d", A.connectDass(A.id, 0, &V.task));
        break;
    case DESCRIBE:
        if (!V.picture && SDL_GetTicks() - V.loaded < 1500) { /* the server tells of it a little later */
            V.due = SDL_GetTicks() + 50;
            return;
        }
        describe();
        pause = 300;
        break;
    case SHOW:
        say("plane: window -> %d", plane_window());
        plane_state(V.want_paused ? PAUSED : PLAYING);
        V.step = 0;
        V.on_plane = 1;
        pthread_mutex_lock(&lock);
        info.shown = 1;
        pthread_mutex_unlock(&lock);
        return;
    }
    V.step++;
    V.due = SDL_GetTicks() + (Uint32)pause;
}

/* ---- the stream ---- */

static void ask(void);

/* Not everyone's webOS 4 takes the kind of transport named, nor left out: the other way, once. On 4.5 a TV channel needs it
 * named: with it left out the server fills the buffer and never says that it's loaded. */
static void refused(const char *why)
{
    say("video: %s (transport %s)", why, V.typed ? "named" : "left out");
    if (V.tries < 2) {
        command("unload", "");
        V.media[0] = 0;
        V.typed = !V.typed;
        V.step = 0;
        if (!plane_open()) fail(T("Телевизор не отдаёт видеослой"));
        else ask();
    } else {
        fail(why);
    }
}

static void take_voice(int k)
{
    char more[60];
    snprintf(more, sizeof more, ",\"type\":\"audio\",\"index\":%d", k);
    command("selectTrack", more);
}

#define NO_SOUND "Audio Codec Not Supported"

static int on_event(LSHandle *sh, LSMessage *m, void *of)
{
    (void)sh;
    if ((intptr_t)of != V.number) return 1;
    cJSON *o = cJSON_Parse(B.Payload(m)), *v;
    char why[180] = "";
    cJSON_ArrayForEach(v, o) {
        const char *k = v->string;
        if (!strcmp(k, "currentTime")) {
            int ms = (int)deep_num(v, "currentTime", 0);
            if (ms > 0) V.heard = 1;
            if (V.land && ms > 0 && info.state == VIDEO_PLAYING && V.on_plane && SDL_GetTicks() - V.sought > 700) {
                say("video: at %.1f s %.1f s after a seek to %.1f", ms / 1000.0, (SDL_GetTicks() - V.sought) / 1000.0, V.land / 1000.0);
                V.land = 0; /* (up to 10 s early: at the beginning of a piece of the stream, and asking again changes nothing) */
            }
            pthread_mutex_lock(&lock);
            info.position = ms;
            info.at = SDL_GetTicks();
            pthread_mutex_unlock(&lock);
            continue;
        }
        if (!strcmp(k, "bufferRange")) continue;
        if (!strcmp(k, "loadCompleted")) {
            V.heard = 1;
            V.loaded = SDL_GetTicks();
            if (X.id[0]) { /* it's in its window already */
                V.on_plane = 1;
                pthread_mutex_lock(&lock);
                info.shown = 1;
                pthread_mutex_unlock(&lock);
            } else {
                V.step = 1;
                V.due = V.loaded;
            }
            if (V.from > 0) {
                seek_to(V.from);
                V.from = 0;
            }
            if (V.voice >= 0) take_voice(V.voice);
        } else if (!strcmp(k, "videoInfo")) {
            V.heard = 1;
            cJSON_Delete(V.picture);
            V.picture = cJSON_Duplicate(v, 1);
            if (V.on_plane && !X.id[0]) describe();
        } else if (!strcmp(k, "sourceInfo")) {
            V.heard = 1;
            pthread_mutex_lock(&lock);
            info.duration = (int)deep_num(v, "duration", 0);
            info.voices = 0;
            const cJSON *t;
            cJSON_ArrayForEach(t, deep(v, "audioTrackInfo")) {
                if (info.voices == sizeof info.voice / sizeof *info.voice) break;
                const cJSON *lang = cJSON_GetObjectItemCaseSensitive(t, "language");
                snprintf(info.voice[info.voices].lang, sizeof info.voice->lang, "%s", cJSON_IsString(lang) && lang->valuestring[0] != '(' ? lang->valuestring : "");
                info.voice[info.voices++].channels = (int)deep_num(t, "channels", 0);
            }
            if (V.unsung && !info.voices) snprintf(why, sizeof why, "%s", NO_SOUND);
            pthread_mutex_unlock(&lock);
        } else if (!strcmp(k, "playing") || !strcmp(k, "paused")) {
            int playing = k[1] == 'l';
            V.heard = 1;
            set_state(playing ? VIDEO_PLAYING : VIDEO_PAUSED);
            if (V.on_plane && !X.id[0]) {
                plane_state(playing ? PLAYING : PAUSED);
                if (playing) plane_window(); /* the first word on it may have come too early */
            }
        } else if (!strcmp(k, "bufferingStart") || !strcmp(k, "bufferingEnd")) {
            pthread_mutex_lock(&lock);
            info.buffering = k[9] == 'S';
            pthread_mutex_unlock(&lock);
        } else if (!strcmp(k, "endOfStream")) {
            set_state(VIDEO_ENDED);
        } else if (!strcmp(k, "error") || (!strcmp(k, "errorCode") && v->valuedouble)) {
            const cJSON *t = deep(o, "errorText"), *c = deep(o, "errorCode");
            snprintf(why, sizeof why, "%.0f %.120s", cJSON_IsNumber(c) ? c->valuedouble : 0, cJSON_IsString(t) ? t->valuestring : T("ошибка плеера"));
            if (strstr(why, NO_SOUND)) why[0] = 0, V.unsung = 1; /* it's of one of the tracks: the file plays with the others, which are named next */
        } else {
            continue;
        }
        say("video: %s, %.1f s", k, (SDL_GetTicks() - V.asked) / 1000.0);
    }
    cJSON_Delete(o);
    if (why[0]) {
        if (V.on_plane) fail(why);
        else {
            if (strstr(why, "Not Found")) V.tries = 2; /* the address is bad, whatever the transport */
            refused(why);
        }
    }
    return 1;
}

static int on_load(LSHandle *sh, LSMessage *m, void *of)
{
    (void)sh;
    cJSON *o = cJSON_Parse(B.Payload(m));
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(o, "mediaId");
    const char *media = cJSON_IsString(id) && !is_no(o) ? id->valuestring : "";
    if ((intptr_t)of != V.number) { /* stopped before it was answered */
        if (*media) {
            char payload[200];
            snprintf(payload, sizeof payload, "{\"mediaId\":\"%s\"}", media);
            call("unload", payload, 0, on_done);
        }
    } else if (!*media || strlen(media) >= sizeof V.media || strpbrk(media, "\"\\")) {
        const cJSON *t = deep(o, "errorText");
        char why[160];
        snprintf(why, sizeof why, T("Медиасервер отказал: %.100s"), cJSON_IsString(t) ? t->valuestring : T("без причины"));
        refused(why);
    } else {
        char payload[200];
        strcpy(V.media, media);
        snprintf(payload, sizeof payload, "{\"connectionId\":\"%s\"}", media);
        call("notifyForeground", payload, 0, on_done);
        snprintf(payload, sizeof payload, "{\"mediaId\":\"%s\"}", media);
        V.subscription = call("subscribe", payload, 1, on_event);
        if (!V.want_paused) command("play", "");
    }
    cJSON_Delete(o);
    return 1;
}

static void unsubscribe(void)
{
    if (!V.subscription) return;
    LSError e;
    B.ErrorInit(&e);
    if (!B.CallCancel(B.sh, V.subscription, &e)) B.ErrorFree(&e);
    V.subscription = 0;
}

static void ask(void)
{
    unsubscribe();
    V.number++;
    V.tries++;
    V.heard = V.loaded = V.unsung = 0;
    V.asked = SDL_GetTicks();
    cJSON *o = cJSON_CreateObject(), *p = cJSON_AddObjectToObject(o, "payload"), *option = cJSON_AddObjectToObject(p, "option");
    cJSON_AddStringToObject(o, "uri", V.url);
    cJSON_AddStringToObject(o, "type", "media");
    cJSON_AddBoolToObject(option, "useSeekableRanges", 1);
    cJSON_AddStringToObject(option, "appId", V.app);
    cJSON_AddStringToObject(option, "windowId", X.id[0] ? X.id : "window_id_dummy"); /* with none, the stream is named and never fetched */
    cJSON *head = cJSON_AddObjectToObject(cJSON_AddObjectToObject(option, "transmission"), "httpHeader");
    cJSON_AddStringToObject(head, "referer", "");
    cJSON_AddStringToObject(head, "cookies", "");
    cJSON_AddStringToObject(head, "userAgent", "Mozilla/5.0 (Web0S; Linux/SmartTV) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/53.0.2785.34 Safari/537.36 WebAppManager");
    cJSON_AddBoolToObject(cJSON_AddObjectToObject(option, "bufferControl"), "userBufferCtrl", 0);
    if (V.typed) cJSON_AddStringToObject(p, "mediaTransportType", strstr(V.url, ".m3u8") ? "HLS" : "URI");
    char *text = cJSON_PrintUnformatted(o);
    say("video: asked for %s, transport %s", strstr(V.url, ".m3u8") ? "HLS" : "a file", V.typed ? "named" : "left out");
    call("load", text, 0, on_load);
    free(text);
    cJSON_Delete(o);
}

static void stop(void)
{
    if (B.sh) {
        unsubscribe();
        command("unload", "");
    }
    V.number++;
    V.media[0] = 0;
    V.step = V.on_plane = 0;
    free(V.url);
    V.url = NULL;
    cJSON_Delete(V.picture);
    V.picture = NULL;
    plane_close();
}

static void start(Order *o)
{
    stop();
    V.url = o->url;
    o->url = NULL;
    V.from = o->ms;
    V.voice = o->voice;
    V.land = 0;
    V.tries = V.want_paused = V.retried = 0;
    V.typed = 1;
    if (X.id[0]) V.tries = 1; /* there's no other way to ask from webOS 5 on */
    pthread_mutex_lock(&lock);
    memset(&info, 0, sizeof info);
    info.state = VIDEO_LOADING;
    pthread_mutex_unlock(&lock);
    const char *app = getenv("APPID");
    snprintf(V.app, sizeof V.app, "%s", app && *app ? app : KPUPPY_ID);
    if (!open_bus()) fail(T("Нет связи с медиасервером телевизора"));
    else if (X.id[0]) ask();
    else if (!plane_library()) fail(T("Этот телевизор не даёт приложению показать видео"));
    else if (!plane_open()) fail(T("Телевизор не отдаёт видеослой"));
    else ask();
}

static int carry_out(Order *o)
{
    switch (o->kind) {
    case DO_PLAY: start(o); break;
    case DO_PAUSE: V.want_paused = 1; command("pause", ""); break;
    case DO_RESUME: V.want_paused = 0; command("play", ""); break;
    case DO_VOICE: take_voice(o->voice); break;
    case DO_SEEK:
        seek_to(o->ms);
        break;
    case DO_STOP:
    case DO_QUIT:
        stop();
        set_state(VIDEO_OFF);
        break;
    }
    return o->kind != DO_QUIT;
}

static void *run(void *arg)
{
    (void)arg;
    for (int on = 1; on;) {
        pthread_mutex_lock(&lock);
        Order *o = orders;
        if (o) orders = o->next;
        VideoState state = info.state;
        pthread_mutex_unlock(&lock);
        if (o) {
            on = carry_out(o);
            free(o->url);
            free(o);
            continue;
        }
        if (B.ctx) while (B.Iteration(B.ctx, 0)) { }
        if (state != VIDEO_OFF && state != VIDEO_FAILED) {
            plane_step();
            if (V.url && !V.loaded && SDL_GetTicks() - V.asked > (V.heard ? (V.tries < 2 ? 20000u : 40000u) : strstr(V.url, ".m3u8") ? 10000u : 25000u)) {
                if (!strstr(V.url, ".m3u8")) V.tries = 2; /* a file's head may be large, and take it 18 s; the other transport wouldn't be faster */
                refused(T("Медиасервер молчит"));
            }
        }
        usleep(state == VIDEO_OFF ? 50000 : 10000);
    }
    /* the last commands still have to leave */
    for (int i = 0; B.ctx && i < 20; i++) {
        while (B.Iteration(B.ctx, 0)) { }
        usleep(10000);
    }
    return NULL;
}

static void order(Kind kind, const char *url, int ms, int voice)
{
    if (!started) return;
    Order *o = calloc(1, sizeof *o), **p;
    o->kind = kind;
    o->url = url ? strdup(url) : NULL;
    o->ms = ms;
    o->voice = voice;
    pthread_mutex_lock(&lock);
    for (p = &orders; *p; p = &(*p)->next) { }
    *p = o;
    pthread_mutex_unlock(&lock);
}

void video_start(void)
{
    own_window();
    static const int crashes[] = { SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL };
    for (unsigned i = 0; i < sizeof crashes / sizeof *crashes; i++) signal(crashes[i], on_crash);
    started = pthread_create(&thread, NULL, run, NULL) == 0;
}

void video_play(const char *url, int from_ms, int voice)
{
    pthread_mutex_lock(&lock); /* at once, so the screen doesn't see the last film's end */
    memset(&info, 0, sizeof info);
    info.state = VIDEO_LOADING;
    pthread_mutex_unlock(&lock);
    order(DO_PLAY, url, from_ms, voice);
}
void video_pause(int paused) { order(paused ? DO_PAUSE : DO_RESUME, NULL, 0, -1); }
void video_seek(int ms) { order(DO_SEEK, NULL, ms < 0 ? 0 : ms, -1); }
void video_voice(int k) { order(DO_VOICE, NULL, 0, k); }
void video_stop(void)
{
    order(DO_STOP, NULL, 0, -1);
    ahead_stop();
}

void video_quit(void)
{
    if (!started) return;
    order(DO_QUIT, NULL, 0, -1);
    pthread_join(thread, NULL);
    started = 0;
    if (X.id[0]) X.destroy(X.id);
}

VideoInfo video_info(void)
{
    pthread_mutex_lock(&lock);
    VideoInfo i = info;
    pthread_mutex_unlock(&lock);
    return i;
}

const int video_alone = 1;
int video_floats(void) { return 0; }
int video_small(int on) { (void)on; return 0; }
int video_casts(void) { return CASTS_NOT; }
void video_cast(void) { }

void video_see_through(SDL_Window *win)
{
    /* SDL_SysWMinfo, with room: LG's SDL writes more than its header says */
    struct {
        SDL_version version;
        int system;
        void *display, *surface, *room[64];
    } wm = { 0 };
    unsigned char (*get)(SDL_Window *, void *) = NULL;
    void (*marshal)(void *, unsigned, ...) = NULL;
    void *lib = dlopen("libwayland-client.so.0", RTLD_NOW);
    *(void **)&get = dlsym(RTLD_DEFAULT, "SDL_GetWindowWMInfo");
    if (lib) *(void **)&marshal = dlsym(lib, "wl_proxy_marshal");
    SDL_GetVersion(&wm.version);
    if (!get || !marshal || !get(win, &wm) || wm.system != 6 /* Wayland */ || !wm.surface) {
        say("window: not Wayland's, left as it is");
        return;
    }
    marshal(wm.surface, 4 /* wl_surface.set_opaque_region */, NULL);
    say("window: see-through");
}
