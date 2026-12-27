package com.dbziw.game;

/** Junta toque + controle fisico e envia ao runtime (bits do controle do PS2, ativos em 1). */
public final class PadState {
    public static final int L2 = 0x0001, R2 = 0x0002, L1 = 0x0004, R1 = 0x0008;
    public static final int TRIANGLE = 0x0010, CIRCLE = 0x0020, CROSS = 0x0040, SQUARE = 0x0080;
    public static final int SELECT = 0x0100, L3 = 0x0200, R3 = 0x0400, START = 0x0800;
    public static final int UP = 0x1000, RIGHT = 0x2000, DOWN = 0x4000, LEFT = 0x8000;

    private static int touchBtn, physBtn, hatBtn;
    private static int tLx = 128, tLy = 128, tRx = 128, tRy = 128;
    private static int pLx = 128, pLy = 128, pRx = 128, pRy = 128;
    private static int lastB = -1, lastRx = -1, lastRy = -1, lastLx = -1, lastLy = -1;

    private PadState() {}

    public static synchronized void setTouch(int buttons, int lx, int ly) {
        setTouch(buttons, lx, ly, 128, 128);
    }

    /** Toque: botoes e os dois analogicos da tela (128 = centro). Um controle fisico com o analogico fora do centro tem prioridade. */
    public static synchronized void setTouch(int buttons, int lx, int ly, int rx, int ry) {
        touchBtn = buttons;
        tLx = lx;
        tLy = ly;
        tRx = rx;
        tRy = ry;
        push();
    }

    public static synchronized void setPhysKey(int bit, boolean down) {
        if (down) physBtn |= bit; else physBtn &= ~bit;
        push();
    }

    public static synchronized void setPhysAxes(int hat, int lx, int ly, int rx, int ry) {
        hatBtn = hat;
        pLx = lx;
        pLy = ly;
        pRx = rx;
        pRy = ry;
        push();
    }

    private static boolean centered(int v) {
        return v > 128 - 24 && v < 128 + 24;
    }

    private static void push() {
        int b = touchBtn | physBtn | hatBtn;
        int lx = centered(pLx) ? tLx : pLx;
        int ly = centered(pLy) ? tLy : pLy;
        int rx = centered(pRx) ? tRx : pRx;
        int ry = centered(pRy) ? tRy : pRy;
        if (b == lastB && lx == lastLx && ly == lastLy && rx == lastRx && ry == lastRy) return;
        lastB = b; lastLx = lx; lastLy = ly; lastRx = rx; lastRy = ry;
        try {
            Native.setPad(b, rx, ry, lx, ly);
        } catch (Throwable t) {
            /* biblioteca ausente: a MainActivity ja mostrou o erro */
        }
    }
}
