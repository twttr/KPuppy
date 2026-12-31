/* See video.h: Android's own player, in Film.java. The film's surface lies under SDL's, which is clear where nothing is drawn. */
#include <SDL.h>
#include <jni.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "log.h"
#include "video.h"

static jclass film;
static jmethodID m_play, m_pause, m_seek, m_voice, m_stop, m_casts, m_cast;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static VideoInfo info;
static int number; /* of the film: what's told of an earlier one is late */

const int video_alone = 0;
void video_see_through(SDL_Window *win) { (void)win; } /* KPuppyActivity does it */

void video_start(void)
{
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    jclass c = (*env)->FindClass(env, "com/kpuppy/app/Film");
    film = (*env)->NewGlobalRef(env, c);
    (*env)->DeleteLocalRef(env, c);
    m_play = (*env)->GetStaticMethodID(env, film, "play", "(ILjava/lang/String;II)V");
    m_pause = (*env)->GetStaticMethodID(env, film, "pause", "(Z)V");
    m_seek = (*env)->GetStaticMethodID(env, film, "seek", "(I)V");
    m_voice = (*env)->GetStaticMethodID(env, film, "voice", "(I)V");
    m_stop = (*env)->GetStaticMethodID(env, film, "stop", "()V");
    m_casts = (*env)->GetStaticMethodID(env, film, "casts", "()Z");
    m_cast = (*env)->GetStaticMethodID(env, film, "cast", "()V");
}

void video_play(const char *url, int from_ms, int voice)
{
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    pthread_mutex_lock(&lock);
    memset(&info, 0, sizeof info);
    info.state = VIDEO_LOADING;
    int its = ++number;
    pthread_mutex_unlock(&lock);
    jstring s = (*env)->NewStringUTF(env, url);
    (*env)->CallStaticVoidMethod(env, film, m_play, its, s, from_ms, voice);
    (*env)->DeleteLocalRef(env, s);
}

void video_pause(int paused) { JNIEnv *env = SDL_AndroidGetJNIEnv(); (*env)->CallStaticVoidMethod(env, film, m_pause, (jboolean)(paused != 0)); }
void video_seek(int ms) { JNIEnv *env = SDL_AndroidGetJNIEnv(); (*env)->CallStaticVoidMethod(env, film, m_seek, ms < 0 ? 0 : ms); }
void video_voice(int k) { JNIEnv *env = SDL_AndroidGetJNIEnv(); (*env)->CallStaticVoidMethod(env, film, m_voice, k); }

void video_stop(void)
{
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    pthread_mutex_lock(&lock);
    number++;
    info.state = VIDEO_OFF;
    pthread_mutex_unlock(&lock);
    (*env)->CallStaticVoidMethod(env, film, m_stop);
}

void video_quit(void) { video_stop(); }
int video_floats(void) { return 0; }
int video_small(int on) { (void)on; return 0; }
int video_casts(void) { JNIEnv *env = SDL_AndroidGetJNIEnv(); return (*env)->CallStaticBooleanMethod(env, film, m_casts) ? CASTS_BY_GOOGLE : CASTS_NOT; }
void video_cast(void)
{
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    say("video: the list of screens");
    (*env)->CallStaticVoidMethod(env, film, m_cast);
}

VideoInfo video_info(void)
{
    pthread_mutex_lock(&lock);
    VideoInfo i = info;
    pthread_mutex_unlock(&lock);
    return i;
}

JNIEXPORT void JNICALL Java_com_kpuppy_app_Film_told(JNIEnv *env, jclass c, jint its, jint state, jboolean shown, jboolean buffering, jint position, jint duration, jstring error, jstring tv)
{
    const char *why = error ? (*env)->GetStringUTFChars(env, error, NULL) : NULL, *where = tv ? (*env)->GetStringUTFChars(env, tv, NULL) : NULL;
    pthread_mutex_lock(&lock);
    int now = its == number, news = now && ((int)info.state != state || info.shown != shown || !info.cast[0] != !where);
    if (now) {
        info.state = (VideoState)state;
        info.shown = shown;
        info.buffering = shown && buffering;
        info.position = position;
        info.duration = duration;
        info.at = SDL_GetTicks();
        snprintf(info.error, sizeof info.error, "%s", why ? why : "");
        snprintf(info.cast, sizeof info.cast, "%s", where ? where : "");
    }
    pthread_mutex_unlock(&lock);
    static const char *const names[] = { "off", "loading", "playing", "paused", "ended", "failed" };
    if (news) say("video: %s%s%s, at %.1f of %.1f s %s", names[state], shown ? ", shown" : "", where ? " on a TV" : "", position / 1000.0, duration / 1000.0, why ? why : "");
    if (why) (*env)->ReleaseStringUTFChars(env, error, why);
    if (where) (*env)->ReleaseStringUTFChars(env, tv, where);
}

JNIEXPORT void JNICALL Java_com_kpuppy_app_Film_voices(JNIEnv *env, jclass c, jint its, jstring all)
{
    const char *s = (*env)->GetStringUTFChars(env, all, NULL);
    if (!s) return;
    say("video: voices %s", s);
    pthread_mutex_lock(&lock);
    if (its == number) {
        info.voices = 0;
        for (const char *at = s; *at && info.voices < (int)(sizeof info.voice / sizeof *info.voice);) {
            size_t n = strcspn(at, ":");
            snprintf(info.voice[info.voices].lang, sizeof info.voice->lang, "%.*s", (int)n, at);
            info.voice[info.voices++].channels = at[n] ? atoi(at + n + 1) : 0;
            at += strcspn(at, ",");
            if (*at) at++;
        }
    }
    pthread_mutex_unlock(&lock);
    (*env)->ReleaseStringUTFChars(env, all, s);
}
