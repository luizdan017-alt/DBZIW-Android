package com.dbziw.game;

import android.content.Context;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.view.MotionEvent;
import android.view.View;

/** Cores e pequenos auxiliares de interface. */
final class Ui {
    static final int ACCENT = 0xFFFFD21E, ACCENT_DARK = 0xFFE89A00, AQUA = 0xFFFFE135;
    static final int BG = 0xFF071634, CARD = 0xE60D2148, LINE = 0xFF2F5296, YELLOW = 0xFFFFE135,
            RED_LIGHT = 0xFFE52A1E, RED_DARK = 0xFF98090B;
    static final int PANEL = 0xF20D2148, TEXT = 0xFFFFFFFF, DIM = 0xB3FFFFFF, FAINT = 0x66FFFFFF;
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
