package com.dbziw.game;

import android.app.Activity;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.ImageView;

/** O editor dos controles na tela, fora do jogo: o mesmo TouchOverlay e o mesmo painel do MENU do jogo, gravando nas mesmas
 *  preferencias, que o jogo le ao iniciar. */
public class ControlsEditorActivity extends Activity {
    private TouchOverlay pad;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        Diag.install(this);
        Sfx.init(this);
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Ui.BG);
        ImageView back = new ImageView(this);
        back.setScaleType(ImageView.ScaleType.CENTER_CROP);
        back.setImageDrawable(Ui.image(this, "art_banner"));
        back.setAlpha(0.35f);
        root.addView(back, new FrameLayout.LayoutParams(-1, -1));

        pad = new TouchOverlay(this);
        pad.setPrefs(getSharedPreferences("iw", MODE_MULTI_PROCESS));
        root.addView(pad, new FrameLayout.LayoutParams(-1, -1));

        PadEditPanel panel = new PadEditPanel(this, pad);
        pad.setEditListener(panel);
        FrameLayout.LayoutParams pl = new FrameLayout.LayoutParams((int) Ui.dp(this, 520), -2, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        pl.bottomMargin = (int) Ui.dp(this, 8);
        root.addView(panel, pl);

        Widgets.GlossyButton done = new Widgets.GlossyButton(this, true);
        done.setLabel("CONCLUIR");
        done.setTextFraction(0.46f);
        done.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                finish();
            }
        });
        FrameLayout.LayoutParams dl = new FrameLayout.LayoutParams((int) Ui.dp(this, 190), (int) Ui.dp(this, 56), Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        dl.topMargin = (int) Ui.dp(this, 10);
        root.addView(done, dl);
        setContentView(root);
        pad.setEdit(true);
        panel.refresh();
    }

    @Override
    public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) {
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    @Override
    protected void onPause() {
        super.onPause();
        pad.save();
    }
}
