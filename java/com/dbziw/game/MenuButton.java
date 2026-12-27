package com.dbziw.game;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;

/** O botao MENU do jogo: translucido como os controles (segue a transparencia geral). Um toque abre o menu; segurar 2 segundos
 *  solta o botao para arrastar. A posicao fica guardada como fracao da tela. */
final class MenuButton extends View {
    private static final long HOLD_MS = 2000;
    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF r = new RectF();
    private final SharedPreferences prefs;
    private final Runnable open;
    private boolean down, dragging, moved;
    private float downX, downY, startX, startY;

    private final Runnable hold = new Runnable() {
        @Override
        public void run() {
            if (!down || moved) return;
            dragging = true;
            performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
            invalidate();
        }
    };

    MenuButton(Context c, SharedPreferences prefs, Runnable open) {
        super(c);
        this.prefs = prefs;
        this.open = open;
    }

    /** Coloca o botao onde foi deixado (chamado quando o tamanho da tela e conhecido). */
    void place() {
        View parent = (View) getParent();
        if (parent == null || parent.getWidth() == 0 || getWidth() == 0) return;
        float maxX = parent.getWidth() - getWidth(), maxY = parent.getHeight() - getHeight();
        setX(clamp(prefs.getFloat("menu_x", 0.5f)) * maxX);
        setY(clamp(prefs.getFloat("menu_y", 0f)) * maxY);
    }

    private static float clamp(float v) {
        return v < 0f ? 0f : v > 1f ? 1f : v;
    }

    @Override
    protected void onLayout(boolean changed, int l, int t, int rr, int b) {
        super.onLayout(changed, l, t, rr, b);
        place();
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        View parent = (View) getParent();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                down = true;
                dragging = moved = false;
                downX = e.getRawX();
                downY = e.getRawY();
                startX = getX();
                startY = getY();
                postDelayed(hold, HOLD_MS);
                invalidate();
                return true;
            case MotionEvent.ACTION_MOVE: {
                float dx = e.getRawX() - downX, dy = e.getRawY() - downY;
                if (dragging) {
                    setX(clamp((startX + dx) / Math.max(1, parent.getWidth() - getWidth())) * (parent.getWidth() - getWidth()));
                    setY(clamp((startY + dy) / Math.max(1, parent.getHeight() - getHeight())) * (parent.getHeight() - getHeight()));
                } else if (Math.hypot(dx, dy) > ViewConfiguration.get(getContext()).getScaledTouchSlop()) {
                    moved = true;
                }
                return true;
            }
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL: {
                boolean tap = e.getActionMasked() == MotionEvent.ACTION_UP && !dragging && !moved;
                if (dragging) {
                    prefs.edit().putFloat("menu_x", getX() / Math.max(1, parent.getWidth() - getWidth()))
                            .putFloat("menu_y", getY() / Math.max(1, parent.getHeight() - getHeight())).commit();
                }
                removeCallbacks(hold);
                down = dragging = false;
                invalidate();
                if (tap) open.run();
                return true;
            }
            default:
                return true;
        }
    }

    private int col(int rgb, float a) {
        float f = prefs.getInt("pad_opacity", 55) / 55f;
        int al = Math.round(Math.min(1f, Math.max(0f, a * f)) * 255f);
        return (rgb & 0x00FFFFFF) | (al << 24);
    }

    @Override
    protected void onDraw(Canvas c) {
        float h = getHeight(), w = getWidth(), in = h * 0.08f;
        r.set(in, in, w - in, h - in);
        p.setStyle(Paint.Style.FILL);
        p.setColor(dragging ? col(0x5CE1FF, 0.70f) : col(0x0E1826, down ? 0.75f : 0.52f));
        c.drawRoundRect(r, h / 2, h / 2, p);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(Math.max(2f, h * 0.06f));
        p.setColor(col(0xFFFFFF, dragging ? 1f : 0.55f));
        c.drawRoundRect(r, h / 2, h / 2, p);
        p.setStyle(Paint.Style.FILL);
        p.setTypeface(Typeface.DEFAULT_BOLD);
        p.setTextAlign(Paint.Align.CENTER);
        p.setTextSize(h * 0.36f);
        p.setColor(col(0xFFFFFF, 0.92f));
        c.drawText("MENU", w / 2, h / 2 - (p.descent() + p.ascent()) / 2f, p);
    }
}
