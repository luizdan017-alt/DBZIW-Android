package com.dbziw.game;

/** Opcoes de resolucao: tamanho da imagem de saida e escala interna (em % do tamanho de saida). */
final class Quality {
    private Quality() {}

    static final int[][] OUT = {{960, 544}, {1280, 720}, {1600, 900}, {1920, 1080}};
    static final String[] OUT_LABELS = {"960×544 (padrão)", "1280×720 (HD)", "1600×900 (HD+)", "1920×1080 (Full HD)"};
    static final int[] SCALES = {50, 60, 70, 80, 90, 100, 125, 150, 175, 200, 250, 300};

    static String[] scaleLabels() {
        String[] s = new String[SCALES.length];
        for (int i = 0; i < s.length; i++) s[i] = SCALES[i] + "%" + (SCALES[i] == 100 ? " (padrão)" : "");
        return s;
    }

    static int outIndex(int v) {
        return v >= 0 && v < OUT.length ? v : 0;
    }

    static int scaleIndex(int pct) {
        for (int i = 0; i < SCALES.length; i++) if (SCALES[i] == pct) return i;
        return 5;
    }

    /** Texto da resolucao interna (o que o jogo realmente desenha), com o mesmo limite de 4x do runtime. */
    static String describe(int outIdx, int pct) {
        int w = OUT[outIndex(outIdx)][0], h = OUT[outIndex(outIdx)][1];
        float rsx = w / 512f * pct / 100f, rsy = h / 448f * pct / 100f;
        boolean cut = rsx > 4f || rsy > 4f;
        if (rsx > 4f) rsx = 4f;
        if (rsy > 4f) rsy = 4f;
        return "Desenha em " + Math.round(512 * rsx) + "×" + Math.round(448 * rsy) + " e entrega " + w + "×" + h + " à tela"
                + (cut ? "  (limitado a 4× a resolução do PS2)" : "");
    }
}
