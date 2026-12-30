package com.dbziw.game;

import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.ColorStateList;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.os.Build;
import android.view.Gravity;
import android.view.View;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

import java.io.File;

/** As paginas VIDEO, CONTROLES, EXTRAS e SOBRE: cartoes por assunto; chave para o que liga e desliga, lista para escolhas.
 *  As opcoes do jogo (as mesmas da tela "segure SELECT") vao para settings.txt. */
final class SettingsPages {
    static final int PLAY = 0, VIDEO = 1, CONTROLS = 2, EXTRAS = 3, ABOUT = 4;

    interface Host {
        void showLog();

        void resetPad();

        void clearShaderCache();

        void openVulkanTest();

        void openDrivers();

        void reload();

        void editControls();

        void mapControls();

        void openLink(String url);
    }

    private interface Choice {
        void chosen(int idx);
    }

    private final Context context;
    private final SharedPreferences prefs;
    private final SettingsStore store;
    private final Host host;
    private LinearLayout page, body;

    SettingsPages(Context c, SharedPreferences prefs, SettingsStore store, Host host) {
        this.context = c;
        this.prefs = prefs;
        this.store = store;
        this.host = host;
    }

    private int dp(float v) {
        return Math.round(Ui.dp(context, v));
    }

    private TextView text(String s, float sp, int color, boolean bold) {
        TextView t = new TextView(context);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    /* ---------------------------------------------------------------- pecas */

    /** Um cartao com titulo (barra vermelha ao lado). Se "open" for falso, comeca fechado e o titulo abre e fecha. */
    private void card(String title, final boolean collapsible) {
        LinearLayout card = new LinearLayout(context);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(new Fx.Card(context));
        card.setPadding(dp(18), dp(8), dp(18), dp(10));
        LinearLayout head = new LinearLayout(context);
        head.setGravity(Gravity.CENTER_VERTICAL);
        head.setMinimumHeight(dp(44));
        View mark = new View(context);
        mark.setBackground(Ui.rounded(0xFFE0261B, dp(2), 0, 0));
        head.addView(mark, new LinearLayout.LayoutParams(dp(4), dp(18)));
        TextView t = text(title.toUpperCase(), 13, 0xFFFFFFFF, true);
        t.setLetterSpacing(0.08f);
        t.setPadding(dp(10), 0, 0, 0);
        head.addView(t, new LinearLayout.LayoutParams(0, -2, 1f));
        card.addView(head);
        final LinearLayout inner = new LinearLayout(context);
        inner.setOrientation(LinearLayout.VERTICAL);
        card.addView(inner);
        if (collapsible) {
            final TextView chevron = text("▼", 12, 0xFFFFC21A, true);
            head.addView(chevron);
            inner.setVisibility(View.GONE);
            head.setSoundEffectsEnabled(false);
            head.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    boolean show = inner.getVisibility() != View.VISIBLE;
                    Sfx.tap();
                    inner.setVisibility(show ? View.VISIBLE : View.GONE);
                    chevron.setText(show ? "▲" : "▼");
                }
            });
        }
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.bottomMargin = dp(12);
        page.addView(card, lp);
        body = inner;
    }

    private void divider() {
        if (body.getChildCount() == 0) return;
        View v = new View(context);
        v.setBackgroundColor(0x1FFFFFFF);
        body.addView(v, new LinearLayout.LayoutParams(-1, 1));
    }

    private LinearLayout texts(String title, String help) {
        LinearLayout col = new LinearLayout(context);
        col.setOrientation(LinearLayout.VERTICAL);
        col.addView(text(title, 15, 0xFFFFFFFF, false));
        if (help != null) {
            TextView h = text(help, 12, 0xFF9FB2DD, false);
            h.setPadding(0, dp(3), 0, 0);
            col.addView(h);
        }
        return col;
    }

    private LinearLayout row(String title, String help) {
        divider();
        LinearLayout r = new LinearLayout(context);
        r.setGravity(Gravity.CENTER_VERTICAL);
        r.setMinimumHeight(dp(52));
        r.setPadding(0, dp(9), 0, dp(9));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, -2, 1f);
        lp.rightMargin = dp(12);
        r.addView(texts(title, help), lp);
        body.addView(r);
        return r;
    }

    private void toggle(String title, String help, boolean on, final Choice cb) {
        LinearLayout r = row(title, help);
        final Switch s = new Switch(context);
        int[][] st = {{android.R.attr.state_checked}, {}};
        s.setThumbTintList(new ColorStateList(st, new int[]{0xFFFFFFFF, 0xFFB8C4E0}));
        s.setTrackTintList(new ColorStateList(st, new int[]{0xFFE0261B, 0xFF4A5C8C}));
        s.setChecked(on);
        s.setSoundEffectsEnabled(false);
        s.setOnCheckedChangeListener(new android.widget.CompoundButton.OnCheckedChangeListener() {
            @Override
            public void onCheckedChanged(android.widget.CompoundButton b, boolean v) {
                Sfx.tap();
                cb.chosen(v ? 1 : 0);
            }
        });
        r.addView(s);
        r.setSoundEffectsEnabled(false);
        r.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                s.toggle();
            }
        });
    }

    private void prefToggle(String title, String help, final String key, boolean def) {
        toggle(title, help, prefs.getBoolean(key, def), new Choice() {
            @Override
            public void chosen(int v) {
                prefs.edit().putBoolean(key, v == 1).commit();
            }
        });
    }

    /** O valor atual numa caixa; o toque abre a lista de opcoes. */
    private void select(final String title, String help, final String[] labels, int cur, final Choice cb) {
        LinearLayout r = row(title, help);
        final int[] at = {cur};
        final TextView value = text(labels[cur] + "  ▾", 13, 0xFFFFFFFF, true);
        value.setGravity(Gravity.CENTER);
        value.setPadding(dp(10), dp(8), dp(10), dp(8));
        value.setMaxWidth(dp(150));
        value.setBackground(Ui.rounded(0xFF132A5E, dp(8), 0xFF3A62B0, dp(1)));
        r.addView(value);
        r.setSoundEffectsEnabled(false);
        r.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                Sfx.tap();
                Popup.list(context, title, labels, at[0], new Popup.Pick() {
                    @Override
                    public void picked(int which) {
                        at[0] = which;
                        value.setText(labels[which] + "  ▾");
                        cb.chosen(which);
                    }
                });
            }
        });
    }

    private void slider(String title, final String key, final int min, final int max, int def, final String unit) {
        divider();
        LinearLayout r = new LinearLayout(context);
        r.setOrientation(LinearLayout.VERTICAL);
        r.setPadding(0, dp(9), 0, dp(9));
        LinearLayout top = new LinearLayout(context);
        top.addView(text(title, 15, 0xFFFFFFFF, false), new LinearLayout.LayoutParams(0, -2, 1f));
        final TextView val = text(prefs.getInt(key, def) + unit, 14, 0xFFFFC21A, true);
        top.addView(val);
        r.addView(top);
        SeekBar sb = new SeekBar(context);
        sb.setMax(max - min);
        sb.setProgress(prefs.getInt(key, def) - min);
        sb.setProgressTintList(ColorStateList.valueOf(0xFFE0261B));
        sb.setThumbTintList(ColorStateList.valueOf(0xFFFFC21A));
        sb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar s, int p, boolean user) {
                val.setText((p + min) + unit);
                if (user) prefs.edit().putInt(key, p + min).commit();
            }

            @Override
            public void onStartTrackingTouch(SeekBar s) {
            }

            @Override
            public void onStopTrackingTouch(SeekBar s) {
                prefs.edit().putInt(key, s.getProgress() + min).commit();
            }
        });
        r.addView(sb, new LinearLayout.LayoutParams(-1, dp(34)));
        body.addView(r);
    }

    private void action(String label, View.OnClickListener l) {
        Widgets.GlossyButton b = new Widgets.GlossyButton(context, false);
        b.setLabel(label);
        b.setTextFraction(0.34f);
        b.setOnClickListener(l);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, dp(50));
        lp.topMargin = dp(6);
        lp.bottomMargin = dp(2);
        body.addView(b, lp);
    }

    private void note(String s) {
        TextView t = text(s, 12.5f, 0xFF9FB2DD, false);
        t.setPadding(0, dp(4), 0, dp(8));
        t.setLineSpacing(0, 1.15f);
        body.addView(t);
    }

    /** Uma secao do settings.txt: o que so tem Ligado/Desligado vira chave. */
    private void storeRows(int section) {
        for (final SettingsStore.Item it : store.sections[section].items) {
            final boolean two = it.labels.length == 2 && (it.labels[0].equals("Ligado") || it.labels[1].equals("Ligado"));
            if (two) {
                final int onIndex = it.labels[0].equals("Ligado") ? 0 : 1;
                toggle(it.title, it.help, store.index(it) == onIndex, new Choice() {
                    @Override
                    public void chosen(int v) {
                        store.set(it, v == 1 ? onIndex : 1 - onIndex);
                    }
                });
            } else {
                select(it.title, it.help, it.labels, store.index(it), new Choice() {
                    @Override
                    public void chosen(int idx) {
                        store.set(it, idx);
                    }
                });
            }
        }
    }

    /* ---------------------------------------------------------------- paginas */
    private void video() {
        card("Imagem", false);
        int oi = Quality.outIndex(prefs.getInt("out_size", 0));
        int si = Quality.scaleIndex(prefs.getInt("res_pct", 100));
        final TextView[] info = new TextView[1];
        select("Tamanho da imagem", "Maior = mais nítido e mais pesado.", Quality.OUT_LABELS, oi, new Choice() {
            @Override
            public void chosen(int idx) {
                prefs.edit().putInt("out_size", idx).commit();
                info[0].setText(Quality.describe(idx, prefs.getInt("res_pct", 100)));
            }
        });
        select("Escala de resolução", "Acima de 100%: bordas mais lisas. Abaixo: mais leve.", Quality.scaleLabels(), si, new Choice() {
            @Override
            public void chosen(int idx) {
                prefs.edit().putInt("res_pct", Quality.SCALES[idx]).commit();
                info[0].setText(Quality.describe(prefs.getInt("out_size", 0), Quality.SCALES[idx]));
            }
        });
        info[0] = text(Quality.describe(oi, Quality.SCALES[si]), 12, 0xFFFFC21A, false);
        info[0].setPadding(0, 0, 0, dp(8));
        body.addView(info[0]);
        prefToggle("Mostrar o FPS no jogo", null, "show_fps", false);

        card("Exibição", false);
        storeRows(0);

        card("Renderizador", false);
        select("API gráfica", "O Vulkan é experimental: se falhar, o jogo volta ao OpenGL ES.", new String[]{"OpenGL ES", "Vulkan"},
                prefs.getBoolean("renderer_vulkan", false) ? 1 : 0, new Choice() {
                    @Override
                    public void chosen(int idx) {
                        prefs.edit().putBoolean("renderer_vulkan", idx == 1).commit();
                        new File(context.getFilesDir(), "vulkan_falhou.txt").delete();
                        new File(context.getFilesDir(), "vulkan_testando.txt").delete();
                    }
                });
        action("DRIVERS DE GPU", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.openDrivers();
            }
        });
        action("TESTAR O VULKAN", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.openVulkanTest();
            }
        });

        card("Avançado", true);
        toggle("Efeitos animados do launcher", "Desligue para poupar bateria.", prefs.getBoolean("fx", true), new Choice() {
            @Override
            public void chosen(int v) {
                prefs.edit().putBoolean("fx", v == 1).commit();
                Fx.on = v == 1;
                host.reload();
            }
        });
        prefToggle("Usar os núcleos rápidos", "Recomendado.", "big_cores", true);
        prefToggle("Vídeos em outro núcleo", "Experimental. Se algo ficar estranho, desligue.", "ipu_thread", false);
        prefToggle("Guardar os shaders compilados", "Evita travadas quando um efeito aparece pela primeira vez.", "shader_cache", true);
        action("LIMPAR SHADERS", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.clearShaderCache();
            }
        });
    }

    private void controls() {
        card("Controles na tela", false);
        android.graphics.drawable.Drawable pic = Ui.image(context, "art_pad");
        if (pic != null) {   /* a imagem vem da arte privada; sem ela, o desenho */
            ImageView iv = new ImageView(context);
            iv.setScaleType(ImageView.ScaleType.FIT_CENTER);
            iv.setImageDrawable(pic);
            body.addView(iv, new LinearLayout.LayoutParams(-1, dp(190)));
        } else {
            body.addView(new Art.Controller(context), new LinearLayout.LayoutParams(-1, dp(120)));
        }
        action("EDITAR OS CONTROLES", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.editControls();
            }
        });
        note("Arraste cada botão e escolha tamanho, transparência e quais aparecem.");

        card("Controle físico", false);
        action("MAPEAMENTO DOS BOTÕES", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.mapControls();
            }
        });
        note("USB ou Bluetooth. Cada controle guarda o seu mapeamento; vale ao iniciar o jogo.");

        card("Aparência", false);
        slider("Transparência geral", "pad_opacity", 10, 100, 55, "%");
        slider("Tamanho geral", "pad_size", 60, 160, 100, "%");

        card("Comportamento", false);
        prefToggle("Vibração ao tocar", null, "haptics", true);
        prefToggle("Analógico flutuante", "Aparece onde o dedo toca.", "stick_float", false);
        prefToggle("Esconder com controle físico", "Bluetooth ou USB.", "auto_hide", true);
        prefToggle("Pausar ao abrir o menu", null, "pause_on_menu", true);
        action("RESTAURAR OS CONTROLES", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.resetPad();
            }
        });
    }

    private void extras() {
        card("Luta", false);
        select("Dificuldade da CPU", "\"Do jogo\" mantém a escolha dos menus. Também muda pelo botão MENU durante o jogo.",
                Difficulty.LABELS, Difficulty.index(prefs), new Choice() {
                    @Override
                    public void chosen(int idx) {
                        prefs.edit().putInt("cpu_level", Difficulty.LEVELS[idx]).commit();
                    }
                });
        card("Conteúdo e efeitos", false);
        storeRows(1);
        card("Trapaças: jogador 1 (você)", true);
        storeRows(2);
        card("Trapaças: jogador 2 (oponente)", true);
        storeRows(3);
    }

    private void link(final String title, final String url, String what) {
        divider();
        LinearLayout col = texts(title, what);
        col.setPadding(0, dp(9), 0, dp(9));
        TextView u = text(url.replace("https://", ""), 11.5f, 0xFF7FB2FF, false);
        u.setPaintFlags(u.getPaintFlags() | Paint.UNDERLINE_TEXT_FLAG);
        col.addView(u);
        col.setSoundEffectsEnabled(false);
        col.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                Sfx.tap();
                host.openLink(url);
            }
        });
        body.addView(col);
    }

    private String version() {
        try {
            return context.getPackageManager().getPackageInfo(context.getPackageName(), 0).versionName;
        } catch (Exception e) {
            return "?";
        }
    }

    private void about() {
        card("Dragon Ball Z: Infinite World", false);
        ImageView logo = new ImageView(context);
        logo.setImageDrawable(Ui.image(context, "art_logo"));
        body.addView(logo, new LinearLayout.LayoutParams(-1, dp(88)));
        note("Launcher v" + version() + "\nPS2, versão USA (SLUS-21842)\nDesenvolvedora: Dimps  ·  Publicação: Atari\nProjeto de fãs, não oficial.");

        card("Créditos e repositórios", false);
        link("arielxflores / DBZ-Infinite-World-Vita", "https://github.com/arielxflores/DBZ-Infinite-World-Vita",
                "Projeto principal: a base deste port (AGPL-3.0).");
        link("z3xox / Tenkaichi3Decomp", "https://github.com/z3xox/Tenkaichi3Decomp", "Apoio do projeto principal.");
        link("Rage-lab / Dragonball-Z-Infinite-World-Decomp", "https://github.com/Rage-lab/Dragonball-Z-Infinite-World-Decomp", "Nomes de funções.");
        link("dfdx047 / Tenkaichi3DecompAndroid", "https://github.com/dfdx047/Tenkaichi3DecompAndroid", "Referência para Vulkan, drivers e controles.");
        link("bylaws / libadrenotools", "https://github.com/bylaws/libadrenotools", "Drivers Vulkan.");

        card("Informações técnicas", false);
        note(Build.MANUFACTURER + " " + Build.MODEL + "  ·  Android " + Build.VERSION.RELEASE
                + "\nRenderizador: " + (prefs.getBoolean("renderer_vulkan", false) ? "Vulkan" : "OpenGL ES")
                + "\nDados: " + context.getFilesDir().getAbsolutePath());
        prefToggle("Mostrar o log no jogo", null, "show_log", false);
        action("VER O ÚLTIMO LOG", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.showLog();
            }
        });
        action("RESTAURAR OPÇÕES DO JOGO", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                Popup.confirm(context, "Restaurar opções", "Voltar exibição, extras e trapaças ao padrão? Os saves não são tocados.", "Restaurar", new Runnable() {
                    @Override
                    public void run() {
                        store.resetDefaults();
                        host.reload();
                    }
                });
            }
        });
    }

    void build(int which, LinearLayout into) {
        page = into;
        if (which == VIDEO) video();
        else if (which == CONTROLS) controls();
        else if (which == EXTRAS) extras();
        else if (which == ABOUT) about();
    }
}
