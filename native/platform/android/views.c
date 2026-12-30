/* The rows and the menu as Compose shows them (Views.kt), on a phone or a tablet. See views.h.
 * SDL's loop runs on a thread of its own: what's to be shown goes to the other as JSON, and what's done there waits in a queue till views_wait(), which calls the
 * functions at the end from this one. */
#include <SDL.h>
#include <android/bitmap.h>
#include <jni.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "cJSON.h"
#include "log.h"
#include "platform.h"
#include "views.h"
#include "words.h"

static jclass views;
static jmethodID m_show, m_wait, m_picture;
static Page *held;           /* the title whose menu is open */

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

static cJSON *array(cJSON *in, const char *name) { return cJSON_AddArrayToObject(in, name); }
static void word(cJSON *in, const char *s) { cJSON_AddItemToArray(in, cJSON_CreateString(s)); }
static void number(cJSON *in, int n) { cJSON_AddItemToArray(in, cJSON_CreateNumber(n)); }

static void parts(cJSON *in, const char *name, const int *part, int n)
{
    cJSON *all = array(in, name);
    for (int i = 0; i < n; i++) {
        cJSON *one = cJSON_CreateArray();
        number(one, part[i]);
        word(one, part_name(part[i]));
        cJSON_AddItemToArray(all, one);
    }
}

static cJSON *section(const Section *s)
{
    cJSON *o = cJSON_CreateObject(), *cells = array(o, "cells");
    cJSON_AddNumberToObject(o, "row", s->row);
    cJSON_AddStringToObject(o, "name", s->name);
    cJSON_AddBoolToObject(o, "waits", s->waits);
    cJSON_AddBoolToObject(o, "wide", s->wide);
    cJSON_AddBoolToObject(o, "whole", s->whole);
    for (int k = 0; k < s->n; k++) {
        Cell c = scene_cell(s->row, k);
        if (!c.id) continue;
        cJSON *one = cJSON_CreateArray();
        number(one, k);
        number(one, c.id);
        number(one, c.badge);
        number(one, c.done);
        word(one, c.name);
        word(one, c.picture);
        word(one, c.note);
        cJSON_AddItemToArray(cells, one);
    }
    return o;
}

/* The held title's menu, as far as the cinema has told of it. */
static void menu(cJSON *in)
{
    int what[PAGE_ACTIONS];
    char s[200];
    cJSON *o = cJSON_AddObjectToObject(in, "held"), *does = array(o, "does"), *folders = array(o, "folders");
    cJSON_AddStringToObject(o, "name", held->t.it.title);
    cJSON_AddBoolToObject(o, "known", held->t.it.detailed);
    cJSON_AddNumberToObject(o, "times", held->folders_times);
    for (int i = 0, n = held->t.it.detailed ? page_menu(held, what) : 0; i < n; i++) {
        cJSON *one = cJSON_CreateArray();
        page_menu_says(held, what[i], s, sizeof s);
        number(one, what[i]);
        word(one, s);
        cJSON_AddItemToArray(does, one);
    }
    for (int k = 0; k < held->folders_n; k++) {
        cJSON *one = cJSON_CreateArray();
        number(one, held->folders[k].has);
        word(one, held->folders[k].title);
        cJSON_AddItemToArray(folders, one);
    }
}

void views_show(const Scene *s, int bar, const char *said, int busy)
{
    static char *was;
    cJSON *o = cJSON_CreateObject(), *words = array(o, "words"), *tabs = array(o, "tabs");
    if (!s) held = NULL;
    cJSON_AddBoolToObject(o, "covers", s != NULL);
    cJSON_AddBoolToObject(o, "bar", bar);
    cJSON_AddBoolToObject(o, "busy", busy);
    cJSON_AddStringToObject(o, "said", said);
    cJSON_AddNumberToObject(o, "tab", scene_tab());
    for (int i = 0; i < TABS; i++) word(tabs, scene_tab_name(i));
    /* in the order of Word in Views.kt */
    const char *const all[] = { T("Все"), T("Отмена"), T("Создать"), T("Новая папка закладок"), T("Название папки"), T("В закладки"), T("Отметки о просмотре тоже пропадут") };
    for (unsigned i = 0; i < sizeof all / sizeof *all; i++) word(words, all[i]);
    if (s) {
        cJSON *rows = array(o, "rows");
        cJSON_AddStringToObject(o, "title", s->title);
        cJSON_AddNumberToObject(o, "part", s->part);
        parts(o, "beside", s->beside, s->beside_n);
        parts(o, "links", s->links, s->links_n);
        for (int i = 0; i < s->n; i++) cJSON_AddItemToArray(rows, section(&s->s[i]));
    }
    if (held) menu(o);
    char *now = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (!now || (was && !strcmp(was, now))) {
        free(now);
        return;
    }
    free(was);
    was = now;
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

FROM_VIEWS(void, hold, jint row, jint k, jint id) { held = scene_hold(row, k, id); A.dirty = 1; }
FROM_VIEWS(void, letGo) { held = NULL; A.dirty = 1; }
FROM_VIEWS(void, act, jint what)
{
    int can[PAGE_ACTIONS];
    A.dirty = 1;
    for (int i = 0, n = held && held->t.it.detailed ? page_menu(held, can) : 0; i < n; i++) if (can[i] == what) {
        page_do(held, what);
        return;
    }
}

FROM_VIEWS(void, inFolder, jint k) { if (held && k < held->folders_n) page_folder(held, k), A.dirty = 1; }

FROM_VIEWS(void, want, jint n, jbyteArray url, jint w, jint h)
{
    char s[400] = "";
    jsize len = SDL_min((*env)->GetArrayLength(env, url), (jsize)sizeof s - 1);
    (*env)->GetByteArrayRegion(env, url, 0, len, (jbyte *)s);
    job_image(s, TAG_VIEWS, n, 0, w, h, 2);
}

FROM_VIEWS(jboolean, unwant, jint n) { return (jboolean)job_drop(TAG_VIEWS, n, 0); }
