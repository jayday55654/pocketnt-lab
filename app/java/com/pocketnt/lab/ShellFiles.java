package com.pocketnt.lab;

import android.content.ContentResolver;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;

/**
 * Real app-private C: and SAF D: file operations for the shell File Explorer.
 * C: is <filesDir>/drive_c. D: is a user-picked Storage Access Framework tree
 * (persisted by the activity); no broad storage permission is used.
 */
public class ShellFiles {
    public static class Entry {
        public String name = "";
        public boolean dir = false;
        public long size = -1;
        public long modified = 0;
        public String docId = "";
        public File file = null;

        public String ext() {
            int dot = name.lastIndexOf('.');
            if (dot < 0 || dot == name.length() - 1) return "";
            return name.substring(dot + 1).toLowerCase(Locale.US);
        }

        public boolean isWindowsExecutable() {
            String e = ext();
            return "exe".equals(e) || "msi".equals(e);
        }

        public boolean isWcp() {
            return "wcp".equals(ext());
        }
    }

    public static String sanitizeName(String raw) {
        if (raw == null) return "file";
        String s = raw.replace('\\', '_').replace('/', '_').replace("..", "_");
        s = s.replaceAll("[^A-Za-z0-9._ ()+\\-]", "_").trim();
        while (s.startsWith(".")) s = s.substring(1);
        if (s.isEmpty()) s = "file";
        if (s.length() > 96) {
            String ext = "";
            int dot = s.lastIndexOf('.');
            if (dot > 0 && s.length() - dot <= 8) {
                ext = s.substring(dot);
                s = s.substring(0, 96 - ext.length()) + ext;
            } else {
                s = s.substring(0, 96);
            }
        }
        return s;
    }

    public static String formatSize(long bytes) {
        if (bytes < 0) return "";
        if (bytes < 1024) return bytes + " B";
        if (bytes < 1024L * 1024L) {
            return String.format(Locale.US, "%.1f KB", bytes / 1024f);
        }
        if (bytes < 1024L * 1024L * 1024L) {
            return String.format(Locale.US, "%.1f MB",
                    bytes / (1024f * 1024f));
        }
        return String.format(Locale.US, "%.2f GB",
                bytes / (1024f * 1024f * 1024f));
    }

    public static File seedDriveC(Context ctx) {
        File dir = new File(ctx.getFilesDir(), "drive_c");
        if (!dir.exists()) dir.mkdirs();
        File readme = new File(dir, "README.txt");
        if (!readme.exists()) {
            FileOutputStream out = null;
            try {
                out = new FileOutputStream(readme);
                out.write(("PocketNT Lab C: drive\n"
                        + "App-private folder for Windows .exe and .msi files.\n"
                        + "Use Setup > Import .exe or tap a file on D: to copy it here.\n"
                        + "Shared storage is never executed directly.\n")
                        .getBytes("UTF-8"));
            } catch (Exception ignored) {
            } finally {
                if (out != null) {
                    try {
                        out.close();
                    } catch (Exception ignored) {
                    }
                }
            }
        }
        return dir;
    }

    public static List<Entry> listC(File dir) {
        List<Entry> out = new ArrayList<>();
        if (dir == null) return out;
        File[] list = dir.listFiles();
        if (list == null) return out;
        for (File f : list) {
            if (f == null || f.getName().startsWith(".")) continue;
            Entry e = new Entry();
            e.name = f.getName();
            e.dir = f.isDirectory();
            e.size = e.dir ? -1 : f.length();
            e.modified = f.lastModified();
            e.file = f;
            out.add(e);
        }
        Collections.sort(out, new Comparator<Entry>() {
            @Override
            public int compare(Entry a, Entry b) {
                if (a.dir != b.dir) return a.dir ? -1 : 1;
                return a.name.compareToIgnoreCase(b.name);
            }
        });
        return out;
    }

    public static List<Entry> listSaf(Context ctx, Uri treeUri,
                                      String parentDocId) throws Exception {
        List<Entry> out = new ArrayList<>();
        if (treeUri == null) return out;
        ContentResolver cr = ctx.getContentResolver();
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(
                treeUri, parentDocId);
        String[] projection = {
                DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE,
                DocumentsContract.Document.COLUMN_SIZE,
                DocumentsContract.Document.COLUMN_LAST_MODIFIED
        };
        Cursor c = null;
        try {
            c = cr.query(children, projection, null, null, null);
            if (c == null) throw new IOException("SAF query returned no cursor");
            int idCol = c.getColumnIndex(
                    DocumentsContract.Document.COLUMN_DOCUMENT_ID);
            int nameCol = c.getColumnIndex(
                    DocumentsContract.Document.COLUMN_DISPLAY_NAME);
            int mimeCol = c.getColumnIndex(
                    DocumentsContract.Document.COLUMN_MIME_TYPE);
            int sizeCol = c.getColumnIndex(
                    DocumentsContract.Document.COLUMN_SIZE);
            int modCol = c.getColumnIndex(
                    DocumentsContract.Document.COLUMN_LAST_MODIFIED);
            while (c.moveToNext()) {
                if (idCol < 0 || nameCol < 0) continue;
                Entry e = new Entry();
                e.docId = c.getString(idCol) == null ? "" : c.getString(idCol);
                e.name = c.getString(nameCol) == null ? "" : c.getString(nameCol);
                if (e.name.startsWith(".")) continue;
                String mime = mimeCol >= 0 && !c.isNull(mimeCol)
                        ? c.getString(mimeCol) : "";
                e.dir = DocumentsContract.Document.MIME_TYPE_DIR.equals(mime);
                e.size = (!e.dir && sizeCol >= 0 && !c.isNull(sizeCol))
                        ? c.getLong(sizeCol) : -1;
                e.modified = modCol >= 0 && !c.isNull(modCol)
                        ? c.getLong(modCol) : 0;
                out.add(e);
            }
        } finally {
            if (c != null) c.close();
        }
        Collections.sort(out, new Comparator<Entry>() {
            @Override
            public int compare(Entry a, Entry b) {
                if (a.dir != b.dir) return a.dir ? -1 : 1;
                return a.name.compareToIgnoreCase(b.name);
            }
        });
        return out;
    }

    public interface Progress {
        void onProgress(long copied, long total);
    }

    /** Copies an input stream to an app-private file, reporting real bytes. */
    public static long copyToFile(InputStream in, File dest, long totalHint,
                                  Progress progress) throws IOException {
        if (in == null) throw new IOException("No input stream");
        File parent = dest.getParentFile();
        if (parent != null && !parent.exists()) parent.mkdirs();
        File part = new File(dest.getAbsolutePath() + ".part");
        FileOutputStream out = null;
        try {
            out = new FileOutputStream(part);
            byte[] buf = new byte[65536];
            long got = 0;
            long last = 0;
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
                got += n;
                long now = System.currentTimeMillis();
                if (progress != null && now - last > 100) {
                    last = now;
                    progress.onProgress(got, totalHint);
                }
            }
            out.flush();
            out.close();
            out = null;
            if (dest.exists()) dest.delete();
            if (!part.renameTo(dest)) {
                throw new IOException("Could not save " + dest.getName());
            }
            if (progress != null) progress.onProgress(got, got);
            return got;
        } catch (IOException e) {
            if (part.exists()) part.delete();
            throw e;
        } finally {
            if (out != null) {
                try {
                    out.close();
                } catch (Exception ignored) {
                }
            }
        }
    }

    public static String displayName(Context ctx, Uri uri, String fallback) {
        Cursor c = null;
        try {
            c = ctx.getContentResolver().query(uri,
                    new String[]{OpenableColumns.DISPLAY_NAME}, null, null,
                    null);
            if (c != null && c.moveToFirst()) {
                String n = c.getString(0);
                if (n != null && !n.isEmpty()) return n;
            }
        } catch (Exception ignored) {
        } finally {
            if (c != null) c.close();
        }
        return fallback;
    }

    public static long sizeHint(Context ctx, Uri uri) {
        Cursor c = null;
        try {
            c = ctx.getContentResolver().query(uri,
                    new String[]{OpenableColumns.SIZE}, null, null, null);
            if (c != null && c.moveToFirst() && !c.isNull(0)) {
                return c.getLong(0);
            }
        } catch (Exception ignored) {
        } finally {
            if (c != null) c.close();
        }
        return -1;
    }

    public static String treeDisplayLabel(String treeUri) {
        if (treeUri == null) return "Not mapped";
        String decoded = Uri.decode(treeUri);
        int tree = decoded.indexOf("/tree/");
        String tail = tree >= 0 ? decoded.substring(tree + 6) : decoded;
        int slash = tail.indexOf('/');
        if (slash >= 0) tail = tail.substring(0, slash);
        int colon = tail.indexOf(':');
        if (colon >= 0) tail = tail.substring(colon + 1);
        if (tail.isEmpty() || "primary".equals(tail)) tail = "Phone storage";
        if (tail.length() > 26) tail = tail.substring(0, 26) + "…";
        return "D: " + tail + " (SAF)";
    }
}
