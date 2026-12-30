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
    private static final String[] TABS = {"JOGAR", "VÍDEO", "CONTROLES", "EXTRAS", "SOBRE"};

    private SharedPreferences prefs;
    private ScrollView scroll;
    private LinearLayout page;
    private final NavItem[] tabs = new NavItem[TABS.length];
    private static final int[] ICONS = {Art.BALL, Art.CLAPPER, Art.PAD, Art.STAR, Art.INFO};
    private int tab;
    private boolean land;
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
        getWindow().setStatusBarColor(0x00000000);
        getWindow().setNavigationBarColor(0xFF040B1F);
        buildUi();
        refreshIso();
    }

    @Override
    public void onConfigurationChanged(android.content.res.Configuration cfg) {
        super.onConfigurationChanged(cfg);
        buildUi();   /* retrato e paisagem tem desenhos proprios */
    }

    private void applyBars() {
        int f = View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN;
        if (land) f |= View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY;
        getWindow().getDecorView().setSystemUiVisibility(f);
    }

    @Override
    public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) applyBars();
    }

    private int statusHeight() {
        int id = getResources().getIdentifier("status_bar_height", "dimen", "android");
        return id > 0 ? getResources().getDimensionPixelSize(id) : dp(26);
    }

    private void buildUi() {
        land = getResources().getDisplayMetrics().widthPixels > getResources().getDisplayMetrics().heightPixels;
        applyBars();
        Fx.on = prefs.getBoolean("fx", true);
        FrameLayout root = new FrameLayout(this);
        root.addView(new Fx.Background(this), new FrameLayout.LayoutParams(-1, -1));
        LinearLayout screen = new LinearLayout(this);
        screen.setOrientation(land ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        root.addView(screen, new FrameLayout.LayoutParams(-1, -1));

        LinearLayout nav = new LinearLayout(this);
        nav.setOrientation(land ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL);
        nav.setBackgroundColor(0xF2040B1F);
        for (int i = 0; i < TABS.length; i++) {
            final int idx = i;
            tabs[i] = new NavItem(this, TABS[i], ICONS[i]);
            tabs[i].setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    Sfx.tap();
                    if (idx != tab) showTab(idx);
                }
            });
            nav.addView(tabs[i], land ? new LinearLayout.LayoutParams(-1, 0, 1f) : new LinearLayout.LayoutParams(0, -1, 1f));
        }

        scroll = new ScrollView(this);
        scroll.setVerticalScrollBarEnabled(false);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(col);
        page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);

        playBtn = new Widgets.GlossyButton(this, true);
        playBtn.setArt(Art.BALL);
        playBtn.setHighlight(true);
        playBtn.setTextFraction(0.38f);
        playBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                onPlay();
            }
        });

        if (land) {
            /* lateral de navegacao | arte, logo e JOGAR | pagina */
            screen.addView(nav, new LinearLayout.LayoutParams(dp(76), -1));
            LinearLayout hero = new LinearLayout(this);
            hero.setOrientation(LinearLayout.VERTICAL);
            hero.addView(new ArtView(this, 0.62f, 0.22f), new LinearLayout.LayoutParams(-1, -2));
            LinearLayout.LayoutParams ll = new LinearLayout.LayoutParams(-1, 0, 1f);
            ll.topMargin = -dp(18);
            hero.addView(logo(), ll);
            hero.addView(playBtn, margins(-1, dp(62), 20, 2));
            View gap = new View(this);
            hero.addView(gap, new LinearLayout.LayoutParams(-1, dp(10)));
            screen.addView(hero, new LinearLayout.LayoutParams(0, -1, 0.44f));
            col.addView(page, margins(-1, -2, 10, 12));
            screen.addView(scroll, new LinearLayout.LayoutParams(0, -1, 0.56f));
        } else {
            /* arte de ponta a ponta se desfazendo no fundo; logo; pagina; barra embaixo */
            col.addView(new ArtView(this, 0.66f, 0f), new LinearLayout.LayoutParams(-1, -2));
            LinearLayout.LayoutParams ll = new LinearLayout.LayoutParams(-1, dp(104));
            ll.gravity = Gravity.CENTER_HORIZONTAL;
            ll.topMargin = -dp(20);
            col.addView(logo(), ll);
            col.addView(page, margins(-1, -2, 12, 8));
            screen.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1f));
            screen.addView(nav, new LinearLayout.LayoutParams(-1, dp(66)));
        }
        setContentView(root);
        showTab(tab);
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

    private TextView label(String s, float sp, int color) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        t.setGravity(Gravity.CENTER);
        return t;
    }

    /** O logo com os aneis de energia atras. */
    private View logo() {
        FrameLayout f = new FrameLayout(this);
        f.addView(new Fx.Aura(this), new FrameLayout.LayoutParams(-1, -1));
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(dp(236), -1, Gravity.CENTER);
        f.addView(image("art_logo", ImageView.ScaleType.FIT_CENTER), lp);
        return f;
    }

    private void showTab(int i) {
        boolean changed = i != tab;
        tab = i;
        for (int k = 0; k < tabs.length; k++) tabs[k].setOn(k == i);
        page.removeAllViews();
        statusView = null;
        disc = null;
        if (i == SettingsPages.PLAY) playPage();
        else new SettingsPages(this, prefs, new SettingsStore(getFilesDir()), this).build(i, page);
        page.addView(new View(this), new LinearLayout.LayoutParams(-1, dp(20)));
        if (changed) {
            scroll.scrollTo(0, 0);
            page.setAlpha(0f);
            page.setTranslationY(dp(14));
            page.animate().alpha(1f).translationY(0f).setDuration(180).start();
        }
    }

    private void playPage() {
        if (!land) {
            if (playBtn.getParent() != null) ((android.view.ViewGroup) playBtn.getParent()).removeView(playBtn);
            page.addView(playBtn, margins(-1, dp(66), 4, 0));
        }
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(new Fx.Card(this));
        card.setPadding(dp(16), dp(18), dp(16), dp(16));
        android.util.DisplayMetrics m = getResources().getDisplayMetrics();
        int paneW = land ? (int) ((m.widthPixels - dp(76)) * 0.56f) - dp(48) : m.widthPixels - dp(52);
        int coverW = Math.min(paneW * 68 / 100, dp(236)), coverH = coverW * 1435 / 1000, discD = Math.min(paneW * 66 / 100, dp(226));
        FrameLayout art = new FrameLayout(this);
        disc = image("art_disc", ImageView.ScaleType.FIT_CENTER);
        art.addView(disc, new FrameLayout.LayoutParams(discD, discD, Gravity.RIGHT | Gravity.CENTER_VERTICAL));
        ImageView cover = image("art_cover", ImageView.ScaleType.FIT_CENTER);
        cover.setOutlineProvider(new android.view.ViewOutlineProvider() {
            @Override
            public void getOutline(View v, android.graphics.Outline o) {
                o.setRoundRect(0, 0, v.getWidth(), v.getHeight(), dp(16));
            }
        });
        cover.setClipToOutline(true);
        art.addView(cover,
                new FrameLayout.LayoutParams(coverW, coverH, Gravity.LEFT | Gravity.CENTER_VERTICAL));
        LinearLayout.LayoutParams alp = new LinearLayout.LayoutParams(Math.min(coverW + discD / 2, paneW), coverH);
        alp.gravity = Gravity.CENTER_HORIZONTAL;
        card.addView(art, alp);
        statusView = label("", 13, Ui.TEXT);
        card.addView(statusView, margins(-1, -2, 0, 10));
        Widgets.GlossyButton imp = new Widgets.GlossyButton(this, false);
        imp.setLabel("IMPORTAR ISO");
        imp.setTextFraction(0.32f);
        imp.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                pickIso();
            }
        });
        card.addView(imp, margins(-1, dp(48), 24, 8));
        page.addView(card, margins(-1, -2, 0, land ? 0 : 10));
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
        if (statusView != null) {
            statusView.setText(status);
            statusView.setTextColor(color);
        }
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
    public void mapControls() {
        startActivity(new Intent(this, MappingActivity.class));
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
