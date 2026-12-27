package com.dbziw.game;

import android.content.Context;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.view.MotionEvent;
import android.view.View;

/** Cores e pequenos auxiliares de interface. */
final class Ui {
    static final int ACCENT = 0xFFE0B45C, ACCENT_DARK = 0xFFB08640, AQUA = 0xFFE9CF8E;
    static final int BG = 0xFF0E0C09, CARD = 0xFF19160F, LINE = 0xFF4A4232, GOLD_LIGHT = 0xFFF0DCAA, GOLD_DARK = 0xFFB08C4C;
    static final int PANEL = 0xF219160F, TEXT = 0xFFF6EEDD, DIM = 0xB3FFFFFF, FAINT = 0x66FFFFFF;
    static final int GREEN = 0xFF6EE696, RED = 0xFFFF6B6B, AMBER = 0xFFFFC857;

    private Ui() {}

    static float dp(Context c, float v) {
        return v * c.getResources().getDisplayMetrics().density;
    }

    static GradientDrawable rounded(int fill, float radius, int strokeColor, float strokePx) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setCornerRadius(radius);
        if (strokePx > 0) g.setStroke(Math.max(1, Math.round(strokePx)), strokeColor);
        return g;
    }

    static GradientDrawable vertical(int top, int bottom, float radius) {
        GradientDrawable g = new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[]{top, bottom});
        g.setCornerRadius(radius);
        return g;
    }

    /** Imagem dos recursos pelo nome (sem precisar de R.java). */
    static Drawable image(Context c, String name) {
        int id = c.getResources().getIdentifier(name, "drawable", c.getPackageName());
        return id == 0 ? null : c.getResources().getDrawable(id);
    }

    /** Feedback de toque: o item encolhe um pouco enquanto pressionado (o clique continua funcionando). */
    static void pressable(View v) {
        v.setOnTouchListener(new View.OnTouchListener() {
            @Override
            public boolean onTouch(View view, MotionEvent e) {
                int a = e.getActionMasked();
                if (a == MotionEvent.ACTION_DOWN) view.animate().scaleX(0.96f).scaleY(0.96f).setDuration(80).start();
                else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL)
                    view.animate().scaleX(1f).scaleY(1f).setDuration(120).start();
                return false;
            }
        });
    }
}
