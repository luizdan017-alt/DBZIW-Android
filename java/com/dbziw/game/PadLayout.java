package com.dbziw.game;

import org.json.JSONException;
import org.json.JSONObject;

/**
 * O layout dos controles na tela: cada controle tem a sua posicao, tamanho, transparencia e visibilidade. So codigo puro (sem
 * desenho): a geometria e o acerto de toque ficam aqui para serem testados no computador. Guardado como JSON em "pad_layout_v2".
 *
 * Posicao: fracao da tela (centro do controle). NaN = "a padrao", calculada para o tamanho e a proporcao da tela de agora,
 * entao um controle que o usuario nunca mexeu continua no lugar certo ao girar a tela ou mudar o tamanho geral.
 */
final class PadLayout {
    static final int DPAD = 0, STICK_L = 1, STICK_R = 2, TRIANGLE = 3, CIRCLE = 4, CROSS = 5, SQUARE = 6, L1 = 7, L2 = 8, R1 = 9, R2 = 10,
            L3 = 11, R3 = 12, SELECT = 13, START = 14, N = 15;
    static final int K_DPAD = 0, K_STICK = 1, K_ROUND = 2, K_PILL = 3;

    static final String[] NAME = {"Direcional", "Analógico esquerdo", "Analógico direito", "Triângulo", "Círculo", "X", "Quadrado", "L1", "L2", "R1", "R2",
            "L3", "R3", "Select", "Start"};
    /** O texto curto no desenho do botao (e na lista de botoes). */
    static final String[] LABEL = {"Direcional", "Analóg. esq.", "Analóg. dir.", "△", "○", "✕", "□", "L1", "L2", "R1", "R2", "L3", "R3", "SELECT", "START"};
    static final String[] ID = {"dpad", "stick_l", "stick_r", "tri", "cir", "cro", "squ", "l1", "l2", "r1", "r2", "l3", "r3", "select", "start"};
    static final int[] KIND = {K_DPAD, K_STICK, K_STICK, K_ROUND, K_ROUND, K_ROUND, K_ROUND, K_PILL, K_PILL, K_PILL, K_PILL, K_ROUND, K_ROUND, K_PILL, K_PILL};
    static final int[] BIT = {0, 0, 0, PadState.TRIANGLE, PadState.CIRCLE, PadState.CROSS, PadState.SQUARE, PadState.L1, PadState.L2, PadState.R1, PadState.R2,
            PadState.L3, PadState.R3, PadState.SELECT, PadState.START};
    /** Quais aparecem de fabrica: o analogico direito, L3 e R3 sao opcionais. */
    static final boolean[] SHOWN = {true, true, false, true, true, true, true, true, true, true, true, false, false, true, true};

    static final float MIN_SCALE = 0.40f, MAX_SCALE = 2.20f;
    static final int MIN_OPACITY = 10, MAX_OPACITY = 100, DEF_OPACITY = 55;

    static final class Item {
        float x = Float.NaN, y = Float.NaN;
        float scale = 1f;
        int opacity = DEF_OPACITY;
        boolean visible;
    }

    final Item[] it = new Item[N];

    PadLayout() {
        for (int c = 0; c < N; c++) {
            it[c] = new Item();
            it[c].visible = SHOWN[c];
        }
    }

    Item get(int c) {
        return it[c];
    }

    boolean hasPos(int c) {
        return !Float.isNaN(it[c].x) && !Float.isNaN(it[c].y);
    }

    void resetControl(int c) {
        Item n = new Item();
        n.visible = SHOWN[c];
        it[c] = n;
    }

    void resetAll() {
        for (int c = 0; c < N; c++) resetControl(c);
    }

    /* ------------------------------------------------------------------ geometria */
    /** A unidade de medida: tudo e multiplo dela. gs = o tamanho geral (pad_size / 100). */
    static float unit(int w, int h, float gs) {
        return 0.115f * Math.min(w, h) * gs;
    }

    /** Onde o controle fica por padrao (fracoes da tela), para a tela w x h e o tamanho geral gs. */
    static void defaultPos(int c, int w, int h, float gs, float[] out) {
        float u = unit(w, h, gs), d = 1.15f * u;
        float fw = Math.max(1, w), fh = Math.max(1, h);
        switch (c) {
            case DPAD: out[0] = 0.13f; out[1] = 0.70f; break;
            case STICK_L: out[0] = 0.31f; out[1] = 0.74f; break;
            case STICK_R: out[0] = 0.62f; out[1] = 0.76f; break;
            case TRIANGLE: out[0] = 0.87f; out[1] = 0.68f - d / fh; break;
            case CIRCLE: out[0] = 0.87f + d / fw; out[1] = 0.68f; break;
            case CROSS: out[0] = 0.87f; out[1] = 0.68f + d / fh; break;
            case SQUARE: out[0] = 0.87f - d / fw; out[1] = 0.68f; break;
            case L2: out[0] = 0.07f; out[1] = 0.22f; break;
            case L1: out[0] = 0.07f; out[1] = 0.22f + u / fh; break;
            case R2: out[0] = 0.93f; out[1] = 0.22f; break;
            case R1: out[0] = 0.93f; out[1] = 0.22f + u / fh; break;
            case L3: out[0] = 0.20f; out[1] = 0.48f; break;
            case R3: out[0] = 0.80f; out[1] = 0.46f; break;
            case SELECT: out[0] = 0.50f - 1.2f * u / fw; out[1] = 0.90f; break;
            case START: out[0] = 0.50f + 1.2f * u / fw; out[1] = 0.90f; break;
            default: out[0] = 0.5f; out[1] = 0.5f;
        }
    }

    private final float[] tmp = new float[2];

    float cx(int c, int w, int h, float gs) {
        if (hasPos(c)) return it[c].x * w;
        defaultPos(c, w, h, gs, tmp);
        return tmp[0] * w;
    }

    float cy(int c, int w, int h, float gs) {
        if (hasPos(c)) return it[c].y * h;
        defaultPos(c, w, h, gs, tmp);
        return tmp[1] * h;
    }

    /** Fixa a posicao (em pixels), mantendo o centro dentro da tela. */
    void setCenter(int c, float px, float py, int w, int h) {
        it[c].x = Math.max(0.02f, Math.min(0.98f, px / Math.max(1, w)));
        it[c].y = Math.max(0.03f, Math.min(0.97f, py / Math.max(1, h)));
    }

    /** Largura e altura do controle em pixels (a bola do analogico e a area do direcional: diametro). */
    static void size(int c, float u, float scale, float[] out) {
        float s = u * scale;
        switch (c) {
            case DPAD: out[0] = out[1] = 3.46f * s; break;
            case STICK_L:
            case STICK_R: out[0] = out[1] = 2.7f * s; break;
            case L3:
            case R3: out[0] = out[1] = 1.0f * s; break;
            case SELECT:
            case START: out[0] = 1.6f * s; out[1] = 0.58f * s; break;
            case L1: case L2: case R1: case R2: out[0] = 2.0f * s; out[1] = 0.78f * s; break;
            default: out[0] = out[1] = 1.28f * s;   /* botoes redondos */
        }
    }

    /** O raio da area em que o dedo seleciona o controle no modo de edicao. */
    float editRadius(int c, float u) {
        float[] sz = new float[2];
        size(c, u, it[c].scale, sz);
        return Math.max(Math.max(sz[0], sz[1]) / 2f, 0.55f * u) + 0.15f * u;
    }

    /** O controle visivel mais perto do ponto, dentro da area de edicao (so no modo de edicao: inclui os escondidos). -1 se nenhum. */
    int pickForEdit(float x, float y, int w, int h, float gs) {
        float u = unit(w, h, gs), best = Float.MAX_VALUE;
        int pick = -1;
        for (int c = 0; c < N; c++) {
            float d = (float) Math.hypot(x - cx(c, w, h, gs), y - cy(c, w, h, gs));
            if (d <= editRadius(c, u) && d < best) {
                best = d;
                pick = c;
            }
        }
        return pick;
    }

    /** O raio da zona onde o dedo "pega" o analogico (maior que o desenho). */
    float stickZone(int c, float u) {
        return 2.4f * 1.35f * u * it[c].scale;
    }

    float stickRadius(int c, float u) {
        return 1.35f * u * it[c].scale;
    }

    /** Qual analogico (STICK_L ou STICK_R) o toque em (x,y) pega, ou -1. Escolhe o mais perto se as zonas se cruzam. */
    int stickAt(float x, float y, int w, int h, float gs) {
        float u = unit(w, h, gs), best = Float.MAX_VALUE;
        int pick = -1;
        for (int c = STICK_L; c <= STICK_R; c++) {
            if (!it[c].visible) continue;
            float d = (float) Math.hypot(x - cx(c, w, h, gs), y - cy(c, w, h, gs));
            if (d < stickZone(c, u) && d < best) {
                best = d;
                pick = c;
            }
        }
        return pick;
    }

    /** Os botoes do PS2 (bits do PadState) que um dedo em (x,y) aperta: direcional, botoes redondos e gatilhos visiveis. Os analogicos nao entram. */
    int buttonsAt(float x, float y, int w, int h, float gs) {
        float u = unit(w, h, gs);
        int b = 0;
        for (int c = 0; c < N; c++) {
            if (!it[c].visible) continue;
            float cx = cx(c, w, h, gs), cy = cy(c, w, h, gs), s = u * it[c].scale;
            switch (KIND[c]) {
                case K_DPAD: {
                    float dx = x - cx, dy = y - cy, r = (float) Math.hypot(dx, dy);
                    if (r < 1.95f * s && r > 0.3f * s) {
                        float ax = dx / r, ay = dy / r;
                        if (ax > 0.38f) b |= PadState.RIGHT;
                        if (ax < -0.38f) b |= PadState.LEFT;
                        if (ay > 0.38f) b |= PadState.DOWN;
                        if (ay < -0.38f) b |= PadState.UP;
                    }
                    break;
                }
                case K_ROUND: {
                    float hit = (c == L3 || c == R3 ? 0.75f : 0.9f) * s;
                    if (Math.hypot(x - cx, y - cy) < hit) b |= BIT[c];
                    break;
                }
                case K_PILL: {
                    float[] sz = new float[2];
                    size(c, u, it[c].scale, sz);
                    float m = 0.12f * s;
                    if (Math.abs(x - cx) <= sz[0] / 2 + m && Math.abs(y - cy) <= sz[1] / 2 + m) b |= BIT[c];
                    break;
                }
                default:
                    break;
            }
        }
        return b;
    }

    /* ------------------------------------------------------------------ JSON */
    String toJson() {
        JSONObject o = new JSONObject();
        try {
            o.put("v", 2);
            for (int c = 0; c < N; c++) {
                Item i = it[c];
                JSONObject j = new JSONObject();
                if (hasPos(c)) {
                    j.put("x", Math.round(i.x * 10000) / 10000.0);
                    j.put("y", Math.round(i.y * 10000) / 10000.0);
                }
                if (Math.abs(i.scale - 1f) > 0.001f) j.put("s", Math.round(i.scale * 1000) / 1000.0);
                if (i.opacity != DEF_OPACITY) j.put("o", i.opacity);
                if (i.visible != SHOWN[c]) j.put("on", i.visible);
                if (j.length() > 0) o.put(ID[c], j);
            }
        } catch (JSONException e) {
            /* nao acontece com chaves fixas */
        }
        return o.toString();
    }

    /** Le o JSON; qualquer coisa ruim vira o valor padrao daquele campo (nunca lanca). */
    static PadLayout fromJson(String s) {
        PadLayout l = new PadLayout();
        if (s == null || s.isEmpty()) return l;
        try {
            JSONObject o = new JSONObject(s);
            for (int c = 0; c < N; c++) {
                JSONObject j = o.optJSONObject(ID[c]);
                if (j == null) continue;
                Item i = l.it[c];
                if (j.has("x") && j.has("y")) {
                    double x = j.optDouble("x", Double.NaN), y = j.optDouble("y", Double.NaN);
                    if (!Double.isNaN(x) && !Double.isNaN(y) && !Double.isInfinite(x) && !Double.isInfinite(y)) {
                        i.x = (float) Math.max(0.02, Math.min(0.98, x));
                        i.y = (float) Math.max(0.03, Math.min(0.97, y));
                    }
                }
                double sc = j.optDouble("s", 1.0);
                if (!Double.isNaN(sc) && !Double.isInfinite(sc)) i.scale = (float) Math.max(MIN_SCALE, Math.min(MAX_SCALE, sc));
                i.opacity = Math.max(MIN_OPACITY, Math.min(MAX_OPACITY, j.optInt("o", DEF_OPACITY)));
                i.visible = j.optBoolean("on", SHOWN[c]);
            }
        } catch (JSONException e) {
            return new PadLayout();
        }
        return l;
    }

    /**
     * Converte as posicoes do layout antigo (seis grupos, "pos_<g>_x/y") para este: cada controle recebe a posicao exata que tinha,
     * na tela w x h e com o tamanho geral gs. gx/gy: a posicao de cada grupo antigo (0 direcional, 1 analogico, 2 botoes, 3 L1/L2, 4 R1/R2, 5 select/start).
     */
    static PadLayout fromLegacy(float[] gx, float[] gy, int w, int h, float gs) {
        PadLayout l = new PadLayout();
        float u = unit(w, h, gs), d = 1.15f * u, fw = Math.max(1, w), fh = Math.max(1, h);
        l.it[DPAD].x = gx[0]; l.it[DPAD].y = gy[0];
        l.it[STICK_L].x = gx[1]; l.it[STICK_L].y = gy[1];
        l.it[TRIANGLE].x = gx[2]; l.it[TRIANGLE].y = gy[2] - d / fh;
        l.it[CIRCLE].x = gx[2] + d / fw; l.it[CIRCLE].y = gy[2];
        l.it[CROSS].x = gx[2]; l.it[CROSS].y = gy[2] + d / fh;
        l.it[SQUARE].x = gx[2] - d / fw; l.it[SQUARE].y = gy[2];
        l.it[L2].x = gx[3]; l.it[L2].y = gy[3];
        l.it[L1].x = gx[3]; l.it[L1].y = gy[3] + u / fh;
        l.it[R2].x = gx[4]; l.it[R2].y = gy[4];
        l.it[R1].x = gx[4]; l.it[R1].y = gy[4] + u / fh;
        l.it[SELECT].x = gx[5] - 1.2f * u / fw; l.it[SELECT].y = gy[5];
        l.it[START].x = gx[5] + 1.2f * u / fw; l.it[START].y = gy[5];
        for (int c = 0; c < N; c++) {
            if (l.hasPos(c)) {
                l.it[c].x = Math.max(0.02f, Math.min(0.98f, l.it[c].x));
                l.it[c].y = Math.max(0.03f, Math.min(0.97f, l.it[c].y));
            }
        }
        return l;
    }
}
