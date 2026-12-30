package com.dbziw.game;

import android.app.ActivityManager;
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.SystemClock;
import android.system.Os;
import android.system.OsConstants;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.View;

import java.io.BufferedReader;
import java.io.FileReader;

/** Medidor de RAM (do aparelho), CPU (do jogo) e GPU em circulos. Arrasta com um dedo; pinca ou MENU mudam o tamanho.
 *  A GPU depende de o Android deixar o app ler o contador do driver; sem isso aparece N/D. */
final class MeterView extends View {
    static final float MIN = 0.6f, MAX = 2f;
    private static final String[] GPU_FILES = {"/sys/class/kgsl/kgsl-3d0/gpu_busy_percentage", "/sys/class/kgsl/kgsl-3d0/gpubusy",
            "/sys/kernel/gpu/gpu_busy", "/sys/class/misc/mali0/device/utilization"};

    private final SharedPreferences prefs;
    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF oval = new RectF();
    private final Handler ui = new Handler();
    private final ScaleGestureDetector pinch;
    private HandlerThread thread;
    private Handler worker;
    private volatile int ram = -1, cpu = -1, gpu = -1;
    private long lastTicks = -1, lastTime;
    private float scale, grabX, grabY;
    private boolean dragging;

    MeterView(Context c, SharedPreferences pr) {
        super(c);
        prefs = pr;
        scale = Math.max(MIN, Math.min(MAX, pr.getFloat("meter_scale", 1f)));
        pinch = new ScaleGestureDetector(c, new ScaleGestureDetector.SimpleOnScaleGestureListener() {
            @Override
            public boolean onScale(ScaleGestureDetector d) {
                setMeterScale(scale * d.getScaleFactor());
                return true;
            }
        });
    }

    float meterScale() {
        return scale;
    }

    void setMeterScale(float s) {
        scale = Math.max(MIN, Math.min(MAX, s));
        requestLayout();
        invalidate();
    }

    void saveScale() {
        prefs.edit().putFloat("meter_scale", scale).commit();
    }

    void start() {
        if (thread != null) return;
        lastTicks = -1;
        thread = new HandlerThread("meter", android.os.Process.THREAD_PRIORITY_BACKGROUND);
        thread.start();
        final Handler h = new Handler(thread.getLooper());
        worker = h;
        h.post(new Runnable() {
            @Override
            public void run() {
                sample();
                ui.post(new Runnable() {
                    @Override
                    public void run() {
                        invalidate();
                    }
                });
                h.postDelayed(this, 1000);
            }
        });
    }

    void stop() {
        if (thread == null) return;
        worker.removeCallbacksAndMessages(null);
        thread.quit();
        thread = null;
    }

    private static String line(String path) {
        try {
            BufferedReader r = new BufferedReader(new FileReader(path));
            try {
                return r.readLine();
            } finally {
                r.close();
            }
        } catch (Exception e) {
            return null;
        }
    }

    private void sample() {
        ActivityManager.MemoryInfo mi = new ActivityManager.MemoryInfo();
        ((ActivityManager) getContext().getSystemService(Context.ACTIVITY_SERVICE)).getMemoryInfo(mi);
        ram = mi.totalMem > 0 ? (int) ((mi.totalMem - mi.availMem) * 100 / mi.totalMem) : -1;

        String st = line("/proc/self/stat");
        long ticks = st == null ? -1 : SysStats.cpuTicks(st), now = SystemClock.elapsedRealtime();
        long hz = Os.sysconf(OsConstants._SC_CLK_TCK), cores = Os.sysconf(OsConstants._SC_NPROCESSORS_CONF);
        if (ticks >= 0 && lastTicks >= 0 && now > lastTime && hz > 0 && cores > 0)
            cpu = (int) Math.min(100, (ticks - lastTicks) * 100000 / (hz * cores * (now - lastTime)));
        lastTicks = ticks;
        lastTime = now;

        int g = -1;
        for (String f : GPU_FILES) {
            String t = line(f);
            if (t != null) g = SysStats.gpuPercent(t, f.endsWith("/gpubusy"));
            if (g >= 0) break;
        }
        gpu = g;
    }

    @Override
    protected void onMeasure(int ws, int hs) {
        int d = Math.round(Ui.dp(getContext(), 56) * scale);
        setMeasuredDimension(d * 3, d);
    }

    @Override
    protected void onDraw(Canvas c) {
        float d = getHeight();
        ring(c, 0, d, "RAM", ram, 0xFF5CE1FF);
        ring(c, d, d, "CPU", cpu, 0xFFFFC21A);
        ring(c, 2 * d, d, "GPU", gpu, 0xFF7CFF6B);
    }

    private void ring(Canvas c, float x, float d, String name, int v, int color) {
        float cx = x + d / 2, cy = d / 2, r = d * 0.42f;
        p.setStyle(Paint.Style.FILL);
        p.setColor(0x990E1826);
        c.drawCircle(cx, cy, d * 0.48f, p);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(d * 0.08f);
        p.setColor(0x44FFFFFF);
        c.drawCircle(cx, cy, r, p);
        if (v >= 0) {
            oval.set(cx - r, cy - r, cx + r, cy + r);
            p.setColor(v >= 90 ? 0xFFFF5A5A : color);
            c.drawArc(oval, -90, v * 3.6f, false, p);
        }
        p.setStyle(Paint.Style.FILL);
        p.setTextAlign(Paint.Align.CENTER);
        p.setTypeface(Typeface.DEFAULT_BOLD);
        p.setColor(0xFFFFFFFF);
        p.setTextSize(d * 0.23f);
        c.drawText(v >= 0 ? v + "%" : "N/D", cx, cy + d * 0.03f, p);
        p.setTextSize(d * 0.16f);
        p.setColor(color);
        c.drawText(name, cx, cy + d * 0.23f, p);
    }

    /** Coloca o medidor na posicao guardada (fracao da tela). */
    @Override
    protected void onLayout(boolean changed, int l, int t, int r, int b) {
        super.onLayout(changed, l, t, r, b);
        View parent = (View) getParent();
        if (parent == null || dragging) return;
        setX(clamp(prefs.getFloat("meter_x", 1f)) * Math.max(0, parent.getWidth() - getWidth()));
        setY(clamp(prefs.getFloat("meter_y", 0f)) * Math.max(0, parent.getHeight() - getHeight()));
    }

    private static float clamp(float v) {
        return v < 0f ? 0f : v > 1f ? 1f : v;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        View parent = (View) getParent();
        pinch.onTouchEvent(e);
        float maxX = Math.max(1, parent.getWidth() - getWidth()), maxY = Math.max(1, parent.getHeight() - getHeight());
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                dragging = true;
                grabX = e.getRawX() - getX();
                grabY = e.getRawY() - getY();
                break;
            case MotionEvent.ACTION_POINTER_DOWN:
                dragging = false;   /* dois dedos: so o tamanho muda */
                break;
            case MotionEvent.ACTION_MOVE:
                if (dragging && e.getPointerCount() == 1) {
                    setX(clamp((e.getRawX() - grabX) / maxX) * maxX);
                    setY(clamp((e.getRawY() - grabY) / maxY) * maxY);
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                if (dragging) prefs.edit().putFloat("meter_x", getX() / maxX).putFloat("meter_y", getY() / maxY).commit();
                dragging = false;
                saveScale();
                break;
            default:
                break;
        }
        return true;
    }
}
