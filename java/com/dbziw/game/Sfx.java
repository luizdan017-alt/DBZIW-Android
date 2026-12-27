package com.dbziw.game;

import android.content.Context;
import android.media.AudioAttributes;
import android.media.SoundPool;

/** Os dois efeitos do launcher: "nav" (abas e seletores) e "ok" (botoes de acao). Sem init() (processo do jogo) fica mudo. */
final class Sfx {
    private static SoundPool pool;
    private static int nav, ok;

    private Sfx() {}

    static synchronized void init(Context c) {
        if (pool != null) return;
        Context app = c.getApplicationContext();
        pool = new SoundPool.Builder().setMaxStreams(3).setAudioAttributes(new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build()).build();
        nav = load(app, "sfx_nav");
        ok = load(app, "sfx_ok");
    }

    private static int load(Context c, String name) {
        int id = c.getResources().getIdentifier(name, "raw", c.getPackageName());
        return id == 0 ? 0 : pool.load(c, id, 1);
    }

    static void nav() {
        play(nav);
    }

    static void ok() {
        play(ok);
    }

    private static void play(int id) {
        if (pool != null && id != 0) pool.play(id, 0.8f, 0.8f, 1, 0, 1f);
    }
}
