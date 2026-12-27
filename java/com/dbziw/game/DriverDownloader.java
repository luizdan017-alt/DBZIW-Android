package com.dbziw.game;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.security.MessageDigest;
import java.util.Locale;

/** Baixa o pacote de um driver para a pasta de cache, conferindo o SHA-256 quando a release publica um. */
final class DriverDownloader {
    interface Progress {
        void onProgress(long done, long total);
    }

    /** So para os testes no computador (servidor local em http). No app fica falso: so https. */
    static boolean allowHttp = false;

    static final long MAX_DOWNLOAD = 150L << 20;

    static final class Cancel {
        volatile boolean flag;
    }

    /** Devolve o arquivo baixado (e conferido). Em qualquer falha apaga o parcial e lanca IOException com o motivo. */
    static File download(File cacheDir, String url, String shaUrl, Progress p, Cancel cancel) throws IOException {
        if (!url.startsWith("https://") && !allowHttp) throw new IOException("Só https.");
        cacheDir.mkdirs();
        File part = new File(cacheDir, "driver.zip.part");
        part.delete();
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setConnectTimeout(15000);
        c.setReadTimeout(30000);
        c.setRequestProperty("User-Agent", "DBZIW-Android");
        MessageDigest md;
        try {
            md = MessageDigest.getInstance("SHA-256");
        } catch (java.security.NoSuchAlgorithmException e) {
            throw new IOException("Sem SHA-256 neste aparelho.");
        }
        try {
            int code = c.getResponseCode();
            if (code != 200) throw new IOException("O servidor respondeu " + code + ".");
            long total = c.getContentLengthLong();
            if (total > MAX_DOWNLOAD) throw new IOException("O arquivo é grande demais para ser um driver.");
            InputStream in = c.getInputStream();
            OutputStream o = new FileOutputStream(part);
            try {
                byte[] b = new byte[64 * 1024];
                long done = 0;
                int r;
                while ((r = in.read(b)) > 0) {
                    if (cancel != null && cancel.flag) throw new IOException("Cancelado.");
                    done += r;
                    if (done > MAX_DOWNLOAD) throw new IOException("O arquivo é grande demais para ser um driver.");
                    o.write(b, 0, r);
                    md.update(b, 0, r);
                    if (p != null) p.onProgress(done, total);
                }
                if (done == 0) throw new IOException("O arquivo veio vazio.");
                if (total > 0 && done != total) throw new IOException("O download terminou incompleto.");
            } finally {
                o.close();
                in.close();
            }
            if (shaUrl != null) {
                String want = firstHex(DriverCatalog.getText(shaUrl));
                String got = hex(md.digest());
                if (want == null) throw new IOException("O arquivo .sha256 da release está ilegível.");
                if (!want.equals(got)) throw new IOException("O SHA-256 do download não confere com o publicado; arquivo descartado.");
            }
            File out = new File(cacheDir, "driver.zip");
            out.delete();
            if (!part.renameTo(out)) throw new IOException("Não consegui guardar o download.");
            return out;
        } catch (IOException e) {
            part.delete();
            throw e;
        } finally {
            c.disconnect();
        }
    }

    /** O primeiro grupo de 64 hexadecimais do texto (formato "<hash>  <arquivo>"), em minusculas, ou null. */
    static String firstHex(String t) {
        for (String w : t.trim().split("\\s+")) {
            if (w.length() == 64 && w.matches("[0-9a-fA-F]{64}")) return w.toLowerCase(Locale.ROOT);
        }
        return null;
    }

    static String hex(byte[] d) {
        StringBuilder s = new StringBuilder();
        for (byte x : d) s.append(String.format(Locale.ROOT, "%02x", x & 0xFF));
        return s.toString();
    }
}
