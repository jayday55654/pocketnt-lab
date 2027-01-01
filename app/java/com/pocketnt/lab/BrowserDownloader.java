package com.pocketnt.lab;

import android.content.Context;
import android.webkit.MimeTypeMap;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLDecoder;
import java.util.Locale;

/**
 * In-app WebView download collector. Streams browser downloads into
 * app-private downloads/<name>.part, reports live progress, supports cancel,
 * and renames the file to its final app-private name only after the stream
 * completes. It never hands the URL to an external system download service or
 * browser.
 */
public class BrowserDownloader {
    public interface Listener {
        void onProgress(String fileName, long received, long total, int pct);

        void onDone(boolean ok, String message, String path, String fileName);
    }

    private static class Cancelled extends Exception {
    }

    private final Context context;
    private volatile boolean cancelled = false;
    private volatile HttpURLConnection conn = null;
    private Thread thread = null;

    public BrowserDownloader(Context context) {
        this.context = context.getApplicationContext();
    }

    public static File downloadsDir(Context ctx) {
        File d = new File(ctx.getFilesDir(), "downloads");
        if (!d.exists()) d.mkdirs();
        return d;
    }

    private static String dispositionName(String contentDisposition) {
        if (contentDisposition == null || contentDisposition.isEmpty()) return "";
        String cd = contentDisposition;
        String lower = cd.toLowerCase(Locale.US);
        String value = "";
        int star = lower.indexOf("filename*=");
        if (star >= 0) {
            value = cd.substring(star + "filename*=".length());
            int semi = value.indexOf(';');
            if (semi >= 0) value = value.substring(0, semi);
            value = value.trim();
            if (value.startsWith("\"") && value.endsWith("\"")
                    && value.length() >= 2) {
                value = value.substring(1, value.length() - 1);
            }
            int quote = value.indexOf("''");
            if (quote >= 0) value = value.substring(quote + 2);
            try {
                value = URLDecoder.decode(value, "UTF-8");
            } catch (Exception ignored) {
            }
            if (!value.isEmpty()) return value;
        }
        int idx = lower.indexOf("filename=");
        if (idx >= 0) {
            value = cd.substring(idx + "filename=".length()).trim();
            if (value.startsWith("\"")) {
                value = value.substring(1);
                int end = value.indexOf('"');
                if (end >= 0) value = value.substring(0, end);
            } else {
                int semi = value.indexOf(';');
                if (semi >= 0) value = value.substring(0, semi);
            }
            return value.trim();
        }
        return "";
    }

    private static String urlName(String url) {
        try {
            String path = new URL(url).getPath();
            int slash = path.lastIndexOf('/');
            if (slash >= 0 && slash + 1 < path.length()) {
                String base = path.substring(slash + 1);
                try {
                    base = URLDecoder.decode(base, "UTF-8");
                } catch (Exception ignored) {
                }
                return base;
            }
        } catch (Exception ignored) {
        }
        return "";
    }

    public static String fileNameFrom(String url, String contentDisposition,
                                      String mime) {
        String name = dispositionName(contentDisposition);
        if (name.isEmpty()) name = urlName(url);
        name = ShellFiles.sanitizeName(name);
        String lower = name.toLowerCase(Locale.US);
        boolean known = lower.endsWith(".exe") || lower.endsWith(".msi")
                || lower.endsWith(".zip") || lower.endsWith(".7z")
                || lower.endsWith(".msix") || lower.endsWith(".appx")
                || lower.endsWith(".bin");
        if (!known) {
            String ext = "";
            if (mime != null) {
                String m = mime.toLowerCase(Locale.US);
                if (m.contains("msdownload") || m.contains("msdos-program")
                        || m.contains("x-exe") || m.contains("x-msdownload")) {
                    ext = ".exe";
                } else if (m.contains("msi") || m.contains("installer")) {
                    ext = ".msi";
                } else if (m.contains("zip")) {
                    ext = ".zip";
                }
            }
            if (ext.isEmpty()) {
                String guess = MimeTypeMap.getSingleton()
                        .getExtensionFromMimeType(mime);
                if (guess != null && !guess.isEmpty()) ext = "." + guess;
            }
            if (ext.isEmpty() && !name.contains(".")) ext = ".bin";
            name = ShellFiles.sanitizeName(name + ext);
        }
        if (name.isEmpty()) name = "download.bin";
        return name;
    }

    public boolean isRunning() {
        return thread != null && thread.isAlive() && !cancelled;
    }

    public void cancel() {
        cancelled = true;
        try {
            if (conn != null) conn.disconnect();
        } catch (Exception ignored) {
        }
    }

    public void start(final String url, final String userAgent,
                      final String contentDisposition, final String mime,
                      final String referer, final String cookie,
                      final long expectedLength, final Listener listener) {
        if (listener == null) return;
        if (url == null || !(url.startsWith("https://")
                || url.startsWith("http://"))) {
            listener.onDone(false, "Download URL must be HTTP(S)", "", "");
            return;
        }
        cancel();
        cancelled = false;
        final File dir = downloadsDir(context);
        final String initialName = fileNameFrom(url, contentDisposition, mime);
        listener.onProgress(initialName, 0, expectedLength, 0);
        thread = new Thread(new Runnable() {
            @Override
            public void run() {
                HttpURLConnection c = null;
                InputStream in = null;
                FileOutputStream out = null;
                File part = null;
                String finalName = initialName;
                try {
                    URL u = new URL(url);
                    c = (HttpURLConnection) u.openConnection();
                    conn = c;
                    c.setInstanceFollowRedirects(true);
                    c.setConnectTimeout(20000);
                    c.setReadTimeout(30000);
                    c.setRequestProperty("User-Agent",
                            userAgent == null || userAgent.isEmpty()
                                    ? "Mozilla/5.0 (Linux; Android) "
                                    + "PocketNT-Lab/0.3.2-alpha" : userAgent);
                    c.setRequestProperty("Accept", "*/*");
                    if (referer != null && !referer.isEmpty()) {
                        c.setRequestProperty("Referer", referer);
                    }
                    if (cookie != null && !cookie.isEmpty()) {
                        c.setRequestProperty("Cookie", cookie);
                    }
                    int code = c.getResponseCode();
                    if (code < 200 || code >= 300) {
                        throw new IOException("HTTP " + code);
                    }
                    String finalUrl = c.getURL() == null ? url
                            : c.getURL().toString();
                    String cd = c.getHeaderField("Content-Disposition");
                    if (cd == null || cd.isEmpty()) cd = contentDisposition;
                    String ct = c.getContentType();
                    if (ct == null || ct.isEmpty()) ct = mime;
                    finalName = fileNameFrom(finalUrl, cd, ct);
                    long total = c.getContentLengthLong();
                    if (total <= 0) total = expectedLength;
                    File dest = new File(dir, finalName);
                    part = new File(dir, finalName + ".part");
                    if (part.exists()) part.delete();
                    in = c.getInputStream();
                    out = new FileOutputStream(part);
                    byte[] buf = new byte[65536];
                    long got = 0;
                    long lastReport = 0;
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        if (cancelled) throw new Cancelled();
                        out.write(buf, 0, n);
                        got += n;
                        long now = System.currentTimeMillis();
                        if (now - lastReport > 120) {
                            lastReport = now;
                            int pct = total > 0
                                    ? (int) Math.min(100, got * 100
                                    / Math.max(1, total)) : -1;
                            listener.onProgress(finalName, got, total, pct);
                        }
                    }
                    out.flush();
                    out.close();
                    out = null;
                    in.close();
                    in = null;
                    if (cancelled) throw new Cancelled();
                    if (got <= 0) throw new IOException("Empty download");
                    if (dest.exists()) dest.delete();
                    if (!part.renameTo(dest)) {
                        throw new IOException("Could not save download");
                    }
                    int pct = total > 0 ? 100 : -1;
                    listener.onProgress(finalName, got, total, pct);
                    listener.onDone(true, "Saved to app-private downloads/",
                            dest.getAbsolutePath(), finalName);
                } catch (Cancelled e) {
                    if (part != null && part.exists()) part.delete();
                    listener.onDone(false, "Cancelled", "", finalName);
                } catch (Exception e) {
                    if (part != null && part.exists()) part.delete();
                    String msg = e.getMessage();
                    if (msg == null || msg.isEmpty()) {
                        msg = e.getClass().getSimpleName();
                    }
                    listener.onDone(false, msg, "", finalName);
                } finally {
                    try {
                        if (out != null) out.close();
                    } catch (Exception ignored) {
                    }
                    try {
                        if (in != null) in.close();
                    } catch (Exception ignored) {
                    }
                    if (c != null) c.disconnect();
                }
            }
        }, "browser-download");
        thread.start();
    }
}
