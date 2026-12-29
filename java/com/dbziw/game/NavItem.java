package com.dbziw.game;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.view.View;

/** Um destino da barra de navegacao (embaixo em retrato, na lateral em paisagem): icone em cima, nome embaixo, e a
 *  marca vermelha com filete dourado no destino atual. */
final class NavItem extends View {
    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF r = new RectF();
    private final String label;
    private final int icon;
    private boolean on;

    NavItem(Context c, String label, int icon) {
        super(c);
        this.label = label;
        this.icon = icon;
        setClickable(true);
        setSoundEffectsEnabled(false);
        setContentDescription(label);
    }

    void setOn(boolean v) {
        on = v;
        setSelected(v);
        invalidate();
    }

    @Override
    protected void drawableStateChanged() {
        super.drawableStateChanged();
        invalidate();
    }

    @Override
    protected void onDraw(Canvas c) {
        float w = getWidth(), h = getHeight(), d = Ui.dp(getContext(), 1);
        float pillW = Math.min(w - 8 * d, 56 * d), pillH = 30 * d, top = h / 2 - 24 * d;
        r.set(w / 2 - pillW / 2, top, w / 2 + pillW / 2, top + pillH);
        p.setStyle(Paint.Style.FILL);
        if (on) {
            float f = Fx.pulse(1.6f);
            p.setStyle(Paint.Style.STROKE);
            for (int k = 3; k >= 1; k--) {
                p.setStrokeWidth((2 + 2 * f) * k * d);
                p.setColor(((int) ((0.35f + 0.65f * f) * 0x78 / k) << 24) | 0x00FF8A10);
                c.drawRoundRect(r, pillH / 2, pillH / 2, p);
            }
            p.setStyle(Paint.Style.FILL);
            /* filete de energia embaixo do destino atual */
            p.setColor(0x00000000 | (((int) (120 + 135 * f)) << 24) | 0x00FFB020);
            c.drawRoundRect(w * 0.18f, h - 3 * d, w * 0.82f, h - d, d, d, p);
            Fx.next(this);
            p.setColor(0xFF000000);
            p.setShader(new LinearGradient(0, r.top, 0, r.bottom, 0xFFFF5A26, 0xFFC20E08, Shader.TileMode.CLAMP));
            c.drawRoundRect(r, pillH / 2, pillH / 2, p);
            p.setShader(null);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(1.5f * d);
            p.setColor(0xFFFFC21A);
            c.drawRoundRect(r, pillH / 2, pillH / 2, p);
        } else if (isPressed()) {
            p.setColor(0x33FFFFFF);
            c.drawRoundRect(r, pillH / 2, pillH / 2, p);
        }
        p.setAlpha(255);
        Art.icon(c, icon, w / 2, r.centerY(), 18 * d, p);
        p.setShader(null);
        p.setStyle(Paint.Style.FILL);
        p.setColor(on ? 0xFFFFFFFF : 0xFFAFC0E8);
        p.setTypeface(on ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        p.setTextAlign(Paint.Align.CENTER);
        float size = 11 * getResources().getDisplayMetrics().scaledDensity;
        p.setTextSize(size);
        float tw = p.measureText(label);
        if (tw > w - 2 * d) p.setTextSize(size * (w - 2 * d) / tw);
        c.drawText(label, w / 2, top + pillH + 14 * d, p);
    }
}
