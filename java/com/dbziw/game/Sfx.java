package com.dbziw.game;

import android.content.Context;
import android.media.AudioAttributes;
import android.media.SoundPool;

/** O efeito de toque da interface (res/raw/ui_tap.wav). Sem init() fica mudo. */
final class Sfx {
    private static SoundPool pool;
    private static int tap;

    private Sfx() {}

    static synchronized void init(Context c) {
        if (pool != null) return;
        Context app = c.getApplicationContext();
        pool = new SoundPool.Builder().setMaxStreams(3).setAudioAttributes(new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build()).build();
        int id = app.getResources().getIdentifier("ui_tap", "raw", app.getPackageName());
        tap = id == 0 ? 0 : pool.load(app, id, 1);
    }

    static void tap() {
        if (pool != null && tap != 0) pool.play(tap, 0.8f, 0.8f, 1, 0, 1f);
    }
}
