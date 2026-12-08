package com.doomport;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.Color;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.view.Gravity;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;

public class MainActivity extends Activity {
    private static final int REQ_PICK_WAD = 1;

    /** File names the engine looks for (see IdentifyVersion in d_main.c). */
    private static final List<String> KNOWN_WADS = Arrays.asList(
        "doom.wad", "doom1.wad", "doom2.wad", "doomu.wad", "plutonia.wad",
        "tnt.wad", "doom2f.wad", "freedoom1.wad", "freedoom2.wad");

    private boolean gameStarted;
    private boolean engineStarted;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        NativeBridge.activity = this;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= 28) {
            getWindow().getAttributes().layoutInDisplayCutoutMode =
                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        }
        if (findWad() != null) startGame(); else showImportScreen();
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    @Override protected void onPause() {
        super.onPause();
        if (engineStarted) NativeBridge.nativePause(true);
    }

    @Override protected void onResume() {
        super.onResume();
        if (engineStarted) NativeBridge.nativePause(false);
    }

    /** Back = DOOM menu (ESC), instead of closing the app. */
    @Override public void onBackPressed() {
        if (gameStarted) {
            NativeBridge.nativeKey(ControlsView.K_ESC, true);
            NativeBridge.nativeKey(ControlsView.K_ESC, false);
        } else {
            super.onBackPressed();
        }
    }

    // ---------------------------------------------------------------- WADs
    private File findWad() {
        File[] files = getFilesDir().listFiles();
        if (files == null) return null;
        for (File f : files)
            if (KNOWN_WADS.contains(f.getName().toLowerCase(Locale.ROOT))) return f;
        return null;
    }

    private void showImportScreen() {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER);
        box.setBackgroundColor(Color.BLACK);
        box.setPadding(48, 48, 48, 48);

        TextView t = new TextView(this);
        t.setTextColor(Color.WHITE);
        t.setTextSize(16);
        t.setGravity(Gravity.CENTER);
        t.setText("Falta el archivo de datos (WAD).\n\n"
            + "El código de Doom es libre, pero los niveles y gráficos originales no.\n"
            + "Usa doom1.wad (shareware, gratis), tu propio doom.wad / doom2.wad,\n"
            + "o freedoom1.wad / freedoom2.wad (libres).\n\n"
            + "Nombres aceptados: " + KNOWN_WADS);
        box.addView(t);

        Button pick = new Button(this);
        pick.setText("Elegir archivo WAD");
        pick.setOnClickListener(v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            startActivityForResult(i, REQ_PICK_WAD);
        });
        box.addView(pick, new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        setContentView(box);
    }

    @Override protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req != REQ_PICK_WAD || res != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        String name = displayName(uri).toLowerCase(Locale.ROOT);
        if (!KNOWN_WADS.contains(name)) {
            Toast.makeText(this, "Renombra el archivo a uno de: " + KNOWN_WADS, Toast.LENGTH_LONG).show();
            return;
        }
        try (InputStream in = getContentResolver().openInputStream(uri)) {
            File out = new File(getFilesDir(), name);
            byte[] magic = new byte[4];
            if (in == null || in.read(magic) != 4) throw new Exception("No se pudo leer el archivo");
            String m = new String(magic, "US-ASCII");
            if (!m.equals("IWAD")) throw new Exception("No es un IWAD válido");
            try (OutputStream os = new FileOutputStream(out)) {
                os.write(magic);
                byte[] buf = new byte[1 << 16];
                int n;
                while ((n = in.read(buf)) > 0) os.write(buf, 0, n);
            }
        } catch (Exception ex) {
            Toast.makeText(this, "Error: " + ex.getMessage(), Toast.LENGTH_LONG).show();
            return;
        }
        startGame();
    }

    private String displayName(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, null, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                int i = c.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (i >= 0) return c.getString(i);
            }
        } catch (Exception ignored) { }
        String p = uri.getLastPathSegment();
        return p == null ? "" : p.substring(p.lastIndexOf('/') + 1);
    }

    // ---------------------------------------------------------------- game
    /** SurfaceView kept at 4:3 (DOOM's 320x200 was shown at 4:3 on CRTs). */
    private static class DoomSurface extends SurfaceView {
        DoomSurface(Activity a) { super(a); }
        @Override protected void onMeasure(int wSpec, int hSpec) {
            int w = MeasureSpec.getSize(wSpec), h = MeasureSpec.getSize(hSpec);
            int fitW = Math.min(w, h * 4 / 3);
            setMeasuredDimension(fitW, fitW * 3 / 4);
        }
    }

    private void startGame() {
        gameStarted = true;
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.BLACK);

        DoomSurface sv = new DoomSurface(this);
        root.addView(sv, new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT, Gravity.CENTER));
        root.addView(new ControlsView(this), new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        setContentView(root);

        sv.getHolder().addCallback(new SurfaceHolder.Callback() {
            @Override public void surfaceCreated(SurfaceHolder h) {
                NativeBridge.nativeSetSurface(h.getSurface());
                if (!engineStarted) {
                    engineStarted = true;
                    NativeBridge.nativeStart(getFilesDir().getAbsolutePath());
                }
            }
            @Override public void surfaceChanged(SurfaceHolder h, int f, int w, int hh) {
                NativeBridge.nativeSetSurface(h.getSurface());
            }
            @Override public void surfaceDestroyed(SurfaceHolder h) {
                NativeBridge.nativeSetSurface(null);
            }
        });
    }
}
