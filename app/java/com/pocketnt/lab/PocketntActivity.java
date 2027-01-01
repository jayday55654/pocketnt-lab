package com.pocketnt.lab;

import android.app.NativeActivity;
import android.content.Intent;
import android.content.pm.ShortcutInfo;
import android.content.pm.ShortcutManager;
import android.graphics.Color;
import android.graphics.drawable.Icon;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Toast;

/**
 * PocketNT Lab activity host. Extends NativeActivity so the existing native
 * app glue + libpocketnt_app.so entry point stays unchanged. Adds only the
 * Android plumbing that cannot live in native code: SAF folder picker result
 * bridge, "window of its own" task document, pinned Home-screen shortcut, and
 * edge-to-edge system bar colors/insets. No broad storage permission.
 */
public class PocketntActivity extends NativeActivity {
    private static final int REQ_SAF_TREE = 4107;
    private boolean crispIconsRequested = false;

    private static native void nativeSafTreeResult(String uri);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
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
                applyWindowFlagsOnUi(darkMenuBar, transparentSurface, crispIcons);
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
    }
}
