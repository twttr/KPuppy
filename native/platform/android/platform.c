/* Android, by way of its Java. See platform.h. */
#include <SDL.h>
#include <android/bitmap.h>
#include <android/log.h>
#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/system_properties.h>

#include "log.h"
#include "platform.h"

static jclass activity; /* a worker's thread couldn't find the app's class by its name */
static jmethodID picture, level;

const unsigned platform_window = 0;
const char *platform_name = "Android";
const char *const platform_data = NULL;
const char *const platform_tmp = NULL; /* (logcat has the log) */
const int platform_colours = 0;

void platform_start(char *base, size_t cap)
{
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    jobject it = SDL_AndroidGetActivity();
    jclass c = (*env)->GetObjectClass(env, it);
    activity = (*env)->NewGlobalRef(env, c);
    picture = (*env)->GetStaticMethodID(env, c, "picture", "([BII)Landroid/graphics/Bitmap;");
    level = (*env)->GetStaticMethodID(env, c, "level", "(ZF)F");
    (*env)->DeleteLocalRef(env, c);
    (*env)->DeleteLocalRef(env, it);
    SDL_EnableScreenSaver(); /* (the film keeps the screen on by itself) */
    snprintf(base, cap, "%s/", SDL_AndroidGetInternalStoragePath()); /* (KPuppyActivity put the assets there) */
}

void platform_version(char *out, size_t cap)
{
    char version[PROP_VALUE_MAX] = "";
    __system_property_get("ro.build.version.release", version);
    snprintf(out, cap, "Android %s", version);
}

void platform_locale(char *out, size_t cap)
{
    SDL_Locale *first = SDL_GetPreferredLocales();
    snprintf(out, cap, "%s", first && first->language ? first->language : "");
    SDL_free(first);
}

float platform_level(int loud, float to) { JNIEnv *env = SDL_AndroidGetJNIEnv(); return (*env)->CallStaticFloatMethod(env, activity, level, (jboolean)(loud != 0), to); }
int platform_small(void) { return !SDL_IsAndroidTV() && !SDL_IsTablet(); }
int platform_side(void) { return 0; } /* (KPuppyActivity leaves it free) */
int platform_touch(void) { return !SDL_IsAndroidTV(); }
void platform_log(const char *line) { __android_log_write(ANDROID_LOG_INFO, "KPuppy", line); } /* adb logcat -s KPuppy */
int platform_key(int sym) { return sym; }
const char *platform_typed(const char *text) { return text; }

/* shortcut: the wide pictures stay on the disk as they came, a Bitmap.compress() here if reading them again is slow */
char *platform_jpeg(const unsigned char *rgba, int w, int h, size_t *len) { return NULL; }

/* (read at 1/2, 1/4... of its size) */
unsigned char *platform_picture(const unsigned char *file, size_t len, int *w, int *h, int fit_w, int fit_h)
{
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    unsigned char *rgba = NULL;
    void *px;
    AndroidBitmapInfo info;
    if ((*env)->PushLocalFrame(env, 6)) return NULL;
    jbyteArray bytes = (*env)->NewByteArray(env, (jsize)len);
    if (bytes) (*env)->SetByteArrayRegion(env, bytes, 0, (jsize)len, (const jbyte *)file);
    jobject bitmap = bytes ? (*env)->CallStaticObjectMethod(env, activity, picture, bytes, fit_w, fit_h) : NULL;
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        bitmap = NULL;
        say("picture: Android gave up on %zu bytes", len);
    }
    if (bitmap && !AndroidBitmap_getInfo(env, bitmap, &info) && info.format == ANDROID_BITMAP_FORMAT_RGBA_8888 && !AndroidBitmap_lockPixels(env, bitmap, &px)) {
        size_t row = (size_t)info.width * 4;
        if ((rgba = malloc(row * info.height)))
            for (uint32_t y = 0; y < info.height; y++) memcpy(rgba + y * row, (char *)px + (size_t)y * info.stride, row);
        AndroidBitmap_unlockPixels(env, bitmap);
        /* its memory goes now, not when Java next cleans up: four workers read pictures at once */
        jmethodID recycle = (*env)->GetMethodID(env, (*env)->GetObjectClass(env, bitmap), "recycle", "()V");
        if (recycle) (*env)->CallVoidMethod(env, bitmap, recycle);
        *w = (int)info.width;
        *h = (int)info.height;
    }
    (*env)->PopLocalFrame(env, NULL);
    return rgba;
}
