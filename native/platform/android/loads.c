/* What platform/loader.c asks of Android, by way of Loads.java. See loader.h. */
#include <SDL.h>
#include <jni.h>

#include "loader.h"
#include "platform.h"
#include "words.h"

static jclass loads; /* a loader's thread couldn't find it by its name */
static jmethodID m_may, m_busy;

int loader_there(void) /* (downloads_init() asks first, on the main thread) */
{
    if (!loads) {
        JNIEnv *env = SDL_AndroidGetJNIEnv();
        jclass c = (*env)->FindClass(env, "com/kpuppy/app/Loads");
        loads = (*env)->NewGlobalRef(env, c);
        (*env)->DeleteLocalRef(env, c);
        m_may = (*env)->GetStaticMethodID(env, loads, "may", "()Z");
        m_busy = (*env)->GetStaticMethodID(env, loads, "busy", "(Ljava/lang/String;)V");
    }
    return platform_touch() == 1;
}

int loader_may(void) { JNIEnv *env = SDL_AndroidGetJNIEnv(); return (*env)->CallStaticBooleanMethod(env, loads, m_may); }

void loader_busy(int on)
{
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    jstring s = on ? (*env)->NewStringUTF(env, T("Скачивается. Смотреть можно будет в разделе «Загрузки».")) : NULL;
    (*env)->CallStaticVoidMethod(env, loads, m_busy, s);
    if (s) (*env)->DeleteLocalRef(env, s);
}
