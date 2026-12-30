package com.dbziw.game;

import android.content.Context;
import android.content.SharedPreferences;
import android.hardware.input.InputManager;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.util.SparseArray;

import java.util.HashSet;

/** Controles fisicos (USB ou Bluetooth) no jogo: cada aparelho tem seu estado e seu mapa; todos alimentam o jogador 1. */
final class ControllerInput implements InputManager.InputDeviceListener {
    private static final class Pad {
        PadMap map;
        final HashSet<Integer> keys = new HashSet<Integer>();
        final float[] axes = new float[PadMap.AXES];
        final boolean[] seen = new boolean[PadMap.AXES];
    }

    private final SharedPreferences prefs;
    private final InputManager manager;
    private final Runnable used;
    private final SparseArray<Pad> pads = new SparseArray<Pad>();

    ControllerInput(Context c, SharedPreferences prefs, Runnable used) {
        this.prefs = prefs;
        this.used = used;
        manager = (InputManager) c.getSystemService(Context.INPUT_SERVICE);
        manager.registerInputDeviceListener(this, null);
    }

    /* ---------------------------------------------------------------- identificacao, comum ao mapeamento */
    static boolean isPad(InputDevice d) {
        if (d == null || d.isVirtual()) return false;
        int s = d.getSources();
        return (s & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (s & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                || ((s & InputDevice.SOURCE_DPAD) == InputDevice.SOURCE_DPAD && d.getKeyboardType() != InputDevice.KEYBOARD_TYPE_ALPHABETIC);
    }

    static String prefKey(InputDevice d) {
        return d == null ? "map_default" : "map_" + d.getVendorId() + "_" + d.getProductId() + "_" + d.getName().hashCode();
    }

    static PadMap defaultsFor(InputDevice d) {
        boolean rx = false, triggers = false;
        if (d != null) {
            InputDevice.MotionRange z = d.getMotionRange(MotionEvent.AXIS_Z), rz = d.getMotionRange(MotionEvent.AXIS_RZ);
            boolean zrz = z != null && rz != null;
            boolean rxy = d.getMotionRange(MotionEvent.AXIS_RX) != null && d.getMotionRange(MotionEvent.AXIS_RY) != null;
            triggers = zrz && rxy && z.getMin() >= 0 && rz.getMin() >= 0;
            rx = rxy && (!zrz || triggers);
        }
        return PadMap.defaults(rx, triggers);
    }

    static PadMap mapFor(SharedPreferences prefs, InputDevice d) {
        PadMap m = PadMap.load(prefs.getString(prefKey(d), null));
        return m != null ? m : defaultsFor(d);
    }

    static boolean systemKey(int code) {
        return code == KeyEvent.KEYCODE_HOME || code == KeyEvent.KEYCODE_POWER || code == KeyEvent.KEYCODE_APP_SWITCH
                || code == KeyEvent.KEYCODE_VOLUME_UP || code == KeyEvent.KEYCODE_VOLUME_DOWN || code == KeyEvent.KEYCODE_VOLUME_MUTE;
    }

    static int keyId(KeyEvent e) {
        return e.getKeyCode() != KeyEvent.KEYCODE_UNKNOWN ? e.getKeyCode() : PadMap.SCAN + e.getScanCode();
    }

    static boolean fromPad(KeyEvent e) {
        return (e.getSource() & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (e.getSource() & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK || isPad(e.getDevice());
    }

    /* ---------------------------------------------------------------- eventos */
    private Pad pad(InputDevice d, int id) {
        Pad p = pads.get(id);
        if (p == null) {
            p = new Pad();
            p.map = mapFor(prefs, d);
            pads.put(id, p);
        }
        return p;
    }

    boolean key(KeyEvent e) {
        int code = e.getKeyCode();
        if (systemKey(code)) return false;
        boolean isPad = fromPad(e);
        /* o voltar do proprio aparelho continua abrindo o menu; teclado so entra com tecla mapeada */
        if (!isPad && (code == KeyEvent.KEYCODE_BACK || e.getDevice() == null || e.getDevice().isVirtual())) return false;
        Pad p = pad(e.getDevice(), e.getDeviceId());
        int id = keyId(e);
        if (!p.map.usesKey(id)) return false;
        if (e.getRepeatCount() == 0) {
            if (e.getAction() == KeyEvent.ACTION_DOWN) p.keys.add(id); else p.keys.remove(id);
            push();
        }
        return true;
    }

    boolean motion(MotionEvent e) {
        if ((e.getSource() & InputDevice.SOURCE_CLASS_JOYSTICK) == 0 || e.getAction() != MotionEvent.ACTION_MOVE) return false;
        InputDevice d = e.getDevice();
        if (d == null) return false;
        Pad p = pad(d, e.getDeviceId());
        for (InputDevice.MotionRange r : d.getMotionRanges()) {
            int a = r.getAxis();
            if (a < 0 || a >= PadMap.AXES) continue;
            p.axes[a] = e.getAxisValue(a);
            p.seen[a] = true;
        }
        push();
        return true;
    }

    private static int farther(int a, int b) {
        return Math.abs(b - 128) > Math.abs(a - 128) ? b : a;
    }

    private void push() {
        PadMap.State out = new PadMap.State();
        for (int i = 0; i < pads.size(); i++) {
            Pad p = pads.valueAt(i);
            PadMap.State s = p.map.evaluate(p.keys, p.axes, p.seen);
            out.buttons |= s.buttons;
            out.lx = farther(out.lx, s.lx);
            out.ly = farther(out.ly, s.ly);
            out.rx = farther(out.rx, s.rx);
            out.ry = farther(out.ry, s.ry);
        }
        PadState.setPhys(out.buttons, out.lx, out.ly, out.rx, out.ry);
        if (out.buttons != 0 || out.lx != 128 || out.ly != 128 || out.rx != 128 || out.ry != 128) used.run();
    }

    /** Solta tudo (perda de foco). */
    void release() {
        pads.clear();
        push();
    }

    void close() {
        manager.unregisterInputDeviceListener(this);
    }

    @Override
    public void onInputDeviceAdded(int id) {
    }

    @Override
    public void onInputDeviceRemoved(int id) {
        pads.remove(id);
        push();
    }

    @Override
    public void onInputDeviceChanged(int id) {
        onInputDeviceRemoved(id);
    }
}
