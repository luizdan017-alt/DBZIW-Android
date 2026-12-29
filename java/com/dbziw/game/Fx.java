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
import android.graphics.drawable.Drawable;
import android.os.SystemClock;
import android.view.View;

import java.util.Random;

/** Os efeitos animados do launcher. Cada peca so agenda o proximo quadro de dentro do proprio desenho: quando a tela nao esta
 *  visivel (o jogo aberto), nada e desenhado e nada gasta bateria. "on" vem da opcao "Efeitos animados". */
final class Fx {
    static boolean on = true;
    private static final long FRAME_MS = 33;

    private Fx() {}

    static float seconds() {
        return on ? (SystemClock.uptimeMillis() % 3600000L) / 1000f : 0f;
    }

    static float pulse(float period) {
        return on ? 0.5f + 0.5f * (float) Math.sin(seconds() * 2 * Math.PI / period) : 0.6f;
    }

    static void next(View v) {
        if (on) v.postInvalidateDelayed(FRAME_MS);
    }

    /** Reflexo diagonal que atravessa a forma a cada "period" segundos. */
    static void shine(Canvas c, Path clip, RectF box, Paint p, float period, float offset, int alpha) {
        if (!on) return;
        float t = ((seconds() + offset) % period) / 0.9f;   /* a passagem dura 0,9 s */
        if (t > 1f) return;
        float band = box.height() * 0.9f, x = box.left - band * 2 + (box.width() + band * 4) * t;
        c.save();
        c.clipPath(clip);
        p.setStyle(Paint.Style.FILL);
        p.setColor(0xFF000000);
        p.setShader(new LinearGradient(x - band / 2, box.top, x + band / 2, box.top + band / 2,
                new int[]{0x00FFFFFF, (alpha << 24) | 0x00FFF2C0, 0x00FFFFFF}, null, Shader.TileMode.CLAMP));
        c.drawRect(box, p);
        p.setShader(null);
        c.restore();
    }

    /** Um ponto de luz (faisca). */
    static void spark(Canvas c, Paint p, float x, float y, float r, int rgb, int alpha) {
        p.setShader(null);
        p.setStyle(Paint.Style.FILL);
        p.setColor((alpha / 4 << 24) | rgb);
        c.drawCircle(x, y, r * 2.6f, p);
        p.setColor((alpha << 24) | rgb);
        c.drawCircle(x, y, r, p);
    }

    /** Fundo: azul vivo com claroes, raios que pulsam e faiscas de ki subindo. */
    static final class Background extends View {
        private static final int N = 34;
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final float[] sx = new float[N], sy = new float[N], sp = new float[N], sr = new float[N];
        private final Path[] bolts = new Path[6];
        private Shader sky, glow1, glow2;

        Background(Context c) {
            super(c);
            Random r = new Random(11);
            for (int i = 0; i < N; i++) {
                sx[i] = r.nextFloat();
                sy[i] = r.nextFloat();
                sp[i] = 0.02f + r.nextFloat() * 0.06f;
                sr[i] = 0.7f + r.nextFloat() * 1.5f;
            }
        }

        @Override
        protected void onSizeChanged(int w, int h, int ow, int oh) {
            sky = new LinearGradient(0, 0, 0, h, new int[]{Ui.BG, 0xFF0B3AA8, 0xFF07195A, 0xFF030A26}, new float[]{0.12f, 0.45f, 0.75f, 1f}, Shader.TileMode.CLAMP);
            glow1 = new RadialGradient(0, h * 0.48f, w * 0.7f, 0x8838B6FF, 0x0038B6FF, Shader.TileMode.CLAMP);
            glow2 = new RadialGradient(w, h * 0.72f, w * 0.75f, 0x66FF7A18, 0x00FF7A18, Shader.TileMode.CLAMP);
            Random r = new Random(7);
            for (int k = 0; k < bolts.length; k++) {
                Path b = new Path();
                float x = k % 2 == 0 ? 0 : w, y = h * (0.34f + 0.11f * k), dir = k % 2 == 0 ? 1 : -1;
                b.moveTo(x, y);
                for (int i = 0; i < 10; i++) {
                    x += dir * w * 0.055f;
                    y += (r.nextFloat() - 0.62f) * h * 0.04f;
                    b.lineTo(x, y);
                }
                bolts[k] = b;
            }
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), t = seconds(), d = Ui.dp(getContext(), 1);
            p.setStyle(Paint.Style.FILL);
            p.setColor(0xFF000000);
            p.setShader(sky);
            c.drawRect(0, 0, w, h, p);
            p.setShader(glow1);
            p.setAlpha((int) (170 + 85 * pulse(4.2f)));
            c.drawRect(0, 0, w, h, p);
            p.setShader(glow2);
            p.setAlpha((int) (140 + 110 * pulse(5.6f)));
            c.drawRect(0, 0, w, h, p);
            p.setShader(null);
            p.setStyle(Paint.Style.STROKE);
            for (int k = 0; k < bolts.length; k++) {
                float f = pulse(2.3f + 0.35f * k);
                p.setStrokeWidth(7 * d);
                p.setColor(((int) (10 + 34 * f) << 24) | 0x2FA8FF);
                c.drawPath(bolts[k], p);
                p.setStrokeWidth(1.3f * d);
                p.setColor(((int) (40 + 130 * f) << 24) | 0xA8E4FF);
                c.drawPath(bolts[k], p);
            }
            for (int i = 0; i < N; i++) {
                float life = ((sy[i] - t * sp[i]) % 1f + 1f) % 1f;   /* sobe e recomeca embaixo */
                float x = sx[i] * w + (float) Math.sin(t * 1.3f + i) * 8 * d;
                int a = (int) (200 * Math.min(1f, life * 2.5f));
                spark(c, p, x, life * h, sr[i] * d, i % 3 == 0 ? 0xFFC24A : 0x7FD4FF, a);
            }
            next(this);
        }
    }

    /** Aneis de energia girando atras do logo. */
    static final class Aura extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF r = new RectF();

        Aura(Context c) {
            super(c);
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), cx = w / 2, cy = h * 0.58f, t = seconds(), d = Ui.dp(getContext(), 1);
            float ew = Math.min(w * 0.47f, h * 1.75f), eh = ew * 0.30f;
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeCap(Paint.Cap.ROUND);
            for (int k = 0; k < 3; k++) {
                float s = 1f - k * 0.13f, start = (t * (70 + 35 * k) + k * 120) % 360;
                r.set(cx - ew * s, cy - eh * s, cx + ew * s, cy + eh * s);
                c.save();
                c.rotate(-7 + 5 * k, cx, cy);
                for (int half = 0; half < 2; half++) {
                    p.setStrokeWidth(8 * d);
                    p.setColor(0x3325A7FF);
                    c.drawArc(r, start + 180 * half, 105, false, p);
                    p.setStrokeWidth(2.4f * d);
                    p.setColor(0xCC66D9FF);
                    c.drawArc(r, start + 180 * half, 95, false, p);
                    p.setStrokeWidth(1f * d);
                    p.setColor(0xFFEAFBFF);
                    c.drawArc(r, start + 180 * half + 55, 35, false, p);
                }
                c.restore();
            }
            p.setStrokeCap(Paint.Cap.BUTT);
            next(this);
        }
    }

    /** Cartao azul-marinho com borda luminosa. */
    static final class Card extends Drawable {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF r = new RectF();
        private final float d;

        Card(Context c) {
            d = Ui.dp(c, 1);
        }

        @Override
        public void draw(Canvas c) {
            Rect b = getBounds();
            r.set(b.left + 4 * d, b.top + 4 * d, b.right - 4 * d, b.bottom - 4 * d);
            float rad = 15 * d;
            p.setStyle(Paint.Style.STROKE);
            for (int k = 3; k >= 1; k--) {
                p.setStrokeWidth(2.4f * k * d);
                p.setColor(((0x48 / k) << 24) | 0x00268CFF);
                c.drawRoundRect(r, rad, rad, p);
            }
            p.setStyle(Paint.Style.FILL);
            p.setColor(0xE6081A48);
            c.drawRoundRect(r, rad, rad, p);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(1.4f * d);
            p.setColor(0xFF2F8CFF);
            c.drawRoundRect(r, rad, rad, p);
        }

        @Override
        public void setAlpha(int a) {
        }

        @Override
        public void setColorFilter(ColorFilter f) {
        }

        @Override
        public int getOpacity() {
            return PixelFormat.TRANSLUCENT;
        }
    }
}
