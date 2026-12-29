package com.dbziw.game;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.InputStream;
import java.util.List;

/** Drivers de GPU para o Vulkan: escolher o do sistema ou um personalizado, baixar das fontes (GitHub) ou importar um .zip. */
public class DriversActivity extends Activity {
    private static final int REQ_IMPORT = 41;

    private GpuDrivers store;
    private LinearLayout body;
    private String gpu = "";
    private DriverCatalog.Source source;
    private List<DriverCatalog.Release> releases;
    private String releasesMsg = "";
    private boolean busy;
    private DriverDownloader.Cancel cancel;
    private TextView progress;
    private int gen;   /* descarta respostas antigas quando a fonte muda */

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        Diag.install(this);
        Sfx.init(this);
        store = new GpuDrivers(getFilesDir());
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Ui.BG);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setPadding(40, 30, 40, 24);
        TextView title = new TextView(this);
        title.setText("Drivers de GPU (Vulkan)");
        title.setTextColor(Color.WHITE);
        title.setTextSize(20f);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        col.addView(title);
        ScrollView sv = new ScrollView(this);
        body = new LinearLayout(this);
        body.setOrientation(LinearLayout.VERTICAL);
        sv.addView(body);
        col.addView(sv, new LinearLayout.LayoutParams(-1, 0, 1f));
        Widgets.GlossyButton back = new Widgets.GlossyButton(this, true);
        back.setLabel("VOLTAR");
        back.setTextFraction(0.40f);
        back.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                finish();
            }
        });
        col.addView(back, new LinearLayout.LayoutParams(-1, (int) Ui.dp(this, 52)));
        root.addView(col, new FrameLayout.LayoutParams(-1, -1));
        setContentView(root);
        build();
        new Thread(new Runnable() {
            @Override
            public void run() {
                final String g = GpuInfo.name(DriversActivity.this);
                ui(new Runnable() {
                    @Override
                    public void run() {
                        gpu = g;
                        List<DriverCatalog.Source> l = DriverCatalog.forGpu(g);
                        source = l.isEmpty() ? null : l.get(0);
                        build();
                        if (source != null) loadReleases(false);
                    }
                });
            }
        }).start();
    }

    private void ui(Runnable r) {
        if (!isFinishing()) runOnUiThread(r);
    }

    private TextView text(String s, float size, int color) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(size);
        t.setTextColor(color);
        t.setPadding(0, 6, 0, 6);
        return t;
    }

    private Widgets.GlossyButton button(String label, View.OnClickListener l) {
        Widgets.GlossyButton g = new Widgets.GlossyButton(this, false);
        g.setLabel(label);
        g.setTextFraction(0.34f);
        g.setOnClickListener(l);
        return g;
    }

    private void add(View v) {
        body.addView(v, new LinearLayout.LayoutParams(-1, -2));
    }

    private void addButton(String label, View.OnClickListener l) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, (int) Ui.dp(this, 46));
        lp.topMargin = 6;
        body.addView(button(label, l), lp);
    }

    private void build() {
        body.removeAllViews();
        progress = null;
        add(text("GPU: " + (gpu.isEmpty() ? "(lendo...)" : gpu), 14f, Ui.AQUA));
        add(text("Estes drivers só valem para o Vulkan (renderizador experimental e teste do Vulkan). O OpenGL ES, padrão, usa sempre o driver do sistema.", 12f, Ui.DIM));
        String g = gpu.toLowerCase(java.util.Locale.ROOT);
        if (g.contains("mali") || g.contains("powervr")) {
            add(text("Drivers abertos para Mali e PowerVR são recentes e experimentais: cada um cobre só alguns chips e versões do Android. Teste o Vulkan antes de jogar.", 12f, Ui.AMBER));
        }
        GpuDrivers.Driver sel = store.selected();
        add(text("Driver em uso", 15f, Ui.ACCENT));
        add(driverRow(null, sel == null));
        for (GpuDrivers.Driver d : store.list()) add(driverRow(d, sel != null && sel.id.equals(d.id)));
        addButton("TESTAR O VULKAN COM ESTE DRIVER", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                startActivity(new Intent(DriversActivity.this, VulkanTestActivity.class));
            }
        });
        add(text("Baixar", 15f, Ui.ACCENT));
        if (busy) {
            progress = text("Baixando...", 13f, Ui.AMBER);
            add(progress);
            addButton("CANCELAR O DOWNLOAD", new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    if (cancel != null) cancel.flag = true;
                }
            });
        } else if (source == null) {
            add(text(gpu.isEmpty() ? "Lendo a GPU..." : "Não há fonte de download para esta GPU. Baixe o .zip do driver pelo navegador e use IMPORTAR.", 12f, Ui.DIM));
        } else {
            for (final DriverCatalog.Source s : DriverCatalog.forGpu(gpu)) {
                final boolean on = s == source;
                addButton((on ? "● " : "") + s.label.toUpperCase(), new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        source = s;
                        releases = null;
                        build();
                        loadReleases(false);
                    }
                });
            }
            if (releases == null) {
                add(text(releasesMsg.isEmpty() ? "Consultando o GitHub..." : releasesMsg, 12f, releasesMsg.isEmpty() ? Ui.DIM : Ui.RED));
            } else {
                for (final DriverCatalog.Release r : releases) {
                    add(text(r.title + "  ·  " + r.date, 13f, Ui.TEXT));
                    for (final DriverCatalog.Asset a : r.assets) {
                        addButton("BAIXAR  " + a.name + (a.size > 0 ? "  (" + (a.size + 524288) / 1048576 + " MB)" : "") + (a.shaUrl != null ? "  ✓SHA-256" : ""), new View.OnClickListener() {
                            @Override
                            public void onClick(View v) {
                                download(a);
                            }
                        });
                    }
                }
            }
            addButton("ABRIR A PÁGINA DESTA FONTE NO NAVEGADOR", new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    try {
                        startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(source.page())));
                    } catch (Throwable t) {
                        Toast.makeText(DriversActivity.this, "Sem navegador para abrir a página.", Toast.LENGTH_LONG).show();
                    }
                }
            });
        }
        addButton("IMPORTAR UM .ZIP DE DRIVER", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("*/*");
                startActivityForResult(i, REQ_IMPORT);
            }
        });
        add(text("Atenção: um driver é código de terceiros que passa a rodar dentro do jogo. Use só fontes em que você confia. O download confere o SHA-256 quando a release publica um, mas isso prova integridade, não que o driver funcione no seu aparelho: o Vulkan do aparelho continua sendo o padrão e o teste acima mostra o que vale.", 11f, Ui.FAINT));
    }

    private View driverRow(final GpuDrivers.Driver d, boolean active) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.VERTICAL);
        row.setPadding(16, 10, 16, 10);
        row.setBackground(Ui.rounded(active ? 0x33FFA52F : 0x22FFFFFF, Ui.dp(this, 10), active ? Ui.ACCENT : 0x33FFFFFF, 2f));
        row.addView(text((active ? "● " : "○ ") + (d == null ? "Driver do sistema (padrão)" : d.label()), 14f, active ? Ui.ACCENT : Ui.TEXT));
        if (!active || d != null) {
            LinearLayout acts = new LinearLayout(this);
            if (!active) {
                acts.addView(button("USAR", new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        store.select(d == null ? null : d.id);
                        build();
                    }
                }), new LinearLayout.LayoutParams(0, (int) Ui.dp(this, 42), 1f));
            }
            if (d != null) {
                acts.addView(button("APAGAR", new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        store.delete(d);
                        build();
                    }
                }), new LinearLayout.LayoutParams(0, (int) Ui.dp(this, 42), 1f));
            }
            row.addView(acts, new LinearLayout.LayoutParams(-1, -2));
        }
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.bottomMargin = 8;
        row.setLayoutParams(lp);
        return row;
    }

    private void loadReleases(final boolean refresh) {
        final DriverCatalog.Source s = source;
        final int my = ++gen;
        releasesMsg = "";
        new Thread(new Runnable() {
            @Override
            public void run() {
                List<DriverCatalog.Release> l = null;
                String msg = "";
                try {
                    l = DriverCatalog.releases(s, refresh);
                    if (l.isEmpty()) msg = "Esta fonte não tem nenhum pacote para Android nas últimas releases.";
                } catch (DriverCatalog.RateLimitException e) {
                    msg = e.getMessage() + " Baixe o .zip pelo navegador (botão abaixo) e use IMPORTAR.";
                } catch (Throwable e) {
                    msg = "Não consegui consultar o GitHub: " + e.getMessage();
                }
                final List<DriverCatalog.Release> fl = l;
                final String fm = msg;
                ui(new Runnable() {
                    @Override
                    public void run() {
                        if (my != gen || busy) return;
                        releases = fl == null || fl.isEmpty() ? null : fl;
                        releasesMsg = fm;
                        build();
                    }
                });
            }
        }).start();
    }

    private void download(final DriverCatalog.Asset a) {
        if (busy) return;
        busy = true;
        cancel = new DriverDownloader.Cancel();
        final DriverDownloader.Cancel c = cancel;
        build();
        new Thread(new Runnable() {
            @Override
            public void run() {
                String err = null;
                GpuDrivers.Driver got = null;
                File f = null;
                try {
                    f = DriverDownloader.download(new File(getCacheDir(), "drivers"), a.url, a.shaUrl, new DriverDownloader.Progress() {
                        @Override
                        public void onProgress(final long done, final long total) {
                            ui(new Runnable() {
                                @Override
                                public void run() {
                                    if (progress != null)
                                        progress.setText("Baixando " + a.name + ": " + done / 1048576 + (total > 0 ? " de " + total / 1048576 + " MB (" + done * 100 / total + "%)" : " MB"));
                                }
                            });
                        }
                    }, c);
                    GpuDrivers.Result r = store.importFile(f);
                    got = r.driver;
                    err = r.error;
                } catch (Throwable t) {
                    err = t.getMessage() == null ? t.toString() : t.getMessage();
                } finally {
                    if (f != null) f.delete();
                }
                final GpuDrivers.Driver fg = got;
                final String fe = err;
                ui(new Runnable() {
                    @Override
                    public void run() {
                        busy = false;
                        if (fg != null) {
                            store.select(fg.id);
                            Toast.makeText(DriversActivity.this, "Instalado e escolhido: " + fg.label(), Toast.LENGTH_LONG).show();
                        } else {
                            Toast.makeText(DriversActivity.this, "Falhou: " + fe, Toast.LENGTH_LONG).show();
                        }
                        build();
                    }
                });
            }
        }).start();
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req != REQ_IMPORT || res != RESULT_OK || data == null || data.getData() == null) return;
        final Uri uri = data.getData();
        new Thread(new Runnable() {
            @Override
            public void run() {
                GpuDrivers.Result r;
                try {
                    InputStream in = getContentResolver().openInputStream(uri);
                    if (in == null) throw new java.io.IOException("sem acesso ao arquivo");
                    try {
                        r = store.importStream(in);
                    } finally {
                        in.close();
                    }
                } catch (Throwable t) {
                    r = new GpuDrivers.Result(null, "Não consegui ler o arquivo: " + t.getMessage());
                }
                final GpuDrivers.Result fr = r;
                ui(new Runnable() {
                    @Override
                    public void run() {
                        if (fr.driver != null) {
                            store.select(fr.driver.id);
                            Toast.makeText(DriversActivity.this, "Importado e escolhido: " + fr.driver.label(), Toast.LENGTH_LONG).show();
                        } else {
                            Toast.makeText(DriversActivity.this, "Não importou: " + fr.error, Toast.LENGTH_LONG).show();
                        }
                        build();
                    }
                });
            }
        }).start();
    }

    @Override
    protected void onDestroy() {
        gen++;
        if (cancel != null) cancel.flag = true;
        super.onDestroy();
    }
}
