package com.dbziw.game;

import android.app.Dialog;
import android.content.Context;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/** Janelas de escolha e de confirmacao no tema do app (cabecalho vermelho, cartao azul-marinho, marca dourada). */
final class Popup {
    interface Pick {
        void picked(int index);
    }

    private Popup() {}

    private static int dp(Context c, float v) {
        return Math.round(Ui.dp(c, v));
    }

    private static TextView text(Context c, String s, float sp, int color, boolean bold) {
        TextView t = new TextView(c);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    private static LinearLayout frame(Context c, Dialog d, String title) {
        LinearLayout box = new LinearLayout(c);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setBackground(Ui.rounded(0xFF0B1A3D, dp(c, 18), 0xFFD99A1E, dp(c, 2)));
        box.setPadding(dp(c, 2), dp(c, 2), dp(c, 2), dp(c, 10));
        TextView head = text(c, title.toUpperCase(), 15, 0xFFFFFFFF, true);
        head.setLetterSpacing(0.06f);
        head.setGravity(Gravity.CENTER);
        head.setPadding(dp(c, 16), dp(c, 13), dp(c, 16), dp(c, 13));
        android.graphics.drawable.GradientDrawable g = Ui.vertical(0xFFE8301F, 0xFF7E0709, 0);
        float r = dp(c, 16);
        g.setCornerRadii(new float[]{r, r, r, r, 0, 0, 0, 0});
        head.setBackground(g);
        box.addView(head);
        d.requestWindowFeature(Window.FEATURE_NO_TITLE);
        return box;
    }

    private static void show(Context c, Dialog d, View content) {
        d.setContentView(content);
        Window w = d.getWindow();
        w.setBackgroundDrawable(new ColorDrawable(0));
        int screen = c.getResources().getDisplayMetrics().widthPixels;
        w.setDimAmount(0.7f);
        d.show();
        w.setLayout(Math.min(screen - dp(c, 40), dp(c, 380)), -2);
    }

    private static TextView button(Context c, String s, int fill, int stroke) {
        TextView b = text(c, s, 14, 0xFFFFFFFF, true);
        b.setGravity(Gravity.CENTER);
        b.setPadding(dp(c, 12), dp(c, 11), dp(c, 12), dp(c, 11));
        b.setBackground(Ui.rounded(fill, dp(c, 10), stroke, dp(c, 1)));
        b.setClickable(true);
        b.setSoundEffectsEnabled(false);
        Ui.pressable(b);
        return b;
    }

    static void list(Context c, String title, String[] labels, int current, final Pick pick) {
        final Dialog d = new Dialog(c);
        LinearLayout box = frame(c, d, title);
        LinearLayout rows = new LinearLayout(c);
        rows.setOrientation(LinearLayout.VERTICAL);
        rows.setPadding(dp(c, 10), dp(c, 8), dp(c, 10), dp(c, 4));
        for (int i = 0; i < labels.length; i++) {
            final int idx = i;
            boolean on = i == current;
            LinearLayout row = new LinearLayout(c);
            row.setGravity(Gravity.CENTER_VERTICAL);
            row.setPadding(dp(c, 14), dp(c, 12), dp(c, 14), dp(c, 12));
            row.setBackground(Ui.rounded(on ? 0xFF1B3577 : 0x00000000, dp(c, 10), on ? 0xFFFFC21A : 0x22FFFFFF, dp(c, 1)));
            row.addView(text(c, labels[i], 15, 0xFFFFFFFF, on), new LinearLayout.LayoutParams(0, -2, 1f));
            row.addView(text(c, on ? "◆" : "◇", 16, on ? 0xFFFFC21A : 0xFF6C84C0, false));
            row.setClickable(true);
            row.setSoundEffectsEnabled(false);
            row.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    Sfx.tap();
                    d.dismiss();
                    pick.picked(idx);
                }
            });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.bottomMargin = dp(c, 6);
            rows.addView(row, lp);
        }
        ScrollView sv = new ScrollView(c);
        sv.addView(rows);
        box.addView(sv, new LinearLayout.LayoutParams(-1, 0, 1f));
        TextView cancel = button(c, "CANCELAR", 0xFF132A5E, 0xFF3A62B0);
        cancel.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                Sfx.tap();
                d.dismiss();
            }
        });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.setMargins(dp(c, 10), 0, dp(c, 10), 0);
        box.addView(cancel, lp);
        /* lista longa ou tela baixa (paisagem): a janela nao passa de 85% da altura e rola */
        int max = c.getResources().getDisplayMetrics().heightPixels * 85 / 100;
        int need = dp(c, 120) + labels.length * dp(c, 56);
        show(c, d, box);
        if (need > max) d.getWindow().setLayout(d.getWindow().getAttributes().width, max);
        else sv.setLayoutParams(new LinearLayout.LayoutParams(-1, -2));
    }

    static void confirm(Context c, String title, String message, String yes, final Runnable ok) {
        final Dialog d = new Dialog(c);
        LinearLayout box = frame(c, d, title);
        TextView m = text(c, message, 14, 0xFFD6E0FF, false);
        m.setPadding(dp(c, 18), dp(c, 16), dp(c, 18), dp(c, 16));
        box.addView(m);
        LinearLayout row = new LinearLayout(c);
        row.setPadding(dp(c, 10), 0, dp(c, 10), 0);
        TextView no = button(c, "CANCELAR", 0xFF132A5E, 0xFF3A62B0), y = button(c, yes.toUpperCase(), 0xFFB5140F, 0xFFFFC21A);
        no.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                Sfx.tap();
                d.dismiss();
            }
        });
        y.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                Sfx.tap();
                d.dismiss();
                ok.run();
            }
        });
        LinearLayout.LayoutParams a = new LinearLayout.LayoutParams(0, -2, 1f), b = new LinearLayout.LayoutParams(0, -2, 1f);
        a.rightMargin = dp(c, 8);
        row.addView(no, a);
        row.addView(y, b);
        box.addView(row);
        show(c, d, box);
    }
}
