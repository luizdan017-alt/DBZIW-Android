package com.dbziw.game;

import android.app.Activity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.Bundle;
import android.view.Gravity;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

/** Roda o autoteste do Vulkan do aparelho (a base do renderizador Vulkan nativo) e mostra o resultado, com botao Copiar. */
public class VulkanTestActivity extends Activity implements SurfaceHolder.Callback {
    private TextView out;
    private volatile String result = "";
    private boolean started;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        Diag.install(this);
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(0xFF0A1424);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setPadding(40, 30, 40, 24);
        TextView title = new TextView(this);
        title.setText("Teste do Vulkan do aparelho");
        title.setTextColor(Color.WHITE);
        title.setTextSize(20f);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        col.addView(title);
        TextView sub = new TextView(this);
        sub.setText("Confere, com leitura dos pixels, os recursos que o renderizador Vulkan vai usar. Não mexe no jogo nem no OpenGL.");
        sub.setTextColor(0xFFB8D6EA);
        sub.setTextSize(12f);
        col.addView(sub);
        ScrollView sv = new ScrollView(this);
        out = new TextView(this);
        out.setTypeface(Typeface.MONOSPACE);
        out.setTextSize(11f);
        out.setTextColor(0xFFB0FFB0);
        out.setTextIsSelectable(true);
        out.setText("Executando os testes...");
        out.setPadding(0, 16, 0, 16);
        sv.addView(out);
        col.addView(sv, new LinearLayout.LayoutParams(-1, 0, 1f));
        LinearLayout row = new LinearLayout(this);
        Widgets.GlossyButton copy = new Widgets.GlossyButton(this, false);
        copy.setLabel("COPIAR O RESULTADO");
        copy.setTextFraction(0.36f);
        copy.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
                cm.setPrimaryClip(ClipData.newPlainText("teste do Vulkan", result));
                Toast.makeText(VulkanTestActivity.this, "Copiado", Toast.LENGTH_SHORT).show();
            }
        });
        Widgets.GlossyButton back = new Widgets.GlossyButton(this, true);
        back.setLabel("VOLTAR");
        back.setTextFraction(0.40f);
        back.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                finish();
            }
        });
        row.addView(copy, new LinearLayout.LayoutParams(0, (int) Ui.dp(this, 58), 1f));
        row.addView(back, new LinearLayout.LayoutParams(0, (int) Ui.dp(this, 58), 1f));
        col.addView(row, new LinearLayout.LayoutParams(-1, -2));
        root.addView(col, new FrameLayout.LayoutParams(-1, -1));
        /* a superficie de teste (a apresentacao na tela) fica pequena, no canto */
        SurfaceView surf = new SurfaceView(this);
        surf.getHolder().setFixedSize(320, 180);
        surf.getHolder().addCallback(this);
        root.addView(surf, new FrameLayout.LayoutParams((int) Ui.dp(this, 160), (int) Ui.dp(this, 90), Gravity.TOP | Gravity.END));
        setContentView(root);
    }

    @Override
    public void surfaceCreated(final SurfaceHolder h) {
        if (started) return;
        started = true;
        new Thread(new Runnable() {
            @Override
            public void run() {
                String r;
                try {
                    GpuDrivers.Driver drv = new GpuDrivers(getFilesDir()).selected();
                    if (drv != null) {
                        Native.setGpuDriver(getApplicationInfo().nativeLibraryDir, drv.dir.getAbsolutePath(), drv.library);
                        r = "Driver escolhido: " + drv.label() + "\n" + Native.vkSelfTest(h.getSurface());
                    } else {
                        Native.setGpuDriver(null, null, null);
                        r = "Driver escolhido: do sistema\n" + Native.vkSelfTest(h.getSurface());
                    }
                } catch (Throwable t) {
                    r = "Erro ao rodar o teste: " + t + "\n" + Diag.stack(t);
                    Diag.write(VulkanTestActivity.this, "Teste do Vulkan", t);
                }
                result = r;
                final String shown = r;
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        out.setText(shown);
                    }
                });
            }
        }, "vk-selftest").start();
    }

    @Override
    public void surfaceChanged(SurfaceHolder h, int f, int w, int hh) {
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder h) {
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (isFinishing()) android.os.Process.killProcess(android.os.Process.myPid());
    }
}
