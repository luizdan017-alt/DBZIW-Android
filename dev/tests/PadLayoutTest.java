package com.dbziw.game;

/** Testa no computador (JVM) o modelo dos controles na tela: padroes, JSON, acerto de toque, escolha de analogico, edicao, migracao. */
public class PadLayoutTest {
    static int bad;
    static void check(String n, boolean ok) { System.out.println("[" + (ok ? "OK" : "FALHA") + "] " + n); if (!ok) bad++; }
    static boolean near(float a, float b) { return Math.abs(a - b) < 0.0015f; }
    static final int W = 1920, H = 1080;

    public static void main(String[] a) {
        PadLayout l = new PadLayout();
        check("15 controles; analogico direito, L3 e R3 comecam ocultos", PadLayout.N == 15 && !l.get(PadLayout.STICK_R).visible && !l.get(PadLayout.L3).visible && !l.get(PadLayout.R3).visible
            && l.get(PadLayout.DPAD).visible && l.get(PadLayout.START).visible);
        check("tabelas com 15 entradas", PadLayout.NAME.length == 15 && PadLayout.ID.length == 15 && PadLayout.KIND.length == 15 && PadLayout.BIT.length == 15 && PadLayout.SHOWN.length == 15 && PadLayout.LABEL.length == 15);
        check("ids unicos", new java.util.HashSet<String>(java.util.Arrays.asList(PadLayout.ID)).size() == 15);
        check("padrao nao serializa nada: {\"v\":2}", l.toJson().equals("{\"v\":2}"));

        /* JSON: ida e volta */
        l.get(PadLayout.CROSS).x = 0.9f; l.get(PadLayout.CROSS).y = 0.8f; l.get(PadLayout.CROSS).scale = 1.5f; l.get(PadLayout.CROSS).opacity = 80;
        l.get(PadLayout.L3).visible = true; l.get(PadLayout.START).visible = false;
        PadLayout r = PadLayout.fromJson(l.toJson());
        PadLayout.Item c = r.get(PadLayout.CROSS);
        check("JSON ida e volta (posicao, escala, opacidade, visibilidade)", near(c.x, 0.9f) && near(c.y, 0.8f) && near(c.scale, 1.5f) && c.opacity == 80 && r.get(PadLayout.L3).visible && !r.get(PadLayout.START).visible);
        check("controle sem mudanca continua com posicao padrao (NaN)", !r.hasPos(PadLayout.DPAD) && r.get(PadLayout.DPAD).scale == 1f && r.get(PadLayout.DPAD).opacity == PadLayout.DEF_OPACITY);
        check("so a posicao inteira conta (x sem y e ignorado)", !PadLayout.fromJson("{\"dpad\":{\"x\":0.5}}").hasPos(PadLayout.DPAD));
        for (String bad : new String[]{null, "", "{", "[]", "nao json", "{\"dpad\":5}", "{\"dpad\":{\"x\":\"a\",\"y\":null,\"s\":\"b\",\"o\":\"c\",\"on\":3}}", "{\"v\":99,\"zzz\":{}}"}) {
            PadLayout g = PadLayout.fromJson(bad);
            boolean ok = g.get(PadLayout.DPAD).scale == 1f && g.get(PadLayout.DPAD).opacity == PadLayout.DEF_OPACITY;
            check("JSON ruim vira padrao: " + bad, ok);
        }
        PadLayout cl = PadLayout.fromJson("{\"dpad\":{\"x\":5,\"y\":-3,\"s\":99,\"o\":500},\"l1\":{\"s\":0.0001,\"o\":-4}}");
        check("valores fora do limite sao limitados", cl.get(PadLayout.DPAD).x == 0.98f && cl.get(PadLayout.DPAD).y == 0.03f && cl.get(PadLayout.DPAD).scale == PadLayout.MAX_SCALE
            && cl.get(PadLayout.DPAD).opacity == 100 && cl.get(PadLayout.L1).scale == PadLayout.MIN_SCALE && cl.get(PadLayout.L1).opacity == 10);
        check("NaN/infinito no JSON nao entra", !PadLayout.fromJson("{\"dpad\":{\"x\":1e999,\"y\":0.5}}").hasPos(PadLayout.DPAD));

        /* posicao padrao: adapta a tela e ao tamanho geral */
        float[] p1 = new float[2], p2 = new float[2];
        PadLayout.defaultPos(PadLayout.CIRCLE, 1920, 1080, 1f, p1);
        PadLayout.defaultPos(PadLayout.CIRCLE, 1080, 1920, 1f, p2);
        check("padrao: circulo fica a direita do centro dos botoes", p1[0] > 0.87f && near(p1[1], 0.68f));
        float[] p3 = new float[2];
        PadLayout.defaultPos(PadLayout.CIRCLE, 1920, 1080, 1.5f, p3);
        check("tamanho geral maior afasta os botoes (losango proporcional)", p3[0] > p1[0]);

        /* acerto de toque (padrao, 1920x1080, gs = 1) */
        PadLayout d = new PadLayout();
        float u = PadLayout.unit(W, H, 1f);
        check("unidade 1080p = 0.115*1080", near(u / 124.2f, 1f));
        int[] face = {PadLayout.TRIANGLE, PadLayout.CIRCLE, PadLayout.CROSS, PadLayout.SQUARE};
        for (int f : face) {
            int bits = d.buttonsAt(d.cx(f, W, H, 1f), d.cy(f, W, H, 1f), W, H, 1f);
            check("toque no centro de " + PadLayout.NAME[f] + " aperta so ele", bits == PadLayout.BIT[f]);
        }
        check("toque no vazio nao aperta nada", d.buttonsAt(W / 2f, H / 2f, W, H, 1f) == 0);
        for (int p : new int[]{PadLayout.L1, PadLayout.L2, PadLayout.R1, PadLayout.R2, PadLayout.SELECT, PadLayout.START}) {
            check("gatilho/pilula " + PadLayout.NAME[p], d.buttonsAt(d.cx(p, W, H, 1f), d.cy(p, W, H, 1f), W, H, 1f) == PadLayout.BIT[p]);
        }
        float dx = d.cx(PadLayout.DPAD, W, H, 1f), dy = d.cy(PadLayout.DPAD, W, H, 1f);
        check("direcional: cima", d.buttonsAt(dx, dy - 1.2f * u, W, H, 1f) == PadState.UP);
        check("direcional: direita", d.buttonsAt(dx + 1.2f * u, dy, W, H, 1f) == PadState.RIGHT);
        check("direcional: diagonal baixo+esquerda", d.buttonsAt(dx - 0.9f * u, dy + 0.9f * u, W, H, 1f) == (PadState.DOWN | PadState.LEFT));
        check("direcional: o miolo nao aperta", d.buttonsAt(dx, dy, W, H, 1f) == 0);
        check("direcional: fora do disco nao aperta", d.buttonsAt(dx + 2.2f * u, dy, W, H, 1f) == 0);
        check("controle oculto nao recebe toque (L3)", d.buttonsAt(d.cx(PadLayout.L3, W, H, 1f), d.cy(PadLayout.L3, W, H, 1f), W, H, 1f) == 0);
        d.get(PadLayout.L3).visible = true;
        check("mostrar L3 passa a receber toque", d.buttonsAt(d.cx(PadLayout.L3, W, H, 1f), d.cy(PadLayout.L3, W, H, 1f), W, H, 1f) == PadState.L3);
        d.get(PadLayout.CROSS).visible = false;
        check("ocultar X: o toque nele nao aperta", d.buttonsAt(d.cx(PadLayout.CROSS, W, H, 1f), d.cy(PadLayout.CROSS, W, H, 1f), W, H, 1f) == 0);
        d.get(PadLayout.CROSS).visible = true;
        float cxr = d.cx(PadLayout.CIRCLE, W, H, 1f), cyr = d.cy(PadLayout.CIRCLE, W, H, 1f);
        check("0.8u do centro do circulo aperta; 1.0u nao (raio de toque 0.9u)", d.buttonsAt(cxr + 0.8f * u, cyr, W, H, 1f) == PadState.CIRCLE && d.buttonsAt(cxr + 1.0f * u, cyr, W, H, 1f) == 0);
        d.get(PadLayout.CIRCLE).scale = 2f;
        check("botao dobrado de tamanho tem o dobro de alcance", (d.buttonsAt(cxr + 1.6f * u, cyr, W, H, 1f) & PadState.CIRCLE) != 0);
        d.get(PadLayout.CIRCLE).scale = 1f;
        PadLayout m = new PadLayout();
        m.setCenter(PadLayout.SQUARE, 960, 540, W, H);
        check("mover um botao muda so a posicao dele", near(m.get(PadLayout.SQUARE).x, 0.5f) && near(m.get(PadLayout.SQUARE).y, 0.5f) && !m.hasPos(PadLayout.CIRCLE));
        check("mover com o botao: o toque no lugar novo aperta", m.buttonsAt(960, 540, W, H, 1f) == PadState.SQUARE);
        m.setCenter(PadLayout.SQUARE, -50, 5000, W, H);
        check("o centro nao sai da tela", m.get(PadLayout.SQUARE).x == 0.02f && m.get(PadLayout.SQUARE).y == 0.97f);

        /* analogicos */
        PadLayout s = new PadLayout();
        float sx = s.cx(PadLayout.STICK_L, W, H, 1f), sy = s.cy(PadLayout.STICK_L, W, H, 1f);
        check("toque na zona pega o analogico esquerdo", s.stickAt(sx + 2f * u, sy, W, H, 1f) == PadLayout.STICK_L);
        check("toque longe nao pega", s.stickAt(W / 2f, 20, W, H, 1f) == -1);
        check("analogico direito oculto nao pega", s.stickAt(s.cx(PadLayout.STICK_R, W, H, 1f), s.cy(PadLayout.STICK_R, W, H, 1f), W, H, 1f) == -1);
        s.get(PadLayout.STICK_R).visible = true;
        check("mostrado, o direito pega", s.stickAt(s.cx(PadLayout.STICK_R, W, H, 1f), s.cy(PadLayout.STICK_R, W, H, 1f), W, H, 1f) == PadLayout.STICK_R);
        check("analogicos nunca contam como botao", s.buttonsAt(sx, sy, W, H, 1f) == 0);
        s.setCenter(PadLayout.STICK_R, sx + 1.5f * u, sy, W, H);
        check("zonas que se cruzam: pega o mais perto", s.stickAt(sx + 1.4f * u, sy, W, H, 1f) == PadLayout.STICK_R && s.stickAt(sx + 0.2f * u, sy, W, H, 1f) == PadLayout.STICK_L);

        /* edicao */
        PadLayout e = new PadLayout();
        check("edicao: toca no triangulo -> seleciona o triangulo", e.pickForEdit(e.cx(PadLayout.TRIANGLE, W, H, 1f), e.cy(PadLayout.TRIANGLE, W, H, 1f), W, H, 1f) == PadLayout.TRIANGLE);
        check("edicao: seleciona tambem os ocultos (R3)", e.pickForEdit(e.cx(PadLayout.R3, W, H, 1f), e.cy(PadLayout.R3, W, H, 1f), W, H, 1f) == PadLayout.R3);
        check("edicao: toque no vazio nao seleciona", e.pickForEdit(W / 2f, H / 2f, W, H, 1f) == -1);
        e.resetControl(PadLayout.TRIANGLE);
        e.get(PadLayout.TRIANGLE).scale = 2f; e.setCenter(PadLayout.TRIANGLE, 100, 100, W, H); e.get(PadLayout.TRIANGLE).visible = false; e.resetControl(PadLayout.TRIANGLE);
        check("restaurar um controle volta ao padrao (posicao, escala, visibilidade)", !e.hasPos(PadLayout.TRIANGLE) && e.get(PadLayout.TRIANGLE).scale == 1f && e.get(PadLayout.TRIANGLE).visible);
        e.get(PadLayout.R1).scale = 1.7f; e.resetAll();
        check("restaurar tudo", e.toJson().equals("{\"v\":2}"));

        /* migracao do layout antigo: as posicoes padrao antigas reproduzem o padrao novo */
        float[] ox = {0.13f, 0.31f, 0.87f, 0.07f, 0.93f, 0.50f}, oy = {0.70f, 0.74f, 0.68f, 0.22f, 0.22f, 0.90f};
        PadLayout mig = PadLayout.fromLegacy(ox, oy, W, H, 1f);
        PadLayout def = new PadLayout();
        boolean same = true;
        for (int k = 0; k < PadLayout.N; k++) {
            if (!mig.hasPos(k)) continue;
            same &= near(mig.cx(k, W, H, 1f) / W, def.cx(k, W, H, 1f) / W) && near(mig.cy(k, W, H, 1f) / H, def.cy(k, W, H, 1f) / H);
        }
        check("migracao: posicoes antigas padrao = posicoes novas padrao (12 controles)", same);
        int mapped = 0; for (int k = 0; k < PadLayout.N; k++) if (mig.hasPos(k)) mapped++;
        check("migracao cobre os 12 controles antigos e deixa os novos no padrao", mapped == 12 && !mig.hasPos(PadLayout.STICK_R) && !mig.hasPos(PadLayout.L3) && !mig.hasPos(PadLayout.R3));
        float[] mx = {0.2f, 0.4f, 0.8f, 0.1f, 0.9f, 0.5f}, my = {0.6f, 0.7f, 0.5f, 0.3f, 0.3f, 0.8f};
        PadLayout mv = PadLayout.fromLegacy(mx, my, W, H, 1f);
        check("migracao com posicoes do usuario: o grupo dos botoes volta a ser um losango em torno do ponto antigo",
            near(mv.cx(PadLayout.TRIANGLE, W, H, 1f) / W, 0.8f) && near(mv.cy(PadLayout.CIRCLE, W, H, 1f) / H, 0.5f) && near(mv.cy(PadLayout.CROSS, W, H, 1f) / H - 0.5f, 1.15f * u / H) );
        System.out.println(bad == 0 ? "RESULTADO: TUDO CERTO" : "RESULTADO: " + bad + " FALHA(S)");
        System.exit(bad == 0 ? 0 : 1);
    }
}
