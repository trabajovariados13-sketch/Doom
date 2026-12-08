/* Android side of the port: JNI entry points, ANativeWindow, AAudio, input
 * queue, logging and engine thread lifecycle.
 * Does NOT include any DOOM header (see android_glue.h). */
#include <jni.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <aaudio/AAudio.h>

#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

#include "android_glue.h"

#define TAG "DoomPort"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

#define DOOM_W 320
#define DOOM_H 200

static JavaVM   *g_vm;
static jclass    g_bridge;      /* global ref to NativeBridge */
static jmethodID g_onExit;

/* ---------------------------------------------------------------- window */
static pthread_mutex_t win_lock = PTHREAD_MUTEX_INITIALIZER;
static ANativeWindow  *g_window;
static ANativeWindow_Buffer g_buf;

int Glue_LockFrame(unsigned int **pixels, int *stride)
{
    pthread_mutex_lock(&win_lock);
    if (!g_window || ANativeWindow_lock(g_window, &g_buf, NULL) != 0) {
        pthread_mutex_unlock(&win_lock);
        return 0;
    }
    *pixels = (unsigned int *)g_buf.bits;
    *stride = g_buf.stride;
    return 1;               /* mutex stays held until Unlock */
}

void Glue_UnlockFrame(void)
{
    ANativeWindow_unlockAndPost(g_window);
    pthread_mutex_unlock(&win_lock);
}

/* ----------------------------------------------------------------- input */
#define QSIZE 512
typedef struct { int type, a, b; } QEv;
static QEv q[QSIZE];
static int qhead, qtail;
static pthread_mutex_t q_lock = PTHREAD_MUTEX_INITIALIZER;

static void q_push(int type, int a, int b)
{
    pthread_mutex_lock(&q_lock);
    int next = (qhead + 1) % QSIZE;
    if (next != qtail) {                       /* drop if full */
        q[qhead].type = type; q[qhead].a = a; q[qhead].b = b;
        qhead = next;
    }
    pthread_mutex_unlock(&q_lock);
}

int Glue_PollInput(int *a, int *b)
{
    int type = GLUE_EV_NONE;
    pthread_mutex_lock(&q_lock);
    if (qtail != qhead) {
        type = q[qtail].type; *a = q[qtail].a; *b = q[qtail].b;
        qtail = (qtail + 1) % QSIZE;
    }
    pthread_mutex_unlock(&q_lock);
    return type;
}

/* ----------------------------------------------------------------- audio */
static AAudioStream *g_stream;
static GlueAudioFill g_fill;

static aaudio_data_callback_result_t audio_cb(AAudioStream *s, void *user,
                                              void *data, int32_t frames)
{
    (void)s; (void)user;
    if (g_fill) g_fill((short *)data, frames);
    else memset(data, 0, (size_t)frames * 4);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void Glue_AudioStart(GlueAudioFill fill)
{
    AAudioStreamBuilder *b = NULL;
    g_fill = fill;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) { LOGE("AAudio builder failed"); return; }
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setSampleRate(b, 44100);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setDataCallback(b, audio_cb, NULL);
    if (AAudioStreamBuilder_openStream(b, &g_stream) != AAUDIO_OK) {
        LOGE("AAudio open failed: game continues without sound");
        g_stream = NULL;
    } else {
        AAudioStream_requestStart(g_stream);
    }
    AAudioStreamBuilder_delete(b);
}

void Glue_AudioStop(void)
{
    if (g_stream) {
        AAudioStream_requestStop(g_stream);
        AAudioStream_close(g_stream);
        g_stream = NULL;
    }
    g_fill = NULL;
}

/* ------------------------------------------------------------- lifecycle */
static pthread_mutex_t pause_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  pause_cond = PTHREAD_COND_INITIALIZER;
static int       g_paused;
static long long g_paused_ns;

static long long now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

void Glue_WaitIfPaused(void)
{
    pthread_mutex_lock(&pause_lock);
    if (g_paused) {
        long long t0 = now_ns();
        while (g_paused) pthread_cond_wait(&pause_cond, &pause_lock);
        g_paused_ns += now_ns() - t0;
    }
    pthread_mutex_unlock(&pause_lock);
}

long long Glue_PausedNs(void)
{
    /* The engine thread is blocked in Glue_WaitIfPaused while paused, so only
     * completed pauses need counting. */
    long long v;
    pthread_mutex_lock(&pause_lock);
    v = g_paused_ns;
    pthread_mutex_unlock(&pause_lock);
    return v;
}

void Glue_Exit(const char *message, int code)
{
    JNIEnv *env = NULL;
    int attached = 0;
    (void)code;

    LOGI("engine exit: %s", message ? message : "");
    if ((*g_vm)->GetEnv(g_vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK) {
        if ((*g_vm)->AttachCurrentThread(g_vm, &env, NULL) == JNI_OK) attached = 1;
    }
    if (env && g_bridge && g_onExit) {
        jstring js = (*env)->NewStringUTF(env, message ? message : "");
        (*env)->CallStaticVoidMethod(env, g_bridge, g_onExit, js);
        (*env)->DeleteLocalRef(env, js);
    }
    if (attached) (*g_vm)->DetachCurrentThread(g_vm);
    pthread_exit(NULL);
    for (;;) pause();       /* not reached */
}

/* stdout/stderr -> logcat */
static int log_pipe[2];
static void *log_thread(void *arg)
{
    char buf[512];
    ssize_t n;
    (void)arg;
    while ((n = read(log_pipe[0], buf, sizeof(buf) - 1)) > 0) {
        if (buf[n - 1] == '\n') n--;
        buf[n] = 0;
        __android_log_write(ANDROID_LOG_INFO, TAG, buf);
    }
    return NULL;
}
static void start_logger(void)
{
    pthread_t t;
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    if (pipe(log_pipe) == 0) {
        dup2(log_pipe[1], 1);
        dup2(log_pipe[1], 2);
        pthread_create(&t, NULL, log_thread, NULL);
        pthread_detach(t);
    }
}

static void *engine_thread(void *arg)
{
    (void)arg;
    Doom_Entry();
    return NULL;
}

/* ------------------------------------------------------------------- JNI */
JNIEXPORT jint JNI_OnLoad(JavaVM *vm, void *reserved)
{
    JNIEnv *env;
    jclass c;
    (void)reserved;
    g_vm = vm;
    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK) return -1;
    c = (*env)->FindClass(env, "com/doomport/NativeBridge");
    if (!c) return -1;
    g_bridge = (*env)->NewGlobalRef(env, c);
    g_onExit = (*env)->GetStaticMethodID(env, c, "onEngineExit", "(Ljava/lang/String;)V");
    return JNI_VERSION_1_6;
}

/* Starts the engine thread. filesDir holds the WADs, saves and config. */
JNIEXPORT void JNICALL
Java_com_doomport_NativeBridge_nativeStart(JNIEnv *env, jclass cls, jstring filesDir)
{
    static int started;
    pthread_t t;
    const char *dir;
    (void)cls;
    if (started) return;
    started = 1;

    dir = (*env)->GetStringUTFChars(env, filesDir, NULL);
    setenv("HOME", dir, 1);
    setenv("DOOMWADDIR", dir, 1);
    if (chdir(dir) != 0) LOGE("chdir(%s) failed", dir);
    (*env)->ReleaseStringUTFChars(env, filesDir, dir);

    start_logger();
    pthread_create(&t, NULL, engine_thread, NULL);
    pthread_detach(t);
}

JNIEXPORT void JNICALL
Java_com_doomport_NativeBridge_nativeSetSurface(JNIEnv *env, jclass cls, jobject surface)
{
    (void)cls;
    pthread_mutex_lock(&win_lock);
    if (g_window) { ANativeWindow_release(g_window); g_window = NULL; }
    if (surface) {
        g_window = ANativeWindow_fromSurface(env, surface);
        if (g_window)
            ANativeWindow_setBuffersGeometry(g_window, DOOM_W, DOOM_H,
                                             WINDOW_FORMAT_RGBA_8888);
    }
    pthread_mutex_unlock(&win_lock);
}

JNIEXPORT void JNICALL
Java_com_doomport_NativeBridge_nativeKey(JNIEnv *env, jclass cls, jint key, jboolean down)
{
    (void)env; (void)cls;
    q_push(GLUE_EV_KEY, key, down ? 1 : 0);
}

JNIEXPORT void JNICALL
Java_com_doomport_NativeBridge_nativeLook(JNIEnv *env, jclass cls, jint dx, jint dy)
{
    (void)env; (void)cls;
    q_push(GLUE_EV_LOOK, dx, dy);
}

JNIEXPORT void JNICALL
Java_com_doomport_NativeBridge_nativePause(JNIEnv *env, jclass cls, jboolean paused)
{
    (void)env; (void)cls;
    pthread_mutex_lock(&pause_lock);
    g_paused = paused ? 1 : 0;
    if (!g_paused) pthread_cond_broadcast(&pause_cond);
    pthread_mutex_unlock(&pause_lock);
    if (g_stream) {
        if (paused) AAudioStream_requestPause(g_stream);
        else        AAudioStream_requestStart(g_stream);
    }
}
