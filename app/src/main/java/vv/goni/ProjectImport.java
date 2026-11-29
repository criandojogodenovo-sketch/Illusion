package vv.goni;

import android.content.ContentResolver;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.UUID;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** Stages one SAF file for the path-based native converter. */
final class ProjectImport {
    static final ExecutorService IO = Executors.newSingleThreadExecutor();
    static final String ERROR = "Não foi possível abrir o ficheiro. Tenta escolher novamente.";
    static final String NO_SPACE = "Não há espaço para preparar o ficheiro. Tenta um ficheiro menor.";
    static final String LOG = "IllusionStorage";
    // Serial executor + one process in the manifest: no converter from a
    // previous process is still using the old stages. Never prune live stages
    // during this process, including across activity recreation.
    private static boolean pruned;
    private static final long MAX_RETAINED_BYTES = 2L * 1024 * 1024 * 1024;
    private static final long RESERVED_FREE_BYTES = 64L * 1024 * 1024;
    private static long retainedBytes;

    private ProjectImport() {}

    static final class NotEnoughSpace extends IOException {
        NotEnoughSpace() {
            super("Import staging budget or free disk space exhausted");
        }
    }

    static File stage(Context context, Uri source) throws IOException {
        if (!ContentResolver.SCHEME_CONTENT.equals(source.getScheme())) {
            throw new IOException("Expected a content URI from the system picker");
        }
        ContentResolver resolver = context.getContentResolver();
        String name = null;
        try (Cursor cursor = resolver.query(source, new String[]{OpenableColumns.DISPLAY_NAME},
                null, null, null)) {
            if (cursor != null && cursor.moveToFirst()) name = cursor.getString(0);
        }
        if (!safeName(name)) {
            throw new IOException("No safe DISPLAY_NAME returned by import provider");
        }
        File root = new File(context.getCacheDir(), "project-imports");
        if (!root.isDirectory() && !root.mkdirs()) {
            throw new IOException("Cannot create the import cache");
        }
        if (!pruned) {
            File[] old = root.listFiles();
            if (old != null) {
                for (File directory : old) {
                    if (directory.getName().startsWith("stage-") && directory.isDirectory()) {
                        File[] files = directory.listFiles();
                        if (files != null) for (File file : files) file.delete();
                        directory.delete();
                    }
                }
            }
            pruned = true;
        }
        // Don't delete a handed-off path: the converter may use it even after
        // acknowledging the import command. Refuse new staging before it can
        // consume unbounded cache space, including streams without a known size.
        long budget = Math.min(MAX_RETAINED_BYTES - retainedBytes,
                root.getUsableSpace() - RESERVED_FREE_BYTES);
        if (budget <= 0) throw new NotEnoughSpace();

        File directory = new File(root, "stage-" + UUID.randomUUID());
        if (!directory.mkdir()) throw new IOException("Cannot create an isolated import stage");
        File file = new File(directory, name);
        boolean ready = false;
        try {
            long bytes = 0;
            try (InputStream input = resolver.openInputStream(source)) {
                if (input == null) throw new IOException("Import provider returned a null stream");
                try (FileOutputStream output = new FileOutputStream(file)) {
                    byte[] buffer = new byte[64 * 1024];
                    int n;
                    while ((n = input.read(buffer)) != -1) {
                        if (n > budget - bytes) throw new NotEnoughSpace();
                        output.write(buffer, 0, n);
                        bytes += n;
                    }
                }
            }
            Log.i(LOG, "Assets/import staged uri=" + source + " path=" + file + " bytes=" + bytes);
            retainedBytes += bytes;
            ready = true;
            return file;
        } finally {
            if (!ready) {
                file.delete();
                directory.delete();
            }
        }
    }

    static boolean safeName(String name) {
        if (name == null || name.trim().isEmpty() || ".".equals(name) || "..".equals(name)
                || name.indexOf('/') >= 0 || name.indexOf('\\') >= 0
                || name.getBytes(StandardCharsets.UTF_8).length > 255) {
            return false;
        }
        for (int i = 0; i < name.length(); i++) {
            if (Character.isISOControl(name.charAt(i))) return false;
        }
        return true;
    }
}
