/* Plain-C bridge between the DOOM engine (i_*.c) and Android (jni_glue.c).
 * This header must NOT include any Android or DOOM header, so both sides
 * can be compiled independently (DOOM defines its own `boolean`, true/false). */
#ifndef ANDROID_GLUE_H
#define ANDROID_GLUE_H

#ifdef __cplusplus
extern "C" {
#endif

/* ---- video ---- */
/* Locks the current frame. Returns 1 and fills pixels/stride (in pixels,
 * RGBA8888) if a surface exists; returns 0 if there is nothing to draw on.
 * Every successful Lock must be followed by Unlock (it holds a mutex). */
int  Glue_LockFrame(unsigned int **pixels, int *stride);
void Glue_UnlockFrame(void);

/* ---- input ---- */
#define GLUE_EV_NONE  0
#define GLUE_EV_KEY   1   /* a = doom key code, b = 1 down / 0 up */
#define GLUE_EV_LOOK  2   /* a = dx, b = dy (touch drag) */
int  Glue_PollInput(int *a, int *b);   /* returns GLUE_EV_* */

/* ---- audio ---- */
/* fill() is called from the audio thread: produce `frames` stereo
 * interleaved int16 frames at 44100 Hz. */
typedef void (*GlueAudioFill)(short *out, int frames);
void Glue_AudioStart(GlueAudioFill fill);
void Glue_AudioStop(void);

/* ---- lifecycle ---- */
/* Blocks while the app is in the background. Call once per frame. */
void Glue_WaitIfPaused(void);
/* Total nanoseconds spent paused so far (to keep game time continuous). */
long long Glue_PausedNs(void);
/* Tell Java the engine ended and terminate the engine thread. Never returns. */
void Glue_Exit(const char *message, int code) __attribute__((noreturn));

/* Implemented on the DOOM side (i_main.c): runs the game, never returns. */
void Doom_Entry(void);

#ifdef __cplusplus
}
#endif
#endif
