package com.pocketnt.lab;

import android.animation.ValueAnimator;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.SweepGradient;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.text.Editable;
import android.text.InputType;
import android.text.Layout;
import android.text.StaticLayout;
import android.text.TextPaint;
import android.text.TextUtils;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.TextView;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.InputStream;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Original pocketnt-lab visual shell rendered with Android Canvas and system
 * fonts. Landscape desktop, boot splash, Start menu, Quick Actions, Setup &
 * Checks, curated Get Programs, and honest M3 launch prompts. No copied
 * PocketNT code and no Microsoft/Windows artwork.
 */
public class PocketShellView extends FrameLayout {
    public interface Host {
        String getShellInfo();
        void startSafPicker();
        int runM3Bootstrap();
        void openUrl(String url);
        void exitShell();
        void logShell(String msg);
        void setShellSafeMode(boolean on);
    }

    public static final int SCREEN_SPLASH = 0;
    public static final int SCREEN_DESKTOP = 1;
    public static final int SCREEN_HOME = 2;
    public static final int SCREEN_SETUP = 3;
    public static final int SCREEN_PROGRAMS = 4;
    public static final int SCREEN_SETTINGS = 5;
    public static final int SCREEN_TRASH = 6;
    public static final int SCREEN_FILES = 7;

    private static final int C_TEXT = 0xFFF4F6FF;
    private static final int C_DIM = 0xFFAFB8D0;
    private static final int C_DIM2 = 0xFF8892AE;
    private static final int C_ACCENT = 0xFF8C7BFF;
    private static final int C_PINK = 0xFFFF6FA8;
    private static final int C_ORANGE = 0xFFFFA45C;
    private static final int C_CYAN = 0xFF58D7EB;
    private static final int C_GREEN = 0xFF6FE39A;
    private static final int C_AMBER = 0xFFFFC266;
    private static final int C_RED = 0xFFFF6B7A;

    private final Host host;
    private final ShellCanvas canvas;
    private final EditText searchEdit;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final String logName;
    private boolean ticksStarted = false;

    private final Runnable minuteTick = new Runnable() {
        @Override
        public void run() {
            canvas.updateClock();
            canvas.refreshLive(true);
            canvas.invalidate();
            long delay = 60000L - (System.currentTimeMillis() % 60000L) + 25L;
            handler.postDelayed(this, delay);
        }
    };

    private final Runnable liveTick = new Runnable() {
        @Override
        public void run() {
            canvas.refreshLive(true);
            canvas.invalidate();
            handler.postDelayed(this, 1000L);
        }
    };

    public PocketShellView(Context context, Host host, String screenKey,
                           boolean autoBoot, boolean openStart, boolean hudOn,
                           String initialSearch) {
        super(context);
        this.host = host;
        setWillNotDraw(true);
        setBackgroundColor(Color.TRANSPARENT);
        setClickable(true);
        setFocusable(true);
        setFocusableInTouchMode(false);
        setLayoutParams(new LayoutParams(LayoutParams.MATCH_PARENT,
                LayoutParams.MATCH_PARENT));

        canvas = new ShellCanvas(context);
        addView(canvas, new LayoutParams(LayoutParams.MATCH_PARENT,
                LayoutParams.MATCH_PARENT));

        searchEdit = new EditText(context);
        searchEdit.setBackground(null);
        searchEdit.setHint("Type here to search");
        searchEdit.setHintTextColor(0xFFB3BCD4);
        searchEdit.setTextColor(C_TEXT);
        searchEdit.setTextSize(14.5f);
        searchEdit.setSingleLine(true);
        searchEdit.setGravity(Gravity.CENTER_VERTICAL);
        searchEdit.setPadding(Math.round(canvas.dp(40f)), 0,
                Math.round(canvas.dp(12f)), 0);
        searchEdit.setInputType(InputType.TYPE_CLASS_TEXT
                | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        searchEdit.setImeOptions(EditorInfo.IME_ACTION_SEARCH
                | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        searchEdit.setTypeface(Typeface.create("sans-serif", Typeface.NORMAL));
        searchEdit.setHighlightColor(0x558C7BFF);
        searchEdit.setVisibility(GONE);
        searchEdit.addTextChangedListener(new TextWatcher() {
            @Override
            public void beforeTextChanged(CharSequence s, int start, int count,
                                          int after) {}

            @Override
            public void onTextChanged(CharSequence s, int start, int before,
                                      int count) {}

            @Override
            public void afterTextChanged(Editable s) {
                canvas.setSearchQuery(s == null ? "" : s.toString());
            }
        });
        searchEdit.setOnEditorActionListener(new TextView.OnEditorActionListener() {
            @Override
            public boolean onEditorAction(TextView v, int actionId,
                                          android.view.KeyEvent event) {
                hideKeyboard();
                return true;
            }
        });
        addView(searchEdit, new LayoutParams(LayoutParams.MATCH_PARENT,
                LayoutParams.MATCH_PARENT));

        this.logName = canvas.configure(screenKey, autoBoot, openStart, hudOn,
                initialSearch == null ? "" : initialSearch);
        if (initialSearch != null && !initialSearch.isEmpty()) {
            searchEdit.setText(initialSearch);
            searchEdit.setSelection(searchEdit.getText().length());
        }
        syncSearchEditState();
    }

    public String getLogScreenName() {
        return logName;
    }

    public void refreshNow() {
        canvas.refreshLive(true);
        canvas.invalidate();
    }

    public void onSafResult(boolean mapped, String label) {
        canvas.refreshLive(true);
        canvas.invalidate();
        host.logShell("shell: SAF D: " + (mapped ? "mapped" : "not mapped"));
    }

    public void handleBackKey() {
        if (canvas.handleBack()) return;
        host.exitShell();
    }

    public void handleMenuKey() {
        canvas.handleMenuKey();
    }

    private void hideKeyboard() {
        try {
            InputMethodManager imm = (InputMethodManager) getContext()
                    .getSystemService(Context.INPUT_METHOD_SERVICE);
            if (imm != null && searchEdit.getWindowToken() != null) {
                imm.hideSoftInputFromWindow(searchEdit.getWindowToken(), 0);
            }
        } catch (Exception ignored) {
        }
        searchEdit.clearFocus();
    }

    private void syncSearchEditState() {
        boolean visible = canvas.searchVisible();
        if (visible) {
            if (searchEdit.getVisibility() != VISIBLE) {
                searchEdit.setVisibility(VISIBLE);
                requestLayout();
            }
        } else {
            if (searchEdit.getVisibility() != GONE) {
                hideKeyboard();
                searchEdit.setVisibility(GONE);
                requestLayout();
            }
        }
    }

    private void focusSearchEdit() {
        if (searchEdit.getVisibility() != VISIBLE) return;
        searchEdit.post(new Runnable() {
            @Override
            public void run() {
                searchEdit.requestFocus();
                searchEdit.setSelection(searchEdit.getText().length());
                try {
                    InputMethodManager imm = (InputMethodManager) getContext()
                            .getSystemService(Context.INPUT_METHOD_SERVICE);
                    if (imm != null) {
                        imm.showSoftInput(searchEdit,
                                InputMethodManager.SHOW_IMPLICIT);
                    }
                } catch (Exception ignored) {
                }
            }
        });
    }

    @Override
    protected void onLayout(boolean changed, int left, int top, int right,
                            int bottom) {
        super.onLayout(changed, left, top, right, bottom);
        positionSearchEdit();
    }

    private void positionSearchEdit() {
        if (searchEdit.getVisibility() != VISIBLE) return;
        RectF r = canvas.getSearchBounds();
        if (r == null) return;
        int l = Math.round(r.left);
        int t = Math.round(r.top);
        int w = Math.round(r.width());
        int h = Math.round(r.height());
        LayoutParams lp = (LayoutParams) searchEdit.getLayoutParams();
        if (lp == null) return;
        if (lp.leftMargin != l || lp.topMargin != t || lp.width != w
                || lp.height != h) {
            lp.leftMargin = l;
            lp.topMargin = t;
            lp.width = w;
            lp.height = h;
            searchEdit.setLayoutParams(lp);
        }
    }

    @Override
    public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        canvas.setInsets(insets);
        return insets;
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        return canvas.handleTouch(event);
    }

    @Override
    protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        if (!ticksStarted) {
            ticksStarted = true;
            handler.post(minuteTick);
            handler.post(liveTick);
        }
        canvas.onAttached();
    }

    @Override
    protected void onDetachedFromWindow() {
        ticksStarted = false;
        handler.removeCallbacks(minuteTick);
        handler.removeCallbacks(liveTick);
        canvas.onDetached();
        super.onDetachedFromWindow();
    }

    private static class Hit {
        final RectF r;
        final String kind;
        final int index;
        final String data;

        Hit(RectF r, String kind, int index, String data) {
            this.r = r;
            this.kind = kind;
            this.index = index;
            this.data = data;
        }
    }

    private static class Shortcut {
        final String id;
        final String label;
        final String icon;
        final String action;
        final int c1;
        final int c2;
        final String programId;

        Shortcut(String id, String label, String icon, String action, int c1,
                 int c2, String programId) {
            this.id = id;
            this.label = label;
            this.icon = icon;
            this.action = action;
            this.c1 = c1;
            this.c2 = c2;
            this.programId = programId;
        }
    }

    private static class AppEntry {
        final String label;
        final String sub;
        final String icon;
        final String action;
        final int c1;
        final int c2;

        AppEntry(String label, String sub, String icon, String action, int c1,
                 int c2) {
            this.label = label;
            this.sub = sub;
            this.icon = icon;
            this.action = action;
            this.c1 = c1;
            this.c2 = c2;
        }
    }

    private static class ProgramEntry {
        String id = "";
        String name = "";
        String vendor = "";
        String category = "";
        String officialUrl = "";
        String downloadUrl = "";
        String license = "";
        String notes = "";
    }

    private static class DialogState {
        final String title;
        final String body;
        final String primaryLabel;
        final String primaryAction;
        final String secondaryLabel;

        DialogState(String title, String body, String primaryLabel,
                    String primaryAction, String secondaryLabel) {
            this.title = title;
            this.body = body;
            this.primaryLabel = primaryLabel;
            this.primaryAction = primaryAction;
            this.secondaryLabel = secondaryLabel;
        }
    }

    private class ShellCanvas extends View {
        final float density;
        final float scaledDensity;
        final Typeface regular = Typeface.create("sans-serif", Typeface.NORMAL);
        final Typeface medium = Typeface.create("sans-serif-medium",
                Typeface.NORMAL);
        final Typeface bold = Typeface.create("sans-serif", Typeface.BOLD);
        final TextPaint tp = new TextPaint(Paint.ANTI_ALIAS_FLAG
                | Paint.SUBPIXEL_TEXT_FLAG);
        final Paint sp = new Paint(Paint.ANTI_ALIAS_FLAG);
        final Paint wallpaperPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        final Paint[] glowPaints = new Paint[4];
        final float[] glowX = new float[4];
        final float[] glowY = new float[4];
        final float[] glowR = new float[4];
        final RectF tmp = new RectF();
        final RectF tmp2 = new RectF();
        final ArrayList<Hit> hits = new ArrayList<>();
        final ArrayList<Shortcut> desktopShortcuts = new ArrayList<>();
        final ArrayList<AppEntry> pinnedEntries = new ArrayList<>();
        final ArrayList<AppEntry> recentEntries = new ArrayList<>();
        final ArrayList<AppEntry> visiblePinned = new ArrayList<>();
        final ArrayList<AppEntry> visibleRecent = new ArrayList<>();
        final ArrayList<ProgramEntry> programs = new ArrayList<>();
        final Set<String> visiblePinnedActions = new HashSet<>();
        final Set<String> visibleRecentActions = new HashSet<>();
        final Map<String, String> info = new HashMap<>();
        final StringBuilder sb = new StringBuilder();
        final int[] programC1 = {0xFF3C6E9E, 0xFF5A4E9E, 0xFFB5562D,
                0xFF2E7D6A, 0xFF8A5A2B};
        final int[] programC2 = {0xFF58C4E8, 0xFF8C7BFF, 0xFFFFA45C,
                0xFF6FE39A, 0xFFFFC266};
        final RectF startCardRect = new RectF();
        final RectF startSearchRect = new RectF();
        final RectF startFooterRect = new RectF();
        final RectF quickScaleTrackRect = new RectF();
        final RectF settingsScaleTrackRect = new RectF();
        final RectF dragTrackRect = new RectF();
        final RectF contextAnchor = new RectF();
        final RectF contextCard = new RectF();
        final RectF dialogCard = new RectF();

        boolean bootAuto = false;
        boolean bootStarted = false;
        boolean bootAnimating = false;
        boolean bootDone = false;
        float bootFade = 0f;
        ValueAnimator bootAnimator;
        Runnable bootDelayRunnable;

        int W = 0;
        int H = 0;
        int insetL = 0;
        int insetT = 0;
        int insetR = 0;
        int insetB = 0;
        int screen = SCREEN_SPLASH;
        boolean startMenuOpen = false;
        boolean quickMenuOpen = false;
        boolean showHud = false;
        boolean hudOverride = false;
        int displayScale = 100;
        boolean trackpadMode = false;
        boolean safeMode = false;
        boolean thermalGuard = true;
        boolean bootstrapping = false;
        int contextShortcut = -1;
        float contextX = 0f;
        float contextY = 0f;
        int panelBackScreen = SCREEN_DESKTOP;
        String searchQuery = "";
        String timeText = "";
        String dateText = "";
        DialogState dialog = null;
        long lastInfoAt = 0L;
        boolean readyLogged = false;
        boolean programsLoaded = false;
        int batteryPct = -1;
        int thermalStatus = -1;
        boolean networkConnected = false;
        String networkName = "Offline";
        boolean showScaleSettings = true;

        int downPointerId = -1;
        float downX = 0f;
        float downY = 0f;
        Hit pendingLongPress = null;
        boolean longPressFired = false;
        String draggingScaleKind = null;

        final Runnable longPressRunnable = new Runnable() {
            @Override
            public void run() {
                if (pendingLongPress == null) return;
                longPressFired = true;
                contextShortcut = pendingLongPress.index;
                contextAnchor.set(pendingLongPress.r);
                contextX = downX;
                contextY = downY;
                pendingLongPress = null;
                if (Build.VERSION.SDK_INT >= 26) {
                    performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
                }
                invalidate();
            }
        };

        ShellCanvas(Context context) {
            super(context);
            density = context.getResources().getDisplayMetrics().density;
            scaledDensity = context.getResources().getDisplayMetrics()
                    .scaledDensity;
            setBackgroundColor(Color.TRANSPARENT);
            setClickable(false);
            setWillNotDraw(false);
            initEntries();
            updateClock();
            refreshRuntime();
        }

        float dp(float value) {
            return value * density;
        }

        float spx(float value) {
            return value * scaledDensity;
        }

        void initEntries() {
            pinnedEntries.add(new AppEntry("Files", "App-private C: and D:",
                    "files", "files", 0xFF3D7DFF, 0xFF4FD6F0));
            pinnedEntries.add(new AppEntry("Text Editor", "Notes and config",
                    "editor", "editor", 0xFF6C5CE7, 0xFFB388FF));
            pinnedEntries.add(new AppEntry("Terminal", "Shell contract",
                    "terminal", "terminal", 0xFF1E8E6E, 0xFF57D68D));
            pinnedEntries.add(new AppEntry("Task Monitor", "Live device overview",
                    "monitor", "monitor", 0xFF2D6CB5, 0xFF58D7EB));
            pinnedEntries.add(new AppEntry("Registry / Config",
                    "Settings and profiles", "registry", "registry",
                    0xFFB5562D, 0xFFFFB05C));
            pinnedEntries.add(new AppEntry("Setup & Updates", "Checks and M3 gate",
                    "setup", "setup", 0xFF6C5CE7, 0xFFB388FF));
            pinnedEntries.add(new AppEntry("Get Programs", "Curated official pages",
                    "programs", "programs", 0xFFE8613C, 0xFFFFB05C));
            pinnedEntries.add(new AppEntry("Settings", "Scale, HUD and input",
                    "settings", "settings", 0xFF3E6DD6, 0xFF7A8CFF));

            recentEntries.add(new AppEntry("Device report", "Live checks summary",
                    "monitor", "report", 0xFF2D6CB5, 0xFF58D7EB));
            recentEntries.add(new AppEntry("Files on D:", "SAF phone folder",
                    "files", "files", 0xFF3D7DFF, 0xFF4FD6F0));
            recentEntries.add(new AppEntry("Get Programs", "Official HTTPS only",
                    "programs", "programs", 0xFFE8613C, 0xFFFFB05C));
            recentEntries.add(new AppEntry("Quick guide", "Desktop controls",
                    "editor", "guide", 0xFF6C5CE7, 0xFFB388FF));
        }

        String configure(String key, boolean autoBoot, boolean openStart,
                         boolean hudOn, String initialSearch) {
            SharedPreferences prefs = getContext().getSharedPreferences(
                    "pocket_shell", Context.MODE_PRIVATE);
            displayScale = clampInt(prefs.getInt("display_scale", 100), 100, 350);
            trackpadMode = prefs.getBoolean("trackpad_mode", false);
            safeMode = prefs.getBoolean("safe_mode", false);
            thermalGuard = prefs.getBoolean("thermal_guard", true);
            showHud = prefs.getBoolean("perf_hud", false);
            if (hudOn) {
                showHud = true;
                hudOverride = true;
            }
            searchQuery = initialSearch == null ? "" : initialSearch;
            String name;
            if ("splash".equals(key)) {
                screen = SCREEN_SPLASH;
                name = "splash";
            } else if ("start".equals(key)) {
                screen = SCREEN_DESKTOP;
                startMenuOpen = true;
                bootDone = true;
                bootFade = 1f;
                name = "start";
            } else if ("home".equals(key) || "ui".equals(key)) {
                screen = SCREEN_HOME;
                bootDone = true;
                bootFade = 1f;
                name = "home";
            } else if ("setup".equals(key)) {
                screen = SCREEN_SETUP;
                bootDone = true;
                bootFade = 1f;
                name = "setup";
            } else if ("desktop".equals(key)) {
                screen = SCREEN_DESKTOP;
                bootDone = true;
                bootFade = 1f;
                name = "desktop";
            } else {
                screen = SCREEN_SPLASH;
                bootAuto = autoBoot;
                bootDone = false;
                bootFade = 0f;
                name = autoBoot ? "boot" : "splash";
            }
            return name;
        }

        int clampInt(int v, int lo, int hi) {
            return v < lo ? lo : (v > hi ? hi : v);
        }

        void updateClock() {
            Date now = new Date();
            timeText = new SimpleDateFormat("HH:mm", Locale.US).format(now);
            dateText = new SimpleDateFormat("M/d/yyyy", Locale.US).format(now);
        }

        void refreshRuntime() {
            try {
                android.os.BatteryManager bm = (android.os.BatteryManager)
                        getContext().getSystemService(Context.BATTERY_SERVICE);
                if (bm != null) {
                    batteryPct = bm.getIntProperty(
                            android.os.BatteryManager.BATTERY_PROPERTY_CAPACITY);
                }
            } catch (Exception ignored) {
            }
            try {
                android.os.PowerManager pm = (android.os.PowerManager)
                        getContext().getSystemService(Context.POWER_SERVICE);
                if (pm != null && Build.VERSION.SDK_INT >= 29) {
                    thermalStatus = pm.getCurrentThermalStatus();
                }
            } catch (Exception ignored) {
            }
            try {
                android.net.ConnectivityManager cm =
                        (android.net.ConnectivityManager) getContext()
                                .getSystemService(Context.CONNECTIVITY_SERVICE);
                networkConnected = false;
                networkName = "Offline";
                if (cm != null) {
                    android.net.Network active = cm.getActiveNetwork();
                    if (active != null) {
                        android.net.NetworkCapabilities nc =
                                cm.getNetworkCapabilities(active);
                        if (nc != null && nc.hasCapability(
                                android.net.NetworkCapabilities
                                        .NET_CAPABILITY_INTERNET)) {
                            networkConnected = true;
                            if (nc.hasTransport(
                                    android.net.NetworkCapabilities
                                            .TRANSPORT_WIFI)) {
                                networkName = "Wi-Fi";
                            } else if (nc.hasTransport(
                                    android.net.NetworkCapabilities
                                            .TRANSPORT_CELLULAR)) {
                                networkName = "Cellular";
                            } else if (nc.hasTransport(
                                    android.net.NetworkCapabilities
                                            .TRANSPORT_ETHERNET)) {
                                networkName = "Ethernet";
                            } else {
                                networkName = "Online";
                            }
                        }
                    }
                }
            } catch (Exception ignored) {
            }
        }

        void refreshLive(boolean force) {
            long now = SystemClock.uptimeMillis();
            if (!force && now - lastInfoAt < 500L) return;
            lastInfoAt = now;
            String raw = host.getShellInfo();
            info.clear();
            if (raw != null) {
                String[] lines = raw.split("\n");
                for (String line : lines) {
                    int eq = line.indexOf('=');
                    if (eq > 0) {
                        info.put(line.substring(0, eq).trim(),
                                line.substring(eq + 1).trim());
                    }
                }
            }
            refreshRuntime();
        }

        String info(String key, String fallback) {
            String v = info.get(key);
            if (v == null || v.isEmpty() || "no-native-state".equals(v)) {
                return fallback;
            }
            return v;
        }

        int infoInt(String key, int fallback) {
            try {
                return Integer.parseInt(info(key, String.valueOf(fallback)));
            } catch (Exception e) {
                return fallback;
            }
        }

        boolean searchVisible() {
            return screen == SCREEN_DESKTOP && startMenuOpen
                    && bootDone && dialog == null && !bootAuto;
        }

        void setSearchQuery(String q) {
            searchQuery = q == null ? "" : q;
            invalidate();
        }

        String screenName(int s) {
            switch (s) {
                case SCREEN_SPLASH: return "splash";
                case SCREEN_DESKTOP: return "desktop";
                case SCREEN_HOME: return "home";
                case SCREEN_SETUP: return "setup";
                case SCREEN_PROGRAMS: return "programs";
                case SCREEN_SETTINGS: return "settings";
                case SCREEN_TRASH: return "trash";
                case SCREEN_FILES: return "files";
                default: return "desktop";
            }
        }

        void onAttached() {
            if (bootAuto && !bootStarted && screen == SCREEN_SPLASH) {
                bootStarted = true;
                bootDelayRunnable = new Runnable() {
                    @Override
                    public void run() {
                        startBootFade();
                    }
                };
                postDelayed(bootDelayRunnable, 1000L);
            }
            invalidate();
        }

        void onDetached() {
            if (bootDelayRunnable != null) {
                removeCallbacks(bootDelayRunnable);
                bootDelayRunnable = null;
            }
            if (bootAnimator != null) {
                bootAnimator.cancel();
                bootAnimator = null;
            }
            removeCallbacks(longPressRunnable);
        }

        void startBootFade() {
            if (bootAnimating || screen != SCREEN_SPLASH) return;
            bootAnimating = true;
            bootAnimator = ValueAnimator.ofFloat(0f, 1f);
            bootAnimator.setDuration(600L);
            bootAnimator.addUpdateListener(
                    new ValueAnimator.AnimatorUpdateListener() {
                        @Override
                        public void onAnimationUpdate(ValueAnimator animation) {
                            Object v = animation.getAnimatedValue();
                            bootFade = v instanceof Float ? (Float) v : 1f;
                            invalidate();
                        }
                    });
            bootAnimator.addListener(new android.animation.AnimatorListenerAdapter() {
                @Override
                public void onAnimationEnd(
                        android.animation.Animator animation) {
                    bootAnimating = false;
                    finishBootNow();
                }
            });
            bootAnimator.start();
        }

        void finishBootNow() {
            if (bootAnimator != null) {
                bootAnimator.cancel();
                bootAnimator = null;
            }
            bootAnimating = false;
            bootAuto = false;
            bootDone = true;
            bootFade = 1f;
            screen = SCREEN_DESKTOP;
            syncSearchEditState();
            host.logShell("shell: boot complete -> desktop");
            invalidate();
        }

        void syncSearchEditState() {
            PocketShellView.this.syncSearchEditState();
        }

        void updateInsets(WindowInsets insets) {
            if (insets == null) return;
            int l = 0, t = 0, r = 0, b = 0;
            try {
                if (Build.VERSION.SDK_INT >= 30) {
                    android.graphics.Insets i = insets.getInsets(
                            WindowInsets.Type.displayCutout()
                                    | WindowInsets.Type.systemBars());
                    l = i.left;
                    t = i.top;
                    r = i.right;
                    b = i.bottom;
                } else {
                    l = insets.getSystemWindowInsetLeft();
                    t = insets.getSystemWindowInsetTop();
                    r = insets.getSystemWindowInsetRight();
                    b = insets.getSystemWindowInsetBottom();
                }
                if (Build.VERSION.SDK_INT >= 28) {
                    android.graphics.Insets cut = insets.getDisplayCutout() != null
                            ? insets.getDisplayCutout().getSafeInsetLeft() >= 0
                                    ? android.graphics.Insets.of(
                                            insets.getDisplayCutout()
                                                    .getSafeInsetLeft(),
                                            insets.getDisplayCutout()
                                                    .getSafeInsetTop(),
                                            insets.getDisplayCutout()
                                                    .getSafeInsetRight(),
                                            insets.getDisplayCutout()
                                                    .getSafeInsetBottom())
                                    : android.graphics.Insets.NONE
                            : android.graphics.Insets.NONE;
                    l = Math.max(l, cut.left);
                    t = Math.max(t, cut.top);
                    r = Math.max(r, cut.right);
                    b = Math.max(b, cut.bottom);
                }
            } catch (Exception ignored) {
            }
            if (l != insetL || t != insetT || r != insetR || b != insetB) {
                insetL = l;
                insetT = t;
                insetR = r;
                insetB = b;
                requestLayout();
                invalidate();
            }
        }

        void setInsets(WindowInsets insets) {
            updateInsets(insets);
        }

        @Override
        protected void onSizeChanged(int w, int h, int oldw, int oldh) {
            super.onSizeChanged(w, h, oldw, oldh);
            W = w;
            H = h;
            buildWallpaper();
            if (W > 0 && H > 0) {
                readyLogged = true;
                host.logShell("shell: ready " + W + "x" + H + " orientation="
                        + (W > H ? "landscape" : "portrait"));
            }
            requestLayout();
        }

        void buildWallpaper() {
            if (W <= 0 || H <= 0) return;
            LinearGradient lg = new LinearGradient(0, 0, W, H,
                    new int[]{0xFF0B0E24, 0xFF1B1039, 0xFF2B1137, 0xFF120B1E},
                    new float[]{0f, 0.35f, 0.72f, 1f}, Shader.TileMode.CLAMP);
            wallpaperPaint.setShader(lg);
            float[] cx = {W * 0.80f, W * 0.95f, W * 0.44f, W * 0.07f};
            float[] cy = {H * 0.18f, H * 0.92f, H * 0.98f, H * 0.05f};
            float[] rad = {H * 1.20f, H * 1.05f, H * 0.80f, H * 0.85f};
            int[][] colors = {
                    {0x72FF7A4D, 0x2AFF4F96, 0x00FF4F96},
                    {0x586A4DFF, 0x206A4DFF, 0x006A4DFF},
                    {0x44FF4F96, 0x18FF4F96, 0x00FF4F96},
                    {0x2C4FD6E8, 0x0C4FD6E8, 0x004FD6E8}
            };
            for (int i = 0; i < 4; ++i) {
                glowX[i] = cx[i];
                glowY[i] = cy[i];
                glowR[i] = rad[i];
                Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
                p.setShader(new RadialGradient(cx[i], cy[i], rad[i],
                        colors[i], new float[]{0f, 0.45f, 1f},
                        Shader.TileMode.CLAMP));
                glowPaints[i] = p;
            }
        }

        RectF getSearchBounds() {
            if (W <= 0 || H <= 0) return null;
            computeStartGeometry();
            return new RectF(startSearchRect);
        }

        void computeStartGeometry() {
            float barTop = taskbarTop();
            float avail = barTop - insetT - dp(14f);
            float cardW = Math.min(dp(500f), W - insetL - insetR - dp(24f));
            if (cardW < dp(300f)) cardW = Math.max(dp(240f),
                    W - insetL - insetR - dp(8f));
            float cardH = Math.min(dp(352f), Math.max(dp(180f), avail));
            float left = insetL + dp(12f);
            float bottom = barTop - dp(8f);
            float top = bottom - cardH;
            startCardRect.set(left, top, left + cardW, bottom);
            float pad = dp(14f);
            startSearchRect.set(left + pad, top + dp(12f),
                    left + cardW - pad, top + dp(12f) + dp(36f));
        }

        float taskbarTop() {
            return H - insetB - dp(48f);
        }

        // ---------------------------------------------------------------
        // Paint / text / shape helpers
        // ---------------------------------------------------------------

        void resetShape() {
            sp.setShader(null);
            sp.setStyle(Paint.Style.FILL);
            sp.setColor(Color.WHITE);
            sp.setAlpha(255);
            sp.setStrokeWidth(1f);
            sp.setStrokeCap(Paint.Cap.BUTT);
            sp.setStrokeJoin(Paint.Join.MITER);
        }

        void fillRect(Canvas c, float l, float t, float r, float b, int color) {
            resetShape();
            sp.setColor(color);
            c.drawRect(l, t, r, b, sp);
        }

        void fillRound(Canvas c, float l, float t, float r, float b, float rad,
                       int color) {
            resetShape();
            sp.setColor(color);
            c.drawRoundRect(l, t, r, b, rad, rad, sp);
        }

        void fillRound(Canvas c, RectF rect, float rad, int color) {
            fillRound(c, rect.left, rect.top, rect.right, rect.bottom, rad,
                    color);
        }

        void strokeRound(Canvas c, float l, float t, float r, float b, float rad,
                         float width, int color) {
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(width);
            sp.setColor(color);
            c.drawRoundRect(l, t, r, b, rad, rad, sp);
        }

        void strokeRound(Canvas c, RectF rect, float rad, float width,
                         int color) {
            strokeRound(c, rect.left, rect.top, rect.right, rect.bottom, rad,
                    width, color);
        }

        void line(Canvas c, float x1, float y1, float x2, float y2, float width,
                  int color) {
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(width);
            sp.setStrokeCap(Paint.Cap.ROUND);
            sp.setColor(color);
            c.drawLine(x1, y1, x2, y2, sp);
        }

        void gradientRound(Canvas c, float l, float t, float r, float b,
                           float rad, int c1, int c2) {
            resetShape();
            sp.setShader(new LinearGradient(l, t, r, b, c1, c2,
                    Shader.TileMode.CLAMP));
            c.drawRoundRect(l, t, r, b, rad, rad, sp);
            resetShape();
        }

        void styleText(float sizeSp, int color, Typeface tf,
                       Paint.Align align) {
            tp.setTypeface(tf);
            tp.setTextSize(spx(sizeSp));
            tp.setColor(color);
            tp.setTextAlign(align);
            tp.setLetterSpacing(0f);
            tp.setStyle(Paint.Style.FILL);
            tp.setAlpha(255);
        }

        void text(Canvas c, String s, float x, float y, float sizeSp, int color,
                  Typeface tf, Paint.Align align) {
            styleText(sizeSp, color, tf, align);
            c.drawText(s == null ? "" : s, x, y, tp);
        }

        String ellipsize(String s, float maxWidth, float sizeSp, Typeface tf) {
            if (s == null) return "";
            styleText(sizeSp, C_TEXT, tf, Paint.Align.LEFT);
            if (tp.measureText(s) <= maxWidth) return s;
            return TextUtils.ellipsize(s, tp, Math.max(1f, maxWidth),
                    TextUtils.TruncateAt.END).toString();
        }

        void textEllipsis(Canvas c, String s, float x, float y, float maxWidth,
                          float sizeSp, int color, Typeface tf,
                          Paint.Align align) {
            String cut = ellipsize(s, maxWidth, sizeSp, tf);
            text(c, cut, x, y, sizeSp, color, tf, align);
        }

        float measure(String s, float sizeSp, Typeface tf) {
            styleText(sizeSp, C_TEXT, tf, Paint.Align.LEFT);
            return tp.measureText(s == null ? "" : s);
        }

        StaticLayout makeLayout(String body, float width, float sizeSp, int color) {
            styleText(sizeSp, color, regular, Paint.Align.LEFT);
            return new StaticLayout(body == null ? "" : body, tp,
                    Math.max(1, Math.round(width)), Layout.Alignment.ALIGN_NORMAL,
                    1.12f, 0f, false);
        }

        void addHit(RectF r, String kind, int index, String data) {
            hits.add(new Hit(new RectF(r), kind, index, data));
        }

        void addHit(float l, float t, float r, float b, String kind, int index,
                    String data) {
            hits.add(new Hit(new RectF(l, t, r, b), kind, index, data));
        }

        Hit findHit(float x, float y) {
            for (int i = hits.size() - 1; i >= 0; --i) {
                Hit h = hits.get(i);
                if (h.r.contains(x, y)) return h;
            }
            return null;
        }

        // ---------------------------------------------------------------
        // Touch / key dispatch
        // ---------------------------------------------------------------

        boolean handleTouch(MotionEvent e) {
            float x = e.getX();
            float y = e.getY();
            int action = e.getActionMasked();
            float slop = dp(10f);
            switch (action) {
                case MotionEvent.ACTION_DOWN:
                    downX = x;
                    downY = y;
                    longPressFired = false;
                    draggingScaleKind = null;
                    if (screen == SCREEN_SPLASH) return true;
                    Hit downHit = findHit(x, y);
                    if (downHit != null && ("quick_scale".equals(downHit.kind)
                            || "settings_scale".equals(downHit.kind))) {
                        draggingScaleKind = downHit.kind;
                        dragTrackRect.set(downHit.r);
                        updateScaleFromX(draggingScaleKind, x, false);
                        return true;
                    }
                    if (downHit != null && "shortcut".equals(downHit.kind)
                            && dialog == null && !quickMenuOpen
                            && !startMenuOpen && contextShortcut < 0) {
                        pendingLongPress = downHit;
                        removeCallbacks(longPressRunnable);
                        postDelayed(longPressRunnable, 550L);
                    }
                    return true;
                case MotionEvent.ACTION_MOVE:
                    if (draggingScaleKind != null) {
                        updateScaleFromX(draggingScaleKind, x, false);
                        return true;
                    }
                    if (pendingLongPress != null && (Math.abs(x - downX) > slop
                            || Math.abs(y - downY) > slop)) {
                        cancelPendingLongPress();
                    }
                    return true;
                case MotionEvent.ACTION_UP:
                    removeCallbacks(longPressRunnable);
                    if (draggingScaleKind != null) {
                        updateScaleFromX(draggingScaleKind, x, true);
                        draggingScaleKind = null;
                        return true;
                    }
                    pendingLongPress = null;
                    if (longPressFired) {
                        longPressFired = false;
                        return true;
                    }
                    Hit upHit = findHit(x, y);
                    handleTap(upHit, x, y);
                    return true;
                case MotionEvent.ACTION_CANCEL:
                    cancelPendingLongPress();
                    draggingScaleKind = null;
                    return true;
                default:
                    return true;
            }
        }

        void cancelPendingLongPress() {
            pendingLongPress = null;
            removeCallbacks(longPressRunnable);
        }

        void updateScaleFromX(String kind, float x, boolean persist) {
            if (dragTrackRect.width() <= 0f) return;
            float f = (x - dragTrackRect.left) / dragTrackRect.width();
            if (f < 0f) f = 0f;
            if (f > 1f) f = 1f;
            int pct = Math.round((100f + f * 250f) / 5f) * 5;
            pct = clampInt(pct, 100, 350);
            if (pct != displayScale) {
                displayScale = pct;
                invalidate();
            }
            if (persist) {
                SharedPreferences prefs = getContext().getSharedPreferences(
                        "pocket_shell", Context.MODE_PRIVATE);
                prefs.edit().putInt("display_scale", displayScale).apply();
                host.logShell("shell: display_scale=" + displayScale);
            }
        }

        void handleTap(Hit h, float x, float y) {
            if (screen == SCREEN_SPLASH) return;
            if (dialog != null) {
                if (h != null && "dialog_btn".equals(h.kind)) {
                    handleDialogAction(h.data);
                }
                return;
            }
            if (contextShortcut >= 0) {
                if (h != null && h.kind.startsWith("ctx_")) {
                    handleContextHit(h);
                } else {
                    contextShortcut = -1;
                    invalidate();
                }
                return;
            }
            if (quickMenuOpen) {
                if (h != null && (h.kind.startsWith("quick_")
                        || "menu_btn".equals(h.kind))) {
                    handleQuickHit(h);
                } else if (h != null && "start_btn".equals(h.kind)) {
                    quickMenuOpen = false;
                    startMenuOpen = true;
                    syncSearchEditState();
                    invalidate();
                } else {
                    quickMenuOpen = false;
                    invalidate();
                }
                return;
            }
            if (startMenuOpen) {
                if (h == null) {
                    setStartMenuOpen(false);
                    return;
                }
                if ("start_btn".equals(h.kind)) {
                    setStartMenuOpen(false);
                    return;
                }
                if (h.kind.startsWith("start_")) {
                    handleStartHit(h);
                    return;
                }
                if ("menu_btn".equals(h.kind)) {
                    startMenuOpen = false;
                    quickMenuOpen = true;
                    syncSearchEditState();
                    invalidate();
                    return;
                }
                if ("taskview_btn".equals(h.kind)) {
                    startMenuOpen = false;
                    syncSearchEditState();
                    goScreen(SCREEN_HOME);
                    return;
                }
                setStartMenuOpen(false);
                return;
            }
            if (h == null) return;
            if ("shortcut".equals(h.kind)) {
                Shortcut s = getDesktopShortcut(h.index);
                if (s != null) performShortcut(s);
            } else if ("start_btn".equals(h.kind)) {
                if (screen != SCREEN_DESKTOP) {
                    goScreen(SCREEN_DESKTOP);
                }
                setStartMenuOpen(true);
            } else if ("taskview_btn".equals(h.kind)) {
                goScreen(SCREEN_HOME);
            } else if ("menu_btn".equals(h.kind)) {
                quickMenuOpen = true;
                invalidate();
            } else if ("panel_back".equals(h.kind)) {
                goScreen(panelBackScreen);
            } else if (h.kind.startsWith("home_")) {
                handleHomeHit(h);
            } else if (h.kind.startsWith("setup_")) {
                handleSetupHit(h);
            } else if (h.kind.startsWith("program_")) {
                handleProgramHit(h);
            } else if (h.kind.startsWith("settings_")) {
                handleSettingsHit(h);
            } else if ("files_saf".equals(h.kind)) {
                host.startSafPicker();
            } else if ("trash_home".equals(h.kind)
                    || "trash_files".equals(h.kind)) {
                goScreen("trash_home".equals(h.kind) ? SCREEN_DESKTOP
                        : SCREEN_FILES);
            }
        }

        boolean handleBack() {
            if (screen == SCREEN_SPLASH) {
                if (bootAuto) finishBootNow();
                return true;
            }
            if (dialog != null) {
                dialog = null;
                syncSearchEditState();
                invalidate();
                return true;
            }
            if (contextShortcut >= 0) {
                contextShortcut = -1;
                invalidate();
                return true;
            }
            if (quickMenuOpen) {
                quickMenuOpen = false;
                invalidate();
                return true;
            }
            if (startMenuOpen) {
                setStartMenuOpen(false);
                return true;
            }
            if (screen != SCREEN_DESKTOP) {
                goScreen(panelBackScreen);
                return true;
            }
            return false;
        }

        void handleMenuKey() {
            if (screen == SCREEN_SPLASH) return;
            if (dialog != null) return;
            if (screen != SCREEN_DESKTOP) goScreen(SCREEN_DESKTOP);
            startMenuOpen = false;
            quickMenuOpen = !quickMenuOpen;
            contextShortcut = -1;
            syncSearchEditState();
            invalidate();
        }

        void setStartMenuOpen(boolean open) {
            startMenuOpen = open;
            if (open) {
                quickMenuOpen = false;
                contextShortcut = -1;
                dialog = null;
            }
            syncSearchEditState();
            invalidate();
        }

        void goScreen(int next) {
            if (next != screen) {
                if (screen == SCREEN_DESKTOP || screen == SCREEN_HOME) {
                    panelBackScreen = screen;
                }
            }
            if (next == SCREEN_DESKTOP) {
                panelBackScreen = SCREEN_DESKTOP;
            }
            screen = next;
            startMenuOpen = false;
            quickMenuOpen = false;
            contextShortcut = -1;
            dialog = null;
            if (next == SCREEN_PROGRAMS) loadPrograms();
            syncSearchEditState();
            refreshLive(true);
            host.logShell("shell: screen=" + screenName(next));
            invalidate();
        }

        // ---------------------------------------------------------------
        // Drawing root
        // ---------------------------------------------------------------

        @Override
        protected void onDraw(Canvas c) {
            super.onDraw(c);
            if (W <= 0 || H <= 0) return;
            hits.clear();
            refreshLive(false);

            if (screen == SCREEN_SPLASH) {
                if (bootAuto) {
                    drawWallpaper(c);
                    drawDesktopContent(c, false);
                    drawTaskbar(c, false);
                    if (bootFade < 1f) drawSplash(c, 1f - bootFade);
                } else {
                    drawSplash(c, 1f);
                }
                return;
            }

            drawWallpaper(c);
            if (screen == SCREEN_DESKTOP) {
                drawDesktopContent(c, true);
                drawTaskbar(c, true);
                if (showHud) drawHud(c);
                if (startMenuOpen) drawStartMenu(c);
                if (quickMenuOpen) drawQuickMenu(c);
                if (contextShortcut >= 0) drawContextMenu(c);
            } else {
                drawPanel(c);
                drawTaskbar(c, true);
                if (showHud) drawHud(c);
                if (quickMenuOpen) drawQuickMenu(c);
            }
            if (dialog != null) drawDialog(c);
        }

        void drawWallpaper(Canvas c) {
            if (wallpaperPaint.getShader() == null) buildWallpaper();
            c.drawRect(0, 0, W, H, wallpaperPaint);
            for (int i = 0; i < glowPaints.length; ++i) {
                if (glowPaints[i] != null) {
                    c.drawCircle(glowX[i], glowY[i], glowR[i], glowPaints[i]);
                }
            }
        }

        // ---------------------------------------------------------------
        // Splash
        // ---------------------------------------------------------------

        void drawSplash(Canvas c, float alpha) {
            int a = clampInt(Math.round(alpha * 255f), 0, 255);
            if (a <= 0) return;
            int save = c.saveLayerAlpha(0, 0, W, H, a);
            resetShape();
            sp.setShader(new RadialGradient(W * 0.5f, H * 0.44f,
                    Math.max(W, H) * 0.78f,
                    new int[]{0xFF17305E, 0xFF0B1B3B, 0xFF040A18},
                    new float[]{0f, 0.55f, 1f}, Shader.TileMode.CLAMP));
            c.drawRect(0, 0, W, H, sp);
            resetShape();
            // Deterministic faint stars for an original night-sky texture.
            for (int i = 0; i < 30; ++i) {
                float fx = ((i * 73 + 11) % 97) / 97f;
                float fy = ((i * 37 + 19) % 89) / 89f;
                float dx = fx * W - W * 0.5f;
                float dy = fy * H - H * 0.44f;
                if (dx * dx + dy * dy < H * H * 0.06f) continue;
                resetShape();
                sp.setColor(0xFFB9D4FF);
                sp.setAlpha(28 + (i * 17) % 70);
                c.drawCircle(fx * W, fy * H, dp(0.7f + (i % 3) * 0.45f), sp);
            }
            // Soft vignette edges.
            resetShape();
            sp.setShader(new RadialGradient(W * 0.5f, H * 0.48f,
                    Math.max(W, H) * 0.70f,
                    new int[]{0x00000000, 0x55020712},
                    new float[]{0.55f, 1f}, Shader.TileMode.CLAMP));
            c.drawRect(0, 0, W, H, sp);

            float cx = W * 0.5f;
            float cy = H * 0.40f;
            float r = Math.min(H * 0.155f, dp(74f));
            drawEmblem(c, cx, cy, r, 1f);

            float titleY = cy + r * 1.42f + spx(24f);
            text(c, "PocketNT Lab", cx, titleY, 28f, 0xFFF6F8FF, bold,
                    Paint.Align.CENTER);
            text(c, "Pocket desktop", cx, titleY + spx(24f), 13f, 0xFFB8C4E2,
                    medium, Paint.Align.CENTER);
            float barY = titleY + spx(44f);
            float barW = dp(116f);
            fillRound(c, cx - barW / 2f, barY, cx + barW / 2f, barY + dp(3f),
                    dp(1.5f), 0x33FFFFFF);
            resetShape();
            sp.setShader(new LinearGradient(cx - barW / 2f, barY,
                    cx + barW / 2f, barY, new int[]{C_ACCENT, C_PINK, C_ORANGE},
                    null, Shader.TileMode.CLAMP));
            c.drawRoundRect(new RectF(cx - barW / 2f, barY,
                    cx - barW / 6f, barY + dp(3f)), dp(1.5f), dp(1.5f), sp);
            text(c, "v0.1.1-alpha  •  original Android shell  •  M3 Blocked",
                    cx, H - insetB - dp(18f), 9.5f, 0xFF8C9ABD, regular,
                    Paint.Align.CENTER);
            c.restoreToCount(save);
        }

        void drawEmblem(Canvas c, float cx, float cy, float r, float alpha) {
            int a = clampInt(Math.round(alpha * 255f), 0, 255);
            int save = c.saveLayerAlpha(cx - r * 2.2f, cy - r * 2.2f,
                    cx + r * 2.2f, cy + r * 2.2f, a);
            resetShape();
            sp.setShader(new RadialGradient(cx, cy, r * 2.1f,
                    new int[]{0x668C7BFF, 0x22FF6FA8, 0x00FF6FA8},
                    new float[]{0f, 0.55f, 1f}, Shader.TileMode.CLAMP));
            c.drawCircle(cx, cy, r * 2.1f, sp);
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(r * 0.085f);
            sp.setStrokeCap(Paint.Cap.ROUND);
            sp.setShader(new SweepGradient(cx, cy,
                    new int[]{0xFF8C7BFF, 0xFFFF6FA8, 0xFFFFA45C, 0xFF58D7EB,
                            0xFF8C7BFF},
                    new float[]{0f, 0.25f, 0.5f, 0.75f, 1f}));
            c.drawCircle(cx, cy, r * 0.86f, sp);
            resetShape();
            sp.setColor(0xF2141830);
            c.drawCircle(cx, cy, r * 0.70f, sp);
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(r * 0.036f);
            sp.setColor(0xCCFFFFFF);
            c.save();
            c.rotate(-24f, cx, cy);
            c.drawOval(new RectF(cx - r * 0.56f, cy - r * 0.24f,
                    cx + r * 0.56f, cy + r * 0.24f), sp);
            c.restore();
            resetShape();
            sp.setShader(new LinearGradient(cx - r * 0.3f, cy - r * 0.3f,
                    cx + r * 0.3f, cy + r * 0.3f,
                    new int[]{0xFFFFE0A8, 0xFFFF7A8F}, null,
                    Shader.TileMode.CLAMP));
            c.drawCircle(cx, cy, r * 0.24f, sp);
            resetShape();
            sp.setColor(0xFF8FE8FF);
            c.drawCircle(cx + r * 0.50f, cy - r * 0.30f, r * 0.075f, sp);
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(r * 0.045f);
            sp.setStrokeCap(Paint.Cap.ROUND);
            sp.setColor(0xCC58D7EB);
            c.drawArc(new RectF(cx - r * 0.45f, cy - r * 0.45f,
                    cx + r * 0.45f, cy + r * 0.45f), 210f, 110f, false, sp);
            c.restoreToCount(save);
        }

        // ---------------------------------------------------------------
        // Icons
        // ---------------------------------------------------------------

        void drawAppIcon(Canvas c, float cx, float cy, float size, String icon,
                         int c1, int c2, boolean shortcutBadge,
                         String programId) {
            float half = size * 0.5f;
            gradientRound(c, cx - half, cy - half, cx + half, cy + half,
                    size * 0.25f, c1, c2);
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(Math.max(1f, size * 0.018f));
            sp.setColor(0x33FFFFFF);
            c.drawRoundRect(new RectF(cx - half + dp(0.5f), cy - half + dp(0.5f),
                    cx + half - dp(0.5f), cy + half - dp(0.5f)),
                    size * 0.24f, size * 0.24f, sp);

            c.save();
            c.translate(cx, cy);
            float s = size;
            resetShape();
            sp.setColor(0xFFFFFFFF);
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(Math.max(1.4f, s * 0.06f));
            sp.setStrokeCap(Paint.Cap.ROUND);
            sp.setStrokeJoin(Paint.Join.ROUND);
            if (programId != null && !programId.isEmpty()) {
                drawProgramGlyph(c, programId, s);
            } else if ("files".equals(icon)) {
                Path pth = new Path();
                pth.moveTo(-s * 0.23f, -s * 0.07f);
                pth.lineTo(-s * 0.23f, -s * 0.17f);
                pth.quadTo(-s * 0.23f, -s * 0.22f, -s * 0.17f, -s * 0.22f);
                pth.lineTo(-s * 0.04f, -s * 0.22f);
                pth.lineTo(s * 0.02f, -s * 0.14f);
                pth.lineTo(s * 0.18f, -s * 0.14f);
                pth.quadTo(s * 0.23f, -s * 0.14f, s * 0.23f, -s * 0.08f);
                pth.lineTo(s * 0.23f, s * 0.17f);
                pth.quadTo(s * 0.23f, s * 0.22f, s * 0.17f, s * 0.22f);
                pth.lineTo(-s * 0.17f, s * 0.22f);
                pth.quadTo(-s * 0.23f, s * 0.22f, -s * 0.23f, s * 0.16f);
                pth.close();
                resetShape();
                sp.setColor(0xFFFFFFFF);
                c.drawPath(pth, sp);
                resetShape();
                sp.setStyle(Paint.Style.STROKE);
                sp.setColor(0x66000000);
                sp.setStrokeWidth(Math.max(1f, s * 0.025f));
                c.drawLine(-s * 0.16f, -s * 0.02f, s * 0.16f, -s * 0.02f, sp);
            } else if ("terminal".equals(icon)) {
                c.drawLine(-s * 0.22f, -s * 0.20f, s * 0.22f, -s * 0.20f, sp);
                c.drawLine(s * 0.22f, -s * 0.20f, s * 0.22f, s * 0.20f, sp);
                c.drawLine(s * 0.22f, s * 0.20f, -s * 0.22f, s * 0.20f, sp);
                c.drawLine(-s * 0.22f, s * 0.20f, -s * 0.22f, -s * 0.20f, sp);
                c.drawLine(-s * 0.12f, -s * 0.06f, -s * 0.02f, s * 0.02f, sp);
                c.drawLine(-s * 0.02f, s * 0.02f, -s * 0.12f, s * 0.10f, sp);
                c.drawLine(s * 0.04f, s * 0.10f, s * 0.14f, s * 0.10f, sp);
            } else if ("setup".equals(icon)) {
                Path pth = new Path();
                pth.moveTo(0f, -s * 0.24f);
                pth.lineTo(s * 0.20f, -s * 0.15f);
                pth.lineTo(s * 0.18f, s * 0.06f);
                pth.quadTo(s * 0.14f, s * 0.19f, 0f, s * 0.25f);
                pth.quadTo(-s * 0.14f, s * 0.19f, -s * 0.18f, s * 0.06f);
                pth.lineTo(-s * 0.20f, -s * 0.15f);
                pth.close();
                c.drawPath(pth, sp);
                c.drawLine(-s * 0.08f, 0f, -s * 0.01f, s * 0.07f, sp);
                c.drawLine(-s * 0.01f, s * 0.07f, s * 0.11f, -s * 0.07f,
                        sp);
            } else if ("programs".equals(icon)) {
                c.drawRoundRect(new RectF(-s * 0.19f, -s * 0.10f,
                        s * 0.19f, s * 0.22f), s * 0.06f, s * 0.06f, sp);
                c.drawArc(new RectF(-s * 0.11f, -s * 0.24f, s * 0.11f,
                        s * 0.02f), 180f, 180f, false, sp);
                c.drawLine(-s * 0.09f, s * 0.06f, s * 0.09f, s * 0.06f, sp);
            } else if ("settings".equals(icon)) {
                c.drawCircle(0f, 0f, s * 0.12f, sp);
                for (int i = 0; i < 8; ++i) {
                    double ang = Math.PI * i / 4.0;
                    float x1 = (float) (Math.cos(ang) * s * 0.18f);
                    float y1 = (float) (Math.sin(ang) * s * 0.18f);
                    float x2 = (float) (Math.cos(ang) * s * 0.27f);
                    float y2 = (float) (Math.sin(ang) * s * 0.27f);
                    c.drawLine(x1, y1, x2, y2, sp);
                }
            } else if ("trash".equals(icon)) {
                c.drawLine(-s * 0.20f, -s * 0.16f, s * 0.20f, -s * 0.16f, sp);
                c.drawLine(-s * 0.07f, -s * 0.16f, -s * 0.05f, -s * 0.23f, sp);
                c.drawLine(s * 0.07f, -s * 0.16f, s * 0.05f, -s * 0.23f, sp);
                c.drawLine(s * 0.05f, -s * 0.23f, -s * 0.05f, -s * 0.23f, sp);
                Path pth = new Path();
                pth.moveTo(-s * 0.15f, -s * 0.16f);
                pth.lineTo(-s * 0.12f, s * 0.22f);
                pth.lineTo(s * 0.12f, s * 0.22f);
                pth.lineTo(s * 0.15f, -s * 0.16f);
                c.drawPath(pth, sp);
                c.drawLine(-s * 0.04f, -s * 0.06f, -s * 0.04f, s * 0.12f, sp);
                c.drawLine(s * 0.04f, -s * 0.06f, s * 0.04f, s * 0.12f, sp);
            } else if ("editor".equals(icon)) {
                Path pth = new Path();
                pth.moveTo(-s * 0.18f, -s * 0.24f);
                pth.lineTo(s * 0.07f, -s * 0.24f);
                pth.lineTo(s * 0.19f, -s * 0.12f);
                pth.lineTo(s * 0.19f, s * 0.24f);
                pth.lineTo(-s * 0.18f, s * 0.24f);
                pth.close();
                c.drawPath(pth, sp);
                c.drawLine(-s * 0.09f, -s * 0.03f, s * 0.10f, -s * 0.03f, sp);
                c.drawLine(-s * 0.09f, s * 0.07f, s * 0.10f, s * 0.07f, sp);
                c.drawLine(-s * 0.09f, s * 0.16f, s * 0.04f, s * 0.16f, sp);
            } else if ("monitor".equals(icon)) {
                c.drawRoundRect(new RectF(-s * 0.24f, -s * 0.20f,
                        s * 0.24f, s * 0.10f), s * 0.05f, s * 0.05f, sp);
                c.drawLine(-s * 0.09f, s * 0.20f, s * 0.09f, s * 0.20f, sp);
                c.drawLine(0f, s * 0.10f, 0f, s * 0.20f, sp);
                c.drawLine(-s * 0.16f, -s * 0.01f, -s * 0.07f, -s * 0.01f,
                        sp);
                c.drawLine(-s * 0.07f, -s * 0.01f, -s * 0.02f, -s * 0.10f,
                        sp);
                c.drawLine(-s * 0.02f, -s * 0.10f, s * 0.04f, s * 0.05f, sp);
                c.drawLine(s * 0.04f, s * 0.05f, s * 0.09f, -s * 0.01f, sp);
                c.drawLine(s * 0.09f, -s * 0.01f, s * 0.16f, -s * 0.01f, sp);
            } else if ("registry".equals(icon)) {
                for (int i = -1; i <= 1; ++i) {
                    float yy = i * s * 0.14f;
                    c.drawLine(-s * 0.20f, yy, s * 0.20f, yy, sp);
                    resetShape();
                    sp.setColor(0xFFFFFFFF);
                    float kx = i == 0 ? -s * 0.06f : (i < 0 ? s * 0.09f
                            : -s * 0.12f);
                    c.drawCircle(kx, yy, s * 0.045f, sp);
                    resetShape();
                    sp.setColor(0xFFFFFFFF);
                    sp.setStyle(Paint.Style.STROKE);
                    sp.setStrokeWidth(Math.max(1.4f, s * 0.06f));
                    sp.setStrokeCap(Paint.Cap.ROUND);
                }
            } else if ("home".equals(icon)) {
                Path pth = new Path();
                pth.moveTo(-s * 0.22f, -s * 0.02f);
                pth.lineTo(0f, -s * 0.22f);
                pth.lineTo(s * 0.22f, -s * 0.02f);
                pth.moveTo(-s * 0.15f, -s * 0.04f);
                pth.lineTo(-s * 0.15f, s * 0.20f);
                pth.lineTo(s * 0.15f, s * 0.20f);
                pth.lineTo(s * 0.15f, -s * 0.04f);
                c.drawPath(pth, sp);
            } else {
                c.drawCircle(0f, 0f, s * 0.18f, sp);
            }
            c.restore();

            if (shortcutBadge) {
                float bx = cx - size * 0.40f;
                float by = cy + size * 0.39f;
                float bs = Math.max(dp(13f), size * 0.30f);
                fillRound(c, bx - bs / 2f, by - bs / 2f, bx + bs / 2f,
                        by + bs / 2f, bs * 0.28f, 0xEE141826);
                strokeRound(c, bx - bs / 2f, by - bs / 2f, bx + bs / 2f,
                        by + bs / 2f, bs * 0.28f, Math.max(1f, dp(0.8f)),
                        0x66FFFFFF);
                resetShape();
                sp.setStyle(Paint.Style.STROKE);
                sp.setColor(0xFFFFFFFF);
                sp.setStrokeWidth(Math.max(1f, bs * 0.11f));
                sp.setStrokeCap(Paint.Cap.ROUND);
                sp.setStrokeJoin(Paint.Join.ROUND);
                Path arrow = new Path();
                arrow.moveTo(bx - bs * 0.18f, by + bs * 0.05f);
                arrow.quadTo(bx - bs * 0.02f, by - bs * 0.16f,
                        bx + bs * 0.18f, by - bs * 0.12f);
                arrow.lineTo(bx + bs * 0.08f, by - bs * 0.24f);
                arrow.moveTo(bx + bs * 0.18f, by - bs * 0.12f);
                arrow.lineTo(bx + bs * 0.22f, by + bs * 0.02f);
                c.drawPath(arrow, sp);
            }
        }

        void drawProgramGlyph(Canvas c, String id, float s) {
            if ("7zip".equals(id)) {
                c.drawRoundRect(new RectF(-s * 0.20f, -s * 0.18f,
                        s * 0.20f, s * 0.20f), s * 0.04f, s * 0.04f, sp);
                c.drawLine(0f, -s * 0.12f, 0f, s * 0.13f, sp);
                c.drawLine(-s * 0.06f, -s * 0.06f, s * 0.06f, -s * 0.06f, sp);
                c.drawLine(-s * 0.06f, s * 0.03f, s * 0.06f, s * 0.03f, sp);
            } else if ("putty".equals(id)) {
                c.drawRoundRect(new RectF(-s * 0.22f, -s * 0.18f,
                        s * 0.22f, s * 0.18f), s * 0.05f, s * 0.05f, sp);
                c.drawLine(-s * 0.12f, -s * 0.05f, -s * 0.03f, s * 0.02f, sp);
                c.drawLine(-s * 0.03f, s * 0.02f, -s * 0.12f, s * 0.09f, sp);
                c.drawLine(s * 0.03f, s * 0.09f, s * 0.12f, s * 0.09f, sp);
            } else if ("firefox".equals(id)) {
                c.drawCircle(0f, 0f, s * 0.18f, sp);
                c.drawArc(new RectF(-s * 0.25f, -s * 0.08f, s * 0.25f,
                        s * 0.26f), 180f, 180f, false, sp);
                c.drawLine(-s * 0.17f, s * 0.03f, -s * 0.06f, s * 0.03f, sp);
            } else if ("libreoffice".equals(id)) {
                c.drawRoundRect(new RectF(-s * 0.16f, -s * 0.21f,
                        s * 0.16f, s * 0.21f), s * 0.04f, s * 0.04f, sp);
                c.drawLine(-s * 0.08f, -s * 0.08f, s * 0.08f, -s * 0.08f, sp);
                c.drawLine(-s * 0.08f, 0f, s * 0.08f, 0f, sp);
                c.drawLine(-s * 0.08f, s * 0.08f, s * 0.03f, s * 0.08f, sp);
            } else if ("python".equals(id)) {
                c.drawLine(-s * 0.16f, -s * 0.08f, -s * 0.04f, s * 0.02f, sp);
                c.drawLine(-s * 0.04f, s * 0.02f, -s * 0.16f, s * 0.12f, sp);
                c.drawLine(s * 0.02f, s * 0.12f, s * 0.16f, s * 0.12f, sp);
                c.drawLine(s * 0.16f, s * 0.12f, s * 0.16f, -s * 0.10f, sp);
            } else {
                c.drawRoundRect(new RectF(-s * 0.18f, -s * 0.18f,
                        s * 0.18f, s * 0.18f), s * 0.05f, s * 0.05f, sp);
            }
        }

        void drawTinyIcon(Canvas c, float cx, float cy, float size, String icon,
                          int c1, int c2) {
            drawAppIcon(c, cx, cy, size, icon, c1, c2, false, null);
        }

        // ---------------------------------------------------------------
        // Desktop
        // ---------------------------------------------------------------

        void buildDesktopShortcuts() {
            desktopShortcuts.clear();
            desktopShortcuts.add(new Shortcut("files", "Files", "files",
                    "files", 0xFF3D7DFF, 0xFF4FD6F0, null));
            desktopShortcuts.add(new Shortcut("terminal", "Terminal / Shell",
                    "terminal", "terminal", 0xFF1E8E6E, 0xFF57D68D, null));
            desktopShortcuts.add(new Shortcut("setup", "Setup & Checks", "setup",
                    "setup", 0xFF6C5CE7, 0xFFB388FF, null));
            desktopShortcuts.add(new Shortcut("programs", "Get Programs",
                    "programs", "programs", 0xFFE8613C, 0xFFFFB05C, null));
            desktopShortcuts.add(new Shortcut("settings", "Settings", "settings",
                    "settings", 0xFF3E6DD6, 0xFF7A8CFF, null));
            desktopShortcuts.add(new Shortcut("trash", "Trash", "trash", "trash",
                    0xFFC24568, 0xFFFF7D94, null));
            loadPrograms();
            Set<String> pinned = pinnedProgramIds();
            if (!pinned.isEmpty()) {
                for (int i = 0; i < programs.size(); ++i) {
                    ProgramEntry p = programs.get(i);
                    if (!pinned.contains(p.id)) continue;
                    int ci = i % programC1.length;
                    desktopShortcuts.add(new Shortcut("prog_" + p.id, p.name,
                            "program", "program:" + p.id, programC1[ci],
                            programC2[ci], p.id));
                }
            }
        }

        Shortcut getDesktopShortcut(int index) {
            if (index < 0 || index >= desktopShortcuts.size()) return null;
            return desktopShortcuts.get(index);
        }

        void drawDesktopContent(Canvas c, boolean interactive) {
            buildDesktopShortcuts();
            if (desktopShortcuts.isEmpty() || H <= 0) return;
            float scalePercent = clampInt(displayScale, 100, 350) / 100f;
            float iconScale = 0.85f + 0.30f * scalePercent;
            float labelScale = 0.88f + 0.17f * scalePercent;
            float icon = Math.min(dp(48f) * iconScale, dp(94f));
            float labelSp = 12.5f * labelScale;
            float labelH = spx(labelSp) * 1.35f;
            float cellW = Math.max(dp(108f), icon + dp(42f));
            float cellH = icon + dp(9f) + labelH + dp(16f);
            float margin = dp(22f);
            float availH = taskbarTop() - insetT - dp(20f);
            int count = desktopShortcuts.size();
            int maxRows = Math.max(1, (int) (availH / cellH));
            int cols = 2;
            while (cols < 6 && (count + cols - 1) / cols > maxRows) cols++;
            if (cellW * cols > W - insetL - insetR - dp(32f)) {
                cellW = Math.max(dp(84f), (W - insetL - insetR - dp(32f))
                        / cols);
                icon = Math.min(icon, cellW - dp(18f));
            }
            int rows = (count + cols - 1) / cols;
            if (rows < 1) rows = 1;
            float x0 = insetL + margin;
            float y0 = insetT + dp(18f);
            for (int i = 0; i < count; ++i) {
                Shortcut s = desktopShortcuts.get(i);
                int col = i / rows;
                int row = i % rows;
                if (col >= cols) {
                    col = i % cols;
                    row = i / cols;
                }
                float cellL = x0 + col * cellW;
                float cellT = y0 + row * cellH;
                float cx = cellL + cellW * 0.5f;
                float cy = cellT + dp(4f) + icon * 0.5f;
                drawAppIcon(c, cx, cy, icon, s.icon, s.c1, s.c2, true,
                        s.programId);
                String label = ellipsize(s.label, cellW - dp(10f), labelSp,
                        medium);
                float tw = measure(label, labelSp, medium);
                float pillW = tw + dp(14f);
                float pillH = spx(labelSp) + dp(8f);
                float pillT = cellT + dp(4f) + icon + dp(7f);
                fillRound(c, cx - pillW / 2f, pillT, cx + pillW / 2f,
                        pillT + pillH, dp(7f), 0x99101320);
                text(c, label, cx, pillT + pillH * 0.5f + spx(labelSp) * 0.35f,
                        labelSp, C_TEXT, medium, Paint.Align.CENTER);
                if (interactive) {
                    addHit(cellL + dp(4f), cellT, cellL + cellW - dp(4f),
                            cellT + cellH - dp(4f), "shortcut", i, null);
                }
            }
        }

        void drawTaskbar(Canvas c, boolean interactive) {
            float top = taskbarTop();
            float h = dp(48f);
            float cy = top + h * 0.5f;
            fillRect(c, 0, top, W, H, 0xE60C101B);
            fillRect(c, 0, top, W, top + dp(1f), 0x26FFFFFF);

            float sz = dp(38f);
            float startL = insetL + dp(10f);
            float startT = cy - sz * 0.5f;
            drawStartGlyph(c, startL + sz * 0.5f, cy, sz * 0.62f);
            if (interactive) {
                addHit(startL - dp(2f), top + dp(3f), startL + sz + dp(2f),
                        top + h - dp(3f), "start_btn", 0, null);
            }
            float tvL = startL + sz + dp(6f);
            drawTaskViewGlyph(c, tvL + sz * 0.5f, cy, sz * 0.44f, C_DIM);
            if (interactive) {
                addHit(tvL - dp(2f), top + dp(3f), tvL + sz + dp(2f),
                        top + h - dp(3f), "taskview_btn", 0, null);
            }
            float menuL = tvL + sz + dp(6f);
            for (int i = -1; i <= 1; ++i) {
                line(c, menuL + sz * 0.28f, cy + i * sz * 0.20f,
                        menuL + sz * 0.72f, cy + i * sz * 0.20f, dp(2.2f),
                        C_TEXT);
            }
            if (interactive) {
                addHit(menuL - dp(2f), top + dp(3f), menuL + sz + dp(2f),
                        top + h - dp(3f), "menu_btn", 0, null);
            }

            // Tray right: clock/date, network, runtime M3 chip, battery.
            float right = W - insetR - dp(12f);
            float timeSp = 13.5f;
            float dateSp = 9.5f;
            float timeW = measure(timeText, timeSp, bold);
            float dateW = measure(dateText, dateSp, regular);
            float clockW = Math.max(timeW, dateW);
            text(c, timeText, right, cy - dp(1.5f), timeSp, C_TEXT, bold,
                    Paint.Align.RIGHT);
            text(c, dateText, right, cy + dp(12f), dateSp, C_DIM, regular,
                    Paint.Align.RIGHT);
            float x = right - clockW - dp(12f);

            // M3 runtime chip.
            float chipW = dp(38f);
            float chipH = dp(19f);
            fillRound(c, x - chipW, cy - chipH * 0.5f, x, cy + chipH * 0.5f,
                    dp(6f), 0xCC141A2B);
            strokeRound(c, x - chipW, cy - chipH * 0.5f, x, cy + chipH * 0.5f,
                    dp(6f), Math.max(1f, dp(0.8f)), 0x33FFFFFF);
            boolean m3Ready = "1".equals(info("m3_runtime", "0"))
                    && "1".equals(info("m3_bundle", "0"));
            resetShape();
            sp.setColor(m3Ready ? C_GREEN : C_AMBER);
            c.drawCircle(x - chipW + dp(8f), cy, dp(2.6f), sp);
            text(c, "M3", x - chipW + dp(14f), cy + spx(3.2f), 8.5f,
                    m3Ready ? C_TEXT : C_AMBER, bold, Paint.Align.LEFT);
            x -= chipW + dp(8f);

            // Network glyph.
            float ns = dp(18f);
            drawNetworkGlyph(c, x - ns * 0.5f, cy, ns * 0.44f,
                    networkConnected ? C_CYAN : 0xFF6B7490, networkConnected);
            x -= ns + dp(7f);

            // Battery glyph + percent.
            float bs = dp(21f);
            drawBatteryGlyph(c, x - bs, cy, bs, batteryPct);
            if (batteryPct >= 0) {
                text(c, batteryPct + "%", x - bs - dp(4f), cy + spx(3.2f),
                        8.5f, C_DIM, regular, Paint.Align.RIGHT);
                x -= bs + measure(batteryPct + "%", 8.5f, regular) + dp(10f);
            } else {
                x -= bs + dp(6f);
            }
            if (showHud) {
                // tiny accent dot when HUD is on
                resetShape();
                sp.setColor(C_ACCENT);
                c.drawCircle(x, cy, dp(2.5f), sp);
            }
        }

        void drawStartGlyph(Canvas c, float cx, float cy, float size) {
            fillRound(c, cx - size * 0.5f - dp(6f), cy - size * 0.5f - dp(6f),
                    cx + size * 0.5f + dp(6f), cy + size * 0.5f + dp(6f),
                    dp(9f), 0x1AFFFFFF);
            float gap = size * 0.11f;
            float tile = (size - gap) * 0.5f;
            float left = cx - size * 0.5f;
            float top = cy - size * 0.5f;
            gradientRound(c, left, top, left + tile, top + tile, tile * 0.30f,
                    0xFF9B8CFF, 0xFF6C5CE7);
            gradientRound(c, left + tile + gap, top, left + size, top + tile,
                    tile * 0.30f, 0xFFFF8DBB, 0xFFFF5F9E);
            gradientRound(c, left, top + tile + gap, left + tile, top + size,
                    tile * 0.30f, 0xFFFFC27A, 0xFFFF9550);
            gradientRound(c, left + tile + gap, top + tile + gap, left + size,
                    top + size, tile * 0.30f, 0xFF7BE8F5, 0xFF3CBED6);
        }

        void drawTaskViewGlyph(Canvas c, float cx, float cy, float s, int color) {
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(Math.max(1.5f, dp(1.7f)));
            sp.setColor(color);
            c.drawRoundRect(new RectF(cx - s, cy - s * 0.80f, cx + s * 0.55f,
                    cy + s * 0.72f), dp(3f), dp(3f), sp);
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(Math.max(1.5f, dp(1.7f)));
            sp.setColor(color);
            c.drawLine(cx - s * 0.55f, cy + s * 0.94f, cx + s, cy + s * 0.94f,
                    sp);
            c.drawLine(cx + s, cy + s * 0.94f, cx + s, cy - s * 0.55f, sp);
        }

        void drawNetworkGlyph(Canvas c, float cx, float cy, float r,
                              int color, boolean online) {
            resetShape();
            sp.setColor(color);
            c.drawCircle(cx, cy, r * 0.18f, sp);
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(Math.max(1.3f, dp(1.5f)));
            sp.setStrokeCap(Paint.Cap.ROUND);
            sp.setColor(color);
            c.drawArc(new RectF(cx - r * 0.55f, cy - r * 0.30f,
                    cx + r * 0.55f, cy + r * 0.80f), 205f, 130f, false, sp);
            if (online) {
                c.drawArc(new RectF(cx - r * 0.95f, cy - r * 0.62f,
                        cx + r * 0.95f, cy + r * 1.12f), 210f, 120f, false, sp);
            }
        }

        void drawBatteryGlyph(Canvas c, float left, float cy, float width,
                              int pct) {
            float h = dp(10f);
            float bodyW = width - dp(4f);
            strokeRound(c, left, cy - h * 0.5f, left + bodyW, cy + h * 0.5f,
                    dp(2.5f), Math.max(1f, dp(1.2f)),
                    pct >= 0 && pct <= 20 ? C_AMBER : C_DIM);
            resetShape();
            sp.setColor(pct >= 0 && pct <= 20 ? C_AMBER : C_DIM);
            c.drawRoundRect(new RectF(left + bodyW + dp(1f), cy - h * 0.22f,
                    left + bodyW + dp(3f), cy + h * 0.22f), dp(1f), dp(1f),
                    sp);
            if (pct > 0) {
                float fillW = (bodyW - dp(4f)) * clampInt(pct, 0, 100) / 100f;
                fillRound(c, left + dp(2f), cy - h * 0.5f + dp(2f),
                        left + dp(2f) + Math.max(dp(1.5f), fillW),
                        cy + h * 0.5f - dp(2f), dp(1.5f),
                        pct <= 20 ? C_AMBER : C_GREEN);
            }
        }

        // ---------------------------------------------------------------
        // Start menu
        // ---------------------------------------------------------------

        boolean matches(String label, String sub, String query) {
            if (query == null || query.isEmpty()) return true;
            String q = query.toLowerCase(Locale.US).trim();
            if (q.isEmpty()) return true;
            return label != null && label.toLowerCase(Locale.US).contains(q);
        }

        void drawStartMenu(Canvas c) {
            computeStartGeometry();
            RectF card = startCardRect;
            float rad = dp(18f);
            // Soft offset shadow + frosted dark card.
            fillRound(c, card.left + dp(2f), card.top + dp(5f),
                    card.right + dp(2f), card.bottom + dp(5f), rad,
                    0x55000000);
            resetShape();
            sp.setShader(new LinearGradient(card.left, card.top, card.right,
                    card.bottom, new int[]{0xFC202438, 0xFC141828},
                    null, Shader.TileMode.CLAMP));
            c.drawRoundRect(card, rad, rad, sp);
            strokeRound(c, card, rad, Math.max(1f, dp(1f)), 0x38FFFFFF);
            fillRect(c, card.left + dp(16f), card.top + dp(1f),
                    card.right - dp(16f), card.top + dp(2f), 0x2AFFFFFF);
            addHit(card, "start_card", 0, null);

            float pad = dp(14f);
            float left = card.left + pad;
            float right = card.right - pad;
            float top = card.top + dp(12f);

            // Search pill background; real EditText is positioned above it.
            RectF sr = startSearchRect;
            fillRound(c, sr, dp(18f), 0x26FFFFFF);
            strokeRound(c, sr, dp(18f), Math.max(1f, dp(1f)), 0x3DFFFFFF);
            float iconCx = sr.left + dp(18f);
            float iconCy = sr.centerY();
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(Math.max(1.5f, dp(1.7f)));
            sp.setColor(0xFFB7C1DD);
            c.drawCircle(iconCx - dp(1f), iconCy - dp(1f), dp(5.2f), sp);
            c.drawLine(iconCx + dp(3f), iconCy + dp(3f), iconCx + dp(7f),
                    iconCy + dp(7f), sp);
            addHit(sr, "start_search", 0, null);

            float y = sr.bottom + dp(7f);
            float footerH = dp(36f);
            float footerTop = card.bottom - footerH - dp(8f);
            startFooterRect.set(left, footerTop, right, card.bottom - dp(8f));
            float recentBlockH = dp(58f);
            float recentTop = footerTop - recentBlockH;
            float gridTop = y + dp(18f);
            float gridBottom = recentTop - dp(4f);

            // Filter live.
            visiblePinned.clear();
            visibleRecent.clear();
            for (AppEntry e : pinnedEntries) {
                if (matches(e.label, e.sub, searchQuery)) visiblePinned.add(e);
            }
            for (AppEntry e : recentEntries) {
                if (matches(e.label, e.sub, searchQuery)) visibleRecent.add(e);
            }

            text(c, "Pinned", left + dp(2f), y + dp(11f), 11.5f, C_DIM, medium,
                    Paint.Align.LEFT);
            if (!searchQuery.trim().isEmpty()) {
                text(c, visiblePinned.size() + " match"
                                + (visiblePinned.size() == 1 ? "" : "es"),
                        right - dp(2f), y + dp(11f), 9.5f, C_DIM2, regular,
                        Paint.Align.RIGHT);
            }

            if (visiblePinned.isEmpty()) {
                text(c, "No pinned matches for \"" + searchQuery + "\"", left
                                + (right - left) * 0.5f,
                        (gridTop + gridBottom) * 0.5f, 11.5f, C_DIM, regular,
                        Paint.Align.CENTER);
            } else {
                int cols = 4;
                int totalSlots = 8;
                float gridH = Math.max(dp(40f), gridBottom - gridTop);
                float rowH = gridH / 2f;
                float cellW = (right - left) / cols;
                float iconSize = Math.max(dp(20f), Math.min(dp(38f), rowH
                        - spx(10.5f) - dp(16f)));
                float labelSp = 10.5f;
                for (int i = 0; i < visiblePinned.size() && i < totalSlots; ++i) {
                    AppEntry e = visiblePinned.get(i);
                    int col = i % cols;
                    int row = i / cols;
                    float cellL = left + col * cellW;
                    float cellT = gridTop + row * rowH;
                    float cx = cellL + cellW * 0.5f;
                    float cy = cellT + dp(2f) + iconSize * 0.5f;
                    drawAppIcon(c, cx, cy, iconSize, e.icon, e.c1, e.c2, false,
                            null);
                    String label = ellipsize(e.label, cellW - dp(6f), labelSp,
                            regular);
                    text(c, label, cx, cy + iconSize * 0.5f + dp(5f)
                                    + spx(labelSp),
                            labelSp, C_TEXT, regular, Paint.Align.CENTER);
                    addHit(cellL, cellT, cellL + cellW, cellT + rowH,
                            "start_pinned", i, null);
                }
            }

            // Recently added compact 2-column list.
            text(c, "Recently added", left + dp(2f), recentTop + dp(12f),
                    11.5f, C_DIM, medium, Paint.Align.LEFT);
            if (visibleRecent.isEmpty()) {
                text(c, "No recent matches", left + (right - left) * 0.5f,
                        recentTop + dp(34f), 10.5f, C_DIM2, regular,
                        Paint.Align.CENTER);
            } else {
                int rCols = 2;
                float rRowH = Math.max(dp(16f), Math.min(dp(21f),
                        (footerTop - (recentTop + dp(18f)) - dp(4f)) / 2f));
                float rCellW = (right - left) / rCols;
                float listTop = recentTop + dp(17f);
                float dotSize = Math.min(dp(11f), rRowH - dp(4f));
                for (int i = 0; i < visibleRecent.size() && i < 4; ++i) {
                    AppEntry e = visibleRecent.get(i);
                    int col = i % rCols;
                    int row = i / rCols;
                    float cellL = left + col * rCellW;
                    float cellT = listTop + row * rRowH;
                    drawTinyIcon(c, cellL + dp(8f), cellT + rRowH * 0.5f,
                            dotSize, e.icon, e.c1, e.c2);
                    String label = ellipsize(e.label, rCellW - dp(26f), 10.5f,
                            regular);
                    text(c, label, cellL + dp(18f), cellT + rRowH * 0.5f
                                    + spx(10.5f) * 0.35f,
                            10.5f, C_TEXT, regular, Paint.Align.LEFT);
                    addHit(cellL, cellT, cellL + rCellW, cellT + rRowH,
                            "start_recent", i, null);
                }
            }

            // Footer: user avatar/label left, Power/Exit right.
            RectF fr = startFooterRect;
            fillRect(c, fr.left, fr.top, fr.right, fr.top + dp(1f),
                    0x1FFFFFFF);
            float fcy = (fr.top + dp(1f) + fr.bottom) * 0.5f;
            float avatarR = dp(11f);
            resetShape();
            sp.setShader(new LinearGradient(fr.left, fcy - avatarR,
                    fr.left + avatarR * 2f, fcy + avatarR,
                    new int[]{C_ACCENT, C_PINK}, null, Shader.TileMode.CLAMP));
            c.drawCircle(fr.left + avatarR, fcy, avatarR, sp);
            resetShape();
            sp.setColor(0xFFFFFFFF);
            c.drawCircle(fr.left + avatarR, fcy - dp(2.6f), dp(3.2f), sp);
            c.drawRoundRect(new RectF(fr.left + avatarR - dp(5.6f),
                    fcy + dp(1.8f), fr.left + avatarR + dp(5.6f),
                    fcy + dp(7.8f)), dp(3.2f), dp(3.2f), sp);
            text(c, "Local user", fr.left + avatarR * 2f + dp(9f),
                    fcy - dp(1f), 11.5f, C_TEXT, medium, Paint.Align.LEFT);
            text(c, "PocketNT Lab  •  M3 Blocked",
                    fr.left + avatarR * 2f + dp(9f), fcy + dp(9.5f), 8.5f,
                    C_DIM, regular, Paint.Align.LEFT);
            float powerR = dp(12f);
            float pcx = fr.right - powerR - dp(2f);
            fillRound(c, pcx - dp(16f), fcy - dp(16f), pcx + dp(16f),
                    fcy + dp(16f), dp(9f), 0x1AFFFFFF);
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(Math.max(1.6f, dp(1.8f)));
            sp.setStrokeCap(Paint.Cap.ROUND);
            sp.setColor(C_TEXT);
            c.drawArc(new RectF(pcx - dp(6.5f), fcy - dp(6.5f),
                    pcx + dp(6.5f), fcy + dp(6.5f)), -55f, 290f, false, sp);
            c.drawLine(pcx, fcy - dp(8f), pcx, fcy - dp(0.5f), sp);
            addHit(pcx - dp(18f), fcy - dp(16f), fr.right, fcy + dp(16f),
                    "start_power", 0, null);
            addHit(fr.left, fr.top, fr.left + dp(170f), fr.bottom,
                    "start_avatar", 0, null);
        }

        void handleStartHit(Hit h) {
            switch (h.kind) {
                case "start_search":
                    focusSearchEdit();
                    return;
                case "start_card":
                    return;
                case "start_pinned":
                    if (h.index >= 0 && h.index < visiblePinned.size()) {
                        setStartMenuOpen(false);
                        performEntry(visiblePinned.get(h.index));
                    }
                    return;
                case "start_recent":
                    if (h.index >= 0 && h.index < visibleRecent.size()) {
                        setStartMenuOpen(false);
                        performEntry(visibleRecent.get(h.index));
                    }
                    return;
                case "start_avatar":
                    setStartMenuOpen(false);
                    goScreen(SCREEN_SETTINGS);
                    return;
                case "start_power":
                    host.exitShell();
                    return;
                default:
            }
        }

        void focusSearchEdit() {
            PocketShellView.this.focusSearchEdit();
        }

        // ---------------------------------------------------------------
        // Quick actions / settings scale / context menu
        // ---------------------------------------------------------------

        void drawToggle(Canvas c, float right, float cy, boolean on) {
            float w = dp(38f);
            float h = dp(21f);
            float l = right - w;
            fillRound(c, l, cy - h * 0.5f, right, cy + h * 0.5f, h * 0.5f,
                    on ? 0xFF7B6CFF : 0x33FFFFFF);
            float kr = h * 0.5f - dp(3f);
            float kx = on ? right - h * 0.5f : l + h * 0.5f;
            resetShape();
            sp.setColor(0xFFFFFFFF);
            c.drawCircle(kx, cy, kr, sp);
        }

        void drawScaleTrack(Canvas c, RectF trackHit, float left, float right,
                            float y, float sizeSp) {
            float barH = dp(6f);
            float barT = y;
            float barB = y + barH;
            float f = (clampInt(displayScale, 100, 350) - 100) / 250f;
            fillRound(c, left, barT, right, barB, barH * 0.5f, 0x33FFFFFF);
            float fillR = left + Math.max(dp(6f), (right - left) * f);
            gradientRound(c, left, barT, fillR, barB, barH * 0.5f, C_ACCENT,
                    C_PINK);
            float kx = left + (right - left) * f;
            resetShape();
            sp.setColor(0xFFFFFFFF);
            c.drawCircle(kx, (barT + barB) * 0.5f, barH * 1.25f, sp);
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(Math.max(1f, dp(1.4f)));
            sp.setColor(C_ACCENT);
            c.drawCircle(kx, (barT + barB) * 0.5f, barH * 1.25f, sp);
            text(c, "100", left, barB + spx(sizeSp), sizeSp - 1.5f, C_DIM2,
                    regular, Paint.Align.LEFT);
            text(c, "175", left + (right - left) * 0.30f, barB + spx(sizeSp),
                    sizeSp - 1.5f, C_DIM2, regular, Paint.Align.CENTER);
            text(c, "250", left + (right - left) * 0.60f, barB + spx(sizeSp),
                    sizeSp - 1.5f, C_DIM2, regular, Paint.Align.CENTER);
            text(c, "350%", right, barB + spx(sizeSp), sizeSp - 1.5f, C_DIM2,
                    regular, Paint.Align.RIGHT);
            trackHit.set(left - dp(8f), barT - dp(12f), right + dp(8f),
                    barB + dp(18f));
        }

        void drawQuickMenu(Canvas c) {
            float barTop = taskbarTop();
            float cardW = Math.min(dp(340f), W - insetL - insetR - dp(24f));
            float pad = dp(14f);
            float rowH = dp(37f);
            float cardH = dp(12f) + dp(22f) + rowH + dp(54f) + rowH * 3
                    + dp(16f);
            float left = insetL + dp(12f);
            float bottom = barTop - dp(8f);
            float top = bottom - cardH;
            RectF card = tmp;
            card.set(left, top, left + cardW, bottom);
            fillRound(c, left + dp(2f), top + dp(5f), left + cardW + dp(2f),
                    bottom + dp(5f), dp(16f), 0x55000000);
            resetShape();
            sp.setShader(new LinearGradient(left, top, left + cardW, bottom,
                    new int[]{0xFC1E2236, 0xFC131727}, null,
                    Shader.TileMode.CLAMP));
            c.drawRoundRect(card, dp(16f), dp(16f), sp);
            strokeRound(c, card, dp(16f), Math.max(1f, dp(1f)), 0x38FFFFFF);
            addHit(card, "quick_card", 0, null);

            float l = left + pad;
            float r = left + cardW - pad;
            float y = top + dp(12f);
            text(c, "Quick Actions", l, y + dp(13f), 12.5f, C_TEXT, bold,
                    Paint.Align.LEFT);
            text(c, "≡", r, y + dp(14f), 14f, C_DIM, medium,
                    Paint.Align.RIGHT);
            y += dp(22f);
            float rowCy = y + rowH * 0.5f;
            text(c, "Trackpad Mouse Mode", l, rowCy + spx(3.5f), 11.5f,
                    C_TEXT, medium, Paint.Align.LEFT);
            drawToggle(c, r, rowCy, trackpadMode);
            addHit(l, y, r, y + rowH, "quick_trackpad", 0, null);
            y += rowH;

            // Display scaling row with numeric value + track.
            text(c, "Display Scaling", l, y + dp(12f), 11.5f, C_TEXT, medium,
                    Paint.Align.LEFT);
            text(c, displayScale + "%", r, y + dp(12f), 11.5f, C_ACCENT, bold,
                    Paint.Align.RIGHT);
            drawScaleTrack(c, quickScaleTrackRect, l + dp(4f), r - dp(4f),
                    y + dp(22f), 9.5f);
            addHit(quickScaleTrackRect, "quick_scale", 0, null);
            y += dp(54f);

            line(c, l, y, r, y, Math.max(1f, dp(0.8f)), 0x1FFFFFFF);
            rowCy = y + rowH * 0.5f;
            text(c, "Setup & Updates", l, rowCy + spx(3.5f), 11.5f, C_TEXT,
                    medium, Paint.Align.LEFT);
            text(c, "Checks  ›", r, rowCy + spx(3.5f), 10.5f, C_DIM, regular,
                    Paint.Align.RIGHT);
            addHit(l, y, r, y + rowH, "quick_setup", 0, null);
            y += rowH;

            rowCy = y + rowH * 0.5f;
            text(c, "Performance HUD", l, rowCy + spx(3.5f), 11.5f, C_TEXT,
                    medium, Paint.Align.LEFT);
            drawToggle(c, r, rowCy, showHud);
            addHit(l, y, r, y + rowH, "quick_hud", 0, null);
            y += rowH;

            line(c, l, y, r, y, Math.max(1f, dp(0.8f)), 0x1FFFFFFF);
            rowCy = y + rowH * 0.5f;
            text(c, "Exit Pocket desktop", l, rowCy + spx(3.5f), 11.5f, C_RED,
                    medium, Paint.Align.LEFT);
            addHit(l, y, r, y + rowH, "quick_exit", 0, null);
        }

        void handleQuickHit(Hit h) {
            SharedPreferences prefs = getContext().getSharedPreferences(
                    "pocket_shell", Context.MODE_PRIVATE);
            switch (h.kind) {
                case "quick_trackpad":
                    trackpadMode = !trackpadMode;
                    prefs.edit().putBoolean("trackpad_mode", trackpadMode)
                            .apply();
                    host.logShell("shell: trackpad_mode="
                            + (trackpadMode ? "on" : "off"));
                    invalidate();
                    return;
                case "quick_card":
                    return;
                case "quick_scale":
                    return;
                case "menu_btn":
                    quickMenuOpen = false;
                    invalidate();
                    return;
                case "quick_setup":
                    quickMenuOpen = false;
                    goScreen(SCREEN_SETUP);
                    return;
                case "quick_hud":
                    showHud = !showHud;
                    prefs.edit().putBoolean("perf_hud", showHud).apply();
                    host.logShell("shell: perf_hud=" + (showHud ? "on" : "off"));
                    invalidate();
                    return;
                case "quick_exit":
                    host.exitShell();
                    return;
                default:
            }
        }

        void drawContextMenu(Canvas c) {
            Shortcut s = getDesktopShortcut(contextShortcut);
            if (s == null) {
                contextShortcut = -1;
                return;
            }
            float w = dp(196f);
            float pad = dp(10f);
            float titleH = dp(28f);
            float rowH = dp(32f);
            float h = titleH + rowH * 3 + pad * 2f;
            float barTop = taskbarTop();
            float left = contextAnchor.right + dp(6f);
            if (left + w > W - insetR - dp(10f)) {
                left = contextAnchor.left - w - dp(6f);
            }
            if (left < insetL + dp(8f)) left = insetL + dp(8f);
            float top = contextAnchor.top;
            if (top + h > barTop - dp(8f)) top = barTop - dp(8f) - h;
            if (top < insetT + dp(8f)) top = insetT + dp(8f);
            contextCard.set(left, top, left + w, top + h);
            fillRound(c, left + dp(2f), top + dp(4f), left + w + dp(2f),
                    top + h + dp(4f), dp(12f), 0x55000000);
            resetShape();
            sp.setShader(new LinearGradient(left, top, left + w, top + h,
                    new int[]{0xFC202438, 0xFC131727}, null,
                    Shader.TileMode.CLAMP));
            c.drawRoundRect(contextCard, dp(12f), dp(12f), sp);
            strokeRound(c, contextCard, dp(12f), Math.max(1f, dp(1f)),
                    0x38FFFFFF);
            addHit(contextCard, "ctx_card", 0, null);
            textEllipsis(c, s.label, left + pad, top + pad + dp(12f),
                    w - pad * 2f, 11.5f, C_TEXT, bold, Paint.Align.LEFT);
            float y = top + pad + titleH;
            line(c, left + pad, y, left + w - pad, y, Math.max(1f, dp(0.8f)),
                    0x1FFFFFFF);
            String[] labels = {"Open", "Properties", "Dismiss"};
            String[] kinds = {"ctx_open", "ctx_props", "ctx_dismiss"};
            for (int i = 0; i < 3; ++i) {
                float cy = y + rowH * 0.5f;
                text(c, labels[i], left + pad, cy + spx(3.6f), 11.5f,
                        i == 2 ? C_DIM : C_TEXT, regular, Paint.Align.LEFT);
                addHit(left, y, left + w, y + rowH, kinds[i], 0, null);
                y += rowH;
            }
        }

        void handleContextHit(Hit h) {
            Shortcut s = getDesktopShortcut(contextShortcut);
            contextShortcut = -1;
            if ("ctx_open".equals(h.kind) && s != null) {
                performShortcut(s);
            } else if ("ctx_props".equals(h.kind) && s != null) {
                showDialog(s.label + " — shortcut properties",
                        "Target: desktop shell\nAction: " + s.action
                                + "\nIcon: original vector artwork\n\nApp-private tools stay inside the sandbox. Shared storage is never loaded or executed. M3 is Blocked until a real ARM64 phone proves .exe stdout.",
                        "Close", "close", null);
            } else {
                invalidate();
            }
        }

        // ---------------------------------------------------------------
        // HUD
        // ---------------------------------------------------------------

        void drawHud(Canvas c) {
            float w = dp(226f);
            float h = dp(92f);
            float left = W - insetR - dp(14f) - w;
            float top = insetT + dp(14f);
            fillRound(c, left + dp(2f), top + dp(4f), left + w + dp(2f),
                    top + h + dp(4f), dp(12f), 0x55000000);
            fillRound(c, left, top, left + w, top + h, dp(12f), 0xFC171B2C);
            strokeRound(c, left, top, left + w, top + h, dp(12f),
                    Math.max(1f, dp(1f)), 0x38FFFFFF);
            resetShape();
            sp.setColor(C_GREEN);
            c.drawCircle(left + dp(12f), top + dp(14f), dp(2.6f), sp);
            text(c, "PERFORMANCE HUD", left + dp(19f), top + dp(17f), 8.5f,
                    C_GREEN, bold, Paint.Align.LEFT);
            text(c, "corner overlay", left + w - dp(10f), top + dp(17f), 8f,
                    C_DIM2, regular, Paint.Align.RIGHT);
            float x = left + dp(11f);
            float maxW = w - dp(22f);
            String page = info("page", "0") + " B";
            String gpu = info("gpu_family", "unknown") + " • "
                    + info("vk_status", "checking");
            String ram = "--";
            int rt = infoInt("ram_total_mb", 0);
            int ra = infoInt("ram_avail_mb", 0);
            if (rt > 0) ram = (rt - ra) + " / " + rt + " MB";
            String batt = (batteryPct >= 0 ? batteryPct + "%" : "--")
                    + " • Thermal " + thermalLabel();
            textEllipsis(c, "Page " + page + "  •  " + gpu, x, top + dp(35f),
                    maxW, 9.2f, C_TEXT, regular, Paint.Align.LEFT);
            textEllipsis(c, "RAM " + ram + "  •  " + networkName, x,
                    top + dp(51f), maxW, 9.2f, C_DIM, regular,
                    Paint.Align.LEFT);
            textEllipsis(c, "Battery " + batt, x, top + dp(67f), maxW, 9.2f,
                    C_DIM, regular, Paint.Align.LEFT);
            textEllipsis(c, "M3 " + ("1".equals(info("m3_runtime", "0"))
                    && "1".equals(info("m3_bundle", "0")) ? "staged • blocked"
                    : "bundle missing • blocked"), x, top + dp(83f), maxW, 9.2f,
                    C_AMBER, medium, Paint.Align.LEFT);
        }

        String thermalLabel() {
            return thermalText(thermalStatus);
        }

        String thermalText(int status) {
            switch (status) {
                case 0: return "Normal";
                case 1: return "Light";
                case 2: return "Moderate";
                case 3: return "Severe";
                case 4: return "Critical";
                case 5: return "Emergency";
                case 6: return "Shutdown";
                default: return "Unknown";
            }
        }

        // ---------------------------------------------------------------
        // Panels
        // ---------------------------------------------------------------

        void panelContentRect(RectF out) {
            out.set(insetL + dp(20f), insetT + dp(66f),
                    W - insetR - dp(20f), taskbarTop() - dp(8f));
        }

        void drawPanelHeader(Canvas c, String title, String subtitle) {
            float left = insetL + dp(24f);
            float right = W - insetR - dp(24f);
            text(c, title, left, insetT + dp(31f), 21f, C_TEXT, bold,
                    Paint.Align.LEFT);
            textEllipsis(c, subtitle, left, insetT + dp(48f),
                    right - left - dp(120f), 10.5f, C_DIM, regular,
                    Paint.Align.LEFT);
            String backLabel = panelBackScreen == SCREEN_DESKTOP
                    ? "← Desktop" : "← Back";
            float btnW = dp(98f);
            float btnH = dp(31f);
            float bl = right - btnW;
            float bt = insetT + dp(14f);
            fillRound(c, bl, bt, right, bt + btnH, dp(10f), 0x26FFFFFF);
            strokeRound(c, bl, bt, right, bt + btnH, dp(10f),
                    Math.max(1f, dp(0.9f)), 0x38FFFFFF);
            text(c, backLabel, (bl + right) * 0.5f,
                    bt + btnH * 0.5f + spx(3.6f), 10.5f, C_TEXT, medium,
                    Paint.Align.CENTER);
            addHit(bl, bt, right, bt + btnH, "panel_back", 0, null);
        }

        void drawPanelBackground(Canvas c, RectF r) {
            fillRound(c, r.left + dp(2f), r.top + dp(4f), r.right + dp(2f),
                    r.bottom + dp(4f), dp(18f), 0x44000000);
            resetShape();
            sp.setShader(new LinearGradient(r.left, r.top, r.right, r.bottom,
                    new int[]{0xE61B1F31, 0xE6121625}, null,
                    Shader.TileMode.CLAMP));
            c.drawRoundRect(r, dp(18f), dp(18f), sp);
            strokeRound(c, r, dp(18f), Math.max(1f, dp(1f)), 0x30FFFFFF);
        }

        void drawPanel(Canvas c) {
            panelContentRect(tmp2);
            RectF content = tmp2;
            drawPanelBackground(c, content);
            switch (screen) {
                case SCREEN_HOME:
                    drawPanelHeader(c, "Home",
                            "PocketNT Lab overview  •  original native Android shell");
                    drawHome(c, content);
                    break;
                case SCREEN_SETUP:
                    drawPanelHeader(c, "Setup & Checks",
                            "Real device checks  •  M3 stays Blocked until real ARM64 .exe stdout");
                    drawSetup(c, content);
                    break;
                case SCREEN_PROGRAMS:
                    drawPanelHeader(c, "Get Programs",
                            "Curated catalog  •  official HTTPS project pages only  •  no binaries bundled");
                    drawPrograms(c, content);
                    break;
                case SCREEN_SETTINGS:
                    drawPanelHeader(c, "Settings",
                            "Display scaling, input, HUD and shell behavior");
                    drawSettings(c, content);
                    break;
                case SCREEN_TRASH:
                    drawPanelHeader(c, "Trash",
                            "App-private deleted items  •  nothing leaves the sandbox");
                    drawTrash(c, content);
                    break;
                case SCREEN_FILES:
                    drawPanelHeader(c, "Files",
                            "App-private C: and SAF-selected D:  •  no broad storage permission");
                    drawFiles(c, content);
                    break;
                default:
                    break;
            }
        }

        void drawStatCard(Canvas c, RectF r, String label, String value,
                          String sub, int accent) {
            fillRound(c, r, dp(12f), 0x16FFFFFF);
            strokeRound(c, r, dp(12f), Math.max(1f, dp(0.8f)), 0x1FFFFFFF);
            fillRound(c, r.left + dp(10f), r.top + dp(12f),
                    r.left + dp(13f), r.top + dp(28f), dp(1.5f), accent);
            text(c, label, r.left + dp(19f), r.top + dp(17f), 9f, C_DIM,
                    medium, Paint.Align.LEFT);
            textEllipsis(c, value, r.left + dp(10f), r.top + dp(36f),
                    r.width() - dp(20f), 12.5f, C_TEXT, bold,
                    Paint.Align.LEFT);
            if (sub != null) {
                textEllipsis(c, sub, r.left + dp(10f), r.top + dp(50f),
                        r.width() - dp(20f), 8.5f, C_DIM2, regular,
                        Paint.Align.LEFT);
            }
        }

        void drawHome(Canvas c, RectF content) {
            float pad = dp(14f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            float w = inner.width();
            if (w < dp(200f)) return;
            float gap = dp(10f);
            float statH = dp(62f);
            float statW = (w - gap * 3f) / 4f;
            String page = info("page", "0") + " B";
            String gpu = info("gpu_family", "unknown");
            String m3 = "1".equals(info("m3_runtime", "0"))
                    && "1".equals(info("m3_bundle", "0"))
                    ? "Bundle staged" : "Bundle missing";
            drawStatCard(c, new RectF(inner.left, inner.top,
                    inner.left + statW, inner.top + statH), "PAGE SIZE", page,
                    "shim " + ("1".equals(info("shim", "0")) ? "needed"
                            : "not needed"), C_CYAN);
            drawStatCard(c, new RectF(inner.left + statW + gap, inner.top,
                    inner.left + statW * 2f + gap, inner.top + statH),
                    "GPU / VULKAN", gpu, info("vk_status", "checking"),
                    C_ACCENT);
            drawStatCard(c, new RectF(inner.left + (statW + gap) * 2f,
                    inner.top, inner.left + statW * 3f + gap * 2f,
                    inner.top + statH), "RUNTIME", "M3 Blocked", m3, C_AMBER);
            drawStatCard(c, new RectF(inner.left + (statW + gap) * 3f,
                    inner.top, inner.right, inner.top + statH), "NETWORK",
                    networkName, networkConnected ? "online" : "offline",
                    networkConnected ? C_GREEN : C_DIM2);

            float qTop = inner.top + statH + gap;
            float qH = Math.min(dp(82f), inner.bottom - qTop - dp(48f));
            if (qH > dp(48f)) {
                String[] labels = {"Desktop", "Setup & Checks", "Get Programs",
                        "Files", "Choose D:"};
                String[] icons = {"home", "setup", "programs", "files",
                        "files"};
                String[] actions = {"desktop", "setup", "programs", "files",
                        "saf"};
                int[][] cols = {{0xFF6C5CE7, 0xFFB388FF},
                        {0xFF3E6DD6, 0xFF8C7BFF},
                        {0xFFE8613C, 0xFFFFB05C},
                        {0xFF3D7DFF, 0xFF4FD6F0},
                        {0xFF1E8E6E, 0xFF57D68D}};
                float qGap = dp(8f);
                float qW = (w - qGap * 4f) / 5f;
                for (int i = 0; i < 5; ++i) {
                    float l = inner.left + i * (qW + qGap);
                    RectF r = new RectF(l, qTop, l + qW, qTop + qH);
                    fillRound(c, r, dp(12f), 0x16FFFFFF);
                    strokeRound(c, r, dp(12f), Math.max(1f, dp(0.8f)),
                            0x1FFFFFFF);
                    float is = Math.min(dp(32f), qH - dp(32f));
                    drawTinyIcon(c, r.centerX(), r.top + dp(9f) + is * 0.5f,
                            is, icons[i], cols[i][0], cols[i][1]);
                    textEllipsis(c, labels[i], r.centerX(), r.bottom - dp(9f),
                            qW - dp(8f), 10f, C_TEXT, medium,
                            Paint.Align.CENTER);
                    addHit(r, "home_" + actions[i], i, null);
                }
            }

            float noteTop = qTop + qH + gap;
            float noteH = inner.bottom - noteTop;
            if (noteH > dp(30f)) {
                RectF r = new RectF(inner.left, noteTop, inner.right,
                        inner.bottom);
                fillRound(c, r, dp(12f), 0x14FFFFFF);
                strokeRound(c, r, dp(12f), Math.max(1f, dp(0.8f)),
                        0x1FFFFFFF);
                fillRound(c, r.left + dp(12f), r.top + dp(12f),
                        r.left + dp(15f), r.top + dp(26f), dp(1.5f), C_AMBER);
                text(c, "M3 LAUNCH CONTRACT", r.left + dp(22f),
                        r.top + dp(21f), 9f, C_AMBER, bold,
                        Paint.Align.LEFT);
                String status = info("m3_status",
                        "M3 BLOCKED - BUNDLE CHECK PENDING");
                textEllipsis(c, status, r.left + dp(22f), r.top + dp(38f),
                        r.width() - dp(34f), 10.5f, C_TEXT, medium,
                        Paint.Align.LEFT);
                String note = "Desktop app taps stay honest: they open the launch contract prompt until a real ARM64 phone proves x64/i386 .exe stdout. M3 remains Blocked.";
                StaticLayout sl = makeLayout(note, r.width() - dp(34f), 9.5f,
                        C_DIM);
                c.save();
                c.translate(r.left + dp(22f), r.top + dp(45f));
                c.clipRect(0, 0, r.width() - dp(30f),
                        Math.max(0f, r.height() - dp(50f)));
                sl.draw(c);
                c.restore();
            }
        }

        void drawInfoRow(Canvas c, RectF r, String label, String value,
                         String sub, int statusColor) {
            fillRound(c, r, dp(10f), 0x14FFFFFF);
            strokeRound(c, r, dp(10f), Math.max(1f, dp(0.7f)), 0x1BFFFFFF);
            fillRound(c, r.left + dp(8f), r.top + dp(9f), r.left + dp(10.5f),
                    r.bottom - dp(9f), dp(1.2f), statusColor);
            text(c, label, r.left + dp(17f), r.top + dp(14f), 8.8f, C_DIM,
                    medium, Paint.Align.LEFT);
            float valueW = r.width() - dp(26f);
            textEllipsis(c, value, r.left + dp(17f), r.top + dp(29f), valueW,
                    11.5f, C_TEXT, medium, Paint.Align.LEFT);
            if (sub != null && r.height() >= dp(50f)) {
                textEllipsis(c, sub, r.left + dp(17f), r.top + dp(43f),
                        valueW, 8.6f, C_DIM2, regular, Paint.Align.LEFT);
            }
        }

        void drawPillButton(Canvas c, RectF r, String label, boolean primary,
                            boolean enabled) {
            if (primary) {
                if (enabled) {
                    gradientRound(c, r.left, r.top, r.right, r.bottom,
                            r.height() * 0.5f, 0xFF6C5CE7, 0xFF8C7BFF);
                } else {
                    fillRound(c, r, r.height() * 0.5f, 0x336C5CE7);
                }
                text(c, label, r.centerX(), r.centerY() + spx(3.6f), 10.5f,
                        enabled ? 0xFFFFFFFF : 0x88FFFFFF, medium,
                        Paint.Align.CENTER);
            } else {
                fillRound(c, r, r.height() * 0.5f, 0x24FFFFFF);
                strokeRound(c, r, r.height() * 0.5f, Math.max(1f, dp(0.8f)),
                        0x3DFFFFFF);
                text(c, label, r.centerX(), r.centerY() + spx(3.6f), 10.5f,
                        C_TEXT, medium, Paint.Align.CENTER);
            }
        }

        void drawSetup(Canvas c, RectF content) {
            float pad = dp(12f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            float gap = dp(10f);
            float colW = (inner.width() - gap) * 0.5f;
            boolean twoCols = inner.width() >= dp(560f);
            if (!twoCols) colW = inner.width();
            RectF lcol = new RectF(inner.left, inner.top, inner.left + colW,
                    inner.bottom);
            RectF rcol = new RectF(twoCols ? inner.left + colW + gap
                    : inner.left, twoCols ? inner.top : inner.top, inner.right,
                    inner.bottom);
            float rowGap = dp(6f);
            float rowH = dp(45f);
            float avail = lcol.height();
            if (twoCols) {
                rowH = Math.min(dp(49f), (avail - rowGap * 3f - dp(2f)) / 4f);
            } else {
                rowH = dp(40f);
            }
            String page = info("page", "0") + " bytes";
            String pageSub = "16 KB shim: " + ("1".equals(info("shim", "0"))
                    ? "needed" : "not needed");
            String gpu = info("gpu_family", "unknown") + "  •  "
                    + info("vk_status", "checking");
            String gpuSub = info("provider", "provider ?") + "  •  "
                    + info("driver", "driver unknown");
            long freeMb = (long) infoInt("storage_free_mb", 0);
            long totalMb = (long) infoInt("storage_total_mb", 0);
            if (totalMb <= 0) {
                try {
                    android.os.StatFs sf = new android.os.StatFs(
                            getContext().getFilesDir().getAbsolutePath());
                    totalMb = sf.getTotalBytes() / (1024L * 1024L);
                    freeMb = sf.getAvailableBytes() / (1024L * 1024L);
                } catch (Exception ignored) {
                }
            }
            String storage = totalMb > 0
                    ? String.format(Locale.US, "%.1f GB free / %.1f GB total",
                            freeMb / 1024f, totalMb / 1024f)
                    : "storage not reported";
            String cpu = info("abi", "?") + " " + info("bits", "?")
                    + "-bit  •  gate " + info("cpu_gate", "n/a");

            float y = lcol.top;
            RectF row = new RectF(lcol.left, y, lcol.right, y + rowH);
            drawInfoRow(c, row, "PAGE SIZE", page, pageSub, C_CYAN);
            y += rowH + rowGap;
            row.set(lcol.left, y, lcol.right, y + rowH);
            drawInfoRow(c, row, "GPU / VULKAN", gpu, gpuSub,
                    "0".equals(info("vk_rc", "ok")) ? C_RED : C_ACCENT);
            y += rowH + rowGap;
            row.set(lcol.left, y, lcol.right, y + rowH);
            drawInfoRow(c, row, "STORAGE (APP-PRIVATE)", storage,
                    "SAF exposes a user-picked folder as D:", C_GREEN);
            y += rowH + rowGap;
            row.set(lcol.left, y, lcol.right, y + rowH);
            drawInfoRow(c, row, "CPU / ABI", cpu,
                    "page " + page + "  •  games " + info("games", "0"),
                    infoInt("cpu_ok", 0) == 1 ? C_GREEN : C_AMBER);
            if (twoCols && lcol.bottom - (y + rowH) > dp(40f)) {
                float noteTop = y + rowH + rowGap;
                RectF note = new RectF(lcol.left, noteTop, lcol.right,
                        lcol.bottom);
                fillRound(c, note, dp(10f), 0x14FFC266);
                strokeRound(c, note, dp(10f), Math.max(1f, dp(0.8f)),
                        0x33FFC266);
                text(c, "M3 GATE", note.left + dp(11f), note.top + dp(16f),
                        8.8f, C_AMBER, bold, Paint.Align.LEFT);
                textEllipsis(c, "M3 stays Blocked until a real ARM64 phone runs .exe files and stdout is observed.",
                        note.left + dp(11f), note.bottom - dp(10f),
                        note.width() - dp(22f), 9.2f, C_DIM, regular,
                        Paint.Align.LEFT);
            }

            // Right column: M3 bundle, SAF D:, Safe Mode, Thermal Guard, buttons.
            float ry = rcol.top;
            float rRowH = twoCols ? mathRowH(rcol.height()) : dp(42f);
            boolean bundle = "1".equals(info("m3_bundle", "0"));
            boolean runtime = "1".equals(info("m3_runtime", "0"));
            String m3val = bundle && runtime ? "BUNDLE STAGED — LAUNCH BLOCKED"
                    : (bundle ? "BUNDLE PRESENT — RUNTIME MISSING"
                    : "M3 BUNDLE MISSING — INSTALL IN SETUP");
            String m3sub = info("m3_status",
                    "M3 BUNDLE MISSING - APP-PRIVATE m3-bundle/");
            row.set(rcol.left, ry, rcol.right, ry + rRowH);
            drawInfoRow(c, row, "M3 BUNDLE STATUS (BLOCKED)", m3val, m3sub,
                    C_AMBER);
            ry += rRowH + rowGap;

            float safH = rRowH;
            row.set(rcol.left, ry, rcol.right, ry + safH);
            String safLabel = info("d_label", "Not mapped");
            drawInfoRow(c, row, "SAF D: PHONE FOLDER", safLabel,
                    "No broad storage permission",
                    "1".equals(info("saf_selected", "0")) ? C_GREEN
                            : C_DIM2);
            RectF safBtn = new RectF(row.right - dp(104f), row.bottom - dp(23f),
                    row.right - dp(7f), row.bottom - dp(5f));
            drawPillButton(c, safBtn, "Choose folder", false, true);
            addHit(safBtn, "setup_saf", 0, null);
            ry += safH + rowGap;

            float toggleH = twoCols ? dp(39f) : dp(40f);
            row.set(rcol.left, ry, rcol.right, ry + toggleH);
            drawToggleRow(c, row, "SAFE MODE", safeMode,
                    "Disables DXVK/VKD3D overrides when M3 launches",
                    "setup_safe");
            ry += toggleH + rowGap;
            row.set(rcol.left, ry, rcol.right, ry + toggleH);
            drawToggleRow(c, row, "THERMAL GUARD", thermalGuard,
                    "Thermal status: " + thermalText(thermalStatus),
                    "setup_thermal");
            ry += toggleH + dp(7f);

            float btnH = dp(30f);
            float btnY = Math.min(ry, rcol.bottom - btnH);
            float half = (rcol.width() - dp(8f)) * 0.5f;
            RectF recheck = new RectF(rcol.left, btnY, rcol.left + half,
                    btnY + btnH);
            RectF boot = new RectF(rcol.left + half + dp(8f), btnY, rcol.right,
                    btnY + btnH);
            drawPillButton(c, recheck, "Re-check now", false, true);
            drawPillButton(c, boot, bootstrapping ? "Checking M3…"
                    : "Run M3 bootstrap", true, !bootstrapping);
            addHit(recheck, "setup_recheck", 0, null);
            addHit(boot, "setup_bootstrap", 0, null);
        }

        float mathRowH(float colHeight) {
            float available = colHeight - dp(39f) * 2f - dp(7f) - dp(30f)
                    - dp(6f) * 3f;
            float h = available * 0.44f;
            return Math.max(dp(42f), Math.min(dp(58f), h));
        }

        void drawToggleRow(Canvas c, RectF r, String label, boolean on,
                           String sub, String kind) {
            fillRound(c, r, dp(10f), 0x14FFFFFF);
            strokeRound(c, r, dp(10f), Math.max(1f, dp(0.7f)), 0x1BFFFFFF);
            float half = r.width() * 0.5f;
            text(c, label, r.left + dp(11f), r.top + dp(15f), 9f, C_TEXT,
                    bold, Paint.Align.LEFT);
            textEllipsis(c, sub, r.left + dp(11f), r.top + dp(29f),
                    r.width() - dp(62f), 8.5f, C_DIM, regular,
                    Paint.Align.LEFT);
            drawToggle(c, r.right - dp(12f), r.centerY(), on);
            addHit(r, kind, 0, null);
        }

        void handleSetupHit(Hit h) {
            SharedPreferences prefs = getContext().getSharedPreferences(
                    "pocket_shell", Context.MODE_PRIVATE);
            switch (h.kind) {
                case "setup_saf":
                    host.logShell("shell: SAF picker requested from Setup");
                    host.startSafPicker();
                    return;
                case "setup_safe":
                    safeMode = !safeMode;
                    prefs.edit().putBoolean("safe_mode", safeMode).apply();
                    host.setShellSafeMode(safeMode);
                    host.logShell("shell: safe_mode=" + (safeMode ? "on" : "off"));
                    invalidate();
                    return;
                case "setup_thermal":
                    thermalGuard = !thermalGuard;
                    prefs.edit().putBoolean("thermal_guard", thermalGuard)
                            .apply();
                    host.logShell("shell: thermal_guard="
                            + (thermalGuard ? "on" : "off"));
                    invalidate();
                    return;
                case "setup_recheck":
                    refreshLive(true);
                    host.logShell("shell: recheck page=" + info("page", "?")
                            + " m3_bundle=" + info("m3_bundle", "0"));
                    host.logShell("shell: recheck complete");
                    invalidate();
                    return;
                case "setup_bootstrap":
                    if (bootstrapping) return;
                    bootstrapping = true;
                    invalidate();
                    new Thread(new Runnable() {
                        @Override
                        public void run() {
                            final int rc = host.runM3Bootstrap();
                            post(new Runnable() {
                                @Override
                                public void run() {
                                    bootstrapping = false;
                                    refreshLive(true);
                                    String body;
                                    if (rc == 0) {
                                        body = "M3 bootstrap completed. Runtime files are staged in app-private storage. Launch stays Blocked until a real ARM64 phone proves x64/i386 .exe stdout.";
                                    } else {
                                        body = "M3 bootstrap did not complete (rc=" + rc
                                                + "). Place proton-11.0-3-arm64ec.wcp in app-private m3-bundle/ and run on a passing ARM64 CPU gate. Emulator x86_64 reports gate n/a, so bootstrap stays skipped.";
                                    }
                                    showDialog("M3 bootstrap", body, "Close",
                                            "close", null);
                                }
                            });
                        }
                    }).start();
                    return;
                default:
            }
        }

        void drawSettings(Canvas c, RectF content) {
            float pad = dp(14f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            float gap = dp(10f);
            float colW = (inner.width() - gap) * 0.5f;
            RectF left = new RectF(inner.left, inner.top, inner.left + colW,
                    inner.bottom);
            RectF right = new RectF(inner.left + colW + gap, inner.top,
                    inner.right, inner.bottom);
            float rowH = dp(38f);
            float rg = dp(6f);
            float y = left.top;
            RectF r = new RectF(left.left, y, left.right, y + rowH);
            drawToggleRow(c, r, "TRACKPAD MOUSE MODE", trackpadMode,
                    "Tap click • long-press right-click", "settings_trackpad");
            y += rowH + rg;
            r.set(left.left, y, left.right, y + rowH);
            drawToggleRow(c, r, "PERFORMANCE HUD", showHud,
                    "Small top-right corner overlay • off by default",
                    "settings_hud");
            y += rowH + rg;
            r.set(left.left, y, left.right, y + rowH);
            drawToggleRow(c, r, "SAFE MODE", safeMode,
                    "Disables DXVK/VKD3D overrides when M3 launches",
                    "settings_safe");
            y += rowH + rg;
            r.set(left.left, y, left.right, y + rowH);
            drawToggleRow(c, r, "THERMAL GUARD", thermalGuard,
                    "Thermal status: " + thermalText(thermalStatus),
                    "settings_thermal");

            float ry = right.top;
            RectF scaleCard = new RectF(right.left, ry, right.right,
                    ry + dp(64f));
            fillRound(c, scaleCard, dp(10f), 0x14FFFFFF);
            strokeRound(c, scaleCard, dp(10f), Math.max(1f, dp(0.7f)),
                    0x1BFFFFFF);
            text(c, "DISPLAY SCALING", scaleCard.left + dp(11f),
                    scaleCard.top + dp(15f), 9f, C_TEXT, bold,
                    Paint.Align.LEFT);
            text(c, displayScale + "%", scaleCard.right - dp(11f),
                    scaleCard.top + dp(15f), 10.5f, C_ACCENT, bold,
                    Paint.Align.RIGHT);
            drawScaleTrack(c, settingsScaleTrackRect, scaleCard.left + dp(15f),
                    scaleCard.right - dp(15f), scaleCard.top + dp(25f), 9f);
            addHit(settingsScaleTrackRect, "settings_scale", 0, null);
            ry += dp(64f) + gap;

            RectF info = new RectF(right.left, ry, right.right, right.bottom);
            fillRound(c, info, dp(10f), 0x14FFFFFF);
            strokeRound(c, info, dp(10f), Math.max(1f, dp(0.7f)), 0x1BFFFFFF);
            text(c, "SHELL", info.left + dp(11f), info.top + dp(16f), 9f,
                    C_ACCENT, bold, Paint.Align.LEFT);
            String facts = "PocketNT Lab " + info("version", "0.1.1-alpha")
                    + "\nLandscape sensorLandscape desktop\nImmersive sticky fullscreen + cutout insets\n"
                    + "Original Canvas vector artwork • system fonts\nM3 launch contract: Blocked";
            StaticLayout sl = makeLayout(facts, info.width() - dp(22f), 9.5f,
                    C_DIM);
            c.save();
            c.translate(info.left + dp(11f), info.top + dp(25f));
            c.clipRect(0, 0, info.width() - dp(18f),
                    Math.max(0f, info.height() - dp(32f)));
            sl.draw(c);
            c.restore();
            RectF openDesk = new RectF(info.left + dp(11f),
                    info.bottom - dp(32f), info.left + dp(112f),
                    info.bottom - dp(9f));
            drawPillButton(c, openDesk, "Open desktop", true, true);
            addHit(openDesk, "settings_desktop", 0, null);
        }

        void handleSettingsHit(Hit h) {
            SharedPreferences prefs = getContext().getSharedPreferences(
                    "pocket_shell", Context.MODE_PRIVATE);
            switch (h.kind) {
                case "settings_trackpad":
                    trackpadMode = !trackpadMode;
                    prefs.edit().putBoolean("trackpad_mode", trackpadMode)
                            .apply();
                    invalidate();
                    return;
                case "settings_hud":
                    showHud = !showHud;
                    hudOverride = false;
                    prefs.edit().putBoolean("perf_hud", showHud).apply();
                    host.logShell("shell: perf_hud=" + (showHud ? "on" : "off"));
                    invalidate();
                    return;
                case "settings_safe":
                    safeMode = !safeMode;
                    prefs.edit().putBoolean("safe_mode", safeMode).apply();
                    host.setShellSafeMode(safeMode);
                    invalidate();
                    return;
                case "settings_thermal":
                    thermalGuard = !thermalGuard;
                    prefs.edit().putBoolean("thermal_guard", thermalGuard)
                            .apply();
                    invalidate();
                    return;
                case "settings_desktop":
                    goScreen(SCREEN_DESKTOP);
                    return;
                default:
            }
        }

        void drawTrash(Canvas c, RectF content) {
            float cx = content.centerX();
            float cy = content.centerY() - dp(16f);
            drawAppIcon(c, cx, cy - dp(30f), dp(54f), "trash", 0xFFC24568,
                    0xFFFF7D94, false, null);
            text(c, "Trash is empty", cx, cy + dp(14f), 16f, C_TEXT, bold,
                    Paint.Align.CENTER);
            String msg = "Files deleted inside the app-private desktop arrive here after M3 runtime verification. Nothing was removed from your phone or shared storage.";
            StaticLayout sl = makeLayout(msg, Math.min(dp(460f),
                    content.width() - dp(50f)), 10f, C_DIM);
            c.save();
            c.translate(cx - sl.getWidth() * 0.5f, cy + dp(24f));
            sl.draw(c);
            c.restore();
            float bw = dp(122f);
            RectF b = new RectF(cx - bw * 0.5f, cy + dp(66f),
                    cx + bw * 0.5f, cy + dp(66f) + dp(30f));
            drawPillButton(c, b, "Back to desktop", true, true);
            addHit(b, "trash_home", 0, null);
            RectF f = new RectF(cx - bw * 0.5f, cy + dp(102f),
                    cx + bw * 0.5f, cy + dp(102f) + dp(30f));
            drawPillButton(c, f, "Open Files", false, true);
            addHit(f, "trash_files", 0, null);
        }

        void drawFiles(Canvas c, RectF content) {
            float pad = dp(14f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            float gap = dp(12f);
            float colW = (inner.width() - gap) * 0.5f;
            RectF c1 = new RectF(inner.left, inner.top, inner.left + colW,
                    inner.bottom);
            RectF c2 = new RectF(inner.left + colW + gap, inner.top,
                    inner.right, inner.bottom);
            fillRound(c, c1, dp(12f), 0x14FFFFFF);
            strokeRound(c, c1, dp(12f), Math.max(1f, dp(0.8f)), 0x1FFFFFFF);
            fillRound(c, c2, dp(12f), 0x14FFFFFF);
            strokeRound(c, c2, dp(12f), Math.max(1f, dp(0.8f)), 0x1FFFFFFF);
            text(c, "THIS DEVICE (C:)", c1.left + dp(12f), c1.top + dp(19f),
                    9f, C_CYAN, bold, Paint.Align.LEFT);
            text(c, "App-private files only", c1.left + dp(12f),
                    c1.top + dp(33f), 8.8f, C_DIM2, regular,
                    Paint.Align.LEFT);
            String[] names;
            try {
                File[] list = getContext().getFilesDir().listFiles();
                if (list != null) {
                    List<String> tmpNames = new ArrayList<>();
                    for (File f : list) {
                        tmpNames.add(f.getName() + (f.isDirectory() ? "/" : ""));
                        if (tmpNames.size() >= 5) break;
                    }
                    names = tmpNames.toArray(new String[0]);
                } else {
                    names = new String[0];
                }
            } catch (Exception e) {
                names = new String[0];
            }
            if (names.length == 0) {
                text(c, "No app-private files yet", c1.left + dp(12f),
                        c1.top + dp(56f), 10.5f, C_DIM, regular,
                        Paint.Align.LEFT);
            } else {
                float yy = c1.top + dp(55f);
                for (String name : names) {
                    if (yy > c1.bottom - dp(26f)) break;
                    resetShape();
                    sp.setColor(C_CYAN);
                    c.drawCircle(c1.left + dp(16f), yy - dp(3.5f), dp(2f), sp);
                    textEllipsis(c, name, c1.left + dp(25f), yy,
                            c1.width() - dp(36f), 10f, C_TEXT, regular,
                            Paint.Align.LEFT);
                    yy += dp(21f);
                }
            }
            text(c, "D: PHONE STORAGE (SAF)", c2.left + dp(12f),
                    c2.top + dp(19f), 9f, C_GREEN, bold, Paint.Align.LEFT);
            textEllipsis(c, info("d_label", "Not mapped"),
                    c2.left + dp(12f), c2.top + dp(42f), c2.width() - dp(24f),
                    12f, C_TEXT, medium, Paint.Align.LEFT);
            String note = "The system folder picker maps one user-selected folder as D:. No broad storage permission, and shared storage is never loaded or executed.";
            StaticLayout sl = makeLayout(note, c2.width() - dp(24f), 9.5f,
                    C_DIM);
            c.save();
            c.translate(c2.left + dp(12f), c2.top + dp(54f));
            c.clipRect(0, 0, c2.width() - dp(20f),
                    Math.max(0f, c2.height() - dp(96f)));
            sl.draw(c);
            c.restore();
            RectF b = new RectF(c2.left + dp(12f), c2.bottom - dp(40f),
                    c2.left + dp(166f), c2.bottom - dp(10f));
            drawPillButton(c, b, "Choose phone folder (D:)", true, true);
            addHit(b, "files_saf", 0, null);
        }

        // ---------------------------------------------------------------
        // Get Programs
        // ---------------------------------------------------------------

        void loadPrograms() {
            if (programsLoaded) return;
            programsLoaded = true;
            programs.clear();
            InputStream in = null;
            try {
                AssetManager am = getContext().getAssets();
                in = am.open("config/get-programs.json");
                ByteArrayOutputStream bos = new ByteArrayOutputStream();
                byte[] buf = new byte[4096];
                int n;
                while ((n = in.read(buf)) > 0) bos.write(buf, 0, n);
                String json = bos.toString("UTF-8");
                JSONObject root = new JSONObject(json);
                JSONArray arr = root.optJSONArray("programs");
                if (arr != null) {
                    for (int i = 0; i < arr.length(); ++i) {
                        JSONObject o = arr.getJSONObject(i);
                        ProgramEntry p = new ProgramEntry();
                        p.id = o.optString("id", "");
                        p.name = o.optString("name", p.id);
                        p.vendor = o.optString("vendor", "");
                        p.category = o.optString("category", "");
                        p.officialUrl = o.optString("official_url", "");
                        p.downloadUrl = o.optString("download_url", "");
                        p.license = o.optString("license", "");
                        p.notes = o.optString("notes", "");
                        if (!p.name.isEmpty() && p.officialUrl.startsWith("https://")) {
                            programs.add(p);
                        }
                    }
                }
                host.logShell("shell: get-programs loaded count=" + programs.size());
            } catch (Exception e) {
                host.logShell("shell: get-programs asset error: "
                        + e.getMessage());
            } finally {
                if (in != null) {
                    try {
                        in.close();
                    } catch (Exception ignored) {
                    }
                }
            }
        }

        Set<String> pinnedProgramIds() {
            SharedPreferences prefs = getContext().getSharedPreferences(
                    "pocket_shell", Context.MODE_PRIVATE);
            Set<String> stored = prefs.getStringSet("pinned_programs", null);
            return stored == null ? new HashSet<String>()
                    : new HashSet<>(stored);
        }

        void togglePinnedProgram(String id) {
            Set<String> pinned = pinnedProgramIds();
            boolean added;
            if (pinned.contains(id)) {
                pinned.remove(id);
                added = false;
            } else {
                pinned.add(id);
                added = true;
            }
            getContext().getSharedPreferences("pocket_shell",
                    Context.MODE_PRIVATE).edit()
                    .putStringSet("pinned_programs", new LinkedHashSet<>(pinned))
                    .apply();
            host.logShell("shell: pinned_program " + id + "="
                    + (added ? 1 : 0));
            invalidate();
        }

        void drawPrograms(Canvas c, RectF content) {
            loadPrograms();
            float pad = dp(12f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            if (programs.isEmpty()) {
                text(c, "Get Programs manifest unavailable", content.centerX(),
                        content.centerY(), 13f, C_TEXT, medium,
                        Paint.Align.CENTER);
                return;
            }
            RectF note = new RectF(inner.left, inner.top, inner.right,
                    inner.top + dp(27f));
            fillRound(c, note, dp(9f), 0x1FFFC266);
            strokeRound(c, note, dp(9f), Math.max(1f, dp(0.7f)), 0x33FFC266);
            textEllipsis(c, "User-initiated only • downloads disabled until a reviewer pins SHA-256 and size in config/get-programs.json • official HTTPS URLs only",
                    note.left + dp(10f), note.centerY() + spx(3.3f),
                    note.width() - dp(20f), 9.2f, C_AMBER, medium,
                    Paint.Align.LEFT);
            float listTop = note.bottom + dp(7f);
            int n = programs.size();
            float gap = dp(5f);
            float rowH = Math.max(dp(34f), (inner.bottom - listTop
                    - gap * (n - 1)) / n);
            Set<String> pinned = pinnedProgramIds();
            for (int i = 0; i < n; ++i) {
                ProgramEntry p = programs.get(i);
                int ci = i % programC1.length;
                float top = listTop + i * (rowH + gap);
                RectF r = new RectF(inner.left, top, inner.right, top + rowH);
                fillRound(c, r, dp(10f), 0x14FFFFFF);
                strokeRound(c, r, dp(10f), Math.max(1f, dp(0.7f)),
                        0x1BFFFFFF);
                float iconSize = Math.min(dp(30f), rowH - dp(8f));
                drawAppIcon(c, r.left + dp(8f) + iconSize * 0.5f,
                        r.centerY(), iconSize, "program", programC1[ci],
                        programC2[ci], false, p.id);
                float textL = r.left + iconSize + dp(16f);
                styleText(10.5f, C_TEXT, medium, Paint.Align.LEFT);
                float btnPad = dp(13f);
                float btnPinW = Math.max(dp(70f),
                        tp.measureText("Pin to desktop") + btnPad * 2f);
                float btnOpenW = Math.max(dp(70f),
                        tp.measureText("Open site") + btnPad * 2f);
                float btnH = Math.min(dp(25f), rowH - dp(8f));
                float pinR = r.right - dp(8f);
                float pinL = pinR - btnPinW;
                float openR = pinL - dp(6f);
                float openL = openR - btnOpenW;
                float textW = Math.max(dp(80f), openL - textL - dp(8f));
                textEllipsis(c, p.name, textL, r.top + dp(16f), textW, 12f,
                        C_TEXT, bold, Paint.Align.LEFT);
                String line2 = p.vendor + "  •  " + p.category + "  •  "
                        + p.license;
                textEllipsis(c, line2, textL, r.top + dp(30f), textW, 8.8f,
                        C_DIM, regular, Paint.Align.LEFT);
                if (rowH >= dp(45f)) {
                    textEllipsis(c, p.notes + "  (SHA-256 not pinned)",
                            textL, r.top + dp(42f), textW, 8.2f, C_DIM2,
                            regular, Paint.Align.LEFT);
                }
                RectF open = new RectF(openL, r.centerY() - btnH * 0.5f,
                        openR, r.centerY() + btnH * 0.5f);
                drawPillButton(c, open, "Open site", false, true);
                addHit(open, "program_open", i, null);
                RectF pin = new RectF(pinL, r.centerY() - btnH * 0.5f, pinR,
                        r.centerY() + btnH * 0.5f);
                drawPillButton(c, pin, pinned.contains(p.id) ? "Pinned"
                        : "Pin to desktop", pinned.contains(p.id), true);
                addHit(pin, "program_pin", i, null);
            }
        }

        void handleProgramHit(Hit h) {
            if (h.index < 0 || h.index >= programs.size()) return;
            ProgramEntry p = programs.get(h.index);
            if ("program_open".equals(h.kind)) {
                if (p.officialUrl.startsWith("https://")) {
                    host.logShell("shell: open official page " + p.id);
                    host.openUrl(p.officialUrl);
                }
            } else if ("program_pin".equals(h.kind)) {
                togglePinnedProgram(p.id);
            }
        }

        // ---------------------------------------------------------------
        // Dialog
        // ---------------------------------------------------------------

        void showDialog(String title, String body, String primaryLabel,
                        String primaryAction, String secondaryLabel) {
            dialog = new DialogState(title, body, primaryLabel, primaryAction,
                    secondaryLabel);
            syncSearchEditState();
            invalidate();
        }

        void handleDialogAction(String action) {
            DialogState d = dialog;
            if (d == null) return;
            dialog = null;
            if ("open_setup".equals(action)) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_SETUP);
                return;
            }
            if ("open_programs".equals(action)) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_PROGRAMS);
                return;
            }
            if (d.primaryAction != null && !"close".equals(d.primaryAction)
                    && action.equals(d.primaryAction)) {
                // future actions
            }
            syncSearchEditState();
            invalidate();
        }

        void drawDialog(Canvas c) {
            DialogState d = dialog;
            if (d == null) return;
            fillRect(c, 0, 0, W, H, 0xAA03050C);
            float pad = dp(20f);
            float cardW = Math.min(dp(560f), W - insetL - insetR - dp(32f));
            float innerW = cardW - pad * 2f;
            float titleSize = 17f;
            TextPaint titlePaint = new TextPaint(Paint.ANTI_ALIAS_FLAG
                    | Paint.SUBPIXEL_TEXT_FLAG);
            titlePaint.setTypeface(bold);
            titlePaint.setTextSize(spx(titleSize));
            titlePaint.setColor(C_TEXT);
            titlePaint.setLetterSpacing(0f);
            StaticLayout titleLayout = new StaticLayout(d.title, titlePaint,
                    Math.max(1, Math.round(innerW)),
                    Layout.Alignment.ALIGN_NORMAL, 1f, 0f, false);
            StaticLayout bodyLayout = makeLayout(d.body, innerW, 11.2f, C_DIM);
            float btnH = dp(32f);
            float gap = dp(10f);
            float cardH = pad + titleLayout.getHeight() + dp(8f)
                    + bodyLayout.getHeight() + dp(16f) + btnH + pad * 0.8f;
            float maxH = H - insetT - insetB - dp(28f);
            if (cardH > maxH) cardH = maxH;
            float left = (W - cardW) * 0.5f;
            float top = insetT + (H - insetT - insetB - cardH) * 0.5f;
            dialogCard.set(left, top, left + cardW, top + cardH);
            fillRound(c, left + dp(3f), top + dp(6f), left + cardW + dp(3f),
                    top + cardH + dp(6f), dp(18f), 0x66000000);
            resetShape();
            sp.setShader(new LinearGradient(left, top, left + cardW,
                    top + cardH, new int[]{0xFC232740, 0xFC151929}, null,
                    Shader.TileMode.CLAMP));
            c.drawRoundRect(dialogCard, dp(18f), dp(18f), sp);
            strokeRound(c, dialogCard, dp(18f), Math.max(1f, dp(1f)),
                    0x40FFFFFF);
            fillRound(c, left + pad, top + dp(1f), left + dp(76f),
                    top + dp(4f), dp(1.5f), C_ACCENT);
            c.save();
            c.translate(left + pad, top + pad);
            titleLayout.draw(c);
            c.translate(0, titleLayout.getHeight() + dp(8f));
            c.clipRect(0, 0, innerW, Math.max(0f, cardH - pad * 2f
                    - titleLayout.getHeight() - btnH - dp(22f)));
            bodyLayout.draw(c);
            c.restore();

            float btnY = top + cardH - pad - btnH + dp(2f);
            float primaryW = d.primaryLabel == null ? 0f
                    : measure(d.primaryLabel, 10.5f, medium) + dp(34f);
            float secondaryW = d.secondaryLabel == null ? 0f
                    : measure(d.secondaryLabel, 10.5f, medium) + dp(32f);
            if (d.primaryLabel != null) {
                RectF pr = new RectF(left + cardW - pad - primaryW, btnY,
                        left + cardW - pad, btnY + btnH);
                drawPillButton(c, pr, d.primaryLabel, true, true);
                addHit(pr, "dialog_btn", 0, d.primaryAction == null ? "close"
                        : d.primaryAction);
                if (d.secondaryLabel != null) {
                    RectF sr = new RectF(pr.left - dp(8f) - secondaryW, btnY,
                            pr.left - dp(8f), btnY + btnH);
                    drawPillButton(c, sr, d.secondaryLabel, false, true);
                    addHit(sr, "dialog_btn", 0, "close");
                }
            } else if (d.secondaryLabel != null) {
                RectF sr = new RectF(left + cardW - pad - secondaryW, btnY,
                        left + cardW - pad, btnY + btnH);
                drawPillButton(c, sr, d.secondaryLabel, true, true);
                addHit(sr, "dialog_btn", 0, "close");
            }
        }

        // ---------------------------------------------------------------
        // Shortcut / entry actions
        // ---------------------------------------------------------------

        void performShortcut(Shortcut s) {
            if (s == null) return;
            if ("files".equals(s.action)) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_FILES);
            } else if ("terminal".equals(s.action)) {
                honestM3Prompt("Terminal / Shell");
            } else if ("setup".equals(s.action)) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_SETUP);
            } else if ("programs".equals(s.action)) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_PROGRAMS);
            } else if ("settings".equals(s.action)) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_SETTINGS);
            } else if ("trash".equals(s.action)) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_TRASH);
            } else if (s.action != null && s.action.startsWith("program:")) {
                honestM3Prompt(s.label);
            } else {
                honestM3Prompt(s.label);
            }
        }

        void performEntry(AppEntry e) {
            if (e == null) return;
            switch (e.action) {
                case "files":
                    panelBackScreen = SCREEN_DESKTOP;
                    goScreen(SCREEN_FILES);
                    return;
                case "editor":
                    honestM3Prompt("Text Editor");
                    return;
                case "terminal":
                    honestM3Prompt("Terminal");
                    return;
                case "monitor":
                    goScreen(SCREEN_HOME);
                    return;
                case "registry":
                    panelBackScreen = SCREEN_DESKTOP;
                    goScreen(SCREEN_SETTINGS);
                    return;
                case "setup":
                    panelBackScreen = SCREEN_DESKTOP;
                    goScreen(SCREEN_SETUP);
                    return;
                case "programs":
                    panelBackScreen = SCREEN_DESKTOP;
                    goScreen(SCREEN_PROGRAMS);
                    return;
                case "settings":
                    panelBackScreen = SCREEN_DESKTOP;
                    goScreen(SCREEN_SETTINGS);
                    return;
                case "trash":
                    panelBackScreen = SCREEN_DESKTOP;
                    goScreen(SCREEN_TRASH);
                    return;
                case "report":
                    showDeviceReportDialog();
                    return;
                case "guide":
                    showDialog("Quick guide",
                            "Start button: open the rounded Start menu with live search.\nMenu (≡): Quick Actions with Trackpad Mouse Mode, 100–350% Display Scaling, Setup & Updates, Performance HUD (off by default) and Exit.\nTask View: Home overview with live device checks.\nLong-press a desktop shortcut: context menu with Open, Properties and Dismiss.\n\nOriginal Android Canvas shell. No Microsoft icons or wallpapers, and no copied PocketNT GPL-3.0 code. M3 stays Blocked until real ARM64 phone .exe stdout.",
                            "Close", "close", null);
                    return;
                case "saf":
                    host.startSafPicker();
                    return;
                default:
                    honestM3Prompt(e.label);
            }
        }

        void honestM3Prompt(String appName) {
            boolean bundle = "1".equals(info("m3_bundle", "0"));
            boolean staged = bundle && "1".equals(info("m3_runtime", "0"));
            String body;
            if (!bundle) {
                body = "The M3 bundle is not installed in app-private storage.\n\nOpen Setup & Checks and run M3 bootstrap after placing proton-11.0-3-arm64ec.wcp in the app-private m3-bundle/ folder. Desktop apps stay unavailable until the runtime is staged.";
            } else if (!staged) {
                body = "The M3 bundle archive is present, but runtime/prefix files are not staged yet.\n\nOpen Setup & Checks and run M3 bootstrap. Launch stays Blocked until a real ARM64 phone proves x64/i386 .exe stdout.";
            } else {
                body = "M3 runtime files are staged. Launch stays Blocked until a real ARM64 phone run proves x64 and i386 Windows .exe stdout.\n\nNo Windows output is faked. Connect Setup & Checks for live status.";
            }
            showDialog(appName + " — M3 launch contract", body,
                    "Open Setup & Checks", "open_setup", "Close");
        }

        void showDeviceReportDialog() {
            String page = info("page", "0") + " B"
                    + ("1".equals(info("shim", "0")) ? " (16 KB shim needed)"
                    : "");
            String gpu = info("gpu_family", "unknown") + " / "
                    + info("vk_status", "checking") + "\n"
                    + info("driver", "driver unknown") + " • "
                    + info("provider", "provider ?");
            long freeMb = (long) infoInt("storage_free_mb", 0);
            long totalMb = (long) infoInt("storage_total_mb", 0);
            String storage = totalMb > 0
                    ? String.format(Locale.US, "%.1f GB free of %.1f GB",
                            freeMb / 1024f, totalMb / 1024f)
                    : "not reported";
            String body = "CPU: " + info("abi", "?") + " "
                    + info("bits", "?") + "-bit • gate "
                    + info("cpu_gate", "n/a") + "\n"
                    + "Page size: " + page + "\nGPU / Vulkan: " + gpu + "\n"
                    + "Storage: " + storage + "\n"
                    + "SAF D:: " + info("d_label", "Not mapped") + "\n"
                    + "Battery: " + (batteryPct >= 0 ? batteryPct + "%" : "n/a")
                    + " • Thermal: " + thermalText(thermalStatus) + "\n"
                    + "Network: " + networkName + "\n"
                    + "M3: " + info("m3_status", "M3 BUNDLE MISSING") + "\n"
                    + "Version: " + info("version", "0.1.1-alpha");
            showDialog("Device report", body, "Open Setup & Checks",
                    "open_setup", "Close");
        }

        void handleHomeHit(Hit h) {
            String action = h.kind.substring("home_".length());
            if ("desktop".equals(action)) {
                goScreen(SCREEN_DESKTOP);
            } else if ("setup".equals(action)) {
                panelBackScreen = SCREEN_HOME;
                goScreen(SCREEN_SETUP);
            } else if ("programs".equals(action)) {
                panelBackScreen = SCREEN_HOME;
                goScreen(SCREEN_PROGRAMS);
            } else if ("files".equals(action)) {
                panelBackScreen = SCREEN_HOME;
                goScreen(SCREEN_FILES);
            } else if ("saf".equals(action)) {
                host.startSafPicker();
            }
        }
    }
}
