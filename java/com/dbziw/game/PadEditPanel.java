package com.dbziw.game;

import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.View;
import android.widget.CheckBox;
import android.widget.CompoundButton;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;

/** O painel do modo de edicao dos controles: tamanho, transparencia e visibilidade do controle escolhido, restaurar, e uma fileira
 *  com todos os controles para mostrar ou ocultar com um toque. Fica na metade da tela oposta ao controle escolhido. */
final class PadEditPanel extends LinearLayout implements TouchOverlay.EditListener {
    private static final int SCALE_MIN = Math.round(PadLayout.MIN_SCALE * 100), SCALE_MAX = Math.round(PadLayout.MAX_SCALE * 100);

    private final TouchOverlay pad;
    private final TextView title, sizeLabel, opLabel, hint;
    private final CheckBox showBox;
    private final SeekBar sizeBar, opBar;
    private final TextView[] chips = new TextView[PadLayout.N];
    private boolean updating;

    PadEditPanel(Context c, TouchOverlay overlay) {
        super(c);
        pad = overlay;
        setOrientation(VERTICAL);
        int pd = (int) Ui.dp(c, 12);
        setPadding(pd, (int) Ui.dp(c, 8), pd, (int) Ui.dp(c, 10));
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(0xE60A1424);
        bg.setCornerRadius(Ui.dp(c, 14));
        bg.setStroke(2, 0x66FFE066);
        setBackground(bg);
        setClickable(true);   /* nao deixa o toque passar para o overlay por tras */

        LinearLayout head = new LinearLayout(c);
        head.setGravity(Gravity.CENTER_VERTICAL);
        title = label(c, "", 16f, 0xFFFFE066, true);
        head.addView(title, new LayoutParams(0, -2, 1f));
        showBox = new CheckBox(c);
        showBox.setText("Mostrar");
        showBox.setTextColor(Color.WHITE);
        showBox.setOnCheckedChangeListener(new CompoundButton.OnCheckedChangeListener() {
            @Override
            public void onCheckedChanged(CompoundButton b, boolean on) {
                if (updating || pad.selected() < 0) return;
                pad.layout().get(pad.selected()).visible = on;
                pad.layoutChanged(true);
                refresh();
            }
        });
        head.addView(showBox);
        addView(head, new LayoutParams(-1, -2));

        hint = label(c, "Toque num botão na tela para escolher, ou use a fileira abaixo.", 12f, 0xFFB8D6EA, false);
        addView(hint);

        sizeLabel = label(c, "", 13f, Color.WHITE, false);
        addView(sizeLabel);
        sizeBar = new SeekBar(c);
        sizeBar.setMax(SCALE_MAX - SCALE_MIN);
        sizeBar.setOnSeekBarChangeListener(new Bar() {
            @Override
            void changed(int value) {
                pad.layout().get(pad.selected()).scale = (SCALE_MIN + value) / 100f;
            }
        });
        addView(sizeBar, new LayoutParams(-1, -2));
        opLabel = label(c, "", 13f, Color.WHITE, false);
        addView(opLabel);
        opBar = new SeekBar(c);
        opBar.setMax(PadLayout.MAX_OPACITY - PadLayout.MIN_OPACITY);
        opBar.setOnSeekBarChangeListener(new Bar() {
            @Override
            void changed(int value) {
                pad.layout().get(pad.selected()).opacity = PadLayout.MIN_OPACITY + value;
            }
        });
        addView(opBar, new LayoutParams(-1, -2));

        LinearLayout acts = new LinearLayout(c);
        acts.addView(button(c, "RESTAURAR ESTE", new OnClickListener() {
            @Override
            public void onClick(View v) {
                pad.resetSelected();
            }
        }), new LayoutParams(0, (int) Ui.dp(c, 38), 1f));
        acts.addView(button(c, "RESTAURAR TUDO", new OnClickListener() {
            @Override
            public void onClick(View v) {
                pad.resetPositions();
                refresh();
            }
        }), new LayoutParams(0, (int) Ui.dp(c, 38), 1f));
        addView(acts, new LayoutParams(-1, -2));

        HorizontalScrollView hs = new HorizontalScrollView(c);
        hs.setHorizontalScrollBarEnabled(false);
        LinearLayout row = new LinearLayout(c);
        for (int k = 0; k < PadLayout.N; k++) {
            final int ctl = k;
            TextView t = new TextView(c);
            t.setText(PadLayout.LABEL[k]);
            t.setTextSize(12f);
            t.setTypeface(Typeface.DEFAULT_BOLD);
            t.setGravity(Gravity.CENTER);
            t.setPadding((int) Ui.dp(c, 10), 0, (int) Ui.dp(c, 10), 0);
            t.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    PadLayout.Item i = pad.layout().get(ctl);
                    i.visible = !i.visible;
                    pad.layoutChanged(true);
                    pad.select(ctl);
                    refresh();
                }
            });
            chips[k] = t;
            LayoutParams lp = new LayoutParams(-2, (int) Ui.dp(c, 34));
            lp.rightMargin = (int) Ui.dp(c, 6);
            row.addView(t, lp);
        }
        hs.addView(row);
        LayoutParams hl = new LayoutParams(-1, -2);
        hl.topMargin = (int) Ui.dp(c, 6);
        addView(hs, hl);
        addView(label(c, "Cada botão da fileira liga ou desliga aquele controle.", 11f, 0xFF8FB0C8, false));
        refresh();
    }

    private abstract class Bar implements SeekBar.OnSeekBarChangeListener {
        abstract void changed(int value);

        @Override
        public void onProgressChanged(SeekBar s, int v, boolean user) {
            if (updating || !user || pad.selected() < 0) return;
            changed(v);
            pad.layoutChanged(false);
            refreshLabels();
        }

        @Override
        public void onStartTrackingTouch(SeekBar s) {
        }

        @Override
        public void onStopTrackingTouch(SeekBar s) {
            pad.layoutChanged(true);
        }
    }

    private static TextView label(Context c, String s, float size, int color, boolean bold) {
        TextView t = new TextView(c);
        t.setText(s);
        t.setTextSize(size);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setPadding(0, 2, 0, 2);
        return t;
    }

    private static TextView button(Context c, String s, OnClickListener l) {
        TextView t = label(c, s, 12f, Color.WHITE, true);
        t.setGravity(Gravity.CENTER);
        GradientDrawable g = new GradientDrawable();
        g.setColor(0x44FFFFFF);
        g.setCornerRadius(Ui.dp(c, 10));
        t.setBackground(g);
        t.setOnClickListener(l);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, -1, 1f);
        lp.setMargins(0, 4, 8, 4);
        t.setLayoutParams(lp);
        return t;
    }

    private void refreshLabels() {
        int sel = pad.selected();
        if (sel < 0) return;
        PadLayout.Item i = pad.layout().get(sel);
        sizeLabel.setText("Tamanho: " + Math.round(i.scale * 100) + "%");
        opLabel.setText("Transparência (quanto aparece): " + i.opacity + "%");
    }

    /** Poe nos controles do painel os valores do controle escolhido. */
    void refresh() {
        updating = true;
        int sel = pad.selected();
        boolean has = sel >= 0;
        title.setText(has ? PadLayout.NAME[sel] : "Editar os controles");
        hint.setVisibility(has ? GONE : VISIBLE);
        showBox.setEnabled(has);
        sizeBar.setEnabled(has);
        opBar.setEnabled(has);
        sizeLabel.setVisibility(has ? VISIBLE : GONE);
        opLabel.setVisibility(has ? VISIBLE : GONE);
        sizeBar.setVisibility(has ? VISIBLE : GONE);
        opBar.setVisibility(has ? VISIBLE : GONE);
        showBox.setVisibility(has ? VISIBLE : GONE);
        if (has) {
            PadLayout.Item i = pad.layout().get(sel);
            showBox.setChecked(i.visible);
            sizeBar.setProgress(Math.max(0, Math.min(sizeBar.getMax(), Math.round(i.scale * 100) - SCALE_MIN)));
            opBar.setProgress(Math.max(0, Math.min(opBar.getMax(), i.opacity - PadLayout.MIN_OPACITY)));
            refreshLabels();
        }
        for (int k = 0; k < PadLayout.N; k++) {
            boolean vis = pad.layout().get(k).visible;
            GradientDrawable g = new GradientDrawable();
            g.setCornerRadius(Ui.dp(getContext(), 17));
            g.setColor(vis ? 0xAA1E88B0 : 0x55222B36);
            g.setStroke(k == sel ? 4 : 1, k == sel ? 0xFFFFE066 : 0x55FFFFFF);
            chips[k].setBackground(g);
            chips[k].setTextColor(vis ? Color.WHITE : 0xFF8896A3);
        }
        updating = false;
    }

    /* ------------------------------------------------------------ TouchOverlay.EditListener */
    @Override
    public void onSelected(int ctl) {
        refresh();
        if (ctl >= 0 && getLayoutParams() instanceof FrameLayout.LayoutParams) {
            /* a metade da tela oposta ao controle, para nao tapar o que se esta mexendo */
            float cy = pad.layout().cy(ctl, pad.getWidth(), pad.getHeight(), pad.globalScale());
            FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) getLayoutParams();
            int g = (cy > pad.getHeight() / 2f ? Gravity.TOP : Gravity.BOTTOM) | Gravity.CENTER_HORIZONTAL;
            if (lp.gravity != g) {
                lp.gravity = g;
                setLayoutParams(lp);
            }
        }
    }

    @Override
    public void onLayoutChanged() {
        refresh();
    }
}
