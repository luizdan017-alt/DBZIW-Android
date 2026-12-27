package com.dbziw.game;

import android.view.Surface;

/** Ponte para libiw.so (plat_android.c). So o processo do jogo carrega a biblioteca. */
public final class Native {
    static {
        System.loadLibrary("iw");
    }

    private Native() {}

    /** dataDir: pasta de dados (settings.txt, saves, log). outW/outH: tamanho da imagem entregue a tela. resPct: escala interna
     *  em % do tamanho de saida (25 a 400). bigCores: manter as threads pesadas nos nucleos rapidos. ipuThread: decodificar os
     *  videos (MPEG) em outra thread. O renderizador e o OpenGL ES, ou o Vulkan com setRenderer(1). */
    public static native void init(String dataDir, int outW, int outH, int resPct, int bigCores, int ipuThread, int shaderCache);

    /** Driver Vulkan personalizado para o autoteste do Vulkan (e, no futuro, para o renderizador Vulkan). hooksDir =
     *  applicationInfo.nativeLibraryDir; driverDir = files/drivers/&lt;id&gt;; lib = nome do .so. Tudo null ou vazio = driver do sistema.
     *  O OpenGL ES (padrao) nao usa driver Vulkan. */
    public static native void setGpuDriver(String hooksDir, String driverDir, String lib);

    /** Autoteste do Vulkan (nao mexe no jogo nem no OpenGL). surface pode ser null (so os testes fora da tela). */
    public static native String vkSelfTest(Surface surface);

    /** 1 = renderizador Vulkan (experimental), 0 = OpenGL ES (padrao). Chamar antes de start(); o driver vem de setGpuDriver. */
    public static native void setRenderer(int vulkan);

    /** Nivel da CPU nas lutas: -1 = o do jogo, 0 a 15 = forcado. Chamar antes de start(). */
    public static native void setCpuLevel(int level);

    public static native void setSurface(Surface s);

    /** 1 = imagem ISO 9660, 0 = nao e, -1 = ilegivel. */
    public static native int checkDisc(int fd);

    public static native void setDisc(int fd);

    public static native int start();

    public static native void setPad(int buttons, int rx, int ry, int lx, int ly);

    public static native void setPaused(boolean paused);

    public static native int frames();

    /** 0 = nao iniciado, 1 = rodando, 2 = terminou. */
    public static native int state();
}
