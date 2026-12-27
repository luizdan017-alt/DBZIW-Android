package com.dbziw.game;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.DialogInterface;
import android.graphics.Typeface;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.FileOutputStream;
import java.io.PrintWriter;
import java.io.RandomAccessFile;
import java.io.StringWriter;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/** Diagnostico: registra falhas que fecham o app (crash.txt), mostra erros na tela e le o log do jogo. */
final class Diag {
    private Diag() {}

    /** Instala o registro de falhas no processo atual (o launcher e o jogo rodam em processos diferentes). */
    static void install(Context ctx) {
        final Context c = ctx.getApplicationContext() != null ? ctx.getApplicationContext() : ctx;
        final Thread.UncaughtExceptionHandler prev = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler(new Thread.UncaughtExceptionHandler() {
            @Override
            public void uncaughtException(Thread t, Throwable e) {
                try {
                    write(c, "Falha não tratada na thread '" + t.getName() + "'", e);
                } catch (Throwable x) {
                    /* nada a fazer */
                }
                if (prev != null) prev.uncaughtException(t, e);
            }
        });
    }

    static String stack(Throwable e) {
        StringWriter sw = new StringWriter();
        e.printStackTrace(new PrintWriter(sw));
        return sw.toString();
    }

    static void write(Context c, String where, Throwable e) {
        try {
            FileOutputStream f = new FileOutputStream(new File(c.getFilesDir(), "crash.txt"), true);
            String head = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(new Date()) + "  " + where + "\n";
            f.write((head + stack(e) + "\n").getBytes("UTF-8"));
            f.close();
        } catch (Throwable x) {
            /* sem espaço: ignora */
        }
    }

    static String readCrash(Context c) {
        File f = new File(c.getFilesDir(), "crash.txt");
        if (!f.exists() || f.length() == 0) return null;
        return tail(f, 6000);
    }

    static void clearCrash(Context c) {
        new File(c.getFilesDir(), "crash.txt").delete();
    }

    static String tail(File f, int max) {
        try {
            RandomAccessFile r = new RandomAccessFile(f, "r");
            long len = r.length();
            int n = (int) Math.min(len, max);
            byte[] buf = new byte[n];
            r.seek(len - n);
            r.readFully(buf);
            r.close();
            return new String(buf, "UTF-8");
        } catch (Exception e) {
            return "(erro ao ler " + f.getName() + ": " + e.getMessage() + ")";
        }
    }

    static String readLog(Context c, int max) {
        File f = new File(c.getFilesDir(), "log.txt");
        if (!f.exists() || f.length() == 0) f = new File(c.getFilesDir(), "log_prev.txt");
        if (!f.exists()) return "(ainda não há log: o jogo não foi iniciado)";
        return tail(f, max);
    }

    private static void copy(Activity a, String label, String text) {
        ClipboardManager cm = (ClipboardManager) a.getSystemService(Context.CLIPBOARD_SERVICE);
        cm.setPrimaryClip(ClipData.newPlainText(label, text));
        Toast.makeText(a, "Copiado", Toast.LENGTH_SHORT).show();
    }

    private static void textDialog(final Activity a, String title, final String text, final DialogInterface.OnDismissListener onClose) {
        TextView tv = new TextView(a);
        tv.setText(text);
        tv.setTypeface(Typeface.MONOSPACE);
        tv.setTextSize(10f);
        tv.setTextIsSelectable(true);
        tv.setPadding(32, 16, 32, 16);
        ScrollView sv = new ScrollView(a);
        sv.addView(tv);
        AlertDialog.Builder b = new AlertDialog.Builder(a, AlertDialog.THEME_DEVICE_DEFAULT_DARK)
                .setTitle(title).setView(sv).setPositiveButton("Fechar", null)
                .setNeutralButton("Copiar", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int w) {
                        copy(a, "diagnóstico do app", text);
                    }
                });
        AlertDialog d = b.create();
        if (onClose != null) d.setOnDismissListener(onClose);
        d.show();
    }

    /** Mostra o log do jogo (ultima execucao). */
    static void showLog(Activity a) {
        textDialog(a, "Log da última execução", readLog(a, 12000), null);
    }

    /** Se o app fechou por erro da ultima vez, mostra os detalhes (com botao Copiar) e limpa o registro. */
    static void showCrashIfAny(final Activity a) {
        final String s = readCrash(a);
        if (s == null) return;
        textDialog(a, "O app fechou por um erro na última vez", s, new DialogInterface.OnDismissListener() {
            @Override
            public void onDismiss(DialogInterface d) {
                clearCrash(a);
            }
        });
    }

    /** Uma acao falhou: registra e mostra o erro na hora, em vez de ficar sem resposta. */
    static void showError(Activity a, String where, Throwable e) {
        write(a, where, e);
        textDialog(a, "Erro: " + where, stack(e), null);
    }
}
