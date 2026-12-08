package com.doomport;

import android.app.Activity;
import android.app.AlertDialog;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;
import android.view.Surface;

/** JNI bridge to libdoom.so (see cpp/platform/jni_glue.c). */
public final class NativeBridge {
    static { System.loadLibrary("doom"); }

    public static native void nativeStart(String filesDir);
    public static native void nativeSetSurface(Surface surface);
    public static native void nativeKey(int doomKey, boolean down);
    public static native void nativeLook(int dx, int dy);
    public static native void nativePause(boolean paused);

    static volatile Activity activity;

    /** Called from the engine thread when DOOM quits or hits I_Error(). */
    public static void onEngineExit(final String message) {
        new Handler(Looper.getMainLooper()).post(new Runnable() {
            @Override public void run() {
                final Activity a = activity;
                if (a == null || message == null || message.isEmpty()) {
                    // Normal quit (menu -> Quit): globals in the C engine can't be
                    // reset, so the process is ended and restarts clean next time.
                    Process.killProcess(Process.myPid());
                    return;
                }
                new AlertDialog.Builder(a)
                    .setTitle("DOOM")
                    .setMessage(message)
                    .setCancelable(false)
                    .setPositiveButton("OK", (d, w) -> Process.killProcess(Process.myPid()))
                    .show();
            }
        });
    }

    private NativeBridge() {}
}
