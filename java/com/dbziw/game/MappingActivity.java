package com.dbziw.game;

import android.app.Activity;
import android.content.SharedPreferences;
import android.hardware.input.InputManager;
import android.os.Bundle;
import android.os.Handler;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.List;
import java.util.HashMap;

/** Mapeamento do controle fisico: toque numa funcao e aperte o botao (ou mova o eixo) do controle. */
public class MappingActivity extends Activity implements InputManager.InputDeviceListener {
    private SharedPreferences prefs;
    private InputManager manager;
    private InputDevice device;
    private PadMap map;
    private TextView status, last;
    private final Widgets.GlossyButton[] rows = new Widgets.GlossyButton[PadMap.ACTIONS];
    private final Handler handler = new Handler();

    private int capturing = -1;
    private InputDevice captureDevice;
    private final List<PadMap.Bind> captured = new ArrayList<PadMap.Bind>();
    private float capturedDiff;
    private final HashMap<Integer, float[]> values = new HashMap<Integer, float[]>();
    private final HashMap<Integer, float[]> baseline = new HashMap<Integer, float[]>();

    /* junta o que o mesmo movimento envia (ex.: gatilho que manda tecla e eixo) */
    private final Runnable commit = new Runnable() {
        @Override
        public void run() {
            if (capturing < 0 || captured.isEmpty()) return;
            use(captureDevice);
            map.assign(capturing, captured);
            save();
            stopCapture();
        }
    };

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        Diag.install(this);
        prefs = getSharedPreferences("iw", MODE_MULTI_PROCESS);
        manager = (InputManager) getSystemService(INPUT_SERVICE);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        int m = (int) Ui.dp(this, 16);
        col.setPadding(m, m, m, m);
        col.setBackgroundColor(Ui.BG);
        status = text(15f);
        col.addView(status);
        last = text(13f);
        col.addView(last);
        button(col, "CONCLUIR", true, new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                finish();
            }
        });
        button(col, "RESTAURAR ESTE CONTROLE", false, new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                stopCapture();
                prefs.edit().remove(ControllerInput.prefKey(device)).commit();
                map = ControllerInput.mapFor(prefs, device);
                refresh();
            }
        });
        TextView help = text(12f);
        help.setText("Toque na função e aperte o botão ou mova o eixo. Toque duas vezes na mesma linha para deixar sem botão. Solte os analógicos antes de tocar.");
        col.addView(help);
        for (int i = 0; i < PadMap.ACTIONS; i++) {
            final int action = i;
            rows[i] = button(col, "", false, new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    if (capturing != action) {
                        startCapture(action);
                        return;
                    }
                    stopCapture();   /* segundo toque na mesma linha: fica sem botao */
                    map.clear(action);
                    save();
                    refresh();
                }
            });
        }
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Ui.BG);
        scroll.addView(col);
        setContentView(scroll);
        manager.registerInputDeviceListener(this, null);
        use(firstPad());
        refresh();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        handler.removeCallbacks(commit);
        manager.unregisterInputDeviceListener(this);
    }

    private TextView text(float sp) {
        TextView t = new TextView(this);
        t.setTextSize(sp);
        t.setTextColor(Ui.TEXT);
        t.setPadding(0, 4, 0, 4);
        return t;
    }

    private Widgets.GlossyButton button(LinearLayout col, String label, boolean primary, View.OnClickListener l) {
        Widgets.GlossyButton t = new Widgets.GlossyButton(this, primary);
        t.setLabel(label);
        t.setTextFraction(0.32f);
        t.setOnClickListener(l);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, (int) Ui.dp(this, 50));
        lp.topMargin = (int) Ui.dp(this, 6);
        col.addView(t, lp);
        return t;
    }

    private static InputDevice firstPad() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (ControllerInput.isPad(d)) return d;
        }
        return null;
    }

    private void use(InputDevice d) {
        device = d;
        map = ControllerInput.mapFor(prefs, d);
    }

    private void save() {
        if (device != null) prefs.edit().putString(ControllerInput.prefKey(device), map.save()).commit();
    }

    private static String describe(PadMap.Bind b) {
        if (b.sign != 0) return MotionEvent.axisToString(b.code).replace("AXIS_", "EIXO ") + (b.sign > 0 ? " +" : " −");
        if (b.code >= PadMap.SCAN) return "TECLA " + (b.code - PadMap.SCAN);
        return KeyEvent.keyCodeToString(b.code).replace("KEYCODE_", "").replace("BUTTON_", "BOTÃO ");
    }

    private void refresh() {
        status.setText(device == null ? "Nenhum controle detectado. Conecte por USB (OTG) ou pareie no Bluetooth do Android."
                : "Controle: " + device.getName());
        for (int i = 0; i < PadMap.ACTIONS; i++) {
            String v;
            if (i == capturing) v = "APERTE NO CONTROLE...";
            else if (map.get(i).isEmpty()) v = "—";
            else {
                /* o mapa padrao tem varias opcoes por funcao: mostra a principal */
                v = describe(map.get(i).get(0));
                if (map.get(i).size() > 1) v += " (+" + (map.get(i).size() - 1) + ")";
            }
            rows[i].setLabel(PadMap.NAMES[i] + ":  " + v);
        }
    }

    private void startCapture(int action) {
        handler.removeCallbacks(commit);
        capturing = action;
        captured.clear();
        capturedDiff = 0f;
        baseline.clear();
        for (Integer id : values.keySet()) baseline.put(id, values.get(id).clone());
        refresh();
    }

    private void stopCapture() {
        handler.removeCallbacks(commit);
        capturing = -1;
        captured.clear();
        refresh();
    }

    private void add(InputDevice d, PadMap.Bind b) {
        if (captured.isEmpty()) {
            captureDevice = d;
            handler.postDelayed(commit, 150);
        }
        if (d.getId() == captureDevice.getId()) captured.add(b);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        int code = e.getKeyCode();
        InputDevice d = e.getDevice();
        if (ControllerInput.systemKey(code)) return super.dispatchKeyEvent(e);
        boolean pad = ControllerInput.fromPad(e);
        boolean external = d != null && !d.isVirtual() && code != KeyEvent.KEYCODE_BACK;
        if (!pad && !external) {
            if (code == KeyEvent.KEYCODE_BACK && capturing >= 0) {
                if (e.getAction() == KeyEvent.ACTION_UP) stopCapture();
                return true;
            }
            return super.dispatchKeyEvent(e);
        }
        if (e.getAction() == KeyEvent.ACTION_DOWN && e.getRepeatCount() == 0 && d != null) {
            last.setText("Recebido: " + describe(new PadMap.Bind(ControllerInput.keyId(e), 0, 0)) + "  (" + d.getName() + ")");
            if (capturing >= 0) add(d, new PadMap.Bind(ControllerInput.keyId(e), 0, 0));
        }
        return true;
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        InputDevice d = e.getDevice();
        if ((e.getSource() & InputDevice.SOURCE_CLASS_JOYSTICK) == 0 || e.getAction() != MotionEvent.ACTION_MOVE || d == null)
            return super.dispatchGenericMotionEvent(e);
        float[] now = values.get(d.getId());
        if (now == null) values.put(d.getId(), now = new float[PadMap.AXES]);
        float[] base = baseline.get(d.getId());
        PadMap.Bind best = null;
        float bestDiff = 0.6f;
        for (InputDevice.MotionRange r : d.getMotionRanges()) {
            int a = r.getAxis();
            if (a < 0 || a >= PadMap.AXES) continue;
            now[a] = e.getAxisValue(a);
            float rest = base == null ? 0f : base[a];
            float diff = Math.abs(now[a] - rest);
            if (diff > bestDiff) {
                bestDiff = diff;
                best = new PadMap.Bind(a, now[a] > rest ? 1 : -1, Math.max(-1, Math.min(1, Math.round(rest))));
            }
        }
        if (best != null) {
            last.setText("Recebido: " + describe(best) + "  (" + d.getName() + ")");
            if (capturing >= 0 && bestDiff > capturedDiff && (captureDevice == null || captured.isEmpty() || d.getId() == captureDevice.getId())) {
                for (int i = captured.size() - 1; i >= 0; i--)
                    if (captured.get(i).sign != 0) captured.remove(i);
                capturedDiff = bestDiff;
                add(d, best);
            }
        }
        return true;
    }

    @Override
    public void onInputDeviceAdded(int id) {
        if (device == null) use(firstPad());
        refresh();
    }

    @Override
    public void onInputDeviceRemoved(int id) {
        values.remove(id);
        if (device != null && device.getId() == id) {
            stopCapture();
            use(firstPad());
        }
        refresh();
    }

    @Override
    public void onInputDeviceChanged(int id) {
        refresh();
    }
}
