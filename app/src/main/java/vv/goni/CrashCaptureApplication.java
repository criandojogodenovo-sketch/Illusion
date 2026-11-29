package vv.goni;

import android.app.Application;
import android.util.AtomicFile;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.nio.charset.StandardCharsets;

/** Persists the uncaught JVM exception before Android terminates. */
public final class CrashCaptureApplication extends Application {
    static final String REPORT = "c33-last-java-crash.txt";

    @Override
    public void onCreate() {
        super.onCreate();
        File report = new File(getFilesDir(), REPORT);
        Thread.UncaughtExceptionHandler previous = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((thread, error) -> {
            try {
                save(report, thread, error);
            } catch (Throwable failure) {
                try {
                    Log.e("ILLUSION-CRASH", "Não foi possível gravar a exceção", failure);
                } catch (Throwable ignored) {
                    // Do not replace the original exception with a logging failure.
                }
            } finally {
                if (previous != null) {
                    previous.uncaughtException(thread, error);
                } else {
                    android.os.Process.killProcess(android.os.Process.myPid());
                }
            }
        });
    }

    private static synchronized void save(File report, Thread thread, Throwable error)
            throws java.io.IOException {
        AtomicFile atomic = new AtomicFile(report);
        FileOutputStream stream = atomic.startWrite();
        boolean saved = false;
        try {
            PrintWriter writer = new PrintWriter(
                    new OutputStreamWriter(stream, StandardCharsets.UTF_8));
            writer.println("ILLUSION " + BuildConfig.VERSION_NAME + " / " + BuildConfig.VERSION_CODE);
            writer.println("UTC epoch ms: " + System.currentTimeMillis());
            writer.println("Thread: " + thread.getName());
            error.printStackTrace(writer);
            if (writer.checkError()) throw new java.io.IOException("Falha ao escrever o relatório");
            atomic.finishWrite(stream);
            saved = true;
        } finally {
            if (!saved) atomic.failWrite(stream);
        }
    }
}
