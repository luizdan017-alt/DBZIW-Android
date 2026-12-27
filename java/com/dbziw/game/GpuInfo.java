package com.dbziw.game;

import android.content.Context;
import android.content.SharedPreferences;
import android.opengl.EGL14;
import android.opengl.EGLConfig;
import android.opengl.EGLContext;
import android.opengl.EGLDisplay;
import android.opengl.EGLSurface;
import android.opengl.GLES20;

/** O nome da GPU (GL_RENDERER, ex.: "Adreno (TM) 610"), lido uma vez com um contexto EGL de 1x1 e guardado nas preferencias. */
final class GpuInfo {
    static String name(Context c) {
        SharedPreferences p = c.getSharedPreferences("iw", Context.MODE_MULTI_PROCESS);
        String s = p.getString("gpu_name", "");
        if (s.isEmpty()) {
            s = probe();
            if (!s.isEmpty()) p.edit().putString("gpu_name", s).apply();
        }
        return s;
    }

    /** "" se nao deu para ler. Chamar fora da thread da interface. */
    static String probe() {
        EGLDisplay dpy = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY);
        EGLContext ctx = EGL14.EGL_NO_CONTEXT;
        EGLSurface surf = EGL14.EGL_NO_SURFACE;
        boolean init = false;
        try {
            int[] v = new int[2];
            if (dpy == EGL14.EGL_NO_DISPLAY || !EGL14.eglInitialize(dpy, v, 0, v, 1)) return "";
            init = true;
            int[] attr = {EGL14.EGL_RENDERABLE_TYPE, EGL14.EGL_OPENGL_ES2_BIT, EGL14.EGL_SURFACE_TYPE, EGL14.EGL_PBUFFER_BIT, EGL14.EGL_NONE};
            EGLConfig[] cfg = new EGLConfig[1];
            int[] n = new int[1];
            if (!EGL14.eglChooseConfig(dpy, attr, 0, cfg, 0, 1, n, 0) || n[0] < 1) return "";
            ctx = EGL14.eglCreateContext(dpy, cfg[0], EGL14.EGL_NO_CONTEXT, new int[]{EGL14.EGL_CONTEXT_CLIENT_VERSION, 2, EGL14.EGL_NONE}, 0);
            surf = EGL14.eglCreatePbufferSurface(dpy, cfg[0], new int[]{EGL14.EGL_WIDTH, 1, EGL14.EGL_HEIGHT, 1, EGL14.EGL_NONE}, 0);
            if (ctx == EGL14.EGL_NO_CONTEXT || surf == EGL14.EGL_NO_SURFACE) return "";
            if (!EGL14.eglMakeCurrent(dpy, surf, surf, ctx)) return "";
            String r = GLES20.glGetString(GLES20.GL_RENDERER);
            return r == null ? "" : r;
        } catch (Throwable t) {
            return "";
        } finally {
            if (init) {
                EGL14.eglMakeCurrent(dpy, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT);
                if (surf != EGL14.EGL_NO_SURFACE) EGL14.eglDestroySurface(dpy, surf);
                if (ctx != EGL14.EGL_NO_CONTEXT) EGL14.eglDestroyContext(dpy, ctx);
                EGL14.eglTerminate(dpy);
            }
        }
    }
}
