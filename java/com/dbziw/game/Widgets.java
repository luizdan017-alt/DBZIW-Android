package com.dbziw.game;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.RadialGradient;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.view.MotionEvent;
import android.view.View;

import java.util.Random;

/** Componentes visuais do app: fundo escuro, cartoes de borda fina e botoes dourados. */
final class Widgets {
    private Widgets() {}

    static final Typeface FONT = Typeface.create(Typeface.SERIF, Typeface.BOLD);
    static final int RED_OUTLINE = 0xFF6B4A14;

    /** Texto com preenchimento e contorno, centrado em (cx, cy). */
    static void outlinedText(Canvas c, Paint p, String s, float cx, float cy, float size, int fill, int outline, float ow) {
        p.setShader(null);
        p.setTypeface(FONT);
        p.setTextSize(size);
        p.setTextAlign(Paint.Align.CENTER);
        p.setStrokeJoin(Paint.Join.ROUND);
        float base = cy - (p.descent() + p.ascent()) / 2f;
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(ow * 2f);
        p.setColor(outline);
        c.drawText(s, cx, base, p);
        p.setStyle(Paint.Style.FILL);
        p.setColor(fill);
        c.drawText(s, cx, base, p);
    }

    /* ================================================================ fundo */
    static class ThemeBackground extends View {
        ThemeBackground(Context c) {
            super(c);
            setBackgroundColor(Ui.BG);
        }
    }

    /** Sombra suave em elipse (embaixo da capa). */
    static class GroundShadow extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);

        GroundShadow(Context c) {
            super(c);
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight();
            p.setShader(new RadialGradient(w / 2f, h / 2f, w / 2f, 0xA0000000, 0x00000000, Shader.TileMode.CLAMP));
            c.save();
            c.scale(1f, h / w, w / 2f, h / 2f);
            c.drawCircle(w / 2f, h / 2f, w / 2f, p);
            c.restore();
        }
    }

    /** Brilho redondo (atras do disco). */
    static class RoundGlow extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final int color;

        RoundGlow(Context c, int rgbaCenter) {
            super(c);
            color = rgbaCenter;
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight();
            p.setShader(new RadialGradient(w / 2f, h / 2f, Math.min(w, h) / 2f, color, color & 0x00FFFFFF, Shader.TileMode.CLAMP));
            c.drawRect(0, 0, w, h, p);
        }
    }

    /* ================================================================ cartao */
    static class BezelDrawable extends Drawable {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF r = new RectF();

        @Override
        public void draw(Canvas c) {
            Rect b = getBounds();
            float rad = 0.045f * Math.min(b.width(), b.height());
            r.set(b.left + 2, b.top + 2, b.right - 2, b.bottom - 2);
            p.setStyle(Paint.Style.FILL);
            p.setColor(Ui.CARD);
            c.drawRoundRect(r, rad, rad, p);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(2f);
            p.setColor(Ui.LINE);
            c.drawRoundRect(r, rad, rad, p);
        }

        @Override
        public void setAlpha(int alpha) {
            p.setAlpha(alpha);
        }

        @Override
        public void setColorFilter(ColorFilter cf) {
            p.setColorFilter(cf);
        }

        @Override
        public int getOpacity() {
            return PixelFormat.TRANSLUCENT;
        }
    }

    /* ================================================================ texto com contorno */
    static class OutlineLabel extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private String text = "";
        private int fill = 0xFFFFFFFF, outline = RED_OUTLINE;
        private float frac = 0.62f;

        OutlineLabel(Context c) {
            super(c);
        }

        void setText(String s) {
            text = s;
            invalidate();
        }

        void setColors(int fill, int outline) {
            this.fill = fill;
            this.outline = outline;
            invalidate();
        }

        void setSizeFraction(float f) {
            frac = f;
            invalidate();
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight();
            float size = h * frac;
            p.setTypeface(FONT);
            p.setTextSize(size);
            float tw = p.measureText(text);
            if (tw > w * 0.94f) size *= w * 0.94f / tw;
            outlinedText(c, p, text, w / 2f, h / 2f, size, fill, outline, size * 0.09f);
        }
    }

    /* ================================================================ botao brilhante */
    static class GlossyButton extends View {
        static final int ICON_NONE = 0, ICON_GEAR = 1, ICON_DISC = 2;

        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF body = new RectF(), tmp = new RectF();
        private final Path clip = new Path();
        private boolean red;
        private boolean down;
        private float pulse = 1f;
        private String label = "";
        private int icon = ICON_NONE;
        private float textFrac = 0.46f;

        GlossyButton(Context c, boolean red) {
            super(c);
            setSoundEffectsEnabled(false);   /* so o efeito do app: sem o clique do sistema junto */
            this.red = red;
            setClickable(true);
            setSoundEffectsEnabled(true);
        }

        void setRed(boolean r) {
            if (red != r) {
                red = r;
                invalidate();
            }
        }

        void setLabel(String s) {
            label = s;
            invalidate();
        }

        void setIcon(int i) {
            icon = i;
            invalidate();
        }

        void setTextFraction(float f) {
            textFrac = f;
            invalidate();
        }

        void setPulse(float v) {
            pulse = v;
            invalidate();
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            if (!isEnabled()) return false;
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    down = true;
                    invalidate();
                    return true;
                case MotionEvent.ACTION_MOVE: {
                    boolean in = e.getX() >= 0 && e.getX() <= getWidth() && e.getY() >= 0 && e.getY() <= getHeight();
                    if (in != down) {
                        down = in;
                        invalidate();
                    }
                    return true;
                }
                case MotionEvent.ACTION_UP: {
                    boolean fire = down;
                    down = false;
                    invalidate();
                    if (fire) {
                        Sfx.tap();
                        performClick();
                    }
                    return true;
                }
                case MotionEvent.ACTION_CANCEL:
                    down = false;
                    invalidate();
                    return true;
                default:
                    return true;
            }
        }

        private int art;
        private boolean highlight;
        private final android.graphics.Path hex = new android.graphics.Path();

        void setArt(int kind) {
            art = kind;
            invalidate();
        }

        /** Destaque: borda e brilho dourados (o botao JOGAR e a aba escolhida). */
        void setHighlight(boolean on) {
            highlight = on;
            invalidate();
        }

        @Override
        public boolean dispatchTouchEvent(MotionEvent e) {
            int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) animate().scaleX(0.96f).scaleY(0.96f).setDuration(70).start();
            else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) animate().scaleX(1f).scaleY(1f).setDuration(110).start();
            return super.dispatchTouchEvent(e);
        }

        private void shape(float l, float t, float r, float b) {
            float cut = Math.min((b - t) * 0.34f, (r - l) * 0.12f), cy = (t + b) / 2;
            hex.reset();
            hex.moveTo(l + cut, t);
            hex.lineTo(r - cut, t);
            hex.lineTo(r, cy);
            hex.lineTo(r - cut, b);
            hex.lineTo(l + cut, b);
            hex.lineTo(l, cy);
            hex.close();
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), pad = Ui.dp(getContext(), 4);
            body.set(pad, pad, w - pad, h - pad);
            shape(body.left, body.top, body.right, body.bottom);
            p.setShader(null);
            p.setStyle(Paint.Style.STROKE);
            if (highlight) {   /* aura que pulsa: tracos cada vez mais largos e transparentes (vale em qualquer Android) */
                float f = 0.45f + 0.55f * Fx.pulse(1.6f);
                for (int k = 3; k >= 1; k--) {
                    p.setStrokeWidth(Ui.dp(getContext(), (2.2f + 1.2f * f) * k));
                    p.setColor(((int) (f * 0x90 / k) << 24) | 0x00FF9D12);
                    c.drawPath(hex, p);
                }
            }
            p.setStyle(Paint.Style.FILL);
            p.setColor(0xFF000000);   /* o alfa do brilho nao pode passar para o preenchimento */
            p.setShader(new LinearGradient(0, body.top, 0, body.bottom, new int[]{red || highlight ? 0xFFFF4A22 : 0xFFE0200F, 0xFFC00D0A, 0xFF780406},
                    new float[]{0f, 0.55f, 1f}, Shader.TileMode.CLAMP));
            c.drawPath(hex, p);
            p.setShader(null);
            if (down) {
                p.setColor(0x33000000);
                c.drawPath(hex, p);
            }
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(Ui.dp(getContext(), highlight ? 2.4f : 1.5f));
            p.setColor(highlight ? 0xFFFFE08A : 0xFFD99A1E);
            c.drawPath(hex, p);

            /* brilho no alto, reflexo que passa e, no destaque, faiscas correndo pela borda */
            p.setStyle(Paint.Style.FILL);
            p.setColor(0x26FFFFFF);
            c.save();
            c.clipPath(hex);
            c.drawRect(body.left, body.top, body.right, body.top + body.height() * 0.36f, p);
            c.restore();
            if (isEnabled()) {
                Fx.shine(c, hex, body, p, highlight ? 2.4f : 5.5f, getTop() * 0.004f + getLeft() * 0.002f, highlight ? 0xB0 : 0x70);
                if (highlight && Fx.on) {
                    for (int k = 0; k < 4; k++) {
                        float u = (Fx.seconds() * 0.22f + k * 0.25f) % 1f, cut = body.height() * 0.34f;
                        float x = body.left + cut + (body.width() - 2 * cut) * (k % 2 == 0 ? u : 1f - u), y = k % 2 == 0 ? body.top : body.bottom;
                        Fx.spark(c, p, x, y, Ui.dp(getContext(), 1.8f), 0xFFE9A0, 230);
                    }
                }
                Fx.next(this);
            }
            p.setStyle(Paint.Style.FILL);
            p.setTypeface(Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD_ITALIC));
            float size = body.height() * Math.min(textFrac, 0.40f);
            p.setTextSize(size);
            float is = art == Art.NONE ? 0f : body.height() * 0.52f, gap = is > 0 ? body.height() * 0.16f : 0f;
            float max = body.width() * 0.84f - is - gap;
            float tw = p.measureText(label);
            if (tw > max) {
                p.setTextSize(size * max / tw);
                tw = max;
            }
            float x = body.centerX() - (is + gap + tw) / 2f;
            if (is > 0) Art.icon(c, art, x + is / 2, body.centerY(), is, p);
            p.setShader(null);
            p.setStyle(Paint.Style.FILL);
            p.setColor(0xFFFFFFFF);
            p.setTextAlign(Paint.Align.LEFT);
            p.setShadowLayer(3f, 0f, 2f, 0xCC000000);
            c.drawText(label, x + is + gap, body.centerY() - (p.descent() + p.ascent()) / 2f, p);
            p.clearShadowLayer();
        }
    }
}
