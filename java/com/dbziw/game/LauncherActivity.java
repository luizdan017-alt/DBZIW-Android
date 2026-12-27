package com.dbziw.game;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.animation.Animation;
import android.view.animation.LinearInterpolator;
import android.view.animation.RotateAnimation;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

/** Launcher em retrato: arte no topo, logo, abas (JOGAR, VIDEO, CONTROLES, DRIVER, MAIS), botao dourado e o cartao do disco,
 *  com a capa e o disco girando. O jogo roda em outro processo. */
public class LauncherActivity extends Activity implements SettingsPages.Host {
    private static final int REQ_ISO = 2001;
    private static final String[] TABS = {"JOGAR", "VÍDEO", "CONTROLES", "DRIVER", "MAIS"};

    private SharedPreferences prefs;
    private ScrollView scroll;
    private LinearLayout page;
    private final TextView[] tabs = new TextView[TABS.length];
    private int tab;
    private Widgets.GlossyButton playBtn;
    private TextView statusView;
    private ImageView disc;
    private int isoCode = -1;   /* -2 verificando, -1 sem ISO, depois os codigos de IsoInfo */
    private IsoInfo iso;
    private long lastPlay;

    private int dp(float v) {
        return Math.round(Ui.dp(this, v));
    }

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        Diag.install(this);
        Sfx.init(this);
        prefs = getSharedPreferences("iw", MODE_MULTI_PROCESS);
        if (b != null) tab = b.getInt("tab", 0);
        getWindow().setStatusBarColor(Ui.BG);
        getWindow().setNavigationBarColor(Ui.BG);

        scroll = new ScrollView(this);
        scroll.setBackgroundColor(Ui.BG);
        scroll.setVerticalScrollBarEnabled(false);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(col);
        col.addView(header(), new LinearLayout.LayoutParams(-1, -2));
        col.addView(tabBar(), margins(-1, dp(58), 14, 10));
        page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        col.addView(page, margins(-1, -2, 14, 12));
        setContentView(scroll);
        showTab(tab);
        refreshIso();
    }

    private LinearLayout.LayoutParams margins(int w, int h, int side, int top) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(w, h);
        lp.setMargins(dp(side), dp(top), dp(side), 0);
        return lp;
    }

    private ImageView image(String name, ImageView.ScaleType type) {
        ImageView v = new ImageView(this);
        v.setScaleType(type);
        v.setImageDrawable(Ui.image(this, name));
        return v;
    }

    private TextView label(String s, float sp, int color, float spacing) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        t.setLetterSpacing(spacing);
        t.setGravity(Gravity.CENTER);
        return t;
    }

    /** Arte que se desfaz no fundo, com o logo por cima e o subtitulo. */
    private View header() {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        FrameLayout hero = new FrameLayout(this);
        hero.addView(image("ic_fg", ImageView.ScaleType.CENTER_CROP), new FrameLayout.LayoutParams(-1, -1));
        View fade = new View(this);
        fade.setBackground(new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[]{0x00000000, 0x22000000, Ui.BG}));
        hero.addView(fade, new FrameLayout.LayoutParams(-1, -1));
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(dp(270), dp(120), Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        hero.addView(image("art_logo", ImageView.ScaleType.FIT_CENTER), lp);
        int h = Math.min(getResources().getDisplayMetrics().widthPixels * 3 / 4, dp(330));
        box.addView(hero, new LinearLayout.LayoutParams(-1, h));
        box.addView(label("PORT NATIVO PARA ANDROID", 12, 0xFFB9A57A, 0.3f), margins(-1, -2, 0, 6));
        return box;
    }

    private View tabBar() {
        LinearLayout bar = new LinearLayout(this);
        bar.setBackground(Ui.rounded(Ui.CARD, dp(18), Ui.LINE, dp(1)));
        bar.setPadding(dp(3), dp(3), dp(3), dp(3));
        for (int i = 0; i < TABS.length; i++) {
            final int idx = i;
            TextView t = label(TABS[i], 13, Ui.TEXT, 0f);
            t.setTypeface(Typeface.SERIF, Typeface.BOLD);
            t.setSingleLine(true);
            t.setClickable(true);
            t.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    Sfx.nav();
                    if (idx != tab) showTab(idx);
                }
            });
            Ui.pressable(t);
            tabs[i] = t;
            /* CONTROLES e a palavra mais comprida: fica com mais espaco */
            bar.addView(t, new LinearLayout.LayoutParams(0, -1, i == 2 ? 1.45f : 1f));
        }
        return bar;
    }

    private void showTab(int i) {
        tab = i;
        for (int k = 0; k < tabs.length; k++) {
            boolean on = k == i;
            tabs[k].setTextColor(on ? 0xFF1A1408 : Ui.TEXT);
            tabs[k].setBackground(on ? Ui.vertical(Ui.GOLD_LIGHT, Ui.GOLD_DARK, dp(15)) : null);
        }
        page.removeAllViews();
        playBtn = null;
        statusView = null;
        disc = null;
        if (i == 0) playPage();
        else {
            LinearLayout card = card();
            new SettingsPages(this, prefs, new SettingsStore(getFilesDir()), this).build(i, card);
            page.addView(card, margins(-1, -2, 0, 0));
        }
        View end = new View(this);
        page.addView(end, new LinearLayout.LayoutParams(-1, dp(20)));
    }

    private LinearLayout card() {
        LinearLayout c = new LinearLayout(this);
        c.setOrientation(LinearLayout.VERTICAL);
        c.setBackground(Ui.rounded(Ui.CARD, dp(18), Ui.LINE, dp(1)));
        c.setPadding(dp(16), dp(14), dp(16), dp(16));
        return c;
    }

    private void playPage() {
        playBtn = new Widgets.GlossyButton(this, true);
        playBtn.setTextFraction(0.34f);
        playBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                onPlay();
            }
        });
        page.addView(playBtn, margins(-1, dp(68), 0, 0));

        LinearLayout card = card();
        FrameLayout art = new FrameLayout(this);
        int coverW = dp(132), coverH = dp(180), discD = dp(122);
        disc = image("art_disc", ImageView.ScaleType.FIT_CENTER);
        FrameLayout.LayoutParams dlp = new FrameLayout.LayoutParams(discD, discD, Gravity.CENTER);
        dlp.leftMargin = dp(110);   /* metade do disco fica atras da capa */
        art.addView(disc, dlp);
        FrameLayout.LayoutParams clp = new FrameLayout.LayoutParams(coverW, coverH, Gravity.CENTER);
        clp.rightMargin = dp(50);
        art.addView(image("art_cover", ImageView.ScaleType.FIT_CENTER), clp);
        card.addView(art, new LinearLayout.LayoutParams(-1, dp(190)));
        card.addView(label("DISCO DO JOGO", 13, Ui.ACCENT, 0.2f), margins(-1, -2, 0, 10));
        statusView = label("", 14, Ui.TEXT, 0f);
        card.addView(statusView, margins(-1, -2, 0, 6));
        Widgets.GlossyButton importBtn = new Widgets.GlossyButton(this, false);
        importBtn.setLabel("Importar ISO");
        importBtn.setTextFraction(0.32f);
        importBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                pickIso();
            }
        });
        card.addView(importBtn, margins(-1, dp(56), 0, 12));
        page.addView(card, margins(-1, -2, 0, 12));
        startSpin();
        render();
    }

    private void startSpin() {
        if (disc == null) return;
        RotateAnimation spin = new RotateAnimation(0f, 360f, Animation.RELATIVE_TO_SELF, 0.5f, Animation.RELATIVE_TO_SELF, 0.5f);
        spin.setDuration(9000);
        spin.setRepeatCount(Animation.INFINITE);
        spin.setInterpolator(new LinearInterpolator());
        disc.startAnimation(spin);
    }

    /* ---------------------------------------------------------------- ISO */
    private void refreshIso() {
        final String s = prefs.getString("disc", null);
        iso = null;
        isoCode = s == null ? -1 : -2;
        render();
        if (s == null) return;
        new Thread(new Runnable() {
            @Override
            public void run() {
                final IsoInfo r = IsoInfo.check(getContentResolver(), Uri.parse(s));
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        iso = r;
                        isoCode = r.code;
                        render();
                    }
                });
            }
        }).start();
    }

    private void render() {
        if (playBtn == null) return;
        String status, button = "J O G A R";
        int color = Ui.TEXT;
        if (isoCode == -1) {
            status = "Importe a ISO do jogo (versão USA) para jogar.";
            button = "ESCOLHER ISO";
        } else if (isoCode == -2 || iso == null) {
            status = "Verificando o disco...";
        } else if (isoCode == IsoInfo.OK) {
            status = "Seu disco está pronto para jogar.\n" + iso.name;
        } else {
            status = iso.name + "\n" + iso.detail;
            color = Ui.RED;
            button = "ESCOLHER OUTRA ISO";
        }
        statusView.setText(status);
        statusView.setTextColor(color);
        playBtn.setLabel(button);
        playBtn.setAlpha(isoCode == -2 ? 0.65f : 1f);
    }

    private void pickIso() {
        try {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
            startActivityForResult(i, REQ_ISO);
        } catch (Throwable t) {
            Diag.showError(this, "Abrir o seletor de arquivos", t);
        }
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req != REQ_ISO || res != RESULT_OK || data == null || data.getData() == null) return;
        Uri u = data.getData();
        try {
            getContentResolver().takePersistableUriPermission(u, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (Exception e) {
            /* sem permissao persistente: vale nesta sessao */
        }
        prefs.edit().putString("disc", u.toString()).commit();
        refreshIso();
    }

    private void onPlay() {
        long now = System.currentTimeMillis();
        if (now - lastPlay < 1200) return;
        lastPlay = now;
        try {
            if (isoCode == IsoInfo.OK) startActivity(new Intent(this, GameActivity.class));
            else if (isoCode != -2) pickIso();
        } catch (Throwable t) {
            Diag.showError(this, "Iniciar o jogo", t);
        }
    }

    /* ---------------------------------------------------------------- acoes das abas */
    @Override
    public void reload() {
        showTab(tab);
    }

    @Override
    public void showLog() {
        Diag.showLog(this);
    }

    @Override
    public void resetPad() {
        SharedPreferences.Editor ed = prefs.edit();
        ed.remove(TouchOverlay.PREF_LAYOUT);
        for (int g = 0; g < 6; g++) {
            ed.remove("pos_" + g + "_x");
            ed.remove("pos_" + g + "_y");
        }
        ed.commit();
        Toast.makeText(this, "Controles restaurados ao padrão", Toast.LENGTH_SHORT).show();
    }

    @Override
    public void clearShaderCache() {
        int n = 0;
        java.io.File[] fs = new java.io.File(getFilesDir(), "shaders").listFiles();
        if (fs != null) {
            for (java.io.File f : fs) {
                if (f.getName().endsWith(".bin") && f.delete()) n++;
            }
        }
        Toast.makeText(this, n + " shader(s) removido(s). Serão preparados de novo no próximo jogo.", Toast.LENGTH_LONG).show();
    }

    @Override
    public void openDrivers() {
        try {
            startActivity(new Intent(this, DriversActivity.class));
        } catch (Throwable t) {
            Diag.showError(this, "Abrir os drivers de GPU", t);
        }
    }

    @Override
    public void openVulkanTest() {
        try {
            startActivity(new Intent(this, VulkanTestActivity.class));
        } catch (Throwable t) {
            Diag.showError(this, "Abrir o teste do Vulkan", t);
        }
    }

    /* ---------------------------------------------------------------- ciclo de vida */
    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putInt("tab", tab);
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (tab == 0) startSpin();
        else showTab(tab);   /* o jogo pode ter mudado settings.txt */
        Diag.showCrashIfAny(this);
    }
}
