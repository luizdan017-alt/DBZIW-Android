package com.dbziw.game;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.FileInputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.channels.FileChannel;
import java.util.ArrayList;
import java.util.List;

/** Confere uma ISO escolhida pelo seletor de arquivos: e uma imagem ISO 9660 e tem o executavel da versao USA? */
final class IsoInfo {
    static final int OK = 0, UNREADABLE = 1, NOT_ISO = 2, OTHER = 3;

    int code = UNREADABLE;
    String name = "";
    String detail = "";

    static String displayName(ContentResolver cr, Uri uri) {
        Cursor c = null;
        try {
            c = cr.query(uri, null, null, null, null);
            if (c != null && c.moveToFirst()) {
                int i = c.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (i >= 0) return c.getString(i);
            }
        } catch (Exception e) {
            /* sem nome: usa o final do endereco */
        } finally {
            if (c != null) c.close();
        }
        String s = uri.getLastPathSegment();
        return s == null ? "ISO" : s;
    }

    private static byte[] read(FileChannel ch, long pos, int len) throws IOException {
        ByteBuffer b = ByteBuffer.allocate(len);
        int n = 0;
        while (n < len) {
            int k = ch.read(b, pos + n);
            if (k <= 0) break;
            n += k;
        }
        return n == len ? b.array() : null;
    }

    static IsoInfo check(ContentResolver cr, Uri uri) {
        IsoInfo r = new IsoInfo();
        r.name = displayName(cr, uri);
        ParcelFileDescriptor pfd = null;
        try {
            pfd = cr.openFileDescriptor(uri, "r");
            if (pfd == null) {
                r.detail = "Não consegui abrir o arquivo.";
                return r;
            }
            FileChannel ch = new FileInputStream(pfd.getFileDescriptor()).getChannel();
            byte[] p = read(ch, 16L * 2048, 2048);
            if (p == null) {
                r.detail = "Arquivo pequeno demais para ser uma ISO.";
                r.code = NOT_ISO;
                return r;
            }
            if (p[0] != 1 || p[1] != 'C' || p[2] != 'D' || p[3] != '0' || p[4] != '0' || p[5] != '1') {
                r.code = NOT_ISO;
                r.detail = "Este arquivo não é uma imagem ISO 9660.";
                return r;
            }
            ByteBuffer bb = ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN);
            int lba = bb.getInt(158), size = bb.getInt(166);
            if (lba <= 0 || size <= 0 || size > (1 << 20)) {
                r.code = NOT_ISO;
                r.detail = "Estrutura de disco inesperada.";
                return r;
            }
            int len = ((size + 2047) / 2048) * 2048;
            byte[] dir = read(ch, (long) lba * 2048, len);
            if (dir == null) {
                r.detail = "Não consegui ler a pasta raiz do disco.";
                return r;
            }
            List<String> names = new ArrayList<String>();
            int pos = 0;
            while (pos < size) {
                int ln = dir[pos] & 255;
                if (ln == 0) {
                    pos = (pos / 2048 + 1) * 2048;
                    continue;
                }
                int nl = dir[pos + 32] & 255;
                String nm = new String(dir, pos + 33, nl, "ISO-8859-1");
                int semi = nm.indexOf(';');
                if (semi >= 0) nm = nm.substring(0, semi);
                names.add(nm.toUpperCase());
                pos += ln;
            }
            if (names.contains("SLUS_218.42")) {
                r.code = OK;
                r.detail = "Versão USA (SLUS-21842) verificada";
                return r;
            }
            r.code = OTHER;
            for (String n : names) {
                if (n.startsWith("SLES_") || n.startsWith("SLUS_") || n.startsWith("SCUS_") || n.startsWith("SLPM_") || n.startsWith("SLPS_")) {
                    r.detail = "Disco " + n.replace('_', '-').replace(".", "") + ": este port precisa da versão USA (SLUS-21842).";
                    return r;
                }
            }
            r.detail = "Não é o Dragon Ball Z: Infinite World (USA, SLUS-21842).";
            return r;
        } catch (Exception e) {
            r.code = UNREADABLE;
            r.detail = "Erro ao ler a ISO: " + e.getMessage();
            return r;
        } finally {
            if (pfd != null) {
                try {
                    pfd.close();
                } catch (IOException e) {
                    /* ignora */
                }
            }
        }
    }
}
