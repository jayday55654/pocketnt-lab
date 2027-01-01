package com.pocketnt.lab;

import android.app.NativeActivity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.UriPermission;
import android.content.pm.ActivityInfo;
import android.content.pm.ShortcutInfo;
import android.content.pm.ShortcutManager;
import android.graphics.Color;
import android.graphics.drawable.Icon;
import android.net.ConnectivityManager;
import android.net.LinkProperties;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.webkit.MimeTypeMap;
import android.widget.Toast;

import java.net.InetAddress;
import java.util.List;

/**
 * PocketNT Lab activity host. Extends NativeActivity so the existing native
 * app glue + libpocketnt_app.so entry point stays unchanged. The visual shell
 * is a separate Java Canvas dialog window when not in smoke mode; smoke mode
 * keeps the native Vulkan triangle, input queue, and UI navigation untouched.
 */
public class PocketntActivity extends NativeActivity
        implements PocketShellView.Host {
    private static final int REQ_SAF_TREE = 4107;
    private static final int REQ_SAF_FILE_WCP = 4110;
    private static final int REQ_SAF_FILE_EXE = 4111;
    private boolean crispIconsRequested = false;
    private boolean shellActive = false;
    private PocketShellView shellView;
    private ShellDialog shellDialog;
    private String safUri = "";
    private String safLabel = "Not mapped";
    private String pendingFileKind = "";

    static {
        // NativeActivity loads the library natively; loadLibrary also
        // registers it with this class loader so JNI lookup resolves symbols.
        System.loadLibrary("pocketnt_app");
    }

    private static native String nativeShellInfo();
    private static native void nativeShellSetActive(boolean active);
    private static native void nativeShellSetSafeMode(boolean on);
    private static native int nativeShellBootstrap();
    private static native String nativeShellBootstrapReport();
    private static native String nativeShellProbe();
    private static native void nativeShellSetDns(String csv, boolean vpn);
    private static native String nativeShellLaunch(String exePath);
    private static native String nativeShellPollLaunch();
    private static native String nativeShellGamepadKey(int keycode,
                                                       boolean down);
    private static native String nativeShellGamepadAxis(int axis,
                                                         float value);
    private static native int nativeShellTrackpad(int action, int pointers,
                                                   float x, float y,
                                                   float x2, float y2,
                                                   long timeMs);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        boolean smoke = "smoke".equals(getIntent() == null ? null
                : getIntent().getStringExtra("mode"));
        shellActive = !smoke;
        if (shellActive) {
            setRequestedOrientation(
                    ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        }
        super.onCreate(savedInstanceState);
        Window window = getWindow();
        if (Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false);
        } else {
            View decor = window.getDecorView();
            int vis = decor.getSystemUiVisibility()
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION;
            decor.setSystemUiVisibility(vis);
        }
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams lp = window.getAttributes();
            lp.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            window.setAttributes(lp);
        }
        applyWindowFlagsOnUi(true, true, false);
        if (shellActive) setupShell();
    }

    private boolean hasPersistedRead(String uri) {
        if (uri == null || uri.isEmpty()) return false;
        try {
            List<UriPermission> list = getContentResolver()
                    .getPersistedUriPermissions();
            for (UriPermission p : list) {
                if (p != null && p.isReadPermission()
                        && uri.equals(p.getUri().toString())) {
                    return true;
                }
            }
        } catch (Exception ignored) {
        }
        return false;
    }

    private void setupShell() {
        SharedPreferences prefs = getSharedPreferences("pocket_shell",
                MODE_PRIVATE);
        String storedUri = prefs.getString("saf_tree_uri", "");
        if (hasPersistedRead(storedUri)) {
            safUri = storedUri;
            safLabel = ShellFiles.treeDisplayLabel(storedUri);
        } else {
            safUri = "";
            safLabel = "Not mapped";
            if (!storedUri.isEmpty()) {
                prefs.edit().remove("saf_tree_uri")
                        .putString("saf_label", safLabel).apply();
            }
        }
        Intent intent = getIntent();
        String screenExtra = intent == null ? null
                : intent.getStringExtra("screen");
        String key;
        boolean autoBoot = false;
        boolean openStart = false;
        if (screenExtra == null) {
            key = "boot";
            autoBoot = true;
        } else if ("splash".equals(screenExtra)) {
            key = "splash";
        } else if ("start".equals(screenExtra)) {
            key = "start";
            openStart = true;
        } else if ("home".equals(screenExtra) || "ui".equals(screenExtra)) {
            key = "home";
        } else if ("setup".equals(screenExtra)) {
            key = "setup";
        } else if ("desktop".equals(screenExtra)) {
            key = "desktop";
        } else if ("guide".equals(screenExtra)) {
            key = "guide";
        } else {
            key = "boot";
            autoBoot = true;
        }
        boolean hudOn = false;
        String initialSearch = "";
        String initialWindow = "";
        String launchExe = "";
        try {
            if (intent != null) {
                hudOn = intent.getBooleanExtra("hud", false);
                String q = intent.getStringExtra("search");
                if (q != null) initialSearch = q;
                String w = intent.getStringExtra("window");
                if (w != null) initialWindow = w;
                String e = intent.getStringExtra("launch_exe");
                if (e != null) launchExe = e;
            }
        } catch (Exception ignored) {
        }
        shellView = new PocketShellView(this, this, key, autoBoot, openStart,
                hudOn, initialSearch);
        shellDialog = new ShellDialog(this, shellView);
        shellDialog.show();
        Window dw = shellDialog.getWindow();
        if (dw != null) {
            dw.setLayout(WindowManager.LayoutParams.MATCH_PARENT,
                    WindowManager.LayoutParams.MATCH_PARENT);
        }
        shellDialog.applyImmersiveSticky();
        nativeShellSetActive(true);
        Log.i("PocketNT", "shell: opened screen="
                + shellView.getLogScreenName() + " task=" + getTaskId());
        final String fWindow = initialWindow;
        final String fExe = launchExe;
        if (!fWindow.isEmpty() || !fExe.isEmpty()) {
            shellView.post(new Runnable() {
                @Override
                public void run() {
                    if (shellView == null) return;
                    if (!fWindow.isEmpty()) {
                        shellView.openWindowByName(fWindow);
                    }
                    if (!fExe.isEmpty()) {
                        shellView.launchExeFromShortcut(fExe);
                    }
                }
            });
        }
    }

    @SuppressWarnings("deprecation")
    private int insetTopCompat(WindowInsets insets) {
        if (Build.VERSION.SDK_INT >= 30) {
            return insets.getInsets(WindowInsets.Type.statusBars()
                    | WindowInsets.Type.displayCutout()).top;
        }
        return insets.getSystemWindowInsetTop();
    }

    @SuppressWarnings("deprecation")
    private int insetBottomCompat(WindowInsets insets) {
        if (Build.VERSION.SDK_INT >= 30) {
            return insets.getInsets(WindowInsets.Type.navigationBars()
                    | WindowInsets.Type.displayCutout()).bottom;
        }
        return insets.getSystemWindowInsetBottom();
    }

    public int getStatusBarInsetPx() {
        Window window = getWindow();
        if (window == null) return 0;
        View decor = window.getDecorView();
        if (decor == null) return 0;
        WindowInsets insets = decor.getRootWindowInsets();
        return insets == null ? 0 : insetTopCompat(insets);
    }

    public int getNavBarInsetPx() {
        Window window = getWindow();
        if (window == null) return 0;
        View decor = window.getDecorView();
        if (decor == null) return 0;
        WindowInsets insets = decor.getRootWindowInsets();
        return insets == null ? 0 : insetBottomCompat(insets);
    }

    /** Applies native UI policy flags on the UI thread. */
    public void applyWindowFlags(final boolean darkMenuBar,
                                 final boolean transparentSurface,
                                 final boolean crispIcons) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                applyWindowFlagsOnUi(darkMenuBar, transparentSurface,
                        crispIcons);
            }
        });
    }

    private void applyWindowFlagsOnUi(boolean darkMenuBar,
                                      boolean transparentSurface,
                                      boolean crispIcons) {
        crispIconsRequested = crispIcons;
        Window window = getWindow();
        if (window == null) return;
        View decor = window.getDecorView();
        if (Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false);
            WindowInsetsController controller = window.getInsetsController();
            if (controller != null) {
                int mask = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS
                        | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
                controller.setSystemBarsAppearance(darkMenuBar ? 0 : mask, mask);
            }
        } else if (decor != null) {
            int vis = decor.getSystemUiVisibility()
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION;
            if (darkMenuBar) {
                vis &= ~View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR;
            } else {
                vis |= View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR;
            }
            decor.setSystemUiVisibility(vis);
        }
        if (transparentSurface) {
            window.setStatusBarColor(Color.TRANSPARENT);
            window.setNavigationBarColor(Color.TRANSPARENT);
            if (Build.VERSION.SDK_INT >= 29) {
                window.setStatusBarContrastEnforced(false);
                window.setNavigationBarContrastEnforced(false);
            }
        }
        if (crispIcons && decor != null) {
            // Icon glyphs are drawn as vectors; hardware layer avoids blurry
            // bitmap upscaling above 250% display scale.
            decor.setLayerType(View.LAYER_TYPE_HARDWARE, null);
        }
    }

    /** Opens the Android Storage Access Framework folder picker for D:. */
    public void startSafFolderPicker() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                | Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION
                | Intent.FLAG_GRANT_PREFIX_URI_PERMISSION);
        try {
            startActivityForResult(intent, REQ_SAF_TREE);
        } catch (Exception e) {
            applySafUri(safUri, false);
        }
    }

    /** Opens the SAF document picker for one .wcp bundle or .exe/.msi file. */
    @Override
    public void startSafFilePicker(String kind) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, false);
        pendingFileKind = kind == null ? "exe" : kind;
        int req = "wcp".equals(pendingFileKind) ? REQ_SAF_FILE_WCP
                : REQ_SAF_FILE_EXE;
        try {
            startActivityForResult(intent, req);
        } catch (Exception e) {
            if (shellView != null) {
                shellView.onSafImportFailed(pendingFileKind,
                        "No system document picker available");
            }
        }
    }

    /** Starts a separate document-task window for the desktop shell. */
    @Override
    public void requestOwnWindow(String exePath) {
        Intent intent = new Intent(this, PocketntActivity.class);
        intent.setAction(Intent.ACTION_MAIN);
        intent.addCategory(Intent.CATEGORY_LAUNCHER);
        intent.putExtra("screen", "desktop");
        if (exePath != null && !exePath.isEmpty()) {
            intent.putExtra("launch_exe", exePath);
        }
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_DOCUMENT
                | Intent.FLAG_ACTIVITY_MULTIPLE_TASK
                | Intent.FLAG_ACTIVITY_NEW_TASK);
        try {
            startActivity(intent);
            Log.i("PocketNT", "shell: own_window requested exe="
                    + (exePath == null ? "none" : exePath));
        } catch (Exception e) {
            Log.w("PocketNT", "shell: own_window failed: " + e.getMessage());
            Toast.makeText(this, "Could not open a separate window",
                    Toast.LENGTH_SHORT).show();
        }
    }

    /** Requests a pinned launcher shortcut ("Add to Home screen"). */
    @Override
    public void requestPinShortcut(String id, String label, String exePath) {
        final String safeId = "pocketnt_" + ShellFiles.sanitizeName(
                id == null || id.isEmpty() ? "desktop" : id)
                .replace(' ', '_').replace('(', '_').replace(')', '_');
        final String shortLabel = label == null || label.isEmpty()
                ? "Pocket desktop" : label;
        if (Build.VERSION.SDK_INT < 26) {
            onShortcutResult(false, "Pinned shortcuts need Android 8+");
            return;
        }
        ShortcutManager manager = getSystemService(ShortcutManager.class);
        if (manager == null || !manager.isRequestPinShortcutSupported()) {
            onShortcutResult(false, "Launcher does not support pinned shortcuts");
            return;
        }
        Intent launch = new Intent(this, PocketntActivity.class);
        launch.setAction(Intent.ACTION_MAIN);
        launch.addCategory(Intent.CATEGORY_LAUNCHER);
        launch.putExtra("screen", "desktop");
        if (exePath != null && !exePath.isEmpty()) {
            launch.putExtra("launch_exe", exePath);
        }
        String pinWindow = "";
        if (safeId.endsWith("_sc_files")) {
            pinWindow = "files";
        } else if (safeId.endsWith("_sc_terminal")) {
            pinWindow = "terminal";
        } else if (safeId.endsWith("_sc_programs")) {
            pinWindow = "programs";
        } else if (safeId.endsWith("_sc_setup")
                || safeId.equals("pocketnt_setup_checks")) {
            pinWindow = "setup";
        }
        if (!pinWindow.isEmpty()) {
            launch.putExtra("window", pinWindow);
        }
        Icon icon = Icon.createWithResource(this, getApplicationInfo().icon);
        ShortcutInfo shortcut = new ShortcutInfo.Builder(this, safeId)
                .setShortLabel(shortLabel.length() > 20
                        ? shortLabel.substring(0, 20) : shortLabel)
                .setLongLabel("PocketNT Lab — " + shortLabel)
                .setIcon(icon)
                .setIntent(launch)
                .build();
        boolean requested = false;
        try {
            requested = manager.requestPinShortcut(shortcut, null);
        } catch (Exception e) {
            Log.w("PocketNT", "shell: pin_shortcut error: " + e.getMessage());
        }
        Log.i("PocketNT", "shell: pin_shortcut id=" + safeId + " requested="
                + (requested ? "1" : "0"));
        if (!requested) {
            onShortcutResult(false, "Launcher rejected the pin request");
        } else {
            if (shellView != null) {
                shellView.onPinShortcutResult(true,
                        "Pin request sent for " + shortLabel);
            }
        }
    }

    private void onShortcutResult(final boolean ok, final String msg) {
        Log.i("PocketNT", "shell: pin_shortcut result ok=" + (ok ? "1" : "0")
                + " msg=" + msg);
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (shellView != null) {
                    shellView.onPinShortcutResult(ok, msg);
                }
                Toast.makeText(PocketntActivity.this, msg,
                        Toast.LENGTH_SHORT).show();
            }
        });
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_SAF_TREE) {
            String uri = "";
            if (resultCode == RESULT_OK && data != null
                    && data.getData() != null) {
                Uri tree = data.getData();
                try {
                    int flags = data.getFlags()
                            & (Intent.FLAG_GRANT_READ_URI_PERMISSION
                            | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
                    if (flags == 0) {
                        flags = Intent.FLAG_GRANT_READ_URI_PERMISSION
                                | Intent.FLAG_GRANT_WRITE_URI_PERMISSION;
                    }
                    getContentResolver().takePersistableUriPermission(tree,
                            flags);
                } catch (Exception e) {
                    Log.w("PocketNT", "shell: SAF persist warning: "
                            + e.getMessage());
                }
                uri = tree.toString();
            }
            if (uri.isEmpty()) {
                Log.i("PocketNT", "shell: SAF picker canceled");
                if (shellView != null) {
                    shellView.onSafResult(!safUri.isEmpty(), safLabel, safUri);
                }
                return;
            }
            applySafUri(uri, true);
            return;
        }
        if (requestCode == REQ_SAF_FILE_WCP || requestCode == REQ_SAF_FILE_EXE) {
            String kind = requestCode == REQ_SAF_FILE_WCP ? "wcp" : "exe";
            String uri = "";
            if (resultCode == RESULT_OK && data != null
                    && data.getData() != null) {
                Uri doc = data.getData();
                try {
                    getContentResolver().takePersistableUriPermission(doc,
                            Intent.FLAG_GRANT_READ_URI_PERMISSION);
                } catch (Exception ignored) {
                }
                uri = doc.toString();
            }
            Log.i("PocketNT", "shell: SAF file pick kind=" + kind
                    + " picked=" + (uri.isEmpty() ? "0" : "1"));
            if (uri.isEmpty()) {
                if (shellView != null) {
                    shellView.onSafImportFailed(kind, "File picker canceled");
                }
            } else if (shellView != null) {
                shellView.onSafFilePicked(kind, uri);
            }
        }
    }

    private void applySafUri(String uri, boolean persist) {
        if (uri != null && uri.startsWith("content://")) {
            safUri = uri;
            safLabel = ShellFiles.treeDisplayLabel(uri);
            if (persist) {
                getSharedPreferences("pocket_shell", MODE_PRIVATE).edit()
                        .putString("saf_tree_uri", safUri)
                        .putString("saf_label", safLabel).apply();
            }
            Log.i("PocketNT", "shell: SAF result mapped=1 uri=" + safUri);
        } else {
            safUri = "";
            safLabel = "Not mapped";
            Log.i("PocketNT", "shell: SAF result mapped=0");
        }
        if (shellView != null) {
            shellView.onSafResult(!safUri.isEmpty(), safLabel, safUri);
        }
    }

    @Override
    public String getShellInfo() {
        String base = "";
        try {
            base = nativeShellInfo();
        } catch (Throwable t) {
            base = "";
        }
        if (base == null) base = "";
        boolean mapped = !"Not mapped".equals(safLabel);
        return base + "d_label=" + safLabel.replace("\n", " ")
                + "\nsaf_selected=" + (mapped ? "1" : "0") + "\n";
    }

    @Override
    public String getSafTreeUri() {
        return safUri == null ? "" : safUri;
    }

    @Override
    public void startSafPicker() {
        startSafFolderPicker();
    }

    @Override
    public int runM3Bootstrap() {
        try {
            return nativeShellBootstrap();
        } catch (Throwable t) {
            return -3;
        }
    }

    @Override
    public String getBootstrapReport() {
        try {
            String s = nativeShellBootstrapReport();
            return s == null ? "" : s;
        } catch (Throwable t) {
            return "";
        }
    }

    @Override
    public String launchM3(String exePath) {
        try {
            String s = nativeShellLaunch(exePath);
            return s == null ? "" : s;
        } catch (Throwable t) {
            return "rc=-9\nstatus=JNI launch bridge unavailable\n";
        }
    }

    @Override
    public String pollM3Launch() {
        try {
            String s = nativeShellPollLaunch();
            return s == null ? "" : s;
        } catch (Throwable t) {
            return "";
        }
    }

    /** Collects active network/VPN DNS servers from LinkProperties. */
    private void pushActiveDnsToNative() {
        StringBuilder csv = new StringBuilder();
        boolean vpn = false;
        try {
            ConnectivityManager cm = (ConnectivityManager)
                    getSystemService(CONNECTIVITY_SERVICE);
            if (cm != null) {
                Network active = cm.getActiveNetwork();
                if (active != null) {
                    NetworkCapabilities nc = cm.getNetworkCapabilities(active);
                    if (nc != null && nc.hasTransport(
                            NetworkCapabilities.TRANSPORT_VPN)) {
                        vpn = true;
                    }
                    appendDns(cm.getLinkProperties(active), csv);
                }
                // When a VPN is active, Android can route DNS through it even
                // when the underlying network reports none. Inspect every
                // network and mark VPN transport so gaps stay visible.
                if (Build.VERSION.SDK_INT >= 21) {
                    for (Network n : cm.getAllNetworks()) {
                        NetworkCapabilities nc = cm.getNetworkCapabilities(n);
                        if (nc == null) continue;
                        boolean isVpn = nc.hasTransport(
                                NetworkCapabilities.TRANSPORT_VPN);
                        if (isVpn) {
                            vpn = true;
                            appendDns(cm.getLinkProperties(n), csv);
                        }
                    }
                }
            }
        } catch (Throwable ignored) {
        }
        try {
            nativeShellSetDns(csv.toString(), vpn);
        } catch (Throwable ignored) {
        }
    }

    private static void appendDns(LinkProperties lp, StringBuilder csv) {
        if (lp == null) return;
        try {
            List<InetAddress> servers = lp.getDnsServers();
            if (servers == null) return;
            for (InetAddress a : servers) {
                if (a == null) continue;
                String host = a.getHostAddress();
                if (host == null || host.isEmpty()) continue;
                int pct = host.indexOf('%');
                if (pct >= 0) host = host.substring(0, pct);
                if (csv.length() > 0) csv.append(',');
                csv.append(host);
            }
        } catch (Throwable ignored) {
        }
    }

    @Override
    public String getProbeInfo() {
        pushActiveDnsToNative();
        try {
            String s = nativeShellProbe();
            return s == null ? "" : s;
        } catch (Throwable t) {
            return "";
        }
    }

    /** Android "Open with" chooser for non-.exe/.msi files. */
    @Override
    public void openWith(String path, String contentUri, String name) {
        final String safeName = name == null || name.isEmpty()
                ? "file" : name;
        try {
            Uri uri;
            if (contentUri != null && !contentUri.isEmpty()) {
                uri = Uri.parse(contentUri);
            } else if (path != null && !path.isEmpty()) {
                uri = PocketFileProvider.uriFor(new java.io.File(path));
            } else {
                return;
            }
            String ext = "";
            int dot = safeName.lastIndexOf('.');
            if (dot >= 0 && dot < safeName.length() - 1) {
                ext = safeName.substring(dot + 1).toLowerCase();
            }
            String mime = MimeTypeMap.getSingleton()
                    .getMimeTypeFromExtension(ext);
            if (mime == null || mime.isEmpty()) {
                mime = "*/*";
            }
            Intent view = new Intent(Intent.ACTION_VIEW);
            view.setDataAndType(uri, mime);
            view.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                    | Intent.FLAG_ACTIVITY_NEW_TASK);
            Intent chooser = Intent.createChooser(view,
                    "Open " + safeName);
            chooser.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(chooser);
            Log.i("PocketNT", "shell: open_with name=" + safeName
                    + " mime=" + mime);
        } catch (ActivityNotFoundException e) {
            Toast.makeText(this, "No app can open this file type",
                    Toast.LENGTH_SHORT).show();
        } catch (Exception e) {
            Toast.makeText(this, "Could not open file",
                    Toast.LENGTH_SHORT).show();
        }
    }

    @Override
    public String gamepadKey(int keycode, boolean down) {
        try {
            String s = nativeShellGamepadKey(keycode, down);
            return s == null ? "" : s;
        } catch (Throwable t) {
            return "";
        }
    }

    @Override
    public String gamepadAxis(int axis, float value) {
        try {
            String s = nativeShellGamepadAxis(axis, value);
            return s == null ? "" : s;
        } catch (Throwable t) {
            return "";
        }
    }

    @Override
    public int trackpadEvent(int action, int pointers, float x, float y,
                             float x2, float y2, long timeMs) {
        try {
            return nativeShellTrackpad(action, pointers, x, y, x2, y2,
                    timeMs);
        } catch (Throwable t) {
            return 0;
        }
    }

    @Override
    public void openUrl(String url) {
        if (url == null || !url.startsWith("https://")) return;
        try {
            Intent intent = new Intent(Intent.ACTION_VIEW, Uri.parse(url));
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(intent);
        } catch (ActivityNotFoundException e) {
            Toast.makeText(this, "No browser available for official page",
                    Toast.LENGTH_SHORT).show();
        } catch (Exception e) {
            Toast.makeText(this, "Could not open official page",
                    Toast.LENGTH_SHORT).show();
        }
    }

    @Override
    public void openWebPage(final String url, final String title) {
        if (url == null || !url.startsWith("https://")) return;
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (shellDialog == null || shellView == null) return;
                shellDialog.openInAppPage(url, title,
                        new ShellDialog.WebCapture() {
                            @Override
                            public void onDownloadCaptured(String durl,
                                                           String name) {
                                Log.i("PocketNT", "shell: web download captured name="
                                        + name);
                                if (shellView != null) {
                                    shellView.onWebDownloadCaptured(durl, name);
                                }
                            }
                        });
            }
        });
    }

    @Override
    public void exitShell() {
        Log.i("PocketNT", "shell: exit requested");
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    if (shellDialog != null && shellDialog.isShowing()) {
                        shellDialog.dismiss();
                    }
                } catch (Exception ignored) {
                }
                finish();
            }
        });
    }

    @Override
    public void logShell(String msg) {
        Log.i("PocketNT", msg == null ? "" : msg);
    }

    @Override
    public void setShellSafeMode(boolean on) {
        try {
            nativeShellSetSafeMode(on);
        } catch (Throwable ignored) {
        }
    }

    @Override
    protected void onDestroy() {
        if (shellActive) {
            try {
                nativeShellSetActive(false);
            } catch (Throwable ignored) {
            }
        }
        if (shellDialog != null) {
            try {
                if (shellDialog.isShowing()) shellDialog.dismiss();
            } catch (Exception ignored) {
            }
            shellDialog = null;
        }
        shellView = null;
        super.onDestroy();
    }
}
