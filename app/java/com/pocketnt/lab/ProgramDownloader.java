package com.pocketnt.lab;

import android.content.Context;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.security.MessageDigest;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/**
 * User-initiated HTTPS downloader for curated Get Programs entries.
 * Streams bytes to app-private downloads/, reports real progress, supports
 * cancel, and only keeps a file after exact size + SHA-256 verification.
 */
public class ProgramDownloader {
    public interface Listener {
        void onProgress(String id, long received, long total, int pct);

        void onDone(String id, boolean ok, String message, String path);
    }

    private static class Cancelled extends Exception {
    }

    private static class Job {
        volatile boolean cancelled = false;
        volatile HttpURLConnection conn = null;
        Thread thread;
    }

    private final Context context;
    private final Map<String, Job> jobs = new HashMap<>();

    public ProgramDownloader(Context context) {
        this.context = context.getApplicationContext();
    }

    public static boolean validSha(String s) {
        if (s == null) return false;
        String t = s.trim().toLowerCase(Locale.US);
        if (t.length() != 64) return false;
        for (int i = 0; i < t.length(); ++i) {
            char c = t.charAt(i);
            boolean hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            if (!hex) return false;
        }
        return true;
    }

    public static File downloadsDir(Context ctx) {
        File d = new File(ctx.getFilesDir(), "downloads");
        if (!d.exists()) d.mkdirs();
        return d;
    }

    public static String fileNameFor(String id, String url) {
        String base = "";
        try {
            String path = new URL(url).getPath();
            int slash = path.lastIndexOf('/');
            if (slash >= 0) base = path.substring(slash + 1);
        } catch (Exception ignored) {
        }
        base = ShellFiles.sanitizeName(base);
        String lower = base.toLowerCase(Locale.US);
        if (!lower.endsWith(".exe") && !lower.endsWith(".msi")) {
            base = ShellFiles.sanitizeName(id) + ".exe";
        }
        return base;
    }

    public static String toHex(byte[] data) {
        StringBuilder sb = new StringBuilder(data.length * 2);
        for (byte b : data) {
            sb.append(String.format(Locale.US, "%02x", b & 0xff));
        }
        return sb.toString();
    }

    public static String sha256File(File file) {
        FileInputStream in = null;
        try {
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            in = new FileInputStream(file);
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) md.update(buf, 0, n);
            return toHex(md.digest());
        } catch (Exception e) {
            return "";
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (Exception ignored) {
                }
            }
        }
    }

    public static boolean verifyFile(File file, String sha256, long expectedSize) {
        if (file == null || !file.isFile() || !validSha(sha256)) return false;
        if (expectedSize > 0 && file.length() != expectedSize) return false;
        return sha256.toLowerCase(Locale.US).equals(sha256File(file));
    }

    public boolean isRunning(String id) {
        Job j = jobs.get(id);
        return j != null && !j.cancelled && j.thread != null
                && j.thread.isAlive();
    }

    public void cancel(String id) {
        Job j = jobs.get(id);
        if (j == null) return;
        j.cancelled = true;
        try {
            if (j.conn != null) j.conn.disconnect();
        } catch (Exception ignored) {
        }
    }

    /**
     * Downloads an installer discovered inside the in-app WebView straight into
     * app-private downloads/. There is no pinned SHA-256 for dynamic maker
     * pages, so the file is saved as-is, its SHA-256 is computed and reported,
     * and the UI shows one "Install Now" button that runs the same launch
     * pipeline. HTTPS only, progress + cancel supported.
     */
    public void startDynamic(final String id, final String url,
                             final String fileName, final Listener listener) {
        if (url == null || !url.startsWith("https://")) {
            listener.onDone(id, false,
                    "Download link must use HTTPS", "");
            return;
        }
        String safe = ShellFiles.sanitizeName(fileName == null || fileName.isEmpty()
                ? "installer.exe" : fileName);
        String lower = safe.toLowerCase(Locale.US);
        if (!lower.endsWith(".exe") && !lower.endsWith(".msi")) {
            safe = ShellFiles.sanitizeName(safe + ".exe");
        }
        final String safeName = safe;
        final File dir = downloadsDir(context);
        final File part = new File(dir, safeName + ".part");
        final File dest = new File(dir, safeName);
        final Job job = new Job();
        jobs.put(id, job);
        listener.onProgress(id, 0, 0, 0);
        job.thread = new Thread(new Runnable() {
            @Override
            public void run() {
                HttpURLConnection conn = null;
                InputStream in = null;
                FileOutputStream out = null;
                try {
                    URL u = new URL(url);
                    conn = (HttpURLConnection) u.openConnection();
                    job.conn = conn;
                    conn.setInstanceFollowRedirects(true);
                    conn.setConnectTimeout(20000);
                    conn.setReadTimeout(30000);
                    conn.setRequestProperty("User-Agent",
                            "PocketNT-Lab/0.3.0-alpha");
                    conn.setRequestProperty("Accept-Encoding", "identity");
                    int code = conn.getResponseCode();
                    if (code != 200) throw new IOException("HTTP " + code);
                    long total = conn.getContentLengthLong();
                    MessageDigest md = MessageDigest.getInstance("SHA-256");
                    in = conn.getInputStream();
                    out = new FileOutputStream(part);
                    byte[] buf = new byte[65536];
                    long got = 0;
                    long lastReport = 0;
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        if (job.cancelled) throw new Cancelled();
                        out.write(buf, 0, n);
                        md.update(buf, 0, n);
                        got += n;
                        if (got > 1024L * 1024L * 1024L) {
                            throw new IOException("Download is too large");
                        }
                        long now = System.currentTimeMillis();
                        if (now - lastReport > 120) {
                            lastReport = now;
                            int pct = total > 0 ? (int) Math.min(100,
                                    got * 100 / total) : 0;
                            listener.onProgress(id, got, total > 0 ? total : got,
                                    pct);
                        }
                    }
                    out.flush();
                    out.close();
                    out = null;
                    in.close();
                    in = null;
                    if (job.cancelled) throw new Cancelled();
                    if (got <= 0) throw new IOException("Empty download");
                    String hex = toHex(md.digest());
                    if (dest.exists() && !dest.delete()) {
                        throw new IOException("Could not replace saved file");
                    }
                    if (!part.renameTo(dest)) {
                        throw new IOException("Could not save file");
                    }
                    listener.onProgress(id, got, got, 100);
                    listener.onDone(id, true,
                            "Saved to Downloads • SHA-256 " + hex.substring(0, 12)
                                    + "…", dest.getAbsolutePath());
                } catch (Cancelled c) {
                    if (part.exists()) part.delete();
                    listener.onDone(id, false, "Cancelled", "");
                } catch (Exception e) {
                    if (part.exists()) part.delete();
                    String msg = e.getMessage();
                    if (msg == null || msg.isEmpty()) {
                        msg = e.getClass().getSimpleName();
                    }
                    listener.onDone(id, false, msg, "");
                } finally {
                    try {
                        if (out != null) out.close();
                    } catch (Exception ignored) {
                    }
                    try {
                        if (in != null) in.close();
                    } catch (Exception ignored) {
                    }
                    if (conn != null) conn.disconnect();
                    synchronized (jobs) {
                        if (jobs.get(id) == job) jobs.remove(id);
                    }
                }
            }
        }, "download-" + id);
        job.thread.start();
    }

    public void start(final String id, final String url, final String sha256,
                      final long expectedSize, final String fileName,
                      final Listener listener) {
        if (!validSha(sha256)) {
            listener.onDone(id, false, "SHA-256 is not pinned", "");
            return;
        }
        if (url == null || !url.startsWith("https://")) {
            listener.onDone(id, false, "Download URL must be HTTPS", "");
            return;
        }
        if (expectedSize <= 0) {
            listener.onDone(id, false, "Size is not pinned", "");
            return;
        }
        final String safeName = ShellFiles.sanitizeName(fileName);
        final File dir = downloadsDir(context);
        final File part = new File(dir, safeName + ".part");
        final File dest = new File(dir, safeName);
        final Job job = new Job();
        jobs.put(id, job);
        listener.onProgress(id, 0, expectedSize, 0);
        job.thread = new Thread(new Runnable() {
            @Override
            public void run() {
                HttpURLConnection conn = null;
                InputStream in = null;
                FileOutputStream out = null;
                try {
                    URL u = new URL(url);
                    conn = (HttpURLConnection) u.openConnection();
                    job.conn = conn;
                    conn.setInstanceFollowRedirects(true);
                    conn.setConnectTimeout(20000);
                    conn.setReadTimeout(30000);
                    conn.setRequestProperty("User-Agent",
                            "PocketNT-Lab/0.3.2-alpha");
                    int code = conn.getResponseCode();
                    if (code != 200) {
                        throw new IOException("HTTP " + code);
                    }
                    long total = conn.getContentLengthLong();
                    if (total <= 0) total = expectedSize;
                    MessageDigest md = MessageDigest.getInstance("SHA-256");
                    in = conn.getInputStream();
                    out = new FileOutputStream(part);
                    byte[] buf = new byte[65536];
                    long got = 0;
                    long lastReport = 0;
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        if (job.cancelled) throw new Cancelled();
                        out.write(buf, 0, n);
                        md.update(buf, 0, n);
                        got += n;
                        long now = System.currentTimeMillis();
                        if (now - lastReport > 120) {
                            lastReport = now;
                            int pct = (int) Math.min(100,
                                    got * 100 / Math.max(1, expectedSize));
                            listener.onProgress(id, got, total, pct);
                        }
                    }
                    out.flush();
                    out.close();
                    out = null;
                    in.close();
                    in = null;
                    if (job.cancelled) throw new Cancelled();
                    if (got != expectedSize) {
                        throw new IOException("Size mismatch: got " + got
                                + " bytes, expected " + expectedSize);
                    }
                    String hex = toHex(md.digest());
                    if (!hex.equalsIgnoreCase(sha256.trim())) {
                        throw new IOException("SHA-256 mismatch (got "
                                + hex.substring(0, 12) + "…)");
                    }
                    if (dest.exists()) dest.delete();
                    if (!part.renameTo(dest)) {
                        throw new IOException("Could not save verified file");
                    }
                    listener.onProgress(id, got, expectedSize, 100);
                    listener.onDone(id, true,
                            "SHA-256 verified • " + got + " bytes",
                            dest.getAbsolutePath());
                } catch (Cancelled c) {
                    if (part.exists()) part.delete();
                    listener.onDone(id, false, "Cancelled", "");
                } catch (Exception e) {
                    if (part.exists()) part.delete();
                    String msg = e.getMessage();
                    if (msg == null || msg.isEmpty()) {
                        msg = e.getClass().getSimpleName();
                    }
                    listener.onDone(id, false, msg, "");
                } finally {
                    try {
                        if (out != null) out.close();
                    } catch (Exception ignored) {
                    }
                    try {
                        if (in != null) in.close();
                    } catch (Exception ignored) {
                    }
                    if (conn != null) conn.disconnect();
                    synchronized (jobs) {
                        if (jobs.get(id) == job) jobs.remove(id);
                    }
                }
            }
        }, "download-" + id);
        job.thread.start();
    }
}
