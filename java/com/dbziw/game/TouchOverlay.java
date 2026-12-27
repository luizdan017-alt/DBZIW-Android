package com.dbziw.game;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.DashPathEffect;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;

/**
 * Controles na tela. Cada controle (direcional, dois analogicos, quatro botoes, L1/L2/R1/R2, L3/R3, Select, Start) tem posicao,
 * tamanho, transparencia e visibilidade proprios (PadLayout). Multitoque; o dedo pode deslizar de um botao para outro. O analogico
 * pode ser fixo ou flutuante. No modo de edicao: arrastar move, pinca redimensiona, e o painel (PadEditPanel) ajusta o resto.
 */
public class TouchOverlay extends View {
    static final String PREF_LAYOUT = "pad_layout_v2";

    interface EditListener {
        /** O controle selecionado mudou (-1 = nenhum). */
        void onSelected(int ctl);

        /** Algo do layout mudou por gesto (arrastar, pinca): o painel atualiza os valores. */
        void onLayoutChanged();
    }

    private static final int WHITE = 0xFFFFFF, BLACK = 0x000000, AQUA = 0x5CE1FF, GOLD = 0xFFE066;
    private static final int C_TRI = 0x4CD08A, C_CIR = 0xFF5A5F, C_CRO = 0x5B9DFF, C_SQU = 0xFF8AD0;

    private PadLayout layout = new PadLayout();
    private SharedPreferences prefs;
    private int masterPct = 55;      /* "Transparencia dos controles": 55 = como desenhado */
    private float gs = 1.0f;         /* "Tamanho dos controles" geral */
    private boolean haptics = true, floatStick;
    private boolean edit, hidden;
    private boolean legacyChecked;
    private float f = 1f;            /* fator de transparencia do controle que esta sendo desenhado */

    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF rect = new RectF(), rectO = new RectF(), rectI = new RectF();
    private final Path path = new Path();

    /* toque */
    private final int[] stickPid = {-1, -1};          /* indice 0: analogico esquerdo, 1: direito */
    private final float[] stickOx = new float[2], stickOy = new float[2];   /* centro da base enquanto em uso */
    private final float[] stickX = new float[2], stickY = new float[2];     /* -1..1 */
    private int pressed;

    /* edicao */
    private EditListener listener;
    private int selected = -1;
    private float grabX, grabY;
    private boolean dragging, pinching;
    private float pinchD0, pinchS0;

    public TouchOverlay(Context c) {
        super(c);
        text.setTextAlign(Paint.Align.CENTER);
        text.setFakeBoldText(true);
    }

    public void setPrefs(SharedPreferences sp) {
        prefs = sp;
        reload();
    }

    void setEditListener(EditListener l) {
        listener = l;
    }

    PadLayout layout() {
        return layout;
    }

    int selected() {
        return selected;
    }

    float globalScale() {
        return gs;
    }

    /** Le de novo as preferencias (depois de mudar nos Ajustes). */
    public void reload() {
        if (prefs == null) return;
        masterPct = prefs.getInt("pad_opacity", 55);
        gs = prefs.getInt("pad_size", 100) / 100f;
        haptics = prefs.getBoolean("haptics", true);
        floatStick = prefs.getBoolean("stick_float", false);
        layout = PadLayout.fromJson(prefs.getString(PREF_LAYOUT, ""));
        legacyChecked = prefs.contains(PREF_LAYOUT);
        if (!legacyChecked) tryLegacy();
        invalidate();
    }

    /** Quem tinha posicionado os seis grupos do desenho antigo mantem as posicoes: converte uma vez, quando a tela ja tem tamanho. */
    private void tryLegacy() {
        if (prefs == null || getWidth() == 0 || getHeight() == 0) return;
        legacyChecked = true;
        if (!prefs.contains("pos_0_x") && !prefs.contains("pos_2_x") && !prefs.contains("pos_3_x")) return;
        float[] dx = {0.13f, 0.31f, 0.87f, 0.07f, 0.93f, 0.50f}, dy = {0.70f, 0.74f, 0.68f, 0.22f, 0.22f, 0.90f};
        float[] gx = new float[6], gy = new float[6];
        for (int g = 0; g < 6; g++) {
            gx[g] = prefs.getFloat("pos_" + g + "_x", dx[g]);
            gy[g] = prefs.getFloat("pos_" + g + "_y", dy[g]);
        }
        layout = PadLayout.fromLegacy(gx, gy, getWidth(), getHeight(), gs);
        save();
    }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        super.onSizeChanged(w, h, ow, oh);
        if (!legacyChecked) tryLegacy();
    }

    void save() {
        if (prefs != null) prefs.edit().putString(PREF_LAYOUT, layout.toJson()).commit();
    }

    /** Restaura tudo ao padrao (posicao, tamanho, transparencia e visibilidade de todos os controles). */
    public void resetPositions() {
        layout.resetAll();
        if (prefs != null) {
            SharedPreferences.Editor ed = prefs.edit();
            ed.remove(PREF_LAYOUT);
            for (int g = 0; g < 6; g++) {
                ed.remove("pos_" + g + "_x");
                ed.remove("pos_" + g + "_y");
            }
            ed.commit();
        }
        legacyChecked = true;
        invalidate();
        if (listener != null) listener.onLayoutChanged();
    }

    void resetSelected() {
        if (selected < 0) return;
        layout.resetControl(selected);
        save();
        invalidate();
        if (listener != null) listener.onLayoutChanged();
    }

    /** O painel de edicao mudou algo do controle selecionado ou de outro. */
    void layoutChanged(boolean persist) {
        if (persist) save();
        invalidate();
    }

    void select(int c) {
        if (selected == c) return;
        selected = c;
        invalidate();
        if (listener != null) listener.onSelected(c);
    }

    public void setEdit(boolean on) {
        edit = on;
        dragging = pinching = false;
        if (on) {
            hidden = false;
            releaseAll();
        } else {
            save();
            selected = -1;
        }
        invalidate();
    }

    /** Esconde os controles (um controle fisico esta em uso); o proximo toque na tela os traz de volta. */
    public void setHidden(boolean h) {
        if (hidden != h) {
            hidden = h;
            invalidate();
        }
    }

    private void releaseAll() {
        stickPid[0] = stickPid[1] = -1;
        stickX[0] = stickX[1] = stickY[0] = stickY[1] = 0;
        pressed = 0;
        PadState.setTouch(0, 128, 128, 128, 128);
    }

    /* ---------------------------------------------------------------- geometria */
    private float u() {
        return PadLayout.unit(getWidth(), getHeight(), gs);
    }

    private float cx(int c) {
        return layout.cx(c, getWidth(), getHeight(), gs);
    }

    private float cy(int c) {
        return layout.cy(c, getWidth(), getHeight(), gs);
    }

    private float factor(int c) {
        float eff = layout.get(c).opacity / 100f * (masterPct / 55f);
        return eff / 0.55f;
    }

    /* ---------------------------------------------------------------- toque */
    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (edit) return editTouch(e);
        if (hidden) {
            hidden = false;
            invalidate();
        }
        final int w = getWidth(), h = getHeight();
        int action = e.getActionMasked();
        if (action == MotionEvent.ACTION_CANCEL) {
            releaseAll();
            invalidate();
            return true;
        }
        int up = (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) ? e.getActionIndex() : -1;
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            int i = e.getActionIndex();
            int pid = e.getPointerId(i);
            float x = e.getX(i), y = e.getY(i);
            int st = layout.stickAt(x, y, w, h, gs);
            if (st >= 0 && stickPid[st - PadLayout.STICK_L] < 0) {
                int k = st - PadLayout.STICK_L;
                stickPid[k] = pid;
                if (floatStick) {
                    float r = layout.stickRadius(st, u());
                    stickOx[k] = Math.max(r, Math.min(w - r, x));
                    stickOy[k] = Math.max(r, Math.min(h - r, y));
                } else {
                    stickOx[k] = cx(st);
                    stickOy[k] = cy(st);
                }
            }
        }
        int btn = 0;
        boolean[] seen = new boolean[2];
        for (int i = 0; i < e.getPointerCount(); i++) {
            if (i == up) continue;
            int pid = e.getPointerId(i);
            float x = e.getX(i), y = e.getY(i);
            int k = pid == stickPid[0] ? 0 : pid == stickPid[1] ? 1 : -1;
            if (k >= 0) {
                seen[k] = true;
                float r = layout.stickRadius(PadLayout.STICK_L + k, u());
                float dx = (x - stickOx[k]) / r, dy = (y - stickOy[k]) / r;
                float len = (float) Math.hypot(dx, dy);
                if (len > 1f) {
                    dx /= len;
                    dy /= len;
                    len = 1f;
                }
                if (len < 0.12f) dx = dy = 0;
                stickX[k] = dx;
                stickY[k] = dy;
            } else {
                btn |= layout.buttonsAt(x, y, w, h, gs);
            }
        }
        for (int k = 0; k < 2; k++) {
            if (!seen[k]) {
                stickPid[k] = -1;
                stickX[k] = stickY[k] = 0;
            }
        }
        if (haptics && (btn & ~pressed) != 0) {
            performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY, HapticFeedbackConstants.FLAG_IGNORE_GLOBAL_SETTING);
        }
        pressed = btn;
        PadState.setTouch(btn, axis(stickX[0]), axis(stickY[0]), axis(stickX[1]), axis(stickY[1]));
        invalidate();
        return true;
    }

    private static int axis(float v) {
        int r = 128 + Math.round(v * 127f);
        return r < 0 ? 0 : (r > 255 ? 255 : r);
    }

    private boolean editTouch(MotionEvent e) {
        int action = e.getActionMasked();
        final int w = getWidth(), h = getHeight();
        if (action == MotionEvent.ACTION_DOWN) {
            float x = e.getX(), y = e.getY();
            int pick = layout.pickForEdit(x, y, w, h, gs);
            if (pick >= 0) {
                select(pick);
                grabX = x - cx(pick);
                grabY = y - cy(pick);
                dragging = true;
            } else {
                dragging = false;
            }
            pinching = false;
        } else if (action == MotionEvent.ACTION_POINTER_DOWN && selected >= 0 && e.getPointerCount() == 2) {
            pinching = true;
            dragging = false;
            pinchD0 = Math.max(1f, dist(e));
            pinchS0 = layout.get(selected).scale;
        } else if (action == MotionEvent.ACTION_MOVE) {
            if (pinching && e.getPointerCount() >= 2 && selected >= 0) {
                float s = pinchS0 * dist(e) / pinchD0;
                layout.get(selected).scale = Math.max(PadLayout.MIN_SCALE, Math.min(PadLayout.MAX_SCALE, s));
                if (listener != null) listener.onLayoutChanged();
            } else if (dragging && selected >= 0 && e.getPointerCount() == 1) {
                layout.setCenter(selected, e.getX() - grabX, e.getY() - grabY, w, h);
                if (listener != null) listener.onLayoutChanged();
            }
        } else if (action == MotionEvent.ACTION_POINTER_UP) {
            if (pinching) {
                pinching = false;
                save();
            }
            dragging = false;
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
            if (dragging || pinching) save();
            dragging = pinching = false;
        }
        invalidate();
        return true;
    }

    private static float dist(MotionEvent e) {
        return (float) Math.hypot(e.getX(0) - e.getX(1), e.getY(0) - e.getY(1));
    }

    /* ---------------------------------------------------------------- desenho */
    private int col(int rgb, float a) {
        int al = Math.round(Math.min(1f, Math.max(0f, a * f)) * 255f);
        return (rgb & 0x00FFFFFF) | (al << 24);
    }

    private void fillCircle(Canvas c, float x, float y, float r, int color) {
        p.setShader(null);
        p.setStyle(Paint.Style.FILL);
        p.setColor(color);
        c.drawCircle(x, y, r, p);
    }

    private void ringCircle(Canvas c, float x, float y, float r, int color, float w) {
        p.setShader(null);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(w);
        p.setColor(color);
        c.drawCircle(x, y, r, p);
    }

    private void pill(Canvas c, float x, float y, float w, float h, String label, boolean on, float textSize, float u) {
        rect.set(x - w / 2, y - h / 2, x + w / 2, y + h / 2);
        p.setStyle(Paint.Style.FILL);
        if (on) {
            p.setShader(null);
            p.setColor(col(AQUA, 0.70f));
        } else {
            p.setShader(new LinearGradient(x, y - h / 2, x, y + h / 2, col(0x1B2A3C, 0.62f), col(BLACK, 0.50f), Shader.TileMode.CLAMP));
        }
        c.drawRoundRect(rect, h / 2, h / 2, p);
        p.setShader(null);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(Math.max(2f, h * 0.06f));
        p.setColor(col(on ? AQUA : WHITE, on ? 1f : 0.55f));
        c.drawRoundRect(rect, h / 2, h / 2, p);
        text.setTextSize(textSize);
        text.setColor(col(WHITE, on ? 1.0f : 0.92f));
        c.drawText(label, x, y - (text.descent() + text.ascent()) / 2f, text);
    }

    private void wedge(Canvas c, float x, float y, float ro, float ri, float startDeg, float sweep, boolean on) {
        rectO.set(x - ro, y - ro, x + ro, y + ro);
        rectI.set(x - ri, y - ri, x + ri, y + ri);
        path.reset();
        path.arcTo(rectO, startDeg, sweep);
        path.arcTo(rectI, startDeg + sweep, -sweep);
        path.close();
        p.setShader(null);
        p.setStyle(Paint.Style.FILL);
        p.setColor(on ? col(AQUA, 0.80f) : col(WHITE, 0.10f));
        c.drawPath(path, p);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(Math.max(2f, (ro - ri) * 0.05f));
        p.setColor(on ? col(AQUA, 1f) : col(WHITE, 0.42f));
        c.drawPath(path, p);
    }

    private void drawDpad(Canvas c, float x, float y, float u) {
        float ro = 1.6f * u, ri = 0.46f * ro;
        p.setStyle(Paint.Style.FILL);
        p.setShader(new RadialGradient(x, y, ro * 1.08f, col(BLACK, 0.30f), col(BLACK, 0.52f), Shader.TileMode.CLAMP));
        c.drawCircle(x, y, ro * 1.08f, p);
        ringCircle(c, x, y, ro * 1.08f, col(WHITE, 0.42f), Math.max(2f, 0.05f * u));
        int[] bits = {PadState.UP, PadState.RIGHT, PadState.DOWN, PadState.LEFT};
        for (int k = 0; k < 4; k++) {
            float ang = -90f + 90f * k;
            boolean on = (pressed & bits[k]) != 0;
            wedge(c, x, y, ro, ri, ang - 39f, 78f, on);
            double th = Math.toRadians(ang);
            float ux = (float) Math.cos(th), uy = (float) Math.sin(th), px = -uy, py = ux;
            float rm = (ro + ri) / 2f, s = 0.15f * ro;
            float mx = x + ux * rm, my = y + uy * rm;
            float tipx = mx + ux * s, tipy = my + uy * s;
            float ax = mx - ux * s * 0.55f + px * s, ay = my - uy * s * 0.55f + py * s;
            float bx = mx - ux * s * 0.55f - px * s, by = my - uy * s * 0.55f - py * s;
            p.setShader(null);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeCap(Paint.Cap.ROUND);
            p.setStrokeWidth(Math.max(3f, 0.075f * u));
            p.setColor(on ? col(WHITE, 1f) : col(WHITE, 0.80f));
            c.drawLine(tipx, tipy, ax, ay, p);
            c.drawLine(tipx, tipy, bx, by, p);
            p.setStrokeCap(Paint.Cap.BUTT);
        }
        fillCircle(c, x, y, ri * 0.42f, col(WHITE, 0.20f));
    }

    private void drawStick(Canvas c, int ctl, float u) {
        int k = ctl - PadLayout.STICK_L;
        boolean on = stickPid[k] >= 0;
        float x = on ? stickOx[k] : cx(ctl), y = on ? stickOy[k] : cy(ctl), r = 1.35f * u;
        p.setStyle(Paint.Style.FILL);
        p.setShader(new RadialGradient(x, y, r, col(BLACK, 0.28f), col(BLACK, 0.50f), Shader.TileMode.CLAMP));
        c.drawCircle(x, y, r, p);
        ringCircle(c, x, y, r, col(WHITE, 0.42f), Math.max(2f, 0.05f * u));
        ringCircle(c, x, y, r * 0.5f, col(WHITE, 0.16f), Math.max(1.5f, 0.03f * u));
        float kr = 0.54f * u, kx = x + stickX[k] * r, ky = y + stickY[k] * r;
        p.setStyle(Paint.Style.FILL);
        p.setShader(new RadialGradient(kx - kr * 0.3f, ky - kr * 0.35f, kr * 1.4f,
                on ? col(AQUA, 0.98f) : col(WHITE, 0.70f), on ? col(AQUA, 0.45f) : col(0x8899AA, 0.40f), Shader.TileMode.CLAMP));
        c.drawCircle(kx, ky, kr, p);
        ringCircle(c, kx, ky, kr, on ? col(AQUA, 1f) : col(WHITE, 0.65f), Math.max(2f, 0.05f * u));
        text.setTextSize(0.30f * u);
        text.setColor(col(WHITE, on ? 0.9f : 0.55f));
        c.drawText(k == 0 ? "L" : "R", kx, ky - (text.descent() + text.ascent()) / 2f, text);
    }

    private void roundButton(Canvas c, float x, float y, float r, int rgb, boolean on, int shape, float u, String label) {
        float rr = on ? r * 0.94f : r;
        fillCircle(c, x, y, rr, on ? col(rgb, 0.62f) : col(BLACK, 0.46f));
        ringCircle(c, x, y, rr, col(rgb, on ? 1f : 0.90f), Math.max(2.5f, 0.07f * u));
        int sym = on ? col(WHITE, 1f) : col(rgb, 1f);
        float s = 0.27f * u * (r / (0.64f * u));
        p.setShader(null);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeCap(Paint.Cap.ROUND);
        p.setStrokeJoin(Paint.Join.ROUND);
        p.setStrokeWidth(Math.max(2.5f, 0.07f * u));
        p.setColor(sym);
        if (shape == 0) {   /* triangulo */
            path.reset();
            path.moveTo(x, y - s * 1.05f);
            path.lineTo(x - s * 1.0f, y + s * 0.8f);
            path.lineTo(x + s * 1.0f, y + s * 0.8f);
            path.close();
            c.drawPath(path, p);
        } else if (shape == 1) {   /* circulo */
            c.drawCircle(x, y, s, p);
        } else if (shape == 2) {   /* x */
            c.drawLine(x - s, y - s, x + s, y + s, p);
            c.drawLine(x - s, y + s, x + s, y - s, p);
        } else if (shape == 3) {   /* quadrado */
            rect.set(x - s, y - s, x + s, y + s);
            c.drawRoundRect(rect, s * 0.2f, s * 0.2f, p);
        } else {   /* L3 / R3: texto */
            p.setStyle(Paint.Style.FILL);
            text.setTextSize(r * 0.78f);
            text.setColor(sym);
            c.drawText(label, x, y - (text.descent() + text.ascent()) / 2f, text);
        }
        p.setStrokeCap(Paint.Cap.BUTT);
        p.setStrokeJoin(Paint.Join.MITER);
    }

    private void drawControl(Canvas c, int ctl, float u) {
        float x = cx(ctl), y = cy(ctl), s = u * layout.get(ctl).scale;
        float[] sz = new float[2];
        PadLayout.size(ctl, u, layout.get(ctl).scale, sz);
        boolean on = (pressed & PadLayout.BIT[ctl]) != 0;
        switch (ctl) {
            case PadLayout.DPAD: drawDpad(c, x, y, s); break;
            case PadLayout.STICK_L:
            case PadLayout.STICK_R: drawStick(c, ctl, s); break;
            case PadLayout.TRIANGLE: roundButton(c, x, y, 0.64f * s, C_TRI, on, 0, s, null); break;
            case PadLayout.CIRCLE: roundButton(c, x, y, 0.64f * s, C_CIR, on, 1, s, null); break;
            case PadLayout.CROSS: roundButton(c, x, y, 0.64f * s, C_CRO, on, 2, s, null); break;
            case PadLayout.SQUARE: roundButton(c, x, y, 0.64f * s, C_SQU, on, 3, s, null); break;
            case PadLayout.L3:
            case PadLayout.R3: roundButton(c, x, y, 0.5f * s, 0xC8D4E0, on, 4, s, ctl == PadLayout.L3 ? "L3" : "R3"); break;
            case PadLayout.SELECT:
            case PadLayout.START: pill(c, x, y, sz[0], sz[1], PadLayout.LABEL[ctl], on, 0.26f * s, s); break;
            default: pill(c, x, y, sz[0], sz[1], PadLayout.LABEL[ctl], on, 0.34f * s, s);
        }
    }

    @Override
    protected void onDraw(Canvas c) {
        if (hidden && !edit) return;
        float u = u();
        for (int ctl = 0; ctl < PadLayout.N; ctl++) {
            boolean vis = layout.get(ctl).visible;
            if (!vis && !edit) continue;
            f = vis ? factor(ctl) : 0.45f;
            if (edit && vis) f = Math.max(f, 0.9f);   /* na edicao todos se enxergam bem, qualquer que seja a transparencia escolhida */
            drawControl(c, ctl, u);
        }
        if (edit) drawEditOverlay(c, u);
    }

    private void drawEditOverlay(Canvas c, float u) {
        p.setShader(null);
        p.setStyle(Paint.Style.STROKE);
        for (int ctl = 0; ctl < PadLayout.N; ctl++) {
            boolean sel = ctl == selected, vis = layout.get(ctl).visible;
            float r = layout.editRadius(ctl, u);
            p.setPathEffect(vis ? null : new DashPathEffect(new float[]{u * 0.25f, u * 0.18f}, 0));
            p.setStrokeWidth(sel ? 6f : 2f);
            p.setColor(sel ? 0xFFFFE066 : (vis ? 0x88FFE066 : 0x88AAAAAA));
            c.drawCircle(cx(ctl), cy(ctl), r, p);
            p.setPathEffect(null);
            if (sel || !vis) {
                text.setTextSize(0.30f * u);
                text.setColor(sel ? 0xFFFFE066 : 0xFFCCCCCC);
                String nm = PadLayout.NAME[ctl] + (vis ? "" : " (oculto)");
                c.drawText(nm, cx(ctl), cy(ctl) - r - 0.12f * u, text);
            }
        }
        text.setTextSize(0.34f * u);
        text.setColor(0xFFFFFFFF);
        c.drawText("Toque num botão para escolher · arraste para mover · pinça com dois dedos para o tamanho", getWidth() / 2f, 0.62f * u, text);
    }
}
