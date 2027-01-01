package com.pocketnt.lab;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.webkit.MimeTypeMap;

import java.io.File;
import java.io.FileNotFoundException;

/**
 * Minimal read-only ContentProvider for app-private drive_c files so the
 * Android "Open with" chooser can view non-.exe/.msi files without exposing
 * shared storage. URI shape: content://com.pocketnt.lab.files/<relative path>.
 */
public class PocketFileProvider extends ContentProvider {
    public static final String AUTHORITY = "com.pocketnt.lab.files";

    public static Uri uriFor(File file) {
        String rel = "";
        try {
            File base = file.getCanonicalFile();
            // The canonical path check in openFile() is authoritative; this
            // helper only builds a readable URI for the chooser.
            String root = file.getAbsolutePath();
            int idx = root.indexOf("/drive_c/");
            if (idx >= 0) {
                rel = root.substring(idx + "/drive_c/".length());
            } else {
                rel = file.getName();
            }
        } catch (Exception ignored) {
        }
        StringBuilder encoded = new StringBuilder();
        String[] parts = rel.split("/");
        for (int i = 0; i < parts.length; ++i) {
            if (parts[i].isEmpty()) continue;
            if (encoded.length() > 0) encoded.append('/');
            encoded.append(Uri.encode(parts[i]));
        }
        return Uri.parse("content://" + AUTHORITY + "/" + encoded);
    }

    private File resolve(Uri uri) throws FileNotFoundException {
        if (uri == null) throw new FileNotFoundException("no uri");
        String rel = uri.getPath();
        if (rel == null) rel = "";
        while (rel.startsWith("/")) rel = rel.substring(1);
        if (rel.isEmpty() || rel.contains("..")) {
            throw new FileNotFoundException("bad path");
        }
        try {
            File base = new File(getContext().getFilesDir(), "drive_c")
                    .getCanonicalFile();
            File target = new File(base, rel).getCanonicalFile();
            String basePath = base.getPath();
            String targetPath = target.getPath();
            if (!targetPath.equals(basePath)
                    && !targetPath.startsWith(basePath + File.separator)) {
                throw new FileNotFoundException("outside drive_c");
            }
            if (!target.isFile()) throw new FileNotFoundException("not a file");
            return target;
        } catch (FileNotFoundException e) {
            throw e;
        } catch (Exception e) {
            throw new FileNotFoundException("path error");
        }
    }

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode)
            throws FileNotFoundException {
        if (mode != null && !"r".equals(mode)) {
            throw new SecurityException("read-only provider");
        }
        File f = resolve(uri);
        return ParcelFileDescriptor.open(f, ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override
    public String getType(Uri uri) {
        try {
            String name = resolve(uri).getName();
            int dot = name.lastIndexOf('.');
            if (dot >= 0 && dot < name.length() - 1) {
                String mime = MimeTypeMap.getSingleton()
                        .getMimeTypeFromExtension(
                                name.substring(dot + 1).toLowerCase());
                if (mime != null && !mime.isEmpty()) return mime;
            }
        } catch (Exception ignored) {
        }
        return "application/octet-stream";
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection,
                        String[] selectionArgs, String sortOrder) {
        String[] cols = projection != null ? projection
                : new String[]{OpenableColumns.DISPLAY_NAME,
                OpenableColumns.SIZE};
        MatrixCursor cursor = new MatrixCursor(cols, 1);
        try {
            File f = resolve(uri);
            Object[] row = new Object[cols.length];
            for (int i = 0; i < cols.length; ++i) {
                if (OpenableColumns.DISPLAY_NAME.equals(cols[i])) {
                    row[i] = f.getName();
                } else if (OpenableColumns.SIZE.equals(cols[i])) {
                    row[i] = f.length();
                } else {
                    row[i] = null;
                }
            }
            cursor.addRow(row);
        } catch (Exception ignored) {
        }
        return cursor;
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        throw new UnsupportedOperationException("read-only provider");
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection,
                      String[] selectionArgs) {
        throw new UnsupportedOperationException("read-only provider");
    }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs) {
        throw new UnsupportedOperationException("read-only provider");
    }
}
