package com.dbziw.game;

/** Leitura dos textos do sistema usados pelo medidor. Java puro, testado no computador. */
final class SysStats {
    private SysStats() {}

    /** utime + stime de /proc/self/stat, em ticks; -1 se o texto nao servir. */
    static long cpuTicks(String stat) {
        try {
            String[] f = stat.substring(stat.lastIndexOf(')') + 2).trim().split("\\s+");
            return Long.parseLong(f[11]) + Long.parseLong(f[12]);
        } catch (RuntimeException e) {
            return -1;
        }
    }

    /** Uso da GPU em %: "45 %", "45" ou "ocupado total" (kgsl gpubusy); -1 se o texto nao servir. */
    static int gpuPercent(String text, boolean busyTotal) {
        try {
            String[] f = text.replace("%", " ").trim().split("\\s+");
            long v;
            if (busyTotal) {
                long busy = Long.parseLong(f[0]), total = Long.parseLong(f[1]);
                v = total <= 0 ? 0 : busy * 100 / total;
            } else {
                v = Long.parseLong(f[0].split("@")[0]);
            }
            return v < 0 || v > 100 ? -1 : (int) v;
        } catch (RuntimeException e) {
            return -1;
        }
    }
}
