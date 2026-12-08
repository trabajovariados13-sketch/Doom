package com.doomport;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

/** Transparent touch overlay: left stick (walk/turn), right-side drag (turn),
 *  buttons (fire, use, run, map, menu, enter, yes) and a 1-7 weapon row. */
public class ControlsView extends View {
    // DOOM key codes (doomdef.h)
    static final int K_RIGHT = 0xae, K_LEFT = 0xac, K_UP = 0xad, K_DOWN = 0xaf;
    static final int K_ESC = 27, K_ENTER = 13, K_TAB = 9;
    static final int K_FIRE = 0x80 + 0x1d;   // KEY_RCTRL
    static final int K_RUN = 0x80 + 0x36;    // KEY_RSHIFT
    static final int K_USE = ' ';

    private static final float LOOK_SCALE = 1.5f;   // tune turning speed here

    private static class Btn {
        final String label; final int key; final boolean toggle;
        final RectF r = new RectF();
        boolean down; int pointer = -1;
        Btn(String l, int k, boolean t) { label = l; key = k; toggle = t; }
    }

    private final float dp;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint line = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);

    private final Btn fire = new Btn("FIRE", K_FIRE, false);
    private final Btn use = new Btn("USE", K_USE, false);
    private final Btn run = new Btn("RUN", K_RUN, true);
    private final Btn map = new Btn("MAP", K_TAB, false);
    private final Btn menu = new Btn("MENU", K_ESC, false);
    private final Btn enter = new Btn("OK", K_ENTER, false);
    private final Btn yes = new Btn("Y", 'y', false);
    private final Btn[] weapons = new Btn[7];
    private final Btn[] all;

    // left stick
    private int stickPointer = -1;
    private float stickCx, stickCy, stickX, stickY;
    private boolean kUp, kDown, kLeft, kRight;
    // look drag
    private int lookPointer = -1;
    private float lookLastX;

    public ControlsView(Context c) {
        super(c);
        dp = c.getResources().getDisplayMetrics().density;
        text.setTextAlign(Paint.Align.CENTER);
        text.setColor(0xFFFFFFFF);
        text.setTextSize(14 * dp);
        line.setStyle(Paint.Style.STROKE);
        line.setStrokeWidth(2 * dp);
        line.setColor(0x88FFFFFF);
        fill.setStyle(Paint.Style.FILL);
        for (int i = 0; i < 7; i++) weapons[i] = new Btn(String.valueOf(i + 1), '1' + i, false);
        all = new Btn[] { fire, use, run, map, menu, enter, yes,
                weapons[0], weapons[1], weapons[2], weapons[3], weapons[4], weapons[5], weapons[6] };
    }

    @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
        float m = 16 * dp, big = 88 * dp, mid = 60 * dp, sm = 44 * dp;
        fire.r.set(w - m - big, h - m - big, w - m, h - m);
        use.r.set(w - m - big - mid - m, h - m - mid, w - m - big - m, h - m);
        run.r.set(w - m - big - mid - m, h - m - mid - m - mid, w - m - big - m, h - m - mid - m);
        map.r.set(w - m - big - mid - m - sm - m, h - m - sm, w - m - big - mid - m - m, h - m);
        menu.r.set(m, m, m + sm + 16 * dp, m + sm);
        enter.r.set(m + sm + 16 * dp + m, m, m + sm + 16 * dp + m + sm, m + sm);
        yes.r.set(m + sm + 16 * dp + m + sm + m, m, m + sm + 16 * dp + m + sm + m + sm, m + sm);
        float wx = w / 2f - (7 * sm + 6 * 6 * dp) / 2f + 60 * dp;
        for (int i = 0; i < 7; i++)
            weapons[i].r.set(wx + i * (sm + 6 * dp), m, wx + i * (sm + 6 * dp) + sm, m + sm);
    }

    private void setKey(int key, boolean down) { NativeBridge.nativeKey(key, down); }

    private void press(Btn b, int pointer) {
        if (b.toggle) {
            b.down = !b.down;
            setKey(b.key, b.down);
        } else {
            b.down = true; b.pointer = pointer;
            setKey(b.key, true);
        }
    }

    private void release(Btn b) {
        if (!b.toggle && b.down) { b.down = false; b.pointer = -1; setKey(b.key, false); }
    }

    private void updateStick() {
        float dead = 0.35f * 60 * dp;
        boolean up = stickY < -dead, down = stickY > dead;
        boolean left = stickX < -dead, right = stickX > dead;
        if (up != kUp)       { kUp = up;       setKey(K_UP, up); }
        if (down != kDown)   { kDown = down;   setKey(K_DOWN, down); }
        if (left != kLeft)   { kLeft = left;   setKey(K_LEFT, left); }
        if (right != kRight) { kRight = right; setKey(K_RIGHT, right); }
    }

    private void stopStick() {
        stickPointer = -1; stickX = stickY = 0; updateStick();
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        int action = e.getActionMasked();
        int idx = e.getActionIndex();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                int id = e.getPointerId(idx);
                float x = e.getX(idx), y = e.getY(idx);
                Btn hit = null;
                for (Btn b : all) if (b.r.contains(x, y)) { hit = b; break; }
                if (hit != null) {
                    press(hit, id);
                } else if (x < getWidth() * 0.4f && stickPointer < 0) {
                    stickPointer = id; stickCx = x; stickCy = y; stickX = stickY = 0;
                } else if (x >= getWidth() * 0.4f && lookPointer < 0) {
                    lookPointer = id; lookLastX = x;
                }
                break;
            }
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < e.getPointerCount(); i++) {
                    int id = e.getPointerId(i);
                    if (id == stickPointer) {
                        stickX = e.getX(i) - stickCx; stickY = e.getY(i) - stickCy;
                        updateStick();
                    } else if (id == lookPointer) {
                        float x = e.getX(i);
                        int dx = Math.round((x - lookLastX) * LOOK_SCALE);
                        if (dx != 0) { NativeBridge.nativeLook(dx, 0); lookLastX = x; }
                    }
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
            case MotionEvent.ACTION_CANCEL: {
                int id = e.getPointerId(idx);
                if (action == MotionEvent.ACTION_CANCEL) {
                    for (Btn b : all) release(b);
                    stopStick(); lookPointer = -1;
                    break;
                }
                for (Btn b : all) if (b.pointer == id) release(b);
                if (id == stickPointer) stopStick();
                if (id == lookPointer) lookPointer = -1;
                break;
            }
        }
        invalidate();
        return true;
    }

    @Override protected void onDraw(Canvas c) {
        for (Btn b : all) {
            fill.setColor(b.down ? 0x66FFFFFF : 0x33000000);
            float rad = Math.min(b.r.width(), b.r.height()) / 2f;
            c.drawRoundRect(b.r, rad, rad, fill);
            c.drawRoundRect(b.r, rad, rad, line);
            c.drawText(b.label, b.r.centerX(), b.r.centerY() + 5 * dp, text);
        }
        if (stickPointer >= 0) {
            fill.setColor(0x33000000);
            c.drawCircle(stickCx, stickCy, 60 * dp, fill);
            c.drawCircle(stickCx, stickCy, 60 * dp, line);
            fill.setColor(0x66FFFFFF);
            float len = (float) Math.hypot(stickX, stickY), max = 60 * dp;
            float k = len > max ? max / len : 1f;
            c.drawCircle(stickCx + stickX * k, stickCy + stickY * k, 24 * dp, fill);
        }
    }
}
