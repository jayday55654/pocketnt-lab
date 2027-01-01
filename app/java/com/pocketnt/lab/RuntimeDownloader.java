package com.pocketnt.lab;

import android.content.Context;
import android.os.StatFs;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

/**
 * One-tap M3 runtime downloader. Reads assets/config/runtime-manifest.json,
 * downloads each pinned public HTTPS file in the background, checks exact byte
 * size and SHA-256 on the .part file BEFORE moving it into app-private
 * m3-bundle/, supports cancel and retry, and writes the strict Wow64 registry
 * file (box64ec.dll + wowbox64.dll) for the bootstrap stage.
 * Extraction itself stays in libpocketnt_m3_bootstrap.so. No binary is bundled.
 */
public class RuntimeDownloader {
    public static final class FileSpec {
        public final String id;
        public final String name;
        public final String url;
        public final String sha256;
        public final long sizeBytes;
        public final boolean requiredOn16k;
        public final int partIndex;
        public final String partId;

        FileSpec(String id, String name, String url, String sha256,
                 long sizeBytes, boolean requiredOn16k, int partIndex) {
            this.id = id;
            this.name = name;
            this.url = url;
            this.sha256 = sha256;
            this.sizeBytes = sizeBytes;
            this.requiredOn16k = requiredOn16k;
            this.partIndex = partIndex;
            this.partId = id;
        }
    }

    public static final class Manifest {
        public final ArrayList<FileSpec> files = new ArrayList<>();
        public int parts = 0;
        public int requiredOn16k = 0;
        public String error = "";

        public boolean ok() {
            return error.isEmpty() && parts > 0 && !files.isEmpty();
        }
    }

    public interface Listener {
        /** state is downloading, verifying, verified, done, cancelled or error. */
        void onState(String state, String message);

        void onProgress(int step, int steps, int index, int count,
                        String fileName, long received, long total, int pct);

        void onDone(boolean ok, boolean cancelled, String message);
    }

    private static class Cancelled extends Exception {
    }

    /** The app checks for at least 2 GB free before downloading runtime files. */
    public static final long MIN_FREE_BYTES = 2L * 1024L * 1024L * 1024L;

    private static final String REG_NAME = "m3-box64-wow64.reg";
    private static final String REG_CONTENT =
            "REGEDIT4\r\n"
                    + "\r\n"
                    + "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\amd64]\r\n"
                    + "@=\"box64ec.dll\"\r\n"
                    + "\r\n"
                    + "[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Wow64\\x86]\r\n"
                    + "@=\"wowbox64.dll\"\r\n";

    private final Context context;
    private final Object lock = new Object();
    private volatile boolean running = false;
    private volatile boolean cancelled = false;
    private volatile HttpURLConnection conn = null;
    private Thread worker = null;

    public RuntimeDownloader(Context context) {
        this.context = context.getApplicationContext();
    }

    public boolean isRunning() {
        return running;
    }

    public static File bundleDir(Context ctx) {
        File d = new File(ctx.getFilesDir(), "m3-bundle");
        if (!d.exists()) d.mkdirs();
        return d;
    }

    private static boolean safeName(String s) {
        if (s == null || s.isEmpty() || s.length() > 96) return false;
        if (".".equals(s) || "..".equals(s)) return false;
        for (int i = 0; i < s.length(); ++i) {
            char c = s.charAt(i);
            boolean ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                    || (c >= '0' && c <= '9') || c == '.' || c == '_'
                    || c == '-';
            if (!ok) return false;
        }
        return true;
    }

    private static void readAll(InputStream in, ByteArrayOutputStream bos)
            throws IOException {
        byte[] buf = new byte[4096];
        int n;
        while ((n = in.read(buf)) > 0) bos.write(buf, 0, n);
    }

    /**
     * Parses assets/config/runtime-manifest.json. Every required file must be
     * HTTPS with a 64-hex SHA-256, positive exact size and a safe file name.
     * A bad or missing pin rejects the whole manifest (returns ok()==false).
     */
    public static Manifest loadManifest(Context ctx) {
        Manifest m = new Manifest();
        InputStream in = null;
        try {
            in = ctx.getAssets().open("config/runtime-manifest.json");
            ByteArrayOutputStream bos = new ByteArrayOutputStream();
            readAll(in, bos);
            String json = bos.toString("UTF-8");
            JSONObject root = new JSONObject(json);
            JSONArray parts = root.optJSONArray("required");
            if (parts == null || parts.length() == 0) {
                m.error = "Manifest has no required files";
                return m;
            }
            Set<String> seen = new HashSet<>();
            for (int i = 0; i < parts.length(); ++i) {
                JSONObject part = parts.getJSONObject(i);
                String partId = part.optString("id", "");
                JSONArray files = part.optJSONArray("files");
                if (partId.isEmpty() || files == null || files.length() == 0) {
                    m.error = "Manifest part " + i + " is incomplete";
                    m.files.clear();
                    return m;
                }
                boolean req16 = part.optBoolean("required_on_16k", true);
                m.parts++;
                if (req16) m.requiredOn16k++;
                for (int j = 0; j < files.length(); ++j) {
                    JSONObject f = files.getJSONObject(j);
                    String name = f.optString("name", "");
                    String url = f.optString("url", "");
                    String sha = f.optString("sha256", "").trim()
                            .toLowerCase(Locale.US);
                    long size = f.optLong("size_bytes", 0);
                    if (!safeName(name) || !seen.add(name)) {
                        m.error = "Unsafe or duplicate file name: " + name;
                        m.files.clear();
                        return m;
                    }
                    if (!url.startsWith("https://")) {
                        m.error = name + " URL is not HTTPS";
                        m.files.clear();
                        return m;
                    }
                    if (!ProgramDownloader.validSha(sha) || size <= 0) {
                        m.error = name + " has no pinned SHA-256 and size";
                        m.files.clear();
                        return m;
                    }
                    m.files.add(new FileSpec(partId, name, url, sha, size,
                            req16, m.parts));
                }
            }
            return m;
        } catch (Exception e) {
            m.error = "Cannot read runtime manifest: "
                    + (e.getMessage() == null
                    ? e.getClass().getSimpleName() : e.getMessage());
            m.files.clear();
            return m;
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (Exception ignored) {
                }
            }
        }
    }

    public void cancel() {
        cancelled = true;
        HttpURLConnection c = conn;
        if (c != null) {
            try {
                c.disconnect();
            } catch (Exception ignored) {
            }
        }
    }

    public boolean start(final List<FileSpec> files, final Listener listener) {
        synchronized (lock) {
            if (running) return false;
            if (files == null || files.isEmpty() || listener == null) {
                return false;
            }
            running = true;
            cancelled = false;
            worker = new Thread(new Runnable() {
                @Override
                public void run() {
                    runDownload(files, listener);
                }
            }, "runtime-downloader");
            worker.start();
            return true;
        }
    }

    private static String sha256Hex(File file) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        java.io.FileInputStream fis = new java.io.FileInputStream(file);
        try {
            byte[] buf = new byte[65536];
            int n;
            while ((n = fis.read(buf)) > 0) md.update(buf, 0, n);
        } finally {
            try {
                fis.close();
            } catch (Exception ignored) {
            }
        }
        return ProgramDownloader.toHex(md.digest());
    }

    private static boolean verifiedFile(File file, FileSpec spec) {
        if (file == null || !file.isFile()) return false;
        if (file.length() != spec.sizeBytes) return false;
        try {
            return sha256Hex(file).equalsIgnoreCase(spec.sha256);
        } catch (Exception e) {
            return false;
        }
    }

    private void runDownload(final List<FileSpec> files,
                             final Listener listener) {
        boolean ok = false;
        boolean wasCancelled = false;
        String message = "";
        File currentPart = null;
        try {
            File dir = bundleDir(context);
            int count = files.size();
            int steps = 1;
            long totalAll = 0L;
            for (int i = 0; i < count; ++i) {
                steps = Math.max(steps, files.get(i).partIndex);
                totalAll += Math.max(0L, files.get(i).sizeBytes);
            }
            if (totalAll <= 0L) totalAll = 1L;
            // Storage pre-check: refuse before writing anything when under 2 GB.
            try {
                StatFs sf = new StatFs(context.getFilesDir().getAbsolutePath());
                long freeBytes = sf.getAvailableBytes();
                if (freeBytes < MIN_FREE_BYTES) {
                    message = "Not enough free space. Please free up at least 2 GB, then tap Retry.";
                    listener.onState("error", message);
                    return;
                }
            } catch (Exception ignored) {
            }
            long doneBytes = 0L;
            int lastStep = 1;
            for (int i = 0; i < count; ++i) {
                if (cancelled) throw new Cancelled();
                FileSpec f = files.get(i);
                lastStep = Math.max(1, f.partIndex);
                if (!safeName(f.name) || !f.url.startsWith("https://")
                        || !ProgramDownloader.validSha(f.sha256)
                        || f.sizeBytes <= 0) {
                    throw new IOException("Invalid pinned entry: " + f.name);
                }
                final File dest = new File(dir, f.name);
                final File part = new File(dir, f.name + ".part");
                currentPart = part;
                if (verifiedFile(dest, f)) {
                    listener.onState("verified",
                            "Already verified " + f.name);
                    doneBytes += f.sizeBytes;
                    int overallVerified = (int) Math.min(100L,
                            doneBytes * 100L / totalAll);
                    listener.onProgress(lastStep, steps, i, count, f.name,
                            doneBytes, totalAll, overallVerified);
                    continue;
                }
                listener.onState("downloading",
                        "File " + (i + 1) + "/" + count + " • " + f.name);
                int overallStart = (int) Math.min(100L,
                        doneBytes * 100L / totalAll);
                listener.onProgress(lastStep, steps, i, count, f.name,
                        doneBytes, totalAll, overallStart);
                InputStream in = null;
                FileOutputStream out = null;
                HttpURLConnection c = null;
                try {
                    URL u = new URL(f.url);
                    c = (HttpURLConnection) u.openConnection();
                    conn = c;
                    c.setInstanceFollowRedirects(true);
                    c.setConnectTimeout(20000);
                    c.setReadTimeout(30000);
                    c.setRequestProperty("User-Agent",
                            "PocketNT-Lab/0.3.2-alpha");
                    c.setRequestProperty("Accept-Encoding", "identity");
                    int code = c.getResponseCode();
                    if (code != 200) {
                        throw new IOException("HTTP " + code + " for " + f.name);
                    }
                    MessageDigest md = MessageDigest.getInstance("SHA-256");
                    in = c.getInputStream();
                    out = new FileOutputStream(part);
                    byte[] buf = new byte[65536];
                    long got = 0;
                    long lastReport = 0;
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        if (cancelled) throw new Cancelled();
                        out.write(buf, 0, n);
                        md.update(buf, 0, n);
                        got += n;
                        if (got > f.sizeBytes) {
                            throw new IOException("File is larger than pinned size: "
                                    + f.name);
                        }
                        long now = System.currentTimeMillis();
                        if (now - lastReport > 120 || got == f.sizeBytes) {
                            lastReport = now;
                            long overallGot = doneBytes + got;
                            int pct = (int) Math.min(100L,
                                    overallGot * 100L / totalAll);
                            listener.onProgress(lastStep, steps, i, count,
                                    f.name, overallGot, totalAll, pct);
                        }
                    }
                    out.flush();
                    out.close();
                    out = null;
                    in.close();
                    in = null;
                    if (cancelled) throw new Cancelled();
                    if (got != f.sizeBytes) {
                        throw new IOException("Size mismatch for " + f.name
                                + ": got " + got + ", expected " + f.sizeBytes);
                    }
                    // Strict SHA-256 check on the .part file BEFORE moving it.
                    listener.onState("verifying",
                            "SHA-256 check " + f.name);
                    String hex = ProgramDownloader.toHex(md.digest());
                    if (!hex.equalsIgnoreCase(f.sha256)) {
                        throw new IOException("SHA-256 mismatch for " + f.name
                                + " (got " + hex.substring(0, 12) + "…)");
                    }
                    if (dest.exists() && !dest.delete()) {
                        throw new IOException("Cannot replace " + f.name);
                    }
                    if (!part.renameTo(dest)) {
                        throw new IOException("Cannot move verified " + f.name
                                + " into app-private m3-bundle/");
                    }
                    currentPart = null;
                    doneBytes += got;
                    listener.onState("verified",
                            "SHA-256 verified " + f.name + " • "
                                    + got + " bytes");
                    int overallDone = (int) Math.min(100L,
                            doneBytes * 100L / totalAll);
                    listener.onProgress(lastStep, steps, i, count, f.name,
                            doneBytes, totalAll, overallDone);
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
                    if (conn == c) conn = null;
                }
            }
            if (cancelled) throw new Cancelled();
            // Write the strict Wow64 registry file, atomic rename.
            File regDest = new File(dir, REG_NAME);
            File regPart = new File(dir, REG_NAME + ".part");
            currentPart = regPart;
            FileOutputStream ro = new FileOutputStream(regPart);
            try {
                ro.write(REG_CONTENT.getBytes("UTF-8"));
                ro.flush();
            } finally {
                ro.close();
            }
            if (regDest.exists() && !regDest.delete()) {
                throw new IOException("Cannot replace " + REG_NAME);
            }
            if (!regPart.renameTo(regDest)) {
                throw new IOException("Cannot save " + REG_NAME);
            }
            currentPart = null;
            ok = true;
            message = "All " + count + " runtime files verified by SHA-256";
            listener.onState("done", message);
        } catch (Cancelled c) {
            wasCancelled = true;
            message = "Canceled — verified files kept for retry";
            if (currentPart != null && currentPart.exists()) {
                currentPart.delete();
            }
            listener.onState("cancelled", message);
        } catch (Exception e) {
            if (currentPart != null && currentPart.exists()) {
                currentPart.delete();
            }
            if (cancelled) {
                wasCancelled = true;
                message = "Canceled — verified files kept for retry";
                listener.onState("cancelled", message);
            } else {
                String msg = e.getMessage();
                if (msg == null || msg.isEmpty()) {
                    msg = e.getClass().getSimpleName();
                }
                message = msg;
                listener.onState("error", message);
            }
        } finally {
            synchronized (lock) {
                running = false;
                worker = null;
            }
            listener.onDone(ok, wasCancelled, message);
        }
    }
}
