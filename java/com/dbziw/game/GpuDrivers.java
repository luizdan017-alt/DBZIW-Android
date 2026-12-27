package com.dbziw.game;

import org.json.JSONObject;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * Drivers Vulkan personalizados (Turnip, PanVK, Qualcomm mais novo) no formato AdrenoTools: um .zip com meta.json e o .so
 * do driver. Ficam na pasta PRIVADA do app (files/drivers/&lt;id&gt;/): a libadrenotools nao carrega driver de pasta publica.
 * files/drivers/selected guarda o id escolhido (sem o arquivo: o driver do sistema). O processo do jogo (:game) le o mesmo arquivo.
 */
final class GpuDrivers {
    static final class Driver {
        final String id, name, version, library;
        final File dir;

        Driver(String id, String name, String version, String library, File dir) {
            this.id = id;
            this.name = name;
            this.version = version;
            this.library = library;
            this.dir = dir;
        }

        String label() {
            return version.isEmpty() ? name : name + " (" + version + ")";
        }
    }

    static final class Result {
        final Driver driver;
        final String error;

        Result(Driver d, String e) {
            driver = d;
            error = e;
        }
    }

    /** Teto de cada arquivo extraido (um driver tem de 3 a 20 MB; o Qualcomm mais novo, uns 17 MB). */
    static final long MAX_ENTRY = 160L << 20;
    static final int MAX_ENTRIES = 64;

    private final File root, selectedFile;

    GpuDrivers(File filesDir) {
        root = new File(filesDir, "drivers");
        selectedFile = new File(root, "selected");
    }

    List<Driver> list() {
        List<Driver> out = new ArrayList<Driver>();
        File[] fs = root.listFiles();
        if (fs != null) {
            for (File f : fs) {
                if (!f.isDirectory() || f.getName().startsWith(".")) continue;
                Driver d = read(f);
                if (d != null) out.add(d);
            }
        }
        Collections.sort(out, new Comparator<Driver>() {
            @Override
            public int compare(Driver a, Driver b) {
                return a.name.toLowerCase(Locale.ROOT).compareTo(b.name.toLowerCase(Locale.ROOT));
            }
        });
        return out;
    }

    /** O driver escolhido, ou null (driver do sistema; tambem quando o escolhido foi apagado). */
    Driver selected() {
        String id = readLine(selectedFile);
        if (id == null) return null;
        for (Driver d : list()) {
            if (d.id.equals(id)) return d;
        }
        return null;
    }

    void select(String id) {
        root.mkdirs();
        if (id == null) {
            selectedFile.delete();
            return;
        }
        try {
            OutputStream o = new FileOutputStream(selectedFile);
            try {
                o.write(id.getBytes("UTF-8"));
            } finally {
                o.close();
            }
        } catch (IOException e) {
            /* sem gravar, continua o driver do sistema */
        }
    }

    boolean delete(Driver d) {
        Driver sel = selected();
        if (sel != null && sel.id.equals(d.id)) select(null);
        return deleteTree(d.dir);
    }

    Result importFile(File f) {
        try {
            InputStream in = new FileInputStream(f);
            try {
                return importStream(in);
            } finally {
                in.close();
            }
        } catch (IOException e) {
            return new Result(null, "Não consegui ler o arquivo: " + e.getMessage());
        }
    }

    /** Desempacota um .zip de driver. So entram o meta.json e os .so (pelo nome, sem pastas: um zip malicioso nao escreve fora). */
    Result importStream(InputStream in) {
        root.mkdirs();
        File tmp = new File(root, ".import");
        deleteTree(tmp);
        if (!tmp.mkdirs()) return new Result(null, "Não consegui criar a pasta de trabalho.");
        try {
            ZipInputStream zin = new ZipInputStream(new BufferedInputStream(in));
            try {
                ZipEntry e;
                int seen = 0;
                byte[] buf = new byte[64 * 1024];
                while ((e = zin.getNextEntry()) != null) {
                    if (++seen > MAX_ENTRIES) return fail(tmp, "O pacote tem arquivos demais; não parece um driver.");
                    if (e.isDirectory()) continue;
                    String n = e.getName();
                    String base = n.substring(Math.max(n.lastIndexOf('/'), n.lastIndexOf('\\')) + 1);
                    if (base.isEmpty() || base.startsWith(".")) continue;
                    if (!base.endsWith(".so") && !base.equals("meta.json")) continue;
                    OutputStream o = new FileOutputStream(new File(tmp, base));
                    try {
                        long total = 0;
                        int r;
                        while ((r = zin.read(buf)) > 0) {
                            total += r;
                            if (total > MAX_ENTRY) return fail(tmp, "Um arquivo do pacote é grande demais para ser um driver.");
                            o.write(buf, 0, r);
                        }
                    } finally {
                        o.close();
                    }
                }
            } finally {
                zin.close();
            }
        } catch (IOException e) {
            return fail(tmp, "O arquivo não é um .zip válido (" + e.getMessage() + ").");
        }
        Driver probe = read(tmp);
        if (probe == null) return fail(tmp, "O pacote não tem um driver (.so) nem um meta.json que aponte para ele.");
        String bad = elfProblem(new File(tmp, probe.library));
        if (bad != null) return fail(tmp, bad);
        String id = safeId(probe.name + "-" + probe.version);
        File dest = new File(root, id);
        deleteTree(dest);
        if (!tmp.renameTo(dest)) return fail(tmp, "Não consegui guardar o driver.");
        Driver d = read(dest);
        return d == null ? new Result(null, "Driver importado, mas não consegui lê-lo.") : new Result(d, null);
    }

    private Result fail(File tmp, String msg) {
        deleteTree(tmp);
        return new Result(null, msg);
    }

    private Driver read(File dir) {
        String libName = null, name = null, version = "";
        File meta = new File(dir, "meta.json");
        if (meta.isFile() && meta.length() < (1 << 20)) {
            try {
                JSONObject j = new JSONObject(readAll(meta));
                libName = j.optString("libraryName", "");
                name = j.optString("name", "");
                version = j.optString("driverVersion", "");
            } catch (Exception e) {
                /* meta.json ruim: tenta so pelo .so */
            }
        }
        String lib = null;
        if (libName != null && !libName.isEmpty() && libName.indexOf('/') < 0 && new File(dir, libName).isFile()) {
            lib = libName;
        } else {
            File[] fs = dir.listFiles();
            if (fs != null) {
                sortByName(fs);
                for (File f : fs) {
                    if (f.isFile() && f.getName().endsWith(".so")) {
                        lib = f.getName();
                        break;
                    }
                }
            }
        }
        if (lib == null) return null;
        if (name == null || name.isEmpty()) name = lib.substring(0, lib.length() - 3);
        return new Driver(dir.getName(), name, version == null ? "" : version, lib, dir);
    }

    private static void sortByName(File[] fs) {
        java.util.Arrays.sort(fs, new Comparator<File>() {
            @Override
            public int compare(File a, File b) {
                return a.getName().compareTo(b.getName());
            }
        });
    }

    /** null = a biblioteca e um .so arm64 de 64 bits; senao, o motivo da recusa. (O aparelho e arm64: um driver x86 ou de 32 bits nunca carregaria.) */
    static String elfProblem(File f) {
        byte[] h = new byte[20];
        try {
            InputStream in = new FileInputStream(f);
            try {
                int n = 0, r;
                while (n < h.length && (r = in.read(h, n, h.length - n)) > 0) n += r;
                if (n < h.length) return "O arquivo " + f.getName() + " é pequeno demais para ser um driver.";
            } finally {
                in.close();
            }
        } catch (IOException e) {
            return "Não consegui ler " + f.getName() + ".";
        }
        if (h[0] != 0x7F || h[1] != 'E' || h[2] != 'L' || h[3] != 'F') return f.getName() + " não é uma biblioteca (.so).";
        if (h[4] != 2) return f.getName() + " é de 32 bits; este aparelho precisa de um driver arm64 de 64 bits.";
        int type = (h[16] & 0xFF) | (h[17] & 0xFF) << 8, machine = (h[18] & 0xFF) | (h[19] & 0xFF) << 8;
        if (h[5] != 1 || machine != 183) return f.getName() + " não é para processadores arm64 (aarch64).";
        if (type != 3) return f.getName() + " não é uma biblioteca compartilhada.";
        return null;
    }

    static String safeId(String s) {
        StringBuilder b = new StringBuilder();
        for (char c : s.toLowerCase(Locale.ROOT).toCharArray()) {
            b.append((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_' ? c : '_');
        }
        String r = b.toString();
        while (r.startsWith(".")) r = r.substring(1);
        if (r.length() > 80) r = r.substring(0, 80);
        return r.isEmpty() ? "driver" : r;
    }

    private static String readLine(File f) {
        if (!f.isFile() || f.length() > 4096) return null;
        String s = readAll(f).trim();
        return s.isEmpty() ? null : s;
    }

    private static String readAll(File f) {
        try {
            InputStream in = new FileInputStream(f);
            try {
                java.io.ByteArrayOutputStream o = new java.io.ByteArrayOutputStream();
                byte[] b = new byte[8192];
                int r;
                while ((r = in.read(b)) > 0) o.write(b, 0, r);
                return o.toString("UTF-8");
            } finally {
                in.close();
            }
        } catch (IOException e) {
            return "";
        }
    }

    static boolean deleteTree(File f) {
        if (!f.exists()) return true;
        File[] kids = f.isDirectory() ? f.listFiles() : null;
        if (kids != null) {
            for (File k : kids) deleteTree(k);
        }
        return f.delete();
    }
}
