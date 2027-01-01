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
import android.widget.FrameLayout;

/**
 * Fullscreen Java shell window drawn above the NativeActivity surface.
 * NativeActivity takes ownership of its window surface and input queue, so a
 * separate Dialog window is the clean way to host Java Views/Canvas while
 * leaving the native Vulkan smoke path untouched.
 */
public class ShellDialog extends Dialog {
    private final PocketShellView shell;

    public ShellDialog(Context context, PocketShellView shell) {
        super(context, android.R.style.Theme_DeviceDefault_NoActionBar);
        this.shell = shell;
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        setCancelable(false);
        setCanceledOnTouchOutside(false);
        setContentView(shell, new FrameLayout.LayoutParams(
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

    @Override
    public void onBackPressed() {
        shell.handleBackKey();
    }
}
