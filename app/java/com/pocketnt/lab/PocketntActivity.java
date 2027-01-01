package com.pocketnt.lab;

import android.app.NativeActivity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ActivityInfo;
import android.content.pm.ShortcutInfo;
import android.content.pm.ShortcutManager;
import android.graphics.Color;
import android.graphics.drawable.Icon;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Toast;

/**
 * PocketNT Lab activity host. Extends NativeActivity so the existing native
 * app glue + libpocketnt_app.so entry point stays unchanged. The polished
 * visual shell is a separate Java Canvas dialog window when not in smoke mode;
 * smoke mode keeps the native Vulkan triangle, input queue, and UI navigation
 * path untouched.
 */
public class PocketntActivity extends NativeActivity
        implements PocketShellView.Host {
    private static final int REQ_SAF_TREE = 4107;
    private boolean crispIconsRequested = false;
    private boolean shellActive = false;
    private PocketShellView shellView;
    private ShellDialog shellDialog;
    private String safLabel = "Not mapped";

    static {
        // NativeActivity loads the library natively; loadLibrary also
        // registers it with this class loader so JNI lookup resolves symbols.
        System.loadLibrary("pocketnt_app");
    }

    private static native void nativeSafTreeResult(String uri);
    private static native String nativeShellInfo();
    private static native void nativeShellSetActive(boolean active);
    private static native void nativeShellSetSafeMode(boolean on);
    private static native int nativeShellBootstrap();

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

    private void setupShell() {
        SharedPreferences prefs = getSharedPreferences("pocket_shell",
                MODE_PRIVATE);
        safLabel = prefs.getString("saf_label", "Not mapped");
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
        } else {
            key = "boot";
            autoBoot = true;
        }
        boolean hudOn = false;
        String initialSearch = "";
        try {
            if (intent != null) {
                hudOn = intent.getBooleanExtra("hud", false);
                String q = intent.getStringExtra("search");
                if (q != null) initialSearch = q;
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
                + shellView.getLogScreenName());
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

    /** Opens the Android Storage Access Framework folder picker. */
    public void startSafFolderPicker() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                | Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION
                | Intent.FLAG_GRANT_PREFIX_URI_PERMISSION);
        try {
            startActivityForResult(intent, REQ_SAF_TREE);
        } catch (Exception e) {
            nativeSafTreeResult("");
            applySafLabel("");
        }
    }

    /** Starts a separate recent-apps task card for the desktop shell. */
    public void requestOwnWindow() {
        Intent intent = new Intent(this, PocketntActivity.class);
        intent.setAction(Intent.ACTION_MAIN);
        intent.addCategory(Intent.CATEGORY_LAUNCHER);
        intent.putExtra("screen", "desktop");
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_DOCUMENT
                | Intent.FLAG_ACTIVITY_MULTIPLE_TASK
                | Intent.FLAG_ACTIVITY_NEW_TASK);
        try {
            startActivity(intent);
        } catch (Exception e) {
            // Best effort; the task card contract remains available via intent.
        }
    }

    /** Requests a pinned launcher shortcut ("Add to Home screen"). */
    public void requestPinShortcut() {
        if (Build.VERSION.SDK_INT < 26) return;
        ShortcutManager manager = getSystemService(ShortcutManager.class);
        if (manager == null || !manager.isRequestPinShortcutSupported()) {
            runOnUiThread(new Runnable() {
                @Override
                public void run() {
                    Toast.makeText(PocketntActivity.this,
                            "Launcher does not support pinned shortcuts",
                            Toast.LENGTH_SHORT).show();
                }
            });
            return;
        }
        Intent launch = new Intent(this, PocketntActivity.class);
        launch.setAction(Intent.ACTION_MAIN);
        launch.addCategory(Intent.CATEGORY_LAUNCHER);
        launch.putExtra("screen", "desktop");
        Icon icon = Icon.createWithResource(this, getApplicationInfo().icon);
        ShortcutInfo shortcut = new ShortcutInfo.Builder(this, "pocketnt_desktop")
                .setShortLabel("Pocket desktop")
                .setLongLabel("PocketNT Lab desktop")
                .setIcon(icon)
                .setIntent(launch)
                .build();
        manager.requestPinShortcut(shortcut, null);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_SAF_TREE) return;
        String uri = "";
        if (resultCode == RESULT_OK && data != null && data.getData() != null) {
            Uri tree = data.getData();
            try {
                int flags = data.getFlags()
                        & (Intent.FLAG_GRANT_READ_URI_PERMISSION
                        | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
                getContentResolver().takePersistableUriPermission(tree, flags);
            } catch (Exception e) {
                // Persist may be unavailable for some providers; URI is still
                // returned for this session only.
            }
            uri = tree.toString();
        }
        nativeSafTreeResult(uri);
        applySafLabel(uri);
    }

    private void applySafLabel(String uri) {
        boolean ok = false;
        if (uri != null && uri.startsWith("content://")
                && uri.startsWith("content://com.android.externalstorage.documents/tree/")
                && (uri.contains("primary:") || uri.contains("primary%3A")
                || uri.contains("primary%3a"))) {
            ok = true;
        }
        safLabel = ok ? "D: PHONE STORAGE (SAF)" : "Not mapped";
        getSharedPreferences("pocket_shell", MODE_PRIVATE).edit()
                .putString("saf_label", safLabel).apply();
        Log.i("PocketNT", "shell: SAF result mapped=" + (ok ? 1 : 0));
        if (shellView != null) {
            shellView.onSafResult(ok, safLabel);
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
