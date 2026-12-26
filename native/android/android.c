/* See android.h. */
#include <SDL.h>
#include <android/bitmap.h>
#include <jni.h>
#include <stdlib.h>
#include <string.h>

#include "android.h"
#include "log.h"

static jclass activity; /* a worker's thread couldn't find the app's class by its name */
static jmethodID picture;

void android_start(void)
{
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    jobject it = SDL_AndroidGetActivity();
    jclass c = (*env)->GetObjectClass(env, it);
    activity = (*env)->NewGlobalRef(env, c);
    picture = (*env)->GetStaticMethodID(env, c, "picture", "([BII)Landroid/graphics/Bitmap;");
    (*env)->DeleteLocalRef(env, c);
    (*env)->DeleteLocalRef(env, it);
}

unsigned char *android_picture(const unsigned char *file, size_t len, int *w, int *h, int fit_w, int fit_h)
{
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    unsigned char *rgba = NULL;
    void *px;
    AndroidBitmapInfo info;
    if ((*env)->PushLocalFrame(env, 4)) return NULL;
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
        *w = (int)info.width;
        *h = (int)info.height;
    }
    (*env)->PopLocalFrame(env, NULL);
    return rgba;
}
