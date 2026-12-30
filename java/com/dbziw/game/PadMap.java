package com.dbziw.game;

import java.util.ArrayList;
import java.util.List;
import java.util.Set;

/** Mapa de um controle fisico para o controle do PS2. Java puro (sem Android) para poder ser testado no computador.
 *  Acoes 0..15: o bit (1 << acao) de PadState. Acoes 16..23: direcoes dos analogicos (LX-, LX+, LY-, LY+, RX-, RX+, RY-, RY+).
 *  Os numeros de tecla e de eixo sao os de KeyEvent e MotionEvent. */
final class PadMap {
    static final int ACTIONS = 24, AXES = 64;
    /** Tecla sem codigo no Android: guardada como SCAN + scanCode. */
    static final int SCAN = 100000;
    static final String[] NAMES = {"L2", "R2", "L1", "R1", "TRIÂNGULO", "CÍRCULO", "X (CRUZ)", "QUADRADO",
            "SELECT", "L3", "R3", "START", "CIMA", "DIREITA", "BAIXO", "ESQUERDA",
            "ANALÓGICO E. ←", "ANALÓGICO E. →", "ANALÓGICO E. ↑", "ANALÓGICO E. ↓",
            "ANALÓGICO D. ←", "ANALÓGICO D. →", "ANALÓGICO D. ↑", "ANALÓGICO D. ↓"};

    static final class Bind {
        final int code;   /* tecla, ou eixo */
        final int sign;   /* 0 = tecla; +1/-1 = sentido do eixo */
        final int rest;   /* valor do eixo solto: -1, 0 ou 1 */

        Bind(int code, int sign, int rest) {
            this.code = code;
            this.sign = sign;
            this.rest = rest;
        }

        boolean same(Bind o) {
            return code == o.code && sign == o.sign;
        }

        String save() {
            return sign == 0 ? "k" + code : "a" + code + ":" + sign + ":" + rest;
        }
    }

    static final class State {
        int buttons, lx = 128, ly = 128, rx = 128, ry = 128;
    }

    private final List<List<Bind>> binds = new ArrayList<List<Bind>>();

    PadMap() {
        for (int i = 0; i < ACTIONS; i++) binds.add(new ArrayList<Bind>());
    }

    List<Bind> get(int action) {
        return binds.get(action);
    }

    private void key(int action, int code) {
        binds.get(action).add(new Bind(code, 0, 0));
    }

    private void axis(int action, int ax, int sign) {
        binds.get(action).add(new Bind(ax, sign, 0));
    }

    /** rightOnRx: analogico direito em RX/RY (em vez de Z/RZ). zrzTriggers: Z e RZ sao gatilhos. */
    static PadMap defaults(boolean rightOnRx, boolean zrzTriggers) {
        PadMap m = new PadMap();
        /* nomes padrao do Android: DPAD_*, BUTTON_A.. */
        m.key(12, 19); m.key(14, 20); m.key(15, 21); m.key(13, 22);
        m.key(6, 96); m.key(5, 97); m.key(7, 99); m.key(4, 100);
        m.key(2, 102); m.key(3, 103); m.key(0, 104); m.key(1, 105);
        m.key(9, 106); m.key(10, 107); m.key(11, 108); m.key(8, 109);
        /* controles genericos, BUTTON_1..BUTTON_12, na ordem comum dos adaptadores USB estilo PS2 */
        int[] generic = {4, 5, 6, 7, 0, 1, 2, 3, 8, 11, 9, 10};
        for (int i = 0; i < generic.length; i++) m.key(generic[i], 188 + i);
        m.axis(15, 15, -1); m.axis(13, 15, 1); m.axis(12, 16, -1); m.axis(14, 16, 1);   /* HAT_X, HAT_Y */
        m.axis(0, 17, 1); m.axis(0, 23, 1); m.axis(1, 18, 1); m.axis(1, 22, 1);         /* LTRIGGER, BRAKE, RTRIGGER, GAS */
        if (zrzTriggers) { m.axis(0, 11, 1); m.axis(1, 14, 1); }
        m.axis(16, 0, -1); m.axis(17, 0, 1); m.axis(18, 1, -1); m.axis(19, 1, 1);
        int x = rightOnRx ? 12 : 11, y = rightOnRx ? 13 : 14;
        m.axis(20, x, -1); m.axis(21, x, 1); m.axis(22, y, -1); m.axis(23, y, 1);
        return m;
    }

    /** A acao passa a usar so estas entradas, que saem de qualquer outra acao. */
    void assign(int action, List<Bind> inputs) {
        for (List<Bind> l : binds)
            for (int i = l.size() - 1; i >= 0; i--)
                for (Bind b : inputs)
                    if (l.get(i).same(b)) { l.remove(i); break; }
        binds.get(action).clear();
        binds.get(action).addAll(inputs);
    }

    void clear(int action) {
        binds.get(action).clear();
    }

    boolean usesKey(int code) {
        for (List<Bind> l : binds)
            for (Bind b : l)
                if (b.sign == 0 && b.code == code) return true;
        return false;
    }

    String save() {
        StringBuilder s = new StringBuilder("v1");
        for (int a = 0; a < ACTIONS; a++) {
            s.append(';');
            for (int i = 0; i < binds.get(a).size(); i++) {
                if (i > 0) s.append(',');
                s.append(binds.get(a).get(i).save());
            }
        }
        return s.toString();
    }

    /** null se o texto nao for um mapa valido. */
    static PadMap load(String text) {
        if (text == null) return null;
        String[] parts = text.split(";", -1);
        if (parts.length != ACTIONS + 1 || !parts[0].equals("v1")) return null;
        PadMap m = new PadMap();
        try {
            for (int a = 0; a < ACTIONS; a++) {
                if (parts[a + 1].isEmpty()) continue;
                for (String t : parts[a + 1].split(",")) {
                    if (t.startsWith("k")) {
                        m.key(a, Integer.parseInt(t.substring(1)));
                    } else if (t.startsWith("a")) {
                        String[] f = t.substring(1).split(":");
                        int ax = Integer.parseInt(f[0]), sign = Integer.parseInt(f[1]), rest = Integer.parseInt(f[2]);
                        if (ax < 0 || ax >= AXES || (sign != 1 && sign != -1) || rest < -1 || rest > 1) return null;
                        m.binds.get(a).add(new Bind(ax, sign, rest));
                    } else {
                        return null;
                    }
                }
            }
        } catch (RuntimeException e) {
            return null;
        }
        return m;
    }

    /** Quanto a entrada esta acionada, de 0 a 1. */
    private static float amount(Bind b, Set<Integer> keys, float[] axes, boolean[] seen) {
        if (b.sign == 0) return keys.contains(b.code) ? 1f : 0f;
        if (!seen[b.code]) return 0f;
        float v = (axes[b.code] - b.rest) * b.sign / (b.rest == 0 ? 1f : 2f);
        /* gatilho que repousa em -1 le 0 ate o primeiro movimento: a metade do curso fica de folga */
        if (b.rest != 0) v = (v - 0.5f) * 2f;
        return v <= 0f ? 0f : Math.min(1f, v);
    }

    State evaluate(Set<Integer> keys, float[] axes, boolean[] seen) {
        State s = new State();
        float[] dir = new float[8];
        for (int a = 0; a < ACTIONS; a++) {
            for (Bind b : binds.get(a)) {
                float v = amount(b, keys, axes, seen);
                if (a < 16) {
                    if (v > 0.5f || (b.rest != 0 && v > 0.1f)) s.buttons |= 1 << a;
                } else {
                    dir[a - 16] = Math.max(dir[a - 16], v);
                }
            }
        }
        s.lx = stick(dir[1] - dir[0]);
        s.ly = stick(dir[3] - dir[2]);
        s.rx = stick(dir[5] - dir[4]);
        s.ry = stick(dir[7] - dir[6]);
        return s;
    }

    private static int stick(float v) {
        if (Math.abs(v) < 0.15f) return 128;
        return Math.max(0, Math.min(255, 128 + Math.round(v * 127f)));
    }
}
