/* The rows and the menu as Compose shows them (Views.kt), on a phone or a tablet. See views.h.
 * SDL's loop runs on a thread of its own: what's to be shown goes to the other as JSON, and what's done there waits in a queue till views_wait(), which calls the
 * functions at the end from this one. */
#include <SDL.h>
#include <android/bitmap.h>
#include <jni.h>
#include <string.h>

#include "tell.h"
#include "views.h"

static jclass views;
static jmethodID m_show, m_wait, m_picture;

int views_there(void) { return !SDL_IsAndroidTV(); }
int views_beside(void) { return 1; }

static JNIEnv *java(void)
{
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    if (!views) {
        jclass c = (*env)->FindClass(env, "com/kpuppy/app/Views");
        views = (*env)->NewGlobalRef(env, c);
        (*env)->DeleteLocalRef(env, c);
        m_show = (*env)->GetStaticMethodID(env, views, "show", "([B)V");
        m_wait = (*env)->GetStaticMethodID(env, views, "await", "(I)V");
        m_picture = (*env)->GetStaticMethodID(env, views, "picture", "(ILandroid/graphics/Bitmap;)V");
    }
    return env;
}

void views_show(const Scene *s, int bar, const char *said, int busy)
{
    const char *now = tell(s, bar, said, busy);
    if (!now) return;
    JNIEnv *env = java();
    jsize n = (jsize)strlen(now);
    jbyteArray bytes = (*env)->NewByteArray(env, n); /* (not a string: Java's own form of UTF-8 has no emoji, and ends the app at them) */
    if (!bytes) return;
    (*env)->SetByteArrayRegion(env, bytes, 0, n, (const jbyte *)now);
    (*env)->CallStaticVoidMethod(env, views, m_show, bytes);
    (*env)->DeleteLocalRef(env, bytes);
}

void views_wait(int ms)
{
    JNIEnv *env = java();
    (*env)->CallStaticVoidMethod(env, views, m_wait, ms);
}

void views_take(Result *r)
{
    JNIEnv *env = java();
    if ((*env)->PushLocalFrame(env, 8)) return;
    jobject bitmap = NULL;
    void *px;
    if (r->rgba) {
        jclass c = (*env)->FindClass(env, "android/graphics/Bitmap"), config = (*env)->FindClass(env, "android/graphics/Bitmap$Config");
        jobject how = (*env)->GetStaticObjectField(env, config, (*env)->GetStaticFieldID(env, config, "ARGB_8888", "Landroid/graphics/Bitmap$Config;"));
        jmethodID make = (*env)->GetStaticMethodID(env, c, "createBitmap", "(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;");
        AndroidBitmapInfo info;
        bitmap = (*env)->CallStaticObjectMethod(env, c, make, r->w, r->h, how);
        if ((*env)->ExceptionCheck(env)) { /* no memory left for it */
            (*env)->ExceptionClear(env);
            bitmap = NULL;
        }
        if (bitmap && !AndroidBitmap_getInfo(env, bitmap, &info) && !AndroidBitmap_lockPixels(env, bitmap, &px)) {
            for (int y = 0; y < r->h; y++) memcpy((char *)px + (size_t)y * info.stride, r->rgba + (size_t)y * (size_t)r->w * 4, (size_t)r->w * 4);
            AndroidBitmap_unlockPixels(env, bitmap);
        }
    }
    (*env)->CallStaticVoidMethod(env, views, m_picture, r->a, bitmap);
    (*env)->PopLocalFrame(env, NULL);
}

/* ---- what's done there: called by Views.await() ---- */

#define FROM_VIEWS(type, name, ...) JNIEXPORT type JNICALL Java_com_kpuppy_app_Views_##name(JNIEnv *env, jclass c, ##__VA_ARGS__)

FROM_VIEWS(jboolean, press, jint row, jint k, jint id) { return (jboolean)scene_press(row, k, id); }
FROM_VIEWS(void, play, jint row, jint k, jint id) { scene_play(row, k, id); }
FROM_VIEWS(void, whole, jint row) { scene_all(row); }
FROM_VIEWS(void, part, jint to) { scene_part(to); }
FROM_VIEWS(jboolean, tab, jint to) { return (jboolean)scene_to_tab(to); }

FROM_VIEWS(void, folder, jbyteArray name)
{
    char s[200] = "";
    jsize n = SDL_min((*env)->GetArrayLength(env, name), (jsize)sizeof s - 1);
    (*env)->GetByteArrayRegion(env, name, 0, n, (jbyte *)s);
    scene_folder(s);
}

FROM_VIEWS(void, hold, jint row, jint k, jint id) { tell_hold(row, k, id); }
FROM_VIEWS(void, letGo) { tell_let_go(); }
FROM_VIEWS(void, act, jint what) { tell_do(what); }
FROM_VIEWS(void, inFolder, jint k) { tell_folder(k); }

FROM_VIEWS(void, filter, jint f, jint option) { tell_filter(f, option); }
FROM_VIEWS(void, kept, jint serial, jboolean remove) { tell_kept(serial, remove); }
FROM_VIEWS(void, setting, jint row, jint k) { tell_setting(row, k); }
FROM_VIEWS(void, more) { tell_more(); }

FROM_VIEWS(void, search, jbyteArray words)
{
    char s[400] = "";
    jsize n = SDL_min((*env)->GetArrayLength(env, words), (jsize)sizeof s - 1);
    (*env)->GetByteArrayRegion(env, words, 0, n, (jbyte *)s);
    tell_search(s);
}

FROM_VIEWS(void, backTo, jint page) { tell_back_to(page); }
FROM_VIEWS(void, person, jint k) { tell_person(k); }
FROM_VIEWS(void, like, jint k, jint id) { tell_like(k, id); }
FROM_VIEWS(void, episode, jint k, jint what) { tell_episode(k, what); }
FROM_VIEWS(void, toOffer, jint k) { tell_offer(k); }
FROM_VIEWS(void, offered, jint k) { k < 0 ? tell_no_offer() : tell_choose(k); }

FROM_VIEWS(void, player, jint what) { tell_player(what); }
FROM_VIEWS(void, list, jint list) { tell_list(list); }
FROM_VIEWS(void, row, jint list, jint k) { tell_row(list, k); }
FROM_VIEWS(void, seekTo, jint s) { tell_seek(s); }
FROM_VIEWS(void, loudness, jint part) { tell_loud(part); }

FROM_VIEWS(void, want, jint n, jbyteArray url, jint w, jint h)
{
    char s[400] = "";
    jsize len = SDL_min((*env)->GetArrayLength(env, url), (jsize)sizeof s - 1);
    (*env)->GetByteArrayRegion(env, url, 0, len, (jbyte *)s);
    job_image(s, TAG_VIEWS, n, 0, w, h, 2);
}

FROM_VIEWS(jboolean, unwant, jint n) { return (jboolean)job_drop(TAG_VIEWS, n, 0); }
