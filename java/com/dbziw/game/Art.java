package com.dbziw.game;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.view.View;

import java.util.Random;

/** Desenhos vetoriais do launcher: icones dos botoes, o fundo com energia e o controle. Sem imagens extras. */
final class Art {
    static final int NONE = 0, BALL = 1, CLAPPER = 2, PAD = 3, INFO = 4, STAR = 5;
    private static final int GOLD = 0xFFFFC21A;

    private Art() {}

    /** Icone centrado em (x,y) com lado s. */
    static void icon(Canvas c, int kind, float x, float y, float s, Paint p) {
        float r = s / 2;
        p.setShader(null);
        p.setStyle(Paint.Style.FILL);
        if (kind == BALL) {
            p.setShader(new RadialGradient(x - r * 0.3f, y - r * 0.3f, r * 1.4f, 0xFFFFE45C, 0xFFE87A00, Shader.TileMode.CLAMP));
            c.drawCircle(x, y, r, p);
            p.setShader(null);
            p.setColor(0xFFC8160C);
            Path star = new Path();
            for (int i = 0; i < 10; i++) {
                double a = Math.PI * i / 5 - Math.PI / 2;
                float d = i % 2 == 0 ? r * 0.55f : r * 0.23f;
                float px = x + (float) Math.cos(a) * d, py = y + (float) Math.sin(a) * d;
                if (i == 0) star.moveTo(px, py);
                else star.lineTo(px, py);
            }
            star.close();
            c.drawPath(star, p);
        } else if (kind == CLAPPER) {
            p.setColor(0xFFFFFFFF);
            c.drawRoundRect(new RectF(x - r, y - r * 0.25f, x + r, y + r * 0.8f), r * 0.12f, r * 0.12f, p);
            c.save();
            c.rotate(-14f, x - r, y - r * 0.35f);
            c.drawRect(x - r, y - r * 0.75f, x + r, y - r * 0.35f, p);
            p.setColor(0xFF22304F);
            for (int i = 0; i < 4; i++) {
                float a = x - r + i * r * 0.55f;
                Path q = new Path();
                q.moveTo(a + r * 0.1f, y - r * 0.75f);
                q.lineTo(a + r * 0.35f, y - r * 0.75f);
                q.lineTo(a + r * 0.15f, y - r * 0.35f);
                q.lineTo(a - r * 0.1f, y - r * 0.35f);
                q.close();
                c.drawPath(q, p);
            }
            c.restore();
        } else if (kind == PAD) {
            p.setColor(0xFFFFFFFF);
            c.drawRoundRect(new RectF(x - r, y - r * 0.45f, x + r, y + r * 0.3f), r * 0.4f, r * 0.4f, p);
            c.drawCircle(x - r * 0.65f, y + r * 0.3f, r * 0.36f, p);
            c.drawCircle(x + r * 0.65f, y + r * 0.3f, r * 0.36f, p);
            p.setColor(0xFF22304F);
            c.drawRect(x - r * 0.68f, y - r * 0.15f, x - r * 0.28f, y - r * 0.02f, p);
            c.drawRect(x - r * 0.545f, y - r * 0.29f, x - r * 0.415f, y + r * 0.12f, p);
            c.drawCircle(x + r * 0.36f, y, r * 0.1f, p);
            c.drawCircle(x + r * 0.64f, y - r * 0.17f, r * 0.1f, p);
        } else if (kind == STAR) {
            p.setColor(0xFFFFC21A);
            Path st = new Path();
            for (int i = 0; i < 10; i++) {
                double a = Math.PI * i / 5 - Math.PI / 2;
                float d = i % 2 == 0 ? r : r * 0.45f;
                float px = x + (float) Math.cos(a) * d, py = y + (float) Math.sin(a) * d;
                if (i == 0) st.moveTo(px, py);
                else st.lineTo(px, py);
            }
            st.close();
            c.drawPath(st, p);
        } else if (kind == INFO) {
            p.setColor(0xFFFFFFFF);
            c.drawCircle(x, y, r, p);
            p.setColor(0xFF22304F);
            c.drawCircle(x, y - r * 0.48f, r * 0.16f, p);
            c.drawRoundRect(new RectF(x - r * 0.14f, y - r * 0.2f, x + r * 0.14f, y + r * 0.62f), r * 0.1f, r * 0.1f, p);
        }
    }

    /** Azul-marinho com clarao de ki, raios discretos e silhuetas de cupulas no rodape. Desenho fixo. */
    static final class Background extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);

        Background(Context c) {
            super(c);
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight();
            p.setStyle(Paint.Style.FILL);
            p.setShader(new LinearGradient(0, 0, 0, h, new int[]{Ui.BG, 0xFF0A2560, Ui.BG}, new float[]{0.2f, 0.55f, 1f}, Shader.TileMode.CLAMP));
            c.drawRect(0, 0, w, h, p);
            p.setShader(null);
            Random rnd = new Random(7);
            p.setStyle(Paint.Style.STROKE);
            for (int k = 0; k < 7; k++) {
                Path bolt = new Path();
                float x = k % 2 == 0 ? 0 : w, y = h * (0.3f + 0.09f * k), dir = k % 2 == 0 ? 1 : -1;
                bolt.moveTo(x, y);
                for (int i = 0; i < 9; i++) {
                    x += dir * w * 0.06f;
                    y += (rnd.nextFloat() - 0.5f) * h * 0.035f;
                    bolt.lineTo(x, y);
                }
                p.setStrokeWidth(Ui.dp(getContext(), 7));
                p.setColor(0x14208CFF);
                c.drawPath(bolt, p);
                p.setStrokeWidth(Ui.dp(getContext(), 1.4f));
                p.setColor(0x4D7CCBFF);
                c.drawPath(bolt, p);
            }
            p.setStyle(Paint.Style.FILL);
            p.setColor(0xFF05102A);
            float base = h, u = w / 12f;
            c.drawArc(new RectF(u * 0.4f, base - u * 1.5f, u * 3.4f, base + u * 1.5f), 180, 180, true, p);
            c.drawArc(new RectF(u * 8.6f, base - u * 1.9f, u * 11.8f, base + u * 1.9f), 180, 180, true, p);
            c.drawRect(u * 3.2f, base - u * 0.5f, u * 8.8f, base, p);
        }
    }

    /** Controle no estilo de dois analogicos, desenhado (sem marcas). */
    static final class Controller extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);

        Controller(Context c) {
            super(c);
        }

        private void disc(Canvas c, float x, float y, float r, int fill, int ring) {
            p.setStyle(Paint.Style.FILL);
            p.setColor(fill);
            c.drawCircle(x, y, r, p);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(r * 0.12f);
            p.setColor(ring);
            c.drawCircle(x, y, r, p);
        }

        @Override
        protected void onDraw(Canvas c) {
            float h = getHeight(), u = Math.min(getWidth() / 16f, h / 9f), x = getWidth() / 2f, y = h * 0.42f;
            p.setStyle(Paint.Style.FILL);
            p.setColor(0xFF1B1F2B);
            c.drawRoundRect(new RectF(x - 6.5f * u, y - 2.6f * u, x + 6.5f * u, y + 1.6f * u), 2 * u, 2 * u, p);
            c.drawCircle(x - 5f * u, y + 2.2f * u, 2.1f * u, p);
            c.drawCircle(x + 5f * u, y + 2.2f * u, 2.1f * u, p);
            p.setColor(0xFF2C3346);
            c.drawRoundRect(new RectF(x - 5.7f * u, y - 0.45f * u, x - 2.7f * u, y + 0.45f * u), 0.2f * u, 0.2f * u, p);
            c.drawRoundRect(new RectF(x - 4.65f * u, y - 1.5f * u, x - 3.75f * u, y + 1.5f * u), 0.2f * u, 0.2f * u, p);
            disc(c, x - 2.2f * u, y + 1.7f * u, 1.15f * u, 0xFF10131C, 0xFF3A425A);
            disc(c, x + 2.2f * u, y + 1.7f * u, 1.15f * u, 0xFF10131C, 0xFF3A425A);
            float bx = x + 4.2f * u, d = 1.15f * u, br = 0.55f * u;
            disc(c, bx, y - d, br, 0xFF10131C, 0xFF3FD6B0);
            disc(c, bx + d, y, br, 0xFF10131C, 0xFFFF5A5A);
            disc(c, bx, y + d, br, 0xFF10131C, 0xFF7FA8FF);
            disc(c, bx - d, y, br, 0xFF10131C, 0xFFFF8CC8);
            p.setStyle(Paint.Style.FILL);
            p.setColor(GOLD);
            c.drawRoundRect(new RectF(x - 0.9f * u, y - 0.9f * u, x - 0.2f * u, y - 0.5f * u), 0.2f * u, 0.2f * u, p);
            c.drawRoundRect(new RectF(x + 0.2f * u, y - 0.9f * u, x + 0.9f * u, y - 0.5f * u), 0.2f * u, 0.2f * u, p);
        }
    }
}
