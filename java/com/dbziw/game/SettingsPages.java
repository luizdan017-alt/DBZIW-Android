package com.dbziw.game;

import java.io.File;
import android.app.AlertDialog;
import android.content.Context;
import android.content.DialogInterface;
import android.content.SharedPreferences;
import android.graphics.Paint;
import android.media.MediaCodecInfo;
import android.media.MediaCodecList;
import android.graphics.Typeface;
import android.os.Build;
import android.widget.ImageView;
import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;

/** As opcoes das abas VIDEO, CONTROLES, DRIVER e MAIS do launcher. As opcoes do jogo (Exibicao, Extras, Jogador 1/2) sao as
 *  mesmas da tela "segure SELECT" e vao para settings.txt. */
final class SettingsPages {
    static final int PLAY = 0, VIDEO = 1, CONTROLS = 2, ABOUT = 3;

    interface Host {
        void showLog();

        void resetPad();

        void clearShaderCache();

        void openVulkanTest();

        void openDrivers();

        void editControls();

        void openLink(String url);

        void reload();
    }

    private interface Choice {
        void chosen(int idx);
    }

    private final Context context;
    private final SharedPreferences prefs;
    private final SettingsStore store;
    private final Host host;
    private LinearLayout content;

    SettingsPages(Context c, SharedPreferences prefs, SettingsStore store, Host host) {
        this.context = c;
        this.prefs = prefs;
        this.store = store;
        this.host = host;
    }

    private Context getContext() {
        return context;
    }

    /* ---------------------------------------------------------------- pecas */
    private TextView text(String s, float sp, int color, boolean bold) {
        TextView t = new TextView(getContext());
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    /** Seletor com setas: toque nas setas (ou no nome) para passar para a proxima opcao. */
    private View stepper(final String[] labels, int cur, final Choice cb) {
        Context c = getContext();
        final int[] idx = {cur};
        LinearLayout box = new LinearLayout(c);
        box.setGravity(Gravity.CENTER_VERTICAL);
        box.setBackground(Ui.rounded(0x66040C22, Ui.dp(c, 8), 0xFF2F5296, Ui.dp(c, 1)));
        final TextView left = text("◀", 14, 0xFFFFC21A, true);
        final TextView mid = text(labels[cur], 14, Ui.TEXT, true);
        final TextView rightArrow = text("▶", 14, 0xFFFFC21A, true);
        mid.setGravity(Gravity.CENTER);
        mid.setSingleLine(true);
        left.setGravity(Gravity.CENTER);
        rightArrow.setGravity(Gravity.CENTER);
        int pad = (int) Ui.dp(c, 12);
        left.setPadding(pad, (int) Ui.dp(c, 8), pad, (int) Ui.dp(c, 8));
        rightArrow.setPadding(pad, (int) Ui.dp(c, 8), pad, (int) Ui.dp(c, 8));
        View.OnClickListener next = new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                idx[0] = (idx[0] + 1) % labels.length;
                mid.setText(labels[idx[0]]);
                cb.chosen(idx[0]);
            }
        };
        left.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                idx[0] = (idx[0] + labels.length - 1) % labels.length;
                mid.setText(labels[idx[0]]);
                cb.chosen(idx[0]);
            }
        });
        rightArrow.setOnClickListener(next);
        mid.setOnClickListener(next);
        for (View v : new View[]{left, mid, rightArrow}) v.setSoundEffectsEnabled(false);
        box.addView(left);
        box.addView(mid, new LinearLayout.LayoutParams(0, -2, 1f));
        box.addView(rightArrow);
        return box;
    }

    private void divider() {
        View v = new View(getContext());
        v.setBackgroundColor(0x33FFFFFF);
        content.addView(v, new LinearLayout.LayoutParams(-1, 1));
    }

    private void sectionTitle(String s) {
        TextView t = text(s.toUpperCase(), 12, Ui.AMBER, true);
        t.setPadding(0, (int) Ui.dp(getContext(), 8), 0, (int) Ui.dp(getContext(), 4));
        content.addView(t);
    }

    private void row(String rowTitle, String help, View control) {
        Context c = getContext();
        LinearLayout r = new LinearLayout(c);
        r.setGravity(Gravity.CENTER_VERTICAL);
        r.setPadding(0, (int) Ui.dp(c, 9), 0, (int) Ui.dp(c, 9));
        LinearLayout left = new LinearLayout(c);
        left.setOrientation(LinearLayout.VERTICAL);
        left.addView(text(rowTitle, 15, Ui.TEXT, true));
        if (help != null) {
            TextView h = text(help, 11.5f, Ui.DIM, false);
            h.setPadding(0, (int) Ui.dp(c, 2), 0, 0);
            left.addView(h);
        }
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, -2, 1f);
        lp.rightMargin = (int) Ui.dp(c, 16);
        r.addView(left, lp);
        r.addView(control, new LinearLayout.LayoutParams((int) Ui.dp(c, 148), -2));
        content.addView(r);
        divider();
    }

    private void boolRow(String rowTitle, String help, final String key, boolean def) {
        boolean cur = prefs.getBoolean(key, def);
        row(rowTitle, help, stepper(new String[]{"Desligado", "Ligado"}, cur ? 1 : 0, new Choice() {
            @Override
            public void chosen(int idx) {
                prefs.edit().putBoolean(key, idx == 1).commit();
            }
        }));
    }

    private void sliderRow(String rowTitle, final String key, final int min, final int max, int def, final String unit) {
        Context c = getContext();
        LinearLayout r = new LinearLayout(c);
        r.setOrientation(LinearLayout.VERTICAL);
        r.setPadding(0, (int) Ui.dp(c, 9), 0, (int) Ui.dp(c, 9));
        LinearLayout top = new LinearLayout(c);
        top.addView(text(rowTitle, 15, Ui.TEXT, true), new LinearLayout.LayoutParams(0, -2, 1f));
        final TextView val = text(prefs.getInt(key, def) + unit, 14, Ui.AQUA, true);
        top.addView(val);
        r.addView(top);
        SeekBar sb = new SeekBar(c);
        sb.setMax(max - min);
        sb.setProgress(prefs.getInt(key, def) - min);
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
        r.addView(sb);
        content.addView(r);
        divider();
    }

    private void actionRow(String label, View.OnClickListener l) {
        Context c = getContext();
        Widgets.GlossyButton b = new Widgets.GlossyButton(c, false);
        b.setLabel(label);
        b.setTextFraction(0.34f);
        b.setOnClickListener(l);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, (int) Ui.dp(c, 54));
        lp.topMargin = (int) Ui.dp(c, 8);
        content.addView(b, lp);
    }

    /* ---------------------------------------------------------------- abas */
    private void storeSection(int i) {
        SettingsStore.Section s = store.sections[i];
        sectionTitle(s.title);
        for (final SettingsStore.Item it : s.items) {
            row(it.title, it.help, stepper(it.labels, store.index(it), new Choice() {
                @Override
                public void chosen(int idx) {
                    store.set(it, idx);
                }
            }));
        }
    }

    private void note(String s) {
        TextView t = text(s, 11.5f, Ui.DIM, false);
        t.setPadding(0, (int) Ui.dp(context, 10), 0, (int) Ui.dp(context, 4));
        content.addView(t);
    }

    private void video() {
        sectionTitle("Resolução");
        int oi = Quality.outIndex(prefs.getInt("out_size", 0));
        int si = Quality.scaleIndex(prefs.getInt("res_pct", 100));
        final TextView info = text(Quality.describe(oi, Quality.SCALES[si]), 11.5f, Ui.AQUA, false);
        row("Tamanho da imagem", "Maior = mais nítido e mais pesado. 960×544 é o padrão. Vale na próxima vez que o jogo iniciar.",
                stepper(Quality.OUT_LABELS, oi, new Choice() {
                    @Override
                    public void chosen(int idx) {
                        prefs.edit().putInt("out_size", idx).commit();
                        info.setText(Quality.describe(idx, prefs.getInt("res_pct", 100)));
                    }
                }));
        row("Escala de resolução", "Acima de 100%: bordas mais lisas e mais pesado. Abaixo: mais leve. Vale na próxima vez que o jogo iniciar.",
                stepper(Quality.scaleLabels(), si, new Choice() {
                    @Override
                    public void chosen(int idx) {
                        prefs.edit().putInt("res_pct", Quality.SCALES[idx]).commit();
                        info.setText(Quality.describe(prefs.getInt("out_size", 0), Quality.SCALES[idx]));
                    }
                }));
        content.addView(info);
        boolRow("Mostrar o FPS no jogo", "Um contador de quadros por segundo no canto da tela.", "show_fps", false);
        storeSection(0);
        sectionTitle("Vídeos (cenas)");
        note("Os vídeos do jogo são MPEG-2 e este port os decodifica por software (CPU).");
        note("Decodificador H.264: " + hardwareDecoder("video/avc"));
    }

    private static String hardwareDecoder(String mime) {
        for (MediaCodecInfo i : new MediaCodecList(MediaCodecList.ALL_CODECS).getCodecInfos()) {
            if (i.isEncoder()) continue;
            String n = i.getName();
            if (n.startsWith("OMX.google.") || n.startsWith("c2.android.")) continue;   /* os de software do Android */
            for (String t : i.getSupportedTypes()) {
                if (t.equalsIgnoreCase(mime)) return n;
            }
        }
        return "nenhum";
    }

    private void controls() {
        content.addView(new Art.Controller(context), new LinearLayout.LayoutParams(-1, (int) Ui.dp(context, 130)));
        sectionTitle("Controles na tela");
        actionRow("EDITAR OS CONTROLES", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.editControls();
            }
        });
        note("Arraste cada botão para onde quiser e ajuste tamanho, transparência e quais aparecem.");
        sliderRow("Transparência geral dos controles", "pad_opacity", 10, 100, 55, "%");
        sliderRow("Tamanho geral dos controles", "pad_size", 60, 160, 100, "%");
        boolRow("Vibração ao tocar", "Uma vibração curta quando um botão é pressionado.", "haptics", true);
        boolRow("Analógico flutuante", "O analógico aparece onde o dedo toca, dentro da zona dele.", "stick_float", false);
        boolRow("Esconder com um controle físico", "Ao usar um controle Bluetooth ou USB, os botões da tela somem.", "auto_hide", true);
        boolRow("Pausar ao abrir o menu do jogo", "O jogo fica parado enquanto o menu está aberto.", "pause_on_menu", true);
        actionRow("RESTAURAR OS CONTROLES", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.resetPad();
            }
        });
        storeSection(2);
        storeSection(3);
    }

    private void driver() {
        sectionTitle("Renderizador");
        row("Renderizador",
                "OpenGL ES é o padrão. O Vulkan é experimental: se não iniciar ou falhar, o jogo volta ao OpenGL ES (escolha Vulkan de novo para tentar outra vez).",
                stepper(new String[]{"OpenGL ES", "Vulkan"}, prefs.getBoolean("renderer_vulkan", false) ? 1 : 0, new Choice() {
                    @Override
                    public void chosen(int idx) {
                        prefs.edit().putBoolean("renderer_vulkan", idx == 1).commit();
                        new File(context.getFilesDir(), "vulkan_falhou.txt").delete();
                        new File(context.getFilesDir(), "vulkan_testando.txt").delete();
                    }
                }));
        actionRow("DRIVERS DE GPU (VULKAN)", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.openDrivers();
            }
        });
        actionRow("TESTAR O VULKAN DO APARELHO", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.openVulkanTest();
            }
        });
    }

    private void play() {
        sectionTitle("Luta");
        final int[] levels = {-1, 0, 3, 7, 11, 15};
        int at = 0;
        for (int k = 0; k < levels.length; k++) if (levels[k] == prefs.getInt("cpu_level", -1)) at = k;
        row("Dificuldade da CPU", "\"Do jogo\" mantém a escolha dos menus. As outras forçam o nível da IA em todas as lutas. Vale na próxima vez que o jogo iniciar.",
                stepper(new String[]{"Do jogo", "Muito fácil", "Fácil", "Normal", "Difícil", "Máxima"}, at, new Choice() {
                    @Override
                    public void chosen(int idx) {
                        prefs.edit().putInt("cpu_level", levels[idx]).commit();
                    }
                }));
        storeSection(1);
    }

    private void performance() {
        sectionTitle("Desempenho");
        boolRow("Usar os núcleos rápidos", "Mantém as partes pesadas do jogo nos núcleos mais rápidos (recomendado).", "big_cores", true);
        boolRow("Vídeos em outro núcleo (experimental)", "Pode reduzir os travamentos dos vídeos. Se algo ficar estranho, desligue.", "ipu_thread", false);
        boolRow("Guardar os shaders compilados", "Evita as pequenas travadas quando um efeito aparece pela primeira vez.", "shader_cache", true);
        actionRow("LIMPAR OS SHADERS GUARDADOS", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.clearShaderCache();
            }
        });
    }

    private void technical() {
        sectionTitle("Informações técnicas");
        note("Aparelho: " + Build.MANUFACTURER + " " + Build.MODEL + "  ·  Android " + Build.VERSION.RELEASE
                + "\nRenderizador escolhido: " + (prefs.getBoolean("renderer_vulkan", false) ? "Vulkan" : "OpenGL ES")
                + "\nPasta de dados: " + context.getFilesDir().getAbsolutePath());
        boolRow("Mostrar o log no jogo", "O registro de execução por cima da imagem.", "show_log", false);
        actionRow("VER O LOG DA ÚLTIMA EXECUÇÃO", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.showLog();
            }
        });
        actionRow("RESTAURAR AS CONFIGURAÇÕES DO JOGO", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                new AlertDialog.Builder(context, AlertDialog.THEME_DEVICE_DEFAULT_DARK)
                        .setTitle("Restaurar configurações")
                        .setMessage("Voltar menus, HUD, resolução, extras e trapaças ao padrão? Os saves não são tocados.")
                        .setNegativeButton("Cancelar", null)
                        .setPositiveButton("Restaurar", new DialogInterface.OnClickListener() {
                            @Override
                            public void onClick(DialogInterface d, int w) {
                                store.resetDefaults();
                                host.reload();
                            }
                        }).show();
            }
        });
    }

    private String version() {
        try {
            return context.getPackageManager().getPackageInfo(context.getPackageName(), 0).versionName;
        } catch (Exception e) {
            return "?";
        }
    }

    private void link(String title, String url, String what, boolean main) {
        TextView t = text(title, main ? 17 : 14, Ui.YELLOW, true);
        t.setPadding(0, (int) Ui.dp(context, 12), 0, 0);
        content.addView(t);
        content.addView(text(what, 12, Ui.TEXT, false));
        TextView u = text(url.replace("https://", ""), 12, Ui.DIM, false);
        u.setPaintFlags(u.getPaintFlags() | Paint.UNDERLINE_TEXT_FLAG);
        content.addView(u);
        final String go = url;
        View.OnClickListener open = new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                host.openLink(go);
            }
        };
        t.setSoundEffectsEnabled(false);
        u.setSoundEffectsEnabled(false);
        t.setOnClickListener(open);
        u.setOnClickListener(open);
    }

    private void about() {
        ImageView logo = new ImageView(context);
        logo.setImageDrawable(Ui.image(context, "art_logo"));
        content.addView(logo, new LinearLayout.LayoutParams(-1, (int) Ui.dp(context, 96)));
        note("Launcher: v" + version() + "\nJogo: Dragon Ball Z: Infinite World (PS2, USA, SLUS-21842)\nProjeto de fãs, não oficial.");
        sectionTitle("Desenvolvedora do jogo");
        content.addView(text("Dimps", 20, Ui.YELLOW, true));
        note("Dragon Ball Z: Infinite World, publicado pela Atari.");
        sectionTitle("Projeto principal do port");
        link("arielxflores / DBZ-Infinite-World-Vita", "https://github.com/arielxflores/DBZ-Infinite-World-Vita",
                "A base deste port: recompilador e runtime (AGPL-3.0).", true);
        sectionTitle("Outros repositórios");
        link("z3xox / Tenkaichi3Decomp", "https://github.com/z3xox/Tenkaichi3Decomp", "Apoio do projeto principal.", false);
        link("Rage-lab / Dragonball-Z-Infinite-World-Decomp", "https://github.com/Rage-lab/Dragonball-Z-Infinite-World-Decomp", "Nomes de funções usados pelo projeto principal.", false);
        link("dfdx047 / Tenkaichi3DecompAndroid", "https://github.com/dfdx047/Tenkaichi3DecompAndroid", "Referência para Vulkan, drivers e controles.", false);
        link("bylaws / libadrenotools", "https://github.com/bylaws/libadrenotools", "Carregamento de drivers Vulkan.", false);
    }

    void build(int page, LinearLayout into) {
        content = into;
        if (page == PLAY) play();
        else if (page == VIDEO) {
            video();
            driver();
            performance();
        } else if (page == CONTROLS) controls();
        else if (page == ABOUT) {
            about();
            technical();
        }
    }
}
