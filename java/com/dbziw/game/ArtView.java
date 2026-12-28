package com.dbziw.game;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffXfermode;
import android.graphics.Shader;
import android.graphics.drawable.Drawable;
import android.view.View;

/** O banner fundido no fundo: a propria imagem vai ficando transparente embaixo (e, em paisagem, a direita), em vez de terminar
 *  numa borda reta. Mantem a proporcao e ocupa a largura toda. */
final class ArtView extends View {
    private final Drawable art;
    private final float fadeFrom, fadeSide;
    private final Paint mask = new Paint();

    /** fadeFrom: fracao da altura onde comeca a sumir; fadeSide: fracao da largura, a direita (0 = nenhuma). */
    ArtView(Context c, float fadeFrom, float fadeSide) {
        super(c);
        this.art = Ui.image(c, "art_banner");
        this.fadeFrom = fadeFrom;
        this.fadeSide = fadeSide;
        mask.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.DST_IN));
    }

    @Override
    protected void onMeasure(int ws, int hs) {
        int w = MeasureSpec.getSize(ws);
        setMeasuredDimension(w, w * 941 / 1672);
    }

    @Override
    protected void onDraw(Canvas c) {
        int w = getWidth(), h = getHeight();
        if (art == null || w == 0 || h == 0) return;
        int layer = c.saveLayer(0, 0, w, h, null);
        art.setBounds(0, 0, w, h);
        art.draw(c);
        mask.setShader(new LinearGradient(0, h * fadeFrom, 0, h, new int[]{0xFF000000, 0xAA000000, 0x00000000},
                new float[]{0f, 0.55f, 1f}, Shader.TileMode.CLAMP));
        c.drawRect(0, 0, w, h, mask);
        if (fadeSide > 0) {
            mask.setShader(new LinearGradient(w * (1f - fadeSide), 0, w, 0, 0xFF000000, 0x00000000, Shader.TileMode.CLAMP));
            c.drawRect(0, 0, w, h, mask);
        }
        c.restoreToCount(layer);
    }
}
