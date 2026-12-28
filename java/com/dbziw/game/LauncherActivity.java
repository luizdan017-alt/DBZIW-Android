package com.dbziw.game;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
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

import java.io.File;

/** Launcher em retrato: arte no topo, logo, abas (JOGAR, VIDEO, CONTROLES, DRIVER, MAIS), botao dourado e o cartao do disco,
 *  com a capa e o disco girando. O jogo roda em outro processo. */
public class LauncherActivity extends Activity implements SettingsPages.Host {
    private static final int REQ_ISO = 2001;
    private static final String[] TABS = {"JOGAR", "VÍDEO", "CONTROLES", "SOBRE"};

    private SharedPreferences prefs;
    private ScrollView scroll;
    private LinearLayout page;
    private final Widgets.GlossyButton[] tabs = new Widgets.GlossyButton[TABS.length];
    private static final int[] ICONS = {Art.BALL, Art.CLAPPER, Art.PAD, Art.INFO};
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
        prefs = getSharedPreferences("iw", MODE_MULTI_PROCESS);
        if (b != null) tab = b.getInt("tab", 0);
        getWindow().setStatusBarColor(0x00000000);
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
        getWindow().setNavigationBarColor(Ui.BG);

        /* fundo fixo; conteudo rolavel; barra de abas fixa embaixo */
        FrameLayout root = new FrameLayout(this);
        root.addView(new Art.Background(this), new FrameLayout.LayoutParams(-1, -1));
        LinearLayout screen = new LinearLayout(this);
        screen.setOrientation(LinearLayout.VERTICAL);
        root.addView(screen, new FrameLayout.LayoutParams(-1, -1));
        scroll = new ScrollView(this);
        scroll.setVerticalScrollBarEnabled(false);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(col);
        col.addView(header(), new LinearLayout.LayoutParams(-1, -2));
        page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        col.addView(page, margins(-1, -2, 10, 4));
        screen.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1f));
        screen.addView(tabBar(), new LinearLayout.LayoutParams(-1, dp(56)));
        setContentView(root);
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

    /** O banner inteiro abaixo da barra de status, sem nada por cima dos personagens (so os ultimos pontos da borda de baixo
     *  se desfazem no azul); o logo vem depois, fora da imagem. */
    private View header() {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        int id = getResources().getIdentifier("status_bar_height", "dimen", "android");
        int status = id > 0 ? getResources().getDimensionPixelSize(id) : dp(26);
        int h = getResources().getDisplayMetrics().widthPixels * 941 / 1672;   /* a proporcao do banner */
        FrameLayout pic = new FrameLayout(this);
        pic.addView(image("art_banner", ImageView.ScaleType.FIT_XY), new FrameLayout.LayoutParams(-1, h));
        View down = new View(this);
        down.setBackground(new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[]{0x00071634, Ui.BG}));
        pic.addView(down, new FrameLayout.LayoutParams(-1, dp(12), Gravity.BOTTOM));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, h);
        lp.topMargin = status;
        box.addView(pic, lp);
        LinearLayout.LayoutParams ll = new LinearLayout.LayoutParams(dp(230), dp(96));
        ll.gravity = Gravity.CENTER_HORIZONTAL;
        ll.topMargin = -h / 14;
        box.addView(image("art_logo", ImageView.ScaleType.FIT_CENTER), ll);
        return box;
    }

    private Widgets.GlossyButton button(String text, int icon, boolean red, View.OnClickListener l) {
        Widgets.GlossyButton b = new Widgets.GlossyButton(this, red);
        b.setLabel(text);
        b.setArt(icon);
        b.setOnClickListener(l);
        return b;
    }

    private View.OnClickListener goTo(final int i) {
        return new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                if (i != tab) showTab(i);
            }
        };
    }

    private View tabBar() {
        LinearLayout bar = new LinearLayout(this);
        bar.setBackgroundColor(0xFF040B1F);
        bar.setPadding(dp(2), dp(3), dp(2), dp(3));
        for (int i = 0; i < TABS.length; i++) {
            tabs[i] = button(TABS[i], Art.NONE, false, goTo(i));
            tabs[i].setTextFraction(0.34f);
            bar.addView(tabs[i], new LinearLayout.LayoutParams(0, -1, i == 2 ? 1.3f : 1f));
        }
        return bar;
    }

    private void showTab(int i) {
        boolean changed = i != tab;
        tab = i;
        for (int k = 0; k < tabs.length; k++) tabs[k].setHighlight(k == i);
        page.removeAllViews();
        playBtn = null;
        statusView = null;
        disc = null;
        if (i == SettingsPages.PLAY) playPage();
        else {
            Widgets.GlossyButton title = button(TABS[i], ICONS[i], true, null);
            title.setTextFraction(0.40f);
            title.setClickable(false);
            title.setEnabled(false);
            page.addView(title, margins(-1, dp(52), 20, 0));
            page.addView(pageCard(i), margins(-1, -2, 0, 2));
        }
        View end = new View(this);
        page.addView(end, new LinearLayout.LayoutParams(-1, dp(40)));
        if (changed) {
            scroll.scrollTo(0, 0);
            page.setAlpha(0f);
            page.setTranslationY(dp(14));
            page.animate().alpha(1f).translationY(0f).setDuration(180).start();
        }
    }

    private LinearLayout pageCard(int i) {
        LinearLayout card = card();
        new SettingsPages(this, prefs, new SettingsStore(getFilesDir()), this).build(i, card);
        return card;
    }

    private LinearLayout card() {
        LinearLayout c = new LinearLayout(this);
        c.setOrientation(LinearLayout.VERTICAL);
        c.setBackground(Ui.rounded(Ui.CARD, dp(18), Ui.LINE, dp(1)));
        c.setPadding(dp(16), dp(14), dp(16), dp(16));
        return c;
    }

    private void playPage() {
        playBtn = button("JOGAR", Art.BALL, true, new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                onPlay();
            }
        });
        playBtn.setHighlight(true);
        LinearLayout row = new LinearLayout(this);
        row.addView(playBtn, new LinearLayout.LayoutParams(0, -1, 1.15f));
        row.addView(button("VÍDEO", Art.CLAPPER, false, goTo(SettingsPages.VIDEO)), new LinearLayout.LayoutParams(0, -1, 1f));
        page.addView(row, margins(-1, dp(62), 0, 0));
        LinearLayout row2 = new LinearLayout(this);
        row2.addView(button("CONTROLES", Art.PAD, false, goTo(SettingsPages.CONTROLS)), new LinearLayout.LayoutParams(0, -1, 1.15f));
        row2.addView(button("SOBRE", Art.INFO, false, goTo(SettingsPages.ABOUT)), new LinearLayout.LayoutParams(0, -1, 1f));
        page.addView(row2, margins(-1, dp(56), 0, 2));

        LinearLayout card = card();
        FrameLayout art = new FrameLayout(this);
        int coverW = dp(156), coverH = coverW * 1435 / 1000, discD = dp(170);
        disc = image("art_disc", ImageView.ScaleType.FIT_CENTER);
        art.addView(disc, new FrameLayout.LayoutParams(discD, discD, Gravity.RIGHT | Gravity.CENTER_VERTICAL));
        art.addView(image("art_cover", ImageView.ScaleType.FIT_CENTER),
                new FrameLayout.LayoutParams(coverW, coverH, Gravity.LEFT | Gravity.CENTER_VERTICAL));
        LinearLayout.LayoutParams alp = new LinearLayout.LayoutParams(Math.min(coverW + discD * 6 / 10,
                getResources().getDisplayMetrics().widthPixels - dp(52)), coverH);
        alp.gravity = Gravity.CENTER_HORIZONTAL;
        card.addView(art, alp);
        statusView = label("", 13, Ui.TEXT, 0f);
        card.addView(statusView, margins(-1, -2, 0, 10));
        card.addView(button("IMPORTAR ISO", Art.NONE, false, new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                pickIso();
            }
        }), margins(-1, dp(50), 20, 8));
        page.addView(card, margins(-1, -2, 0, 8));
        page.addView(pageCard(SettingsPages.PLAY), margins(-1, -2, 0, 8));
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
        String status, button = "JOGAR";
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
            button = "OUTRA ISO";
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
        if (res != RESULT_OK || data == null || data.getData() == null) return;
        Uri u = data.getData();
        if (req != REQ_ISO) return;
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
        File[] fs = new File(getFilesDir(), "shaders").listFiles();
        if (fs != null) {
            for (File f : fs) {
                if (f.getName().endsWith(".bin") && f.delete()) n++;
            }
        }
        Toast.makeText(this, n + " shader(s) removido(s). Serão preparados de novo no próximo jogo.", Toast.LENGTH_LONG).show();
    }

    @Override
    public void editControls() {
        startActivity(new Intent(this, ControlsEditorActivity.class));
    }

    @Override
    public void openLink(String url) {
        try {
            startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
        } catch (Throwable t) {
            Toast.makeText(this, url, Toast.LENGTH_LONG).show();
        }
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
        showTab(tab);   /* o jogo pode ter mudado settings.txt */
        Diag.showCrashIfAny(this);
    }
}
