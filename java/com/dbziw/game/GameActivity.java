package com.dbziw.game;

import android.app.Activity;
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.ParcelFileDescriptor;
import android.os.Process;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.RandomAccessFile;

/** O jogo: SurfaceView 960x544 (a imagem), controles na tela e o menu de pausa. Roda no processo ":game"; ao sair,
 *  o processo termina e o launcher aparece. */
public class GameActivity extends Activity implements SurfaceHolder.Callback {
    private SharedPreferences prefs;
    private SurfaceView sv;
    private TouchOverlay pad;
    private TextView logView, fpsView;
    private MenuButton menuBtn;
    private Widgets.GlossyButton doneBtn, fpsToggle, diffItem;
    private PadEditPanel padPanel;
    private LinearLayout menu;

    private boolean nativeOk, surfaceReady, discReady, started;
    private boolean menuOpen, editing;
    private int lastFrames;
    private final Handler handler = new Handler();

    /** Mantem a SurfaceView em 960:544 no centro da tela. */
    static class FitFrame extends FrameLayout {
        private final int aw, ah;

        FitFrame(Context c, int aw, int ah) {
            super(c);
            this.aw = aw;
            this.ah = ah;
        }

        @Override
        protected void onLayout(boolean changed, int l, int t, int r, int b) {
            int w = r - l, h = b - t;
            int cw = w, ch = (int) ((long) w * ah / aw);
            if (ch > h) {
                ch = h;
                cw = (int) ((long) h * aw / ah);
            }
            int x = (w - cw) / 2, y = (h - ch) / 2;
            for (int i = 0; i < getChildCount(); i++) {
                View v = getChildAt(i);
                v.measure(MeasureSpec.makeMeasureSpec(cw, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(ch, MeasureSpec.EXACTLY));
                v.layout(x, y, x + cw, y + ch);
            }
        }
    }

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        Diag.install(this);
        Sfx.init(this);
        prefs = getSharedPreferences("iw", MODE_MULTI_PROCESS);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.BLACK);

        int oi = Quality.outIndex(prefs.getInt("out_size", 0));
        int outW = Quality.OUT[oi][0], outH = Quality.OUT[oi][1];
        FitFrame fit = new FitFrame(this, outW, outH);
        sv = new SurfaceView(this);
        sv.getHolder().setFixedSize(outW, outH);
        sv.getHolder().addCallback(this);
        fit.addView(sv);
        root.addView(fit, new FrameLayout.LayoutParams(-1, -1));

        pad = new TouchOverlay(this);
        pad.setPrefs(prefs);
        root.addView(pad, new FrameLayout.LayoutParams(-1, -1));

        fpsView = new TextView(this);
        fpsView.setTextColor(0xFFB0FFB0);
        fpsView.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        fpsView.setTextSize(13f);
        fpsView.setBackgroundColor(0x77000000);
        fpsView.setPadding(16, 4, 16, 4);
        fpsView.setVisibility(View.GONE);
        FrameLayout.LayoutParams fp = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.START);
        fp.topMargin = 12;
        fp.leftMargin = 12;
        root.addView(fpsView, fp);

        logView = new TextView(this);
        logView.setTypeface(Typeface.MONOSPACE);
        logView.setTextSize(9f);
        logView.setTextColor(0xFFB0FFB0);
        logView.setBackgroundColor(0x99000000);
        logView.setPadding(8, 4, 8, 4);
        logView.setVisibility(View.GONE);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(-1, -2, Gravity.TOP | Gravity.START);
        lp.topMargin = 56;
        root.addView(logView, lp);

        menuBtn = new MenuButton(this, prefs, new Runnable() {
            @Override
            public void run() {
                openMenu();
            }
        });
        root.addView(menuBtn, new FrameLayout.LayoutParams((int) Ui.dp(this, 92), (int) Ui.dp(this, 40), Gravity.TOP | Gravity.START));

        padPanel = new PadEditPanel(this, pad);
        padPanel.setVisibility(View.GONE);
        pad.setEditListener(padPanel);
        FrameLayout.LayoutParams pl = new FrameLayout.LayoutParams((int) Ui.dp(this, 520), -2, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        pl.bottomMargin = (int) Ui.dp(this, 8);
        root.addView(padPanel, pl);

        doneBtn = new Widgets.GlossyButton(this, true);
        doneBtn.setLabel("CONCLUIR");
        doneBtn.setTextFraction(0.46f);
        doneBtn.setVisibility(View.GONE);
        doneBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                stopEditing();
            }
        });
        FrameLayout.LayoutParams dp = new FrameLayout.LayoutParams((int) Ui.dp(this, 190), (int) Ui.dp(this, 56), Gravity.TOP | Gravity.END);
        dp.topMargin = (int) Ui.dp(this, 10);
        dp.rightMargin = (int) Ui.dp(this, 10);
        root.addView(doneBtn, dp);

        menu = new LinearLayout(this);
        menu.setOrientation(LinearLayout.VERTICAL);
        menu.setGravity(Gravity.CENTER);
        menu.setBackgroundColor(0xCC000000);
        menu.setClickable(true);
        menu.setVisibility(View.GONE);
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        int cp = (int) Ui.dp(this, 30);
        card.setPadding(cp, (int) Ui.dp(this, 22), cp, (int) Ui.dp(this, 30));
        card.setBackground(new Widgets.BezelDrawable());
        Widgets.OutlineLabel title = new Widgets.OutlineLabel(this);
        title.setText("PAUSA");
        title.setSizeFraction(0.74f);
        card.addView(title, new LinearLayout.LayoutParams(-1, (int) Ui.dp(this, 46)));
        addMenuItem(card, "CONTINUAR", true, new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                closeMenu();
            }
        });
        addMenuItem(card, "EDITAR OS CONTROLES", false, new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                startEditing();
            }
        });
        fpsToggle = addMenuItem(card, "", false, new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                prefs.edit().putBoolean("show_fps", !prefs.getBoolean("show_fps", false)).commit();
                updateFpsToggle();
                applyFpsVisibility();
            }
        });
        diffItem = addMenuItem(card, "", false, new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                Popup.list(GameActivity.this, "Difficulty", Difficulty.LABELS, Difficulty.index(prefs), new Popup.Pick() {
                    @Override
                    public void picked(int idx) {
                        prefs.edit().putInt("cpu_level", Difficulty.LEVELS[idx]).commit();
                        if (nativeOk) Native.setCpuLevel(Difficulty.LEVELS[idx]);
                        updateDiffItem();
                        Toast.makeText(GameActivity.this, "Vale a partir da próxima luta.", Toast.LENGTH_SHORT).show();
                    }
                });
            }
        });
        updateDiffItem();
        addMenuItem(card, "SAIR PARA O LAUNCHER", false, new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                finish();
            }
        });
        android.widget.ScrollView menuScroll = new android.widget.ScrollView(this);   /* cinco itens: rola em tela baixa */
        menuScroll.addView(card);
        menu.addView(menuScroll, new LinearLayout.LayoutParams((int) Ui.dp(this, 380), -2));
        root.addView(menu, new FrameLayout.LayoutParams(-1, -1));
        updateFpsToggle();

        setContentView(root);

        try {
            Native.init(getFilesDir().getAbsolutePath(), outW, outH, prefs.getInt("res_pct", 100),
                    prefs.getBoolean("big_cores", true) ? 1 : 0, prefs.getBoolean("ipu_thread", false) ? 1 : 0,
                    prefs.getBoolean("shader_cache", true) ? 1 : 0);
            if (prefs.getBoolean("renderer_vulkan", false)) {
                GpuDrivers.Driver drv = new GpuDrivers(getFilesDir()).selected();
                if (drv != null) Native.setGpuDriver(getApplicationInfo().nativeLibraryDir, drv.dir.getAbsolutePath(), drv.library);
                else Native.setGpuDriver(null, null, null);
                Native.setRenderer(1);
                vkWatch = !new File(getFilesDir(), "vulkan_falhou.txt").exists();
                if (!vkWatch) Toast.makeText(this, "O Vulkan falhou antes: usando o OpenGL ES. Desligue e ligue o Vulkan nos Ajustes para tentar de novo.", Toast.LENGTH_LONG).show();
            }
            Native.setCpuLevel(prefs.getInt("cpu_level", -1));
            nativeOk = true;
        } catch (Throwable t) {
            Toast.makeText(this, "Não foi possível carregar a biblioteca do jogo: " + t, Toast.LENGTH_LONG).show();
            finish();
            return;
        }
        String saved = prefs.getString("disc", null);
        if (saved == null || !openDisc(Uri.parse(saved))) {
            Toast.makeText(this, "Escolha a ISO no launcher.", Toast.LENGTH_LONG).show();
            finish();
            return;
        }
        applyFpsVisibility();
        maybeStart();
    }

    /* ---------------------------------------------------------------- pecas de interface */
    private Widgets.GlossyButton addMenuItem(LinearLayout card, String label, boolean primary, View.OnClickListener l) {
        Widgets.GlossyButton t = new Widgets.GlossyButton(this, primary);
        t.setLabel(label);
        t.setTextFraction(primary ? 0.46f : 0.38f);
        t.setOnClickListener(l);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, (int) Ui.dp(this, primary ? 66 : 56));
        lp.topMargin = (int) Ui.dp(this, 8);
        card.addView(t, lp);
        return t;
    }

    private void updateFpsToggle() {
        fpsToggle.setLabel(prefs.getBoolean("show_fps", false) ? "FPS NA TELA: LIGADO" : "FPS NA TELA: DESLIGADO");
    }

    private void applyFpsVisibility() {
        fpsView.setVisibility(prefs.getBoolean("show_fps", false) ? View.VISIBLE : View.GONE);
    }

    /* ---------------------------------------------------------------- menu de pausa */
    private void updateDiffItem() {
        diffItem.setLabel("DIFFICULTY: " + Difficulty.LABELS[Difficulty.index(prefs)].toUpperCase());
    }

    private void openMenu() {
        if (menuOpen) return;
        menuOpen = true;
        menu.setVisibility(View.VISIBLE);
        if (nativeOk && started && prefs.getBoolean("pause_on_menu", true)) Native.setPaused(true);
    }

    private void closeMenu() {
        menuOpen = false;
        menu.setVisibility(View.GONE);
        if (nativeOk) Native.setPaused(false);
    }

    private void startEditing() {
        editing = true;
        menu.setVisibility(View.GONE);
        menuBtn.setVisibility(View.GONE);
        doneBtn.setVisibility(View.VISIBLE);
        pad.setEdit(true);
        padPanel.refresh();
        padPanel.setVisibility(View.VISIBLE);
    }

    private void stopEditing() {
        editing = false;
        pad.setEdit(false);
        padPanel.setVisibility(View.GONE);
        doneBtn.setVisibility(View.GONE);
        menuBtn.setVisibility(View.VISIBLE);
        closeMenu();
    }

    @Override
    public void onBackPressed() {
        if (editing) stopEditing();
        else if (menuOpen) closeMenu();
        else openMenu();
    }

    /* ---------------------------------------------------------------- ISO */
    private boolean openDisc(Uri uri) {
        try {
            ParcelFileDescriptor pfd = getContentResolver().openFileDescriptor(uri, "r");
            if (pfd == null) return false;
            int fd = pfd.detachFd();
            if (Native.checkDisc(fd) != 1) {
                ParcelFileDescriptor.adoptFd(fd).close();
                return false;
            }
            Native.setDisc(fd);
            discReady = true;
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    /* ---------------------------------------------------------------- inicio e acompanhamento */
    private void maybeStart() {
        if (!nativeOk || !surfaceReady || !discReady || started) return;
        started = true;
        Native.start();
        handler.post(poll);
        handler.postDelayed(fpsTick, 1000);
    }

    private boolean vkWatch;   /* Vulkan escolhido e sem falha anterior: avisar se falhar agora */

    private final Runnable poll = new Runnable() {
        @Override
        public void run() {
            int frames = 0, state = 0;
            try {
                frames = Native.frames();
                state = Native.state();
            } catch (Throwable t) {
                /* ignora */
            }
            if (vkWatch && new File(getFilesDir(), "vulkan_falhou.txt").exists()) {
                vkWatch = false;
                Toast.makeText(GameActivity.this, "O Vulkan falhou. Se a imagem parou, feche o jogo e abra de novo: ele usa o OpenGL ES.", Toast.LENGTH_LONG).show();
            }
            if (prefs.getBoolean("show_log", false) || frames == 0) {
                logView.setText(readLog());
                logView.setVisibility(View.VISIBLE);
            } else {
                logView.setVisibility(View.GONE);
            }
            if (state == 2) {
                logView.setVisibility(View.VISIBLE);
                logView.setText("O jogo terminou.\n" + readLog());
                return;
            }
            handler.postDelayed(this, 700);
        }
    };

    private final Runnable fpsTick = new Runnable() {
        @Override
        public void run() {
            int f = 0;
            try {
                f = Native.frames();
            } catch (Throwable t) {
                /* ignora */
            }
            if (fpsView.getVisibility() == View.VISIBLE) fpsView.setText((f - lastFrames) + " FPS");
            lastFrames = f;
            handler.postDelayed(this, 1000);
        }
    };

    private String readLog() {
        File f = new File(getFilesDir(), "log.txt");
        if (!f.exists() || f.length() == 0) f = new File(getFilesDir(), "log_prev.txt");
        if (!f.exists()) return "(sem log ainda)";
        try {
            RandomAccessFile r = new RandomAccessFile(f, "r");
            long len = r.length();
            int n = (int) Math.min(len, 1400);
            byte[] buf = new byte[n];
            r.seek(len - n);
            r.readFully(buf);
            r.close();
            String s = new String(buf, "UTF-8");
            int nl = s.indexOf('\n');
            return nl >= 0 && len > n ? s.substring(nl + 1) : s;
        } catch (Exception e) {
            return "(erro ao ler o log: " + e.getMessage() + ")";
        }
    }

    /* ---------------------------------------------------------------- surface */
    @Override
    public void surfaceCreated(SurfaceHolder h) {
        surfaceReady = true;
        if (nativeOk) Native.setSurface(h.getSurface());
        maybeStart();
    }

    @Override
    public void surfaceChanged(SurfaceHolder h, int format, int w, int hh) {
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder h) {
        surfaceReady = false;
        if (nativeOk) Native.setSurface(null);
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (isFinishing()) Process.killProcess(Process.myPid());   /* as threads do jogo nao terminam sozinhas */
    }

    @Override
    public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) {
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        }
    }

    /* ---------------------------------------------------------------- controle fisico (Bluetooth / USB) */
    private static int keyBit(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_UP: return PadState.UP;
            case KeyEvent.KEYCODE_DPAD_DOWN: return PadState.DOWN;
            case KeyEvent.KEYCODE_DPAD_LEFT: return PadState.LEFT;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return PadState.RIGHT;
            case KeyEvent.KEYCODE_BUTTON_A: return PadState.CROSS;
            case KeyEvent.KEYCODE_BUTTON_B: return PadState.CIRCLE;
            case KeyEvent.KEYCODE_BUTTON_X: return PadState.SQUARE;
            case KeyEvent.KEYCODE_BUTTON_Y: return PadState.TRIANGLE;
            case KeyEvent.KEYCODE_BUTTON_L1: return PadState.L1;
            case KeyEvent.KEYCODE_BUTTON_R1: return PadState.R1;
            case KeyEvent.KEYCODE_BUTTON_L2: return PadState.L2;
            case KeyEvent.KEYCODE_BUTTON_R2: return PadState.R2;
            case KeyEvent.KEYCODE_BUTTON_START: return PadState.START;
            case KeyEvent.KEYCODE_BUTTON_SELECT: return PadState.SELECT;
            case KeyEvent.KEYCODE_BUTTON_THUMBL: return PadState.L3;
            case KeyEvent.KEYCODE_BUTTON_THUMBR: return PadState.R3;
            default: return 0;
        }
    }

    private void gamepadUsed() {
        if (prefs.getBoolean("auto_hide", true)) pad.setHidden(true);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        int bit = keyBit(e.getKeyCode());
        int src = e.getSource();
        if (bit != 0 && (src & (InputDevice.SOURCE_GAMEPAD | InputDevice.SOURCE_DPAD | InputDevice.SOURCE_JOYSTICK)) != 0) {
            if (e.getRepeatCount() == 0) {
                PadState.setPhysKey(bit, e.getAction() == KeyEvent.ACTION_DOWN);
                if (e.getAction() == KeyEvent.ACTION_DOWN) gamepadUsed();
            }
            return true;
        }
        return super.dispatchKeyEvent(e);
    }

    private static int axis(float v) {
        if (Math.abs(v) < 0.15f) return 128;
        return Math.max(0, Math.min(255, 128 + Math.round(v * 127f)));
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if ((e.getSource() & InputDevice.SOURCE_JOYSTICK) != 0 && e.getAction() == MotionEvent.ACTION_MOVE) {
            float hx = e.getAxisValue(MotionEvent.AXIS_HAT_X), hy = e.getAxisValue(MotionEvent.AXIS_HAT_Y);
            int hat = 0;
            if (hx > 0.5f) hat |= PadState.RIGHT;
            if (hx < -0.5f) hat |= PadState.LEFT;
            if (hy > 0.5f) hat |= PadState.DOWN;
            if (hy < -0.5f) hat |= PadState.UP;
            float lt = Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE));
            float rt = Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS));
            if (lt > 0.5f) hat |= PadState.L2;
            if (rt > 0.5f) hat |= PadState.R2;
            int lx = axis(e.getAxisValue(MotionEvent.AXIS_X)), ly = axis(e.getAxisValue(MotionEvent.AXIS_Y));
            int rx = axis(e.getAxisValue(MotionEvent.AXIS_Z)), ry = axis(e.getAxisValue(MotionEvent.AXIS_RZ));
            PadState.setPhysAxes(hat, lx, ly, rx, ry);
            if (hat != 0 || lx != 128 || ly != 128 || rx != 128 || ry != 128) gamepadUsed();
            return true;
        }
        return super.dispatchGenericMotionEvent(e);
    }
}
