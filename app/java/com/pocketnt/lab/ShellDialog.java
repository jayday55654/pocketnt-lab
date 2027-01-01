package com.pocketnt.lab;

import android.app.Dialog;
import android.content.Context;
import android.graphics.Color;
import android.graphics.drawable.ColorDrawable;
import android.os.Build;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.text.TextUtils;
import android.webkit.DownloadListener;
import android.webkit.URLUtil;
import android.webkit.WebResourceRequest;
import android.webkit.WebView;
import android.webkit.WebViewClient;

/**
 * Fullscreen Java shell window drawn above the NativeActivity surface.
 * NativeActivity takes ownership of its window surface and input queue, so a
 * separate Dialog window is the clean way to host Java Views/Canvas while
 * leaving the native Vulkan smoke path untouched.
 */
public class ShellDialog extends Dialog {
    public interface WebCapture {
        void onDownloadCaptured(String url, String suggestedName);
    }

    private final PocketShellView shell;
    private final FrameLayout container;
    private View webOverlay = null;
    private WebView webView = null;

    public ShellDialog(Context context, PocketShellView shell) {
        super(context, android.R.style.Theme_DeviceDefault_NoActionBar);
        this.shell = shell;
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        setCancelable(false);
        setCanceledOnTouchOutside(false);
        container = new FrameLayout(context);
        container.addView(shell, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));
        setContentView(container, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));
        Window w = getWindow();
        if (w != null) {
            w.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
            w.clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);
            w.addFlags(WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN
                    | WindowManager.LayoutParams.FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS
                    | WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED);
            w.setStatusBarColor(Color.TRANSPARENT);
            w.setNavigationBarColor(Color.TRANSPARENT);
            w.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING
                    | WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_HIDDEN);
            if (Build.VERSION.SDK_INT >= 29) {
                w.setStatusBarContrastEnforced(false);
                w.setNavigationBarContrastEnforced(false);
            }
            if (Build.VERSION.SDK_INT >= 30) {
                w.setDecorFitsSystemWindows(false);
            }
            if (Build.VERSION.SDK_INT >= 28) {
                WindowManager.LayoutParams lp = w.getAttributes();
                lp.layoutInDisplayCutoutMode = Build.VERSION.SDK_INT >= 30
                        ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                        : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
                w.setAttributes(lp);
            }
            w.setLayout(WindowManager.LayoutParams.MATCH_PARENT,
                    WindowManager.LayoutParams.MATCH_PARENT);
        }
    }

    /** Immersive sticky fullscreen: status/navigation bars stay hidden. */
    public void applyImmersiveSticky() {
        Window w = getWindow();
        if (w == null) return;
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController c = w.getInsetsController();
            if (c != null) {
                c.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                c.hide(WindowInsets.Type.statusBars()
                        | WindowInsets.Type.navigationBars());
            }
            w.setDecorFitsSystemWindows(false);
        } else {
            View decor = w.getDecorView();
            if (decor != null) {
                decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
            }
        }
    }

    private static boolean isGamepadKey(int key) {
        return (key >= KeyEvent.KEYCODE_BUTTON_A
                && key <= KeyEvent.KEYCODE_BUTTON_MODE)
                || key == KeyEvent.KEYCODE_BUTTON_1
                || key == KeyEvent.KEYCODE_BUTTON_2
                || key == KeyEvent.KEYCODE_BUTTON_3
                || key == KeyEvent.KEYCODE_BUTTON_4
                || key == KeyEvent.KEYCODE_DPAD_UP
                || key == KeyEvent.KEYCODE_DPAD_DOWN
                || key == KeyEvent.KEYCODE_DPAD_LEFT
                || key == KeyEvent.KEYCODE_DPAD_RIGHT;
    }

    @Override
    protected void onStart() {
        super.onStart();
        Window w = getWindow();
        if (w != null) {
            w.setLayout(WindowManager.LayoutParams.MATCH_PARENT,
                    WindowManager.LayoutParams.MATCH_PARENT);
        }
        applyImmersiveSticky();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) applyImmersiveSticky();
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        int key = event.getKeyCode();
        boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
        if (key == KeyEvent.KEYCODE_BACK) {
            int source = event.getSource();
            // Hardware/Bluetooth mice can deliver their right button as
            // KEYCODE_BACK. Never let that leave the desktop or trigger
            // Android Back; show the desktop context menu instead.
            if ((source & InputDevice.SOURCE_MOUSE) != 0
                    || source == InputDevice.SOURCE_MOUSE
                    || source == InputDevice.SOURCE_STYLUS) {
                if (down) shell.handleHardwareRightClick(-1f, -1f);
                return true;
            }
            if (down) shell.handleBackKey();
            return true;
        }
        if (key == KeyEvent.KEYCODE_MENU) {
            if (down) shell.handleMenuKey();
            return true;
        }
        if (key == KeyEvent.KEYCODE_TAB && event.isAltPressed()) {
            if (down) shell.handleAltTab(event.isShiftPressed());
            return true;
        }
        if (isGamepadKey(key)
                && (event.getSource() & InputDevice.SOURCE_GAMEPAD) != 0) {
            shell.handleGamepadKey(key, down);
            return true;
        }
        if (isGamepadKey(key) && down
                && (event.getSource() & InputDevice.SOURCE_JOYSTICK) != 0) {
            shell.handleGamepadKey(key, true);
            return true;
        }
        if (isGamepadKey(key) && !down
                && (event.getSource() & InputDevice.SOURCE_JOYSTICK) != 0) {
            shell.handleGamepadKey(key, false);
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        int source = event.getSource();
        if ((source & InputDevice.SOURCE_MOUSE) != 0) {
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_BUTTON_PRESS
                    && (event.getButtonState() & MotionEvent.BUTTON_SECONDARY) != 0) {
                shell.handleHardwareRightClick(event.getX(), event.getY());
                return true;
            }
            if (action == MotionEvent.ACTION_BUTTON_RELEASE
                    && (event.getButtonState() & MotionEvent.BUTTON_SECONDARY) != 0) {
                return true;
            }
        }
        if ((source & InputDevice.SOURCE_JOYSTICK) != 0
                || (source & InputDevice.SOURCE_GAMEPAD) != 0) {
            if (shell.handleGamepadMotion(event)) return true;
        }
        return super.dispatchGenericMotionEvent(event);
    }

    private int dp(float v) {
        return Math.round(v * getContext().getResources()
                .getDisplayMetrics().density);
    }

    /** Closes the in-app browser overlay, if open. */
    public void closeInAppPage() {
        try {
            if (webView != null) {
                webView.stopLoading();
                webView.setDownloadListener(null);
                webView.destroy();
            }
        } catch (Exception ignored) {
        }
        webView = null;
        if (webOverlay != null && container != null) {
            try {
                container.removeView(webOverlay);
            } catch (Exception ignored) {
            }
        }
        webOverlay = null;
    }

    /**
     * Opens an official HTTPS page inside the app. Any .exe/.msi download it
     * starts is captured into app-private downloads/ and handed to the shell's
     * unified Install Now pipeline (never leaves the app).
     */
    public void openInAppPage(final String url, final String title,
                              final WebCapture capture) {
        if (container == null || url == null || !url.startsWith("https://")) {
            return;
        }
        closeInAppPage();
        try {
            final Context ctx = getContext();
            LinearLayout layout = new LinearLayout(ctx);
            layout.setOrientation(LinearLayout.VERTICAL);
            layout.setBackgroundColor(0xFF0E1220);
            LinearLayout bar = new LinearLayout(ctx);
            bar.setOrientation(LinearLayout.HORIZONTAL);
            bar.setGravity(android.view.Gravity.CENTER_VERTICAL);
            bar.setBackgroundColor(0xFF1A2033);
            bar.setPadding(dp(12f), dp(6f), dp(8f), dp(6f));
            TextView tv = new TextView(ctx);
            tv.setText(title == null || title.isEmpty()
                    ? "Official download page" : title);
            tv.setTextColor(0xFFF4F6FF);
            tv.setTextSize(14f);
            tv.setSingleLine(true);
            tv.setEllipsize(TextUtils.TruncateAt.END);
            bar.addView(tv, new LinearLayout.LayoutParams(0,
                    LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
            Button close = new Button(ctx);
            close.setText("Close");
            close.setTextColor(0xFFFFFFFF);
            close.setTextSize(12f);
            close.setBackgroundColor(0xFF2D3550);
            close.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    closeInAppPage();
                }
            });
            bar.addView(close, new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.WRAP_CONTENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT));
            final WebView wv = new WebView(ctx);
            wv.setBackgroundColor(0xFF0F1422);
            wv.getSettings().setJavaScriptEnabled(true);
            wv.getSettings().setDomStorageEnabled(true);
            wv.getSettings().setAllowFileAccess(false);
            wv.getSettings().setAllowContentAccess(false);
            wv.setWebViewClient(new WebViewClient() {
                @Override
                public boolean shouldOverrideUrlLoading(WebView view,
                                                        WebResourceRequest request) {
                    String u = request == null || request.getUrl() == null
                            ? "" : request.getUrl().toString();
                    return !(u.startsWith("https://")
                            || u.startsWith("http://"));
                }
            });
            wv.setDownloadListener(new DownloadListener() {
                @Override
                public void onDownloadStart(final String downloadUrl,
                                            String userAgent,
                                            String contentDisposition,
                                            String mimetype,
                                            long contentLength) {
                    String name = "installer.exe";
                    try {
                        name = URLUtil.guessFileName(downloadUrl,
                                contentDisposition, mimetype);
                    } catch (Exception ignored) {
                    }
                    final String safeName = ShellFiles.sanitizeName(name);
                    container.post(new Runnable() {
                        @Override
                        public void run() {
                            closeInAppPage();
                            if (capture != null) {
                                capture.onDownloadCaptured(downloadUrl,
                                        safeName);
                            }
                        }
                    });
                }
            });
            layout.addView(bar, new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, dp(46f)));
            layout.addView(wv, new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
            container.addView(layout, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT,
                    FrameLayout.LayoutParams.MATCH_PARENT));
            webOverlay = layout;
            webView = wv;
            wv.loadUrl(url);
        } catch (Exception ignored) {
            closeInAppPage();
        }
    }

    @Override
    public void onBackPressed() {
        if (webOverlay != null) {
            closeInAppPage();
            return;
        }
        shell.handleBackKey();
    }
}
