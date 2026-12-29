package com.dbziw.game;

import android.content.SharedPreferences;

/** As escolhas de dificuldade da CPU (nivel da IA, 0 a 15; -1 = o que o jogo escolher). */
final class Difficulty {
    static final String[] LABELS = {"Do jogo", "Muito fácil", "Fácil", "Normal", "Difícil", "Máxima"};
    static final int[] LEVELS = {-1, 0, 3, 7, 11, 15};

    private Difficulty() {}

    static int index(SharedPreferences p) {
        int v = p.getInt("cpu_level", -1);
        for (int k = 0; k < LEVELS.length; k++) if (LEVELS[k] == v) return k;
        return 0;
    }
}
