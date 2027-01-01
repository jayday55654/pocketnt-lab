package com.pocketnt.lab;

import android.animation.ValueAnimator;
import android.content.ContentResolver;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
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
import android.view.InputDevice;
import android.view.KeyEvent;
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
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.RandomAccessFile;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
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
        void openInAppBrowser(String url);
        void exitShell();
        void logShell(String msg);
        void setShellSafeMode(boolean on);
        String getSafTreeUri();
        void startSafFilePicker(String kind);
        String getBootstrapReport();
        String launchM3(String exePath);
        String pollM3Launch();
        String getProbeInfo();
        String gamepadKey(int keycode, boolean down);
        String gamepadAxis(int axis, float value);
        int trackpadEvent(int action, int pointers, float x, float y,
                          float x2, float y2, long timeMs);
        void requestPinShortcut(String id, String label, String exePath);
        void requestOwnWindow(String exePath);
        void openWith(String path, String contentUri, String name);
        void openWebPage(String url, String title);
    }

    public static final int SCREEN_SPLASH = 0;
    public static final int SCREEN_DESKTOP = 1;
    public static final int SCREEN_HOME = 2;
    public static final int SCREEN_SETUP = 3;
    public static final int SCREEN_PROGRAMS = 4;
    public static final int SCREEN_SETTINGS = 5;
    public static final int SCREEN_TRASH = 6;
    public static final int SCREEN_FILES = 7;
    public static final int SCREEN_TERMINAL = 8;
    public static final int SCREEN_LAUNCHLOG = 9;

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
    private BrowserOverlay browserOverlay;
    private RectF browserOverlayRect = null;
    private final EditText searchEdit;
    private final EditText fileSearchEdit;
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

        fileSearchEdit = new EditText(context);
        fileSearchEdit.setBackground(null);
        fileSearchEdit.setHint("Search C: and D: files…");
        fileSearchEdit.setHintTextColor(0xFFB3BCD4);
        fileSearchEdit.setTextColor(C_TEXT);
        fileSearchEdit.setTextSize(12.5f);
        fileSearchEdit.setSingleLine(true);
        fileSearchEdit.setGravity(Gravity.CENTER_VERTICAL);
        fileSearchEdit.setPadding(Math.round(canvas.dp(28f)), 0,
                Math.round(canvas.dp(10f)), 0);
        fileSearchEdit.setInputType(InputType.TYPE_CLASS_TEXT
                | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        fileSearchEdit.setImeOptions(EditorInfo.IME_ACTION_SEARCH
                | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        fileSearchEdit.setTypeface(Typeface.create("sans-serif",
                Typeface.NORMAL));
        fileSearchEdit.setHighlightColor(0x558C7BFF);
        fileSearchEdit.setVisibility(GONE);
        fileSearchEdit.addTextChangedListener(new TextWatcher() {
            @Override
            public void beforeTextChanged(CharSequence s, int start, int count,
                                          int after) {}

            @Override
            public void onTextChanged(CharSequence s, int start, int before,
                                      int count) {}

            @Override
            public void afterTextChanged(Editable s) {
                canvas.setFileSearchQuery(s == null ? "" : s.toString());
            }
        });
        fileSearchEdit.setOnEditorActionListener(
                new TextView.OnEditorActionListener() {
            @Override
            public boolean onEditorAction(TextView v, int actionId,
                                          android.view.KeyEvent event) {
                hideKeyboard();
                return true;
            }
        });
        addView(fileSearchEdit, new LayoutParams(LayoutParams.MATCH_PARENT,
                LayoutParams.MATCH_PARENT));

        browserOverlay = new BrowserOverlay(context,
                new BrowserOverlay.Callbacks() {
                    @Override
                    public void onBrowserLog(String msg) {
                        host.logShell(msg == null ? "" : msg);
                        canvas.appendConsole(msg == null ? "" : msg);
                    }

                    @Override
                    public void onBrowserExternalIntentBlocked(String scheme) {
                        host.logShell("browser: external_intent=0 blocked_scheme="
                                + scheme);
                    }

                    @Override
                    public void onBrowserDownloadAction(String path,
                                                        String fileName) {
                        if (path == null || path.isEmpty()) return;
                        if (canvas.isWindowsExeName(fileName)) {
                            canvas.launchExe(path, fileName);
                        } else {
                            long size = new File(path).length();
                            String label = fileName == null || fileName.isEmpty()
                                    ? new File(path).getName() : fileName;
                            canvas.showInfoDialog("Browser download",
                                    label + " saved to app-private downloads/ ("
                                            + ShellFiles.formatSize(size)
                                            + ").\n\nUse Files or File Search to open it. .exe/.msi files use the gated M3 launch flow.",
                                    "Close");
                        }
                    }
                });
        browserOverlay.setVisibility(GONE);
        addView(browserOverlay, new LayoutParams(LayoutParams.MATCH_PARENT,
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

    public void onSafResult(boolean mapped, String label, String treeUri) {
        canvas.applySafMapping(mapped, label, treeUri);
    }

    public void onSafFilePicked(String kind, String uri) {
        canvas.startSafImport(kind, uri);
    }

    public void onSafImportFailed(String kind, String reason) {
        canvas.onImportFailed(kind, reason);
    }

    public void onPinShortcutResult(boolean ok, String msg) {
        canvas.note("pin_shortcut " + (ok ? "requested" : "failed") + ": "
                + msg);
        if (!ok) {
            canvas.showInfoDialog("Add to Home screen", msg, "Close");
        }
        canvas.invalidate();
    }

    public void openWindowByName(String name) {
        canvas.postOpenWindowByName(name);
    }

    public void openInAppBrowser(String url) {
        final String target = url;
        post(new Runnable() {
            @Override
            public void run() {
                canvas.openBrowser(target);
            }
        });
    }

    public void launchExeFromShortcut(String exePath) {
        canvas.postLaunchExe(exePath, exePath);
    }

    public void onWebDownloadCaptured(String url, String fileName) {
        canvas.startWebDownload(url, fileName);
    }

    public void handleBackKey() {
        if (canvas.handleBrowserBackKey()) return;
        if (canvas.handleBack()) return;
        host.exitShell();
    }

    public void handleMenuKey() {
        canvas.handleMenuKey();
    }

    public void handleAltTab(boolean shift) {
        canvas.cycleAltTab(shift);
    }

    public void handleGamepadKey(int keycode, boolean down) {
        canvas.onGamepadKey(keycode, down);
    }

    public boolean handleGamepadMotion(MotionEvent event) {
        return canvas.onGamepadMotion(event);
    }

    public void handleHardwareRightClick(float x, float y) {
        canvas.handleMouseRightClick(x, y);
    }

    private void hideKeyboard() {
        try {
            InputMethodManager imm = (InputMethodManager) getContext()
                    .getSystemService(Context.INPUT_METHOD_SERVICE);
            if (imm != null) {
                if (searchEdit.getWindowToken() != null) {
                    imm.hideSoftInputFromWindow(searchEdit.getWindowToken(), 0);
                }
                if (fileSearchEdit.getWindowToken() != null) {
                    imm.hideSoftInputFromWindow(
                            fileSearchEdit.getWindowToken(), 0);
                }
            }
        } catch (Exception ignored) {
        }
        searchEdit.clearFocus();
        fileSearchEdit.clearFocus();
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
        boolean fileVisible = canvas.fileSearchFieldVisible();
        if (fileVisible) {
            if (fileSearchEdit.getVisibility() != VISIBLE) {
                fileSearchEdit.setVisibility(VISIBLE);
                requestLayout();
            }
        } else {
            if (fileSearchEdit.getVisibility() != GONE) {
                fileSearchEdit.clearFocus();
                fileSearchEdit.setVisibility(GONE);
                requestLayout();
            }
        }
    }

    private void focusFileSearchEdit() {
        if (fileSearchEdit.getVisibility() != VISIBLE) return;
        fileSearchEdit.post(new Runnable() {
            @Override
            public void run() {
                fileSearchEdit.requestFocus();
                fileSearchEdit.setSelection(fileSearchEdit.getText().length());
                try {
                    InputMethodManager imm = (InputMethodManager) getContext()
                            .getSystemService(Context.INPUT_METHOD_SERVICE);
                    if (imm != null) {
                        imm.showSoftInput(fileSearchEdit,
                                InputMethodManager.SHOW_IMPLICIT);
                    }
                } catch (Exception ignored) {
                }
            }
        });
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
        positionBrowserOverlay();
    }

    private void positionSearchEdit() {
        if (searchEdit.getVisibility() == VISIBLE) {
            positionEditIn(searchEdit, canvas.getSearchBounds());
        }
        if (fileSearchEdit.getVisibility() == VISIBLE) {
            positionEditIn(fileSearchEdit, canvas.getFileSearchBounds());
        }
    }

    private void updateBrowserOverlay(RectF r) {
        browserOverlayRect = r == null ? null : new RectF(r);
        positionBrowserOverlay();
    }

    private void positionBrowserOverlay() {
        if (browserOverlay == null) return;
        RectF r = browserOverlayRect;
        if (r == null) {
            if (browserOverlay.getVisibility() != GONE) {
                browserOverlay.setVisibility(GONE);
            }
            return;
        }
        int l = Math.round(r.left);
        int t = Math.round(r.top);
        int w = Math.round(r.width());
        int h = Math.round(r.height());
        LayoutParams lp = (LayoutParams) browserOverlay.getLayoutParams();
        if (lp == null) {
            lp = new LayoutParams(w, h);
            browserOverlay.setLayoutParams(lp);
        }
        if (lp.leftMargin != l || lp.topMargin != t || lp.width != w
                || lp.height != h) {
            lp.leftMargin = l;
            lp.topMargin = t;
            lp.width = w;
            lp.height = h;
            browserOverlay.setLayoutParams(lp);
        }
        if (browserOverlay.getVisibility() != VISIBLE) {
            browserOverlay.setVisibility(VISIBLE);
        }
    }

    private void positionEditIn(EditText edit, RectF r) {
        if (r == null) return;
        int l = Math.round(r.left);
        int t = Math.round(r.top);
        int w = Math.round(r.width());
        int h = Math.round(r.height());
        LayoutParams lp = (LayoutParams) edit.getLayoutParams();
        if (lp == null) return;
        if (lp.leftMargin != l || lp.topMargin != t || lp.width != w
                || lp.height != h) {
            lp.leftMargin = l;
            lp.topMargin = t;
            lp.width = w;
            lp.height = h;
            edit.setLayoutParams(lp);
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
        if (browserOverlay != null) browserOverlay.destroy();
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
        final boolean badge;

        Shortcut(String id, String label, String icon, String action, int c1,
                 int c2, String programId) {
            this(id, label, icon, action, c1, c2, programId, false);
        }

        Shortcut(String id, String label, String icon, String action, int c1,
                 int c2, String programId, boolean badge) {
            this.id = id;
            this.label = label;
            this.icon = icon;
            this.action = action;
            this.c1 = c1;
            this.c2 = c2;
            this.programId = programId;
            this.badge = badge;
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
        String group = "";
        String category = "";
        String officialUrl = "";
        String downloadUrl = "";
        String license = "";
        String notes = "";
        String sha256 = "";
        long sizeBytes = 0;
    }

    private static class DialogState {
        final String title;
        final String body;
        final String primaryLabel;
        final String primaryAction;
        final String secondaryLabel;
        final String secondaryAction;

        DialogState(String title, String body, String primaryLabel,
                    String primaryAction, String secondaryLabel) {
            this(title, body, primaryLabel, primaryAction, secondaryLabel,
                    "close");
        }

        DialogState(String title, String body, String primaryLabel,
                    String primaryAction, String secondaryLabel,
                    String secondaryAction) {
            this.title = title;
            this.body = body;
            this.primaryLabel = primaryLabel;
            this.primaryAction = primaryAction;
            this.secondaryLabel = secondaryLabel;
            this.secondaryAction = secondaryAction;
        }
    }

    private static class WinInfo {
        final String id;
        final String title;
        final String icon;
        final int c1;
        final int c2;
        final RectF rect = new RectF();
        boolean placed = false;
        boolean open = false;
        boolean minimized = false;
        boolean maximized = false;

        WinInfo(String id, String title, String icon, int c1, int c2) {
            this.id = id;
            this.title = title;
            this.icon = icon;
            this.c1 = c1;
            this.c2 = c2;
        }
    }

    private static class DownloadJob {
        String state = "idle";
        int pct = 0;
        long received = 0;
        long total = 0;
        String message = "";
        String path = "";
    }

    private static class SearchItem {
        String name = "";
        String path = "";
        long size = -1;
        long modified = 0;
        boolean dir = false;
        boolean windowsExecutable = false;
        String kind = "c"; /* "c" app-private drive_c or "d" SAF tree */
        File file = null;
        String contentUri = "";
        String docId = "";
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
        final RectF tpSpeedTrackRect = new RectF();
        final RectF settingsTpSpeedTrackRect = new RectF();
        final RectF fileSearchRect = new RectF();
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
        int pointerSpeed = 100;
        boolean capturedMouse = false;
        boolean oneFingerDraws = true;
        boolean rtl = false;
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
        boolean probeInFlight = false;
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

        // ---- Floating windows (v0.2.1-alpha; kept in v0.3.1-alpha) ----
        final ArrayList<WinInfo> windows = new ArrayList<>();
        String focusedWindow = "";
        String dragWinId = null;
        float dragOffX = 0f;
        float dragOffY = 0f;
        String resizeWinId = null;
        float resizeStartW = 0f;
        float resizeStartH = 0f;
        float resizeStartX = 0f;
        float resizeStartY = 0f;
        boolean contextDesktop = false;
        String pendingWindow = null;
        boolean windowsPlaced = false;
        boolean altTabVisible = false;
        String altTabId = "";
        String lastGridLog = "";
        final Map<String, String> lastShortcutLog = new HashMap<>();
        String lastTaskbarLog = "";
        String lastQuickMenuLog = "";
        String lastTrackpadLog = "";
        final Runnable hideAltTabRunnable = new Runnable() {
            @Override
            public void run() {
                altTabVisible = false;
                altTabId = "";
                invalidate();
            }
        };

        // ---- Terminals / logs ----
        final ArrayList<String> consoleLines = new ArrayList<>();
        final ArrayList<String> launchLines = new ArrayList<>();
        String launchStatus = "No launch yet";
        String launchDetail = "";
        String launchLogPath = "";
        long launchLogOffset = 0L;
        boolean launchRunning = false;
        int launchExitCode = Integer.MIN_VALUE;
        boolean launchHasExit = false;
        int consoleScroll = 0;
        final Runnable launchPollRunnable = new Runnable() {
            @Override
            public void run() {
                pollLaunch();
            }
        };

        // ---- Files (C: app-private, D: SAF tree) ----
        boolean filesInit = false;
        File cRoot = null;
        File cCurrent = null;
        final ArrayList<File> cStack = new ArrayList<>();
        final ArrayList<ShellFiles.Entry> cEntries = new ArrayList<>();
        int cScroll = 0;
        int cLastMaxRows = 1;
        String dTreeUri = "";
        String dRootDocId = "";
        final ArrayList<String> dDocStack = new ArrayList<>();
        final ArrayList<ShellFiles.Entry> dEntries = new ArrayList<>();
        int dScroll = 0;
        int dLastMaxRows = 1;
        boolean dLoading = false;
        String dError = "";
        int dGen = 0;

        // ---- Get Programs downloads ----
        ProgramDownloader downloader = null;

        // ---- M3 runtime downloader (v0.3.1-alpha) ----
        RuntimeDownloader runtimeDownloader = null;
        RuntimeDownloader.Manifest runtimeManifest = null;
        boolean runtimeManifestLogged = false;
        String runtimeState = "idle";
        String runtimeMessage =
                "3 pinned parts • SHA-256 checked before move • no bundled binaries";
        String runtimeFileName = "";
        int runtimeFileIndex = 0;
        int runtimeFileCount = 4;
        long runtimeReceived = 0L;
        long runtimeTotal = 0L;
        int runtimePct = 0;
        boolean runtimeSetupRunning = false;
        boolean advancedSetupOpen = false;
        String lastSetupLogBtn = "";
        String runtimeDetail = "";
        String runtimeRecoveryLabel = "Retry";
        String runtimeRecoveryAction = "setup_runtime_download";
        int runtimeStep = 1;
        int runtimeSteps = 3;
        String webDownloadText = "";
        int webDownloadPct = 0;
        boolean webDownloadActive = false;
        boolean filesDownloadsView = false;
        int dlScroll = 0;
        int dlLastMaxRows = 1;
        final ArrayList<File> dlEntries = new ArrayList<>();
        String pendingInstallId = "";
        String pendingWebUrl = "";
        String pendingWebName = "";
        final Map<String, DownloadJob> downloads = new HashMap<>();
        boolean downloadedScanned = false;
        int programScroll = 0;
        int programMaxScroll = 0;
        final ArrayList<Object> programRows = new ArrayList<>();
        final Map<String, String> lastProgramOpenLog = new HashMap<>();

        // ---- Start menu all-apps list ----
        final ArrayList<AppEntry> allApps = new ArrayList<>();
        final ArrayList<AppEntry> visibleApps = new ArrayList<>();
        boolean allAppsStale = true;
        final ArrayList<AppEntry> recentCombined = new ArrayList<>();
        int startAppsScroll = 0;
        int startAppsLastMaxRows = 1;

        // ---- File Search (drive_c + SAF D: index) ----
        final ArrayList<SearchItem> searchIndex = new ArrayList<>();
        final ArrayList<SearchItem> searchResults = new ArrayList<>();
        String fileSearchQuery = "";
        int searchSortCol = 0;
        boolean searchSortAsc = true;
        int searchScroll = 0;
        int searchLastMaxRows = 1;
        int searchMaxScroll = 0;
        boolean searchIndexing = false;
        boolean searchIndexStale = true;
        int searchGen = 0;
        int searchCcount = 0;
        int searchDcount = 0;
        String searchStatus = "Not indexed";
        final SimpleDateFormat searchDateFmt =
                new SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.US);

        // ---- SAF import (wcp / exe) ----
        boolean importBusy = false;
        int importPct = 0;
        String importKind = "";
        String importStage = "Idle";
        String importDetail = "No import running";

        // ---- Live diagnostics / controller ----
        final Map<String, String> probe = new HashMap<>();
        long lastProbeAt = 0L;
        Map<String, String> padInfo = new HashMap<>();
        int padEvents = 0;
        String padLast = "none";

        // ---- Trackpad mouse mode ----
        float pointerX = -1f;
        float pointerY = -1f;
        int tpMode = 0;
        boolean tpGesture = false;
        float tpLastX = 0f;
        float tpLastY = 0f;
        float tpDownX = 0f;
        float tpDownY = 0f;
        float tpStartDist = 0f;
        int tpStartScale = 100;
        float tpLastMidY = 0f;
        boolean tpMoved = false;
        boolean tpLongFired = false;
        float tpRippleX = -1f;
        float tpRippleY = -1f;
        long tpRippleAt = 0L;
        String tpLastEvent = "";
        final Runnable tpLongPressRunnable = new Runnable() {
            @Override
            public void run() {
                if (tpMode != 1 || tpMoved || tpLongFired) return;
                tpLongFired = true;
                tpLastEvent = "right-click";
                ripple(pointerX, pointerY);
                Hit hit = findHit(pointerX, pointerY);
                if (hit != null && "shortcut".equals(hit.kind)) {
                    contextShortcut = hit.index;
                    contextAnchor.set(hit.r);
                    contextDesktop = false;
                } else {
                    contextShortcut = -1;
                    contextDesktop = true;
                    contextAnchor.set(pointerX, pointerY, pointerX, pointerY);
                }
                contextX = pointerX;
                contextY = pointerY;
                host.trackpadEvent(2, 1, pointerX, pointerY, pointerX, pointerY,
                        SystemClock.uptimeMillis());
                note("trackpad right-click at " + Math.round(pointerX) + ","
                        + Math.round(pointerY));
                if (Build.VERSION.SDK_INT >= 26) {
                    performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
                }
                invalidate();
            }
        };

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
                syncSearchEditState();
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
            downloader = new ProgramDownloader(context);
            runtimeDownloader = new RuntimeDownloader(context);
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
            pinnedEntries.add(new AppEntry("Files", "C: and Downloads",
                    "files", "files", 0xFF3D7DFF, 0xFF4FD6F0));
            pinnedEntries.add(new AppEntry("Chrome", "Browser for Windows apps",
                    "chrome", "chrome", 0xFF2D6CB5, 0xFFFFC266));
            pinnedEntries.add(new AppEntry("Terminal", "Shell and logs",
                    "terminal", "terminal", 0xFF1E8E6E, 0xFF57D68D));
            pinnedEntries.add(new AppEntry("Task Monitor", "Device overview",
                    "monitor", "monitor", 0xFF2D6CB5, 0xFF58D7EB));
            pinnedEntries.add(new AppEntry("Programs", "Install and open apps",
                    "programs", "programs", 0xFFE8613C, 0xFFFFB05C));
            pinnedEntries.add(new AppEntry("Setup", "Set up Windows apps",
                    "setup", "setup", 0xFF6C5CE7, 0xFFB388FF));
            pinnedEntries.add(new AppEntry("Settings", "Display, input and About",
                    "settings", "settings", 0xFF3E6DD6, 0xFF7A8CFF));
            pinnedEntries.add(new AppEntry("Text Editor", "Notes and config",
                    "editor", "editor", 0xFF6C5CE7, 0xFFB388FF));

            recentEntries.add(new AppEntry("Device report", "Live checks summary",
                    "monitor", "report", 0xFF2D6CB5, 0xFF58D7EB));
            recentEntries.add(new AppEntry("Install Any .exe / .msi",
                    "Use the same one-tap pipeline", "download", "installany",
                    0xFF2E7D6A, 0xFF6FE39A));
            recentEntries.add(new AppEntry("Downloads", "Downloaded installers",
                    "download", "downloads", 0xFF3D7DFF, 0xFF4FD6F0));
            recentEntries.add(new AppEntry("Get Programs", "Official HTTPS only",
                    "programs", "programs", 0xFFE8613C, 0xFFFFB05C));
            recentEntries.add(new AppEntry("Quick guide", "How to get around",
                    "editor", "guide", 0xFF6C5CE7, 0xFFB388FF));
            recentEntries.add(new AppEntry("Launch Log", "M3 output and exit code",
                    "monitor", "launchlog", 0xFF2D6CB5, 0xFF58D7EB));
            recentEntries.add(new AppEntry("File Search", "Fast C: and D: lookup",
                    "search", "search", 0xFF2D6CB5, 0xFF58D7EB));
        }

        boolean isWindowsExeName(String name) {
            String lower = name == null ? "" : name.toLowerCase(Locale.US);
            return lower.endsWith(".exe") || lower.endsWith(".msi");
        }

        void scanDriveCApps(File dir, int depth) {
            if (dir == null || depth > 2) return;
            File[] list = dir.listFiles();
            if (list == null) return;
            for (File f : list) {
                if (f == null || f.getName().startsWith(".")) continue;
                if (f.isDirectory()) {
                    scanDriveCApps(f, depth + 1);
                } else if (isWindowsExeName(f.getName())) {
                    allApps.add(new AppEntry(f.getName(), "C: app-private file",
                            "files", "exe:" + f.getAbsolutePath(),
                            0xFF3D7DFF, 0xFF4FD6F0));
                }
            }
        }

        void buildAllApps() {
            allApps.clear();
            allApps.add(new AppEntry("Files", "App-private C: and SAF D:",
                    "files", "files", 0xFF3D7DFF, 0xFF4FD6F0));
            allApps.add(new AppEntry("File Search",
                    "Index C: and D: • instant filter", "search", "search",
                    0xFF2D6CB5, 0xFF58D7EB));
            allApps.add(new AppEntry("Terminal / Shell",
                    "Shell contract and logs", "terminal", "terminal",
                    0xFF1E8E6E, 0xFF57D68D));
            allApps.add(new AppEntry("PowerShell-style Console",
                    "Console notes and launch output", "terminal", "ps",
                    0xFF1E8E6E, 0xFF57D68D));
            allApps.add(new AppEntry("Task Monitor", "Live device overview",
                    "monitor", "monitor", 0xFF2D6CB5, 0xFF58D7EB));
            allApps.add(new AppEntry("System Info", "Device report", "monitor",
                    "report", 0xFF2D6CB5, 0xFF58D7EB));
            allApps.add(new AppEntry("Registry / Config Viewer",
                    "Settings and profiles", "registry", "registry",
                    0xFFB5562D, 0xFFFFB05C));
            allApps.add(new AppEntry("Setup & Checks",
                    "Checks, runtime downloader and M3 gate", "setup",
                    "setup", 0xFF6C5CE7, 0xFFB388FF));
            allApps.add(new AppEntry("Get Programs",
                    "Official programs and installers", "programs", "programs",
                    0xFFE8613C, 0xFFFFB05C));
            allApps.add(new AppEntry("Chrome",
                    "Install or open the Chrome browser", "chrome", "chrome",
                    0xFF2D6CB5, 0xFFFFC266));
            allApps.add(new AppEntry("Install Any .exe / .msi",
                    "Pick a file and install it in one tap", "download",
                    "installany", 0xFF2E7D6A, 0xFF6FE39A));
            allApps.add(new AppEntry("Downloads",
                    "Downloaded installers ready to open", "download",
                    "downloads", 0xFF3D7DFF, 0xFF4FD6F0));
            allApps.add(new AppEntry("Run", "Launch a file from C: or D:",
                    "run", "run", 0xFF6C5CE7, 0xFFB388FF));
            allApps.add(new AppEntry("Diagnostics / Perf HUD",
                    "Corner performance overlay", "monitor", "hud",
                    0xFF2D6CB5, 0xFF58D7EB));
            allApps.add(new AppEntry("Cleanup / Cache Repair",
                    "Purge shader/runtime cache", "cleanup", "cleanup",
                    0xFF2E7D6A, 0xFF6FE39A));
            allApps.add(new AppEntry("Services / Status",
                    "M3, audio, network state", "monitor", "services",
                    0xFF2D6CB5, 0xFF58D7EB));
            allApps.add(new AppEntry("Remote / SSH Notes",
                    "OpenSSH and remote tips", "notes", "sshnotes",
                    0xFF6C5CE7, 0xFFB388FF));
            allApps.add(new AppEntry("Text Editor", "Notes and config",
                    "editor", "editor", 0xFF6C5CE7, 0xFFB388FF));
            allApps.add(new AppEntry("Launch Log",
                    "M3 output and exit code", "monitor", "launchlog",
                    0xFF2D6CB5, 0xFF58D7EB));
            allApps.add(new AppEntry("Settings", "Scale, HUD and input",
                    "settings", "settings", 0xFF3E6DD6, 0xFF7A8CFF));
            allApps.add(new AppEntry("Trash", "Safe cleanup bin", "trash",
                    "trash", 0xFFC24568, 0xFFFF7D94));
            loadPrograms();
            for (int i = 0; i < programs.size(); ++i) {
                ProgramEntry p = programs.get(i);
                int ci = i % programC1.length;
                DownloadJob job = downloads.get(p.id);
                String sub = (p.group == null || p.group.isEmpty()
                        ? "Official program" : p.group) + " • " + p.vendor;
                if (job != null && "verified".equals(job.state)) {
                    sub = "Installed • Ready to run";
                } else if (job != null && "downloading".equals(job.state)) {
                    sub = "Downloading " + job.pct + "%";
                }
                allApps.add(new AppEntry(p.name, sub, "program",
                        "program:" + p.id, programC1[ci], programC2[ci]));
            }
            if (cRoot != null) scanDriveCApps(cRoot, 0);
            Collections.sort(allApps, new Comparator<AppEntry>() {
                @Override
                public int compare(AppEntry a, AppEntry b) {
                    return a.label.compareToIgnoreCase(b.label);
                }
            });
        }

        // ---------------------------------------------------------------
        // File Search index (real drive_c + persisted SAF D:)
        // ---------------------------------------------------------------

        void initSearchWindow() {
            ensureFilesInit();
            if ((searchIndex.isEmpty() || searchIndexStale) && !searchIndexing) {
                refreshSearchIndex();
            }
        }

        void refreshSearchIndex() {
            searchIndexing = true;
            searchIndexStale = false;
            searchStatus = "Indexing…";
            final int gen = ++searchGen;
            final File root = cRoot != null ? cRoot
                    : ShellFiles.seedDriveC(getContext());
            final String tree = dTreeUri == null ? "" : dTreeUri;
            final String rootDoc = dRootDocId == null ? "" : dRootDocId;
            note("search index start c=1 d=" + (tree.isEmpty() ? 0 : 1));
            new Thread(new Runnable() {
                @Override
                public void run() {
                    final ArrayList<SearchItem> items = new ArrayList<>();
                    final int[] counts = new int[2];
                    scanCIndex(root, root, items, counts, 0);
                    if (tree.startsWith("content://") && !rootDoc.isEmpty()) {
                        scanDIndex(tree, rootDoc, "D:\\", items, counts, 0,
                                Uri.parse(tree));
                    }
                    post(new Runnable() {
                        @Override
                        public void run() {
                            if (gen != searchGen) return;
                            searchIndex.clear();
                            searchIndex.addAll(items);
                            searchCcount = counts[0];
                            searchDcount = counts[1];
                            searchIndexing = false;
                            searchStatus = "Indexed " + items.size()
                                    + " objects";
                            rebuildSearchResults();
                            note("search index count=" + items.size()
                                    + " c=" + counts[0] + " d=" + counts[1]);
                            syncSearchEditState();
                            invalidate();
                        }
                    });
                }
            }, "file-search-index").start();
            invalidate();
        }

        void scanCIndex(File root, File dir, ArrayList<SearchItem> out,
                        int[] counts, int depth) {
            if (dir == null || depth > 8 || out.size() >= 5000) return;
            String rootPath = root == null ? "" : root.getAbsolutePath();
            File[] list;
            try {
                list = dir.listFiles();
            } catch (Exception e) {
                return;
            }
            if (list == null) return;
            for (File f : list) {
                if (f == null || f.getName().startsWith(".")) continue;
                if (out.size() >= 5000) return;
                SearchItem it = new SearchItem();
                it.kind = "c";
                it.file = f;
                it.name = f.getName();
                it.dir = f.isDirectory();
                it.size = it.dir ? -1 : f.length();
                it.modified = f.lastModified();
                String abs = f.getAbsolutePath();
                String rel = abs.startsWith(rootPath)
                        ? abs.substring(rootPath.length()) : abs;
                rel = rel.replace(File.separatorChar, '\\');
                while (rel.startsWith("\\")) rel = rel.substring(1);
                it.path = "C:\\" + rel;
                it.windowsExecutable = !it.dir && isWindowsExeName(it.name);
                out.add(it);
                counts[0]++;
                if (it.dir) scanCIndex(root, f, out, counts, depth + 1);
            }
        }

        void scanDIndex(String tree, String docId, String basePath,
                        ArrayList<SearchItem> out, int[] counts, int depth,
                        Uri treeUri) {
            if (depth > 6 || out.size() >= 5000) return;
            try {
                List<ShellFiles.Entry> list = ShellFiles.listSaf(
                        getContext(), treeUri, docId);
                for (ShellFiles.Entry e : list) {
                    if (out.size() >= 5000) return;
                    SearchItem it = new SearchItem();
                    it.kind = "d";
                    it.name = e.name;
                    it.dir = e.dir;
                    it.size = e.dir ? -1 : e.size;
                    it.modified = e.modified;
                    it.docId = e.docId;
                    it.path = basePath + e.name;
                    try {
                        it.contentUri = DocumentsContract
                                .buildDocumentUriUsingTree(treeUri, e.docId)
                                .toString();
                    } catch (Exception ignored) {
                    }
                    it.windowsExecutable = !it.dir
                            && isWindowsExeName(it.name);
                    out.add(it);
                    counts[1]++;
                    if (it.dir) {
                        scanDIndex(tree, e.docId, it.path + "\\", out,
                                counts, depth + 1, treeUri);
                    }
                }
            } catch (Exception ignored) {
            }
        }

        void rebuildSearchResults() {
            searchResults.clear();
            String q = fileSearchQuery == null ? ""
                    : fileSearchQuery.trim().toLowerCase(Locale.US);
            for (SearchItem it : searchIndex) {
                if (q.isEmpty()
                        || it.name.toLowerCase(Locale.US).contains(q)
                        || it.path.toLowerCase(Locale.US).contains(q)) {
                    searchResults.add(it);
                }
            }
            final int col = searchSortCol;
            final boolean asc = searchSortAsc;
            Collections.sort(searchResults, new Comparator<SearchItem>() {
                @Override
                public int compare(SearchItem a, SearchItem b) {
                    int c;
                    if (col == 0) {
                        c = a.name.compareToIgnoreCase(b.name);
                        if (c == 0) c = a.path.compareToIgnoreCase(b.path);
                    } else if (col == 1) {
                        c = a.path.compareToIgnoreCase(b.path);
                    } else if (col == 2) {
                        c = Long.compare(a.size, b.size);
                    } else {
                        c = Long.compare(a.modified, b.modified);
                    }
                    return asc ? c : -c;
                }
            });
        }

        void setFileSearchQuery(String q) {
            fileSearchQuery = q == null ? "" : q;
            rebuildSearchResults();
            searchScroll = 0;
            invalidate();
        }

        RectF getFileSearchBounds() {
            WinInfo w = findWindow("search");
            if (w == null || W <= 0 || H <= 0) return null;
            RectF b = winBounds(w);
            float pad = dp(8f);
            float left = b.left + dp(2f) + pad;
            float top = b.top + winTitleH() + dp(2f) + pad;
            float right = b.right - dp(2f) - pad - dp(64f) - dp(6f);
            return new RectF(left, top, right, top + dp(28f));
        }

        boolean fileSearchFieldVisible() {
            if (screen != SCREEN_DESKTOP || !bootDone || dialog != null
                    || bootAuto || startMenuOpen || quickMenuOpen
                    || contextShortcut >= 0 || contextDesktop
                    || !"search".equals(focusedWindow)) {
                return false;
            }
            WinInfo w = findWindow("search");
            return w != null && w.open && !w.minimized;
        }

        int purgeDir(File dir, int depth) {
            if (dir == null || !dir.isDirectory() || depth > 8) return 0;
            int removed = 0;
            File[] list = dir.listFiles();
            if (list == null) return 0;
            for (File f : list) {
                if (f == null) continue;
                if (f.isDirectory()) {
                    removed += purgeDir(f, depth + 1);
                }
                try {
                    if (f.delete()) removed++;
                } catch (Exception ignored) {
                }
            }
            return removed;
        }

        void cleanupCaches() {
            int removed = 0;
            try {
                File base = new File(getContext().getFilesDir(),
                        "shader-cache");
                removed = purgeDir(base, 0);
                File marker = new File(base, "launch.marker");
                if (marker.exists()) marker.delete();
            } catch (Exception ignored) {
            }
            searchIndexStale = true;
            note("cleanup cache files=" + removed);
            showDialog("Cleanup",
                    "Removed " + removed
                            + " cached shader/runtime files from app-private shader-cache/.\n\nThe self-healing cache also quarantines corrupted cache files automatically after a failed start.",
                    "Close", "close", null);
        }

        void servicesStatusDialog() {
            String body = "M3: " + info("m3_status", "M3 BUNDLE MISSING")
                    + "\nAudio: " + kv(probe, "audio_backend", "?")
                    + " • integration " + kvInt(probe, "audio_integration", 0)
                    + "\nNetwork: " + networkName + " • "
                    + kv(probe, "net_status", "?")
                    + "\nActive DNS: "
                    + kv(probe, "net_active_dns_state", "NO ACTIVE DNS")
                    + (kv(probe, "net_active_dns", "").isEmpty() ? ""
                            : " (" + kv(probe, "net_active_dns", "") + ")")
                    + "\nVulkan: " + info("gpu_family", "unknown") + " • "
                    + info("vk_status", "?")
                    + "\nShell: " + info("version", "0.3.1-alpha");
            showDialog("Services / Status", body, "Open Setup & Checks",
                    "open_setup", "Close");
        }

        void sshNotesDialog() {
            String body = "Remote / SSH notes\n\n"
                    + "• OpenSSH for Windows is listed in Get Programs (official GitHub release page).\n"
                    + "• Get Programs downloads stay user-initiated, HTTPS only, with SHA-256 verification when an installer is pinned.\n"
                    + "• Network probe reports loopback TCP/UDP plus active network/VPN DNS servers from Android LinkProperties.\n"
                    + "• M3 stays Blocked until a real ARM64 phone proves x64/i386 .exe stdout.";
            showDialog("Remote / SSH Notes", body, "Open Get Programs",
                    "open_programs", "Close");
        }

        // ---------------------------------------------------------------
        // Shared helpers: key/value, console, dialogs, windows
        // ---------------------------------------------------------------

        Map<String, String> parseKv(String raw) {
            Map<String, String> out = new HashMap<>();
            if (raw == null) return out;
            String[] lines = raw.split("\n");
            for (String line : lines) {
                int eq = line.indexOf('=');
                if (eq > 0) {
                    out.put(line.substring(0, eq).trim(),
                            line.substring(eq + 1).trim());
                }
            }
            return out;
        }

        int kvInt(Map<String, String> m, String key, int fallback) {
            String v = m == null ? null : m.get(key);
            if (v == null) return fallback;
            try {
                return Integer.parseInt(v.trim());
            } catch (Exception e) {
                return fallback;
            }
        }

        String kv(Map<String, String> m, String key, String fallback) {
            String v = m == null ? null : m.get(key);
            return v == null || v.isEmpty() ? fallback : v;
        }

        float clampFloat(float v, float lo, float hi) {
            return v < lo ? lo : (v > hi ? hi : v);
        }

        void appendConsole(String line) {
            if (line == null) return;
            consoleLines.add(line);
            while (consoleLines.size() > 180) consoleLines.remove(0);
        }

        void note(String msg) {
            if (msg == null) return;
            host.logShell("shell: " + msg);
            appendConsole(msg);
        }

        void appendLaunch(String line) {
            if (line == null) return;
            launchLines.add(line);
            appendConsole("launch: " + line);
            while (launchLines.size() > 220) launchLines.remove(0);
        }

        void showInfoDialog(String title, String body, String button) {
            showDialog(title, body, button, "close", null);
        }

        void ripple(float x, float y) {
            tpRippleX = x;
            tpRippleY = y;
            tpRippleAt = SystemClock.uptimeMillis();
            postInvalidateDelayed(280L);
        }

        // ---------------------------------------------------------------
        // Floating window manager
        // ---------------------------------------------------------------

        void initWindowList() {
            if (!windows.isEmpty()) return;
            windows.add(new WinInfo("files", "Files", "files", 0xFF3D7DFF,
                    0xFF4FD6F0));
            windows.add(new WinInfo("setup", "Setup & Checks", "setup",
                    0xFF6C5CE7, 0xFFB388FF));
            windows.add(new WinInfo("programs", "Get Programs", "programs",
                    0xFFE8613C, 0xFFFFB05C));
            windows.add(new WinInfo("terminal", "Terminal / Console",
                    "terminal", 0xFF1E8E6E, 0xFF57D68D));
            windows.add(new WinInfo("launchlog", "Launch Log", "monitor",
                    0xFF2D6CB5, 0xFF58D7EB));
            windows.add(new WinInfo("search", "File Search", "search",
                    0xFF2D6CB5, 0xFF58D7EB));
            windows.add(new WinInfo("browser", "Browser", "browser",
                    0xFF2D6CB5, 0xFF58D7EB));
        }

        WinInfo findWindow(String id) {
            initWindowList();
            for (WinInfo w : windows) {
                if (w.id.equals(id)) return w;
            }
            return null;
        }

        RectF workRect() {
            RectF r = new RectF();
            r.set(insetL + dp(4f), insetT + dp(4f), W - insetR - dp(4f),
                    taskbarTop() - dp(5f));
            return r;
        }

        float winTitleH() {
            return dp(30f);
        }

        void placeWindow(WinInfo w, int cascade) {
            RectF work = workRect();
            float ww = Math.min(dp(700f), work.width() * 0.70f);
            if (ww < dp(430f)) ww = Math.min(work.width() - dp(8f), dp(430f));
            if (ww < dp(260f)) ww = work.width();
            float wh = work.height() * 0.95f;
            float left = work.right - ww - dp(10f) - cascade * dp(18f);
            float top = work.top + cascade * dp(8f);
            if (left < work.left) left = work.left;
            if (top + wh > work.bottom) top = Math.max(work.top,
                    work.bottom - wh);
            w.rect.set(left, top, left + ww, top + wh);
            w.placed = true;
        }

        float lastWorkL = 0f;
        float lastWorkT = 0f;
        float lastWorkW = 0f;
        float lastWorkH = 0f;

        void ensureWindowsPlaced() {
            if (W <= 0 || H <= 0) return;
            initWindowList();
            int cascade = 0;
            for (WinInfo w : windows) {
                if (!w.placed) {
                    placeWindow(w, cascade);
                    cascade++;
                }
            }
            RectF work = workRect();
            lastWorkL = work.left;
            lastWorkT = work.top;
            lastWorkW = work.width();
            lastWorkH = work.height();
            windowsPlaced = true;
        }

        RectF winBounds(WinInfo w) {
            if (w.maximized) {
                RectF work = workRect();
                work.inset(dp(2f), dp(2f));
                return work;
            }
            return w.rect;
        }

        void logWindowRect(WinInfo w) {
            if (w == null) return;
            RectF b = winBounds(w);
            host.logShell("shell: window rect id=" + w.id + " x="
                    + Math.round(b.left) + " y=" + Math.round(b.top)
                    + " w=" + Math.round(b.width()) + " h="
                    + Math.round(b.height()));
        }

        WinInfo topWindowAt(float x, float y) {
            WinInfo focused = null;
            for (WinInfo w : windows) {
                if (!w.open || w.minimized) continue;
                if (winBounds(w).contains(x, y)) {
                    if (w.id.equals(focusedWindow)) focused = w;
                    else if (focused == null) focused = w;
                }
            }
            if (focused != null) return focused;
            for (WinInfo w : windows) {
                if (w.open && !w.minimized
                        && winBounds(w).contains(x, y)) return w;
            }
            return null;
        }

        void focusWindowInternal(WinInfo w, boolean log) {
            if (w == null) return;
            w.minimized = false;
            boolean changed = !w.id.equals(focusedWindow);
            focusedWindow = w.id;
            if (log && changed) {
                note("window focused id=" + w.id);
            }
            syncSearchEditState();
            invalidate();
        }

        void openWindow(String id, boolean focus, boolean announce) {
            ensureWindowsPlaced();
            WinInfo w = findWindow(id);
            if (w == null) return;
            boolean wasOpen = w.open;
            w.open = true;
            w.minimized = false;
            if ("files".equals(id)) {
                ensureFilesInit();
                refreshC();
                if (!dTreeUri.isEmpty() && !dDocStack.isEmpty()) {
                    refreshD(dDocStack.get(dDocStack.size() - 1));
                }
            }
            if ("programs".equals(id)) {
                loadPrograms();
                scanDownloaded();
            }
            if ("search".equals(id)) {
                initSearchWindow();
            }
            if (focus) {
                focusedWindow = id;
            }
            if (!wasOpen || announce) {
                note("window open id=" + id);
                logWindowRect(w);
            }
            syncSearchEditState();
            invalidate();
        }

        void openBrowser(String url) {
            if (url == null) return;
            String target = url.trim();
            if (!target.startsWith("https://")
                    && !target.startsWith("http://")) {
                note("browser blocked url scheme");
                return;
            }
            ensureWindowsPlaced();
            WinInfo w = findWindow("browser");
            if (w == null) return;
            boolean wasOpen = w.open;
            w.open = true;
            w.minimized = false;
            screen = SCREEN_DESKTOP;
            panelBackScreen = SCREEN_DESKTOP;
            startMenuOpen = false;
            quickMenuOpen = false;
            contextShortcut = -1;
            contextDesktop = false;
            dialog = null;
            focusedWindow = "browser";
            if (browserOverlay != null) browserOverlay.loadUrl(target);
            host.logShell("shell: browser open in_app=1 external_intent=0 url="
                    + target);
            if (!wasOpen) {
                note("window open id=browser");
                logWindowRect(w);
            } else {
                note("window focused id=browser");
            }
            syncSearchEditState();
            invalidate();
        }

        boolean handleBrowserBackKey() {
            WinInfo w = findWindow("browser");
            if (screen != SCREEN_DESKTOP || w == null || !w.open
                    || w.minimized) return false;
            if (!w.id.equals(focusedWindow)) return false;
            if (dialog != null || startMenuOpen || quickMenuOpen
                    || contextShortcut >= 0 || contextDesktop || trackpadMode) {
                return false;
            }
            if (browserOverlay != null && browserOverlay.canGoBack()) {
                return browserOverlay.goBack();
            }
            return false;
        }

        RectF browserOverlayRect() {
            WinInfo w = findWindow("browser");
            if (screen != SCREEN_DESKTOP || !bootDone || w == null || !w.open
                    || w.minimized) return null;
            if (!w.id.equals(focusedWindow)) return null;
            if (dialog != null || startMenuOpen || quickMenuOpen
                    || contextShortcut >= 0 || contextDesktop || altTabVisible
                    || trackpadMode) {
                return null;
            }
            RectF b = winBounds(w);
            float th = winTitleH();
            float edge = dp(10f);
            float l = b.left + dp(2f);
            float t = b.top + th + dp(2f);
            float r = b.right - dp(2f) - edge;
            float bot = b.bottom - dp(2f) - edge;
            if (r - l < dp(40f) || bot - t < dp(40f)) return null;
            return new RectF(l, t, r, bot);
        }

        void closeWindow(String id) {
            WinInfo w = findWindow(id);
            if (w == null || !w.open) return;
            w.open = false;
            w.minimized = false;
            if ("browser".equals(id) && browserOverlay != null) {
                browserOverlay.onWindowClosed();
            }
            if (id.equals(focusedWindow)) {
                focusedWindow = "";
                for (WinInfo o : windows) {
                    if (o.open && !o.minimized) focusedWindow = o.id;
                }
            }
            note("window state id=" + id + " closed");
            syncSearchEditState();
            invalidate();
        }

        void minimizeWindow(String id) {
            WinInfo w = findWindow(id);
            if (w == null || !w.open) return;
            w.minimized = true;
            if (id.equals(focusedWindow)) {
                focusedWindow = "";
                for (WinInfo o : windows) {
                    if (o.open && !o.minimized) focusedWindow = o.id;
                }
            }
            note("window state id=" + id + " minimized");
            syncSearchEditState();
            invalidate();
        }

        void toggleMaximize(WinInfo w) {
            if (w == null) return;
            w.maximized = !w.maximized;
            focusedWindow = w.id;
            host.logShell("shell: window state id=" + w.id + " "
                    + (w.maximized ? "maximized" : "restored"));
            appendConsole("window " + w.id + (w.maximized ? " maximized"
                    : " restored"));
            logWindowRect(w);
            invalidate();
        }

        void focusWindowById(String id) {
            WinInfo w = findWindow(id);
            if (w == null || !w.open) return;
            w.minimized = false;
            focusedWindow = w.id;
            if ("search".equals(id)) initSearchWindow();
            note("window focused id=" + w.id);
            syncSearchEditState();
            invalidate();
        }

        void postOpenWindowByName(final String name) {
            if (name == null || name.isEmpty()) return;
            post(new Runnable() {
                @Override
                public void run() {
                    String id = name;
                    if ("files".equals(id) || "setup".equals(id)
                            || "programs".equals(id)
                            || "terminal".equals(id)
                            || "launchlog".equals(id)
                            || "search".equals(id)
                            || "browser".equals(id)) {
                        goScreen(SCREEN_DESKTOP);
                        openWindow(id, true, true);
                    } else {
                        goScreen(SCREEN_SETUP);
                    }
                }
            });
        }

        void cycleAltTab(boolean shift) {
            if (screen != SCREEN_DESKTOP || dialog != null) return;
            ArrayList<WinInfo> list = new ArrayList<>();
            for (WinInfo w : windows) {
                if (w.open && !w.minimized) list.add(w);
            }
            if (list.isEmpty()) return;
            int cur = -1;
            for (int i = 0; i < list.size(); ++i) {
                if (list.get(i).id.equals(focusedWindow)) cur = i;
            }
            int next = shift ? (cur <= 0 ? list.size() - 1 : cur - 1)
                    : (cur < 0 || cur + 1 >= list.size() ? 0 : cur + 1);
            WinInfo w = list.get(next);
            focusedWindow = w.id;
            altTabVisible = true;
            altTabId = w.id;
            removeCallbacks(hideAltTabRunnable);
            postDelayed(hideAltTabRunnable, 1800L);
            note("alt+tab focused=" + w.id);
            invalidate();
        }

        String configure(String key, boolean autoBoot, boolean openStart,
                         boolean hudOn, String initialSearch) {
            SharedPreferences prefs = getContext().getSharedPreferences(
                    "pocket_shell", Context.MODE_PRIVATE);
            displayScale = clampInt(prefs.getInt("display_scale", 100), 100, 350);
            trackpadMode = prefs.getBoolean("trackpad_mode", false);
            pointerSpeed = clampInt(prefs.getInt("pointer_speed", 100), 40, 300);
            capturedMouse = prefs.getBoolean("captured_mouse", false);
            oneFingerDraws = prefs.getBoolean("one_finger_draws", true);
            rtl = TextUtils.getLayoutDirectionFromLocale(Locale.getDefault())
                    == View.LAYOUT_DIRECTION_RTL;
            searchEdit.setLayoutDirection(rtl ? View.LAYOUT_DIRECTION_RTL
                    : View.LAYOUT_DIRECTION_LTR);
            fileSearchEdit.setLayoutDirection(rtl ? View.LAYOUT_DIRECTION_RTL
                    : View.LAYOUT_DIRECTION_LTR);
            searchEdit.setGravity(rtl ? (Gravity.CENTER_VERTICAL | Gravity.RIGHT)
                    : (Gravity.CENTER_VERTICAL | Gravity.LEFT));
            searchEdit.setPadding(Math.round(
                    canvas.dp(rtl ? 12f : 40f)), 0,
                    Math.round(canvas.dp(rtl ? 40f : 12f)), 0);
            host.logShell("shell: layout rtl=" + (rtl ? 1 : 0)
                    + " pointer_speed=" + pointerSpeed
                    + " captured_mouse=" + (capturedMouse ? 1 : 0)
                    + " one_finger_draws=" + (oneFingerDraws ? 1 : 0));
            safeMode = prefs.getBoolean("safe_mode", false);
            thermalGuard = prefs.getBoolean("thermal_guard", true);
            showHud = prefs.getBoolean("perf_hud", false);
            host.setShellSafeMode(safeMode);
            if (hudOn) {
                showHud = true;
                hudOverride = true;
            }
            dTreeUri = host.getSafTreeUri();
            if (dTreeUri != null && dTreeUri.startsWith("content://")) {
                try {
                    dRootDocId = DocumentsContract.getTreeDocumentId(
                            Uri.parse(dTreeUri));
                } catch (Exception e) {
                    dTreeUri = "";
                    dRootDocId = "";
                }
            } else {
                dTreeUri = "";
                dRootDocId = "";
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
                screen = SCREEN_DESKTOP;
                bootDone = true;
                bootFade = 1f;
                pendingWindow = "setup";
                name = "setup";
            } else if ("desktop".equals(key)) {
                screen = SCREEN_DESKTOP;
                bootDone = true;
                bootFade = 1f;
                name = "desktop";
            } else if ("guide".equals(key)) {
                screen = SCREEN_DESKTOP;
                bootDone = true;
                bootFade = 1f;
                name = "guide";
            } else {
                screen = SCREEN_SPLASH;
                bootAuto = autoBoot;
                bootDone = false;
                bootFade = 0f;
                name = autoBoot ? "boot" : "splash";
            }
            initWindowList();
            if ("guide".equals(key)) {
                showQuickGuide();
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
            if (now - lastProbeAt > 3000L && !probeInFlight) {
                lastProbeAt = now;
                probeInFlight = true;
                new Thread(new Runnable() {
                    @Override
                    public void run() {
                        final String rawProbe = host.getProbeInfo();
                        post(new Runnable() {
                            @Override
                            public void run() {
                                probe.clear();
                                probe.putAll(parseKv(rawProbe));
                                probeInFlight = false;
                                invalidate();
                            }
                        });
                    }
                }).start();
            }
        }

        // ---------------------------------------------------------------
        // File Explorer (real C: and SAF D:)
        // ---------------------------------------------------------------

        void ensureFilesInit() {
            if (filesInit) return;
            filesInit = true;
            try {
                cRoot = ShellFiles.seedDriveC(getContext());
            } catch (Exception e) {
                cRoot = new File(getContext().getFilesDir(), "drive_c");
            }
            cCurrent = cRoot;
            cStack.clear();
            cStack.add(cRoot);
            refreshC();
            if (!dTreeUri.isEmpty() && dDocStack.isEmpty()) {
                if (dRootDocId.isEmpty()) {
                    try {
                        dRootDocId = DocumentsContract.getTreeDocumentId(
                                Uri.parse(dTreeUri));
                    } catch (Exception e) {
                        dTreeUri = "";
                    }
                }
                if (!dTreeUri.isEmpty()) {
                    dDocStack.add(dRootDocId);
                    refreshD(dRootDocId);
                }
            }
        }

        void refreshC() {
            cEntries.clear();
            if (cCurrent == null) return;
            cEntries.addAll(ShellFiles.listC(cCurrent));
            cScroll = 0;
            note("files c count=" + cEntries.size() + " path=" + cPathLabel());
        }

        void refreshD(final String docId) {
            if (dTreeUri.isEmpty() || docId == null || docId.isEmpty()) {
                dEntries.clear();
                dLoading = false;
                note("files d mapped=0");
                return;
            }
            dLoading = true;
            dError = "";
            dEntries.clear();
            dScroll = 0;
            final int gen = ++dGen;
            final String tree = dTreeUri;
            new Thread(new Runnable() {
                @Override
                public void run() {
                    try {
                        final List<ShellFiles.Entry> list =
                                ShellFiles.listSaf(getContext(),
                                        Uri.parse(tree), docId);
                        post(new Runnable() {
                            @Override
                            public void run() {
                                if (gen != dGen) return;
                                dEntries.clear();
                                dEntries.addAll(list);
                                dLoading = false;
                                dError = "";
                                note("files d count=" + list.size());
                                invalidate();
                            }
                        });
                    } catch (final Exception e) {
                        post(new Runnable() {
                            @Override
                            public void run() {
                                if (gen != dGen) return;
                                dEntries.clear();
                                dLoading = false;
                                dError = e.getMessage() == null
                                        ? "SAF read failed" : e.getMessage();
                                invalidate();
                            }
                        });
                    }
                }
            }, "saf-list").start();
            invalidate();
        }

        void applySafMapping(boolean mapped, String label, String treeUri) {
            refreshLive(true);
            if (mapped && treeUri != null && treeUri.startsWith("content://")) {
                dTreeUri = treeUri;
                try {
                    dRootDocId = DocumentsContract.getTreeDocumentId(
                            Uri.parse(treeUri));
                } catch (Exception e) {
                    dRootDocId = "";
                }
                dDocStack.clear();
                dEntries.clear();
                dScroll = 0;
                dError = "";
                if (!dRootDocId.isEmpty()) {
                    dDocStack.add(dRootDocId);
                    refreshD(dRootDocId);
                }
            } else {
                dTreeUri = "";
                dRootDocId = "";
                dDocStack.clear();
                dEntries.clear();
                dLoading = false;
                dError = "";
            }
            note("SAF D: " + (mapped ? "mapped" : "not mapped"));
            invalidate();
        }

        String cPathLabel() {
            if (cRoot == null || cCurrent == null) return "C:\\";
            String root = cRoot.getAbsolutePath();
            String cur = cCurrent.getAbsolutePath();
            if (cur.equals(root)) return "C:\\";
            String rel = cur.startsWith(root) ? cur.substring(root.length())
                    : cur;
            rel = rel.replace(File.separatorChar, '\\');
            while (rel.startsWith("\\")) rel = rel.substring(1);
            return "C:\\" + rel;
        }

        String dPathLabel() {
            if (dTreeUri.isEmpty()) return "Not mapped";
            if (dDocStack.size() <= 1) {
                return ShellFiles.treeDisplayLabel(dTreeUri);
            }
            String id = dDocStack.get(dDocStack.size() - 1);
            int colon = id.indexOf(':');
            String name = colon >= 0 ? id.substring(colon + 1) : id;
            if (name.isEmpty()) name = "Root";
            return "D: / " + name;
        }

        void pushC(File dir) {
            if (dir == null || !dir.isDirectory()) return;
            cStack.add(dir);
            cCurrent = dir;
            refreshC();
        }

        void popC() {
            if (cStack.size() <= 1) return;
            cStack.remove(cStack.size() - 1);
            cCurrent = cStack.get(cStack.size() - 1);
            refreshC();
        }

        void pushD(String docId) {
            if (docId == null || docId.isEmpty()) return;
            dDocStack.add(docId);
            refreshD(docId);
        }

        void popD() {
            if (dDocStack.size() <= 1) return;
            dDocStack.remove(dDocStack.size() - 1);
            refreshD(dDocStack.get(dDocStack.size() - 1));
        }

        // ---------------------------------------------------------------
        // SAF importer (.wcp bundle / .exe) with real progress
        // ---------------------------------------------------------------

        void setImport(final String stage, final String detail,
                       final int pct) {
            post(new Runnable() {
                @Override
                public void run() {
                    importStage = stage;
                    importDetail = detail;
                    if (pct >= 0) importPct = clampInt(pct, 0, 100);
                    invalidate();
                }
            });
        }

        void onImportFailed(final String kind, final String reason) {
            post(new Runnable() {
                @Override
                public void run() {
                    String msg = reason == null ? "Import failed" : reason;
                    if (msg.toLowerCase(Locale.US).contains("cancel")) {
                        importBusy = false;
                        importStage = "Canceled";
                        importDetail = msg;
                        note("import canceled kind=" + kind);
                        invalidate();
                        return;
                    }
                    importBusy = false;
                    importStage = "Import failed";
                    importDetail = msg;
                    note("import failed kind=" + kind + " reason=" + msg);
                    showInfoDialog("Import failed", msg, "Close");
                    invalidate();
                }
            });
        }

        void startSafImport(final String kind, final String uriStr) {
            if (uriStr == null || !uriStr.startsWith("content://")) {
                onImportFailed(kind, "Invalid document URI");
                return;
            }
            if (importBusy) {
                showInfoDialog("Import in progress",
                        "Wait for the current import to finish.", "Close");
                return;
            }
            final String useKind = "wcp".equals(kind) ? "wcp" : "exe";
            importBusy = true;
            importKind = useKind;
            importPct = 0;
            importStage = "Preparing import";
            importDetail = "Opening SAF document";
            openWindow("setup", true, true);
            note("import start kind=" + useKind);
            invalidate();
            final Uri uri = Uri.parse(uriStr);
            new Thread(new Runnable() {
                @Override
                public void run() {
                    try {
                        String rawName = ShellFiles.displayName(getContext(), uri,
                                "wcp".equals(useKind) ? "bundle.wcp" : "import.bin");
                        long hint = ShellFiles.sizeHint(getContext(), uri);
                        final File dest;
                        if ("wcp".equals(useKind)) {
                            if (!rawName.toLowerCase(Locale.US).endsWith(".wcp")) {
                                onImportFailed(useKind, "Pick a .wcp bundle file (got \"" + rawName + "\")");
                                return;
                            }
                            File bdir = new File(getContext().getFilesDir(), "m3-bundle");
                            bdir.mkdirs();
                            dest = new File(bdir, "proton-11.0-3-arm64ec.wcp");
                        } else {
                            String lower = rawName.toLowerCase(Locale.US);
                            if (!lower.endsWith(".exe") && !lower.endsWith(".msi")) {
                                onImportFailed(useKind, "Pick a Windows .exe or .msi file (got \"" + rawName + "\")");
                                return;
                            }
                            File cdir = ShellFiles.seedDriveC(getContext());
                            dest = new File(cdir, ShellFiles.sanitizeName(rawName));
                        }
                        final String destName = dest.getName();
                        setImport("Copying " + destName,
                                "From SAF picker • " + (hint > 0
                                        ? ShellFiles.formatSize(hint)
                                        : "size unknown"), 0);
                        InputStream in = getContext().getContentResolver()
                                .openInputStream(uri);
                        long copied = ShellFiles.copyToFile(in, dest, hint,
                                new ShellFiles.Progress() {
                                    @Override
                                    public void onProgress(long c, long total) {
                                        int pct = total > 0
                                                ? (int) Math.min(100, c * 100 / total)
                                                : 0;
                                        setImport("Copying " + destName,
                                                ShellFiles.formatSize(c)
                                                        + (total > 0 ? " / "
                                                                + ShellFiles.formatSize(total)
                                                                : " copied"), pct);
                                    }
                                });
                        if (in != null) {
                            try {
                                in.close();
                            } catch (Exception ignored) {
                            }
                        }
                        setImport("Copied " + destName,
                                ShellFiles.formatSize(copied)
                                        + " in app-private storage", 100);
                        searchIndexStale = true;
                        allAppsStale = true;
                        if ("wcp".equals(useKind)) {
                            setImport("Extracting M3 bundle…",
                                    "libpocketnt_m3_bootstrap.so", 100);
                            final int rc = host.runM3Bootstrap();
                            final Map<String, String> rep = parseKv(
                                    host.getBootstrapReport());
                            final String err = kv(rep, "error",
                                    rc == 0 ? "ok" : "rc=" + rc);
                            final String pre = kv(rep, "preloader", "none");
                            final int entries = kvInt(rep, "entries", 0);
                            final long finalCopied = copied;
                            post(new Runnable() {
                                @Override
                                public void run() {
                                    importBusy = false;
                                    importPct = 100;
                                    importStage = rc == 0 ? "Bootstrap OK"
                                            : "Bootstrap rc=" + rc;
                                    importDetail = rc == 0
                                            ? ("preloader " + pre + " • entries " + entries)
                                            : err;
                                    refreshLive(true);
                                    note("import wcp bytes=" + finalCopied
                                            + " bootstrap rc=" + rc + " " + err);
                                    runtimeDetail = (runtimeDetail.isEmpty() ? ""
                                            : runtimeDetail + "\n")
                                            + "manual bundle import rc=" + rc
                                            + " preloader=" + pre + " entries="
                                            + entries + (err.isEmpty() ? ""
                                            : " error=" + err);
                                    if (rc == 0) {
                                        runtimeState = "done";
                                        runtimeRecoveryLabel = "Retry";
                                        runtimeRecoveryAction = "setup_runtime_download";
                                        showInfoDialog("Setup complete",
                                                "The Windows base was imported. Tap Chrome or open Get Programs to install apps.",
                                                "Close");
                                    } else {
                                        runtimeState = "error";
                                        runtimeSystemErrorDialog();
                                    }
                                    invalidate();
                                }
                            });
                        } else {
                            final String destPath = dest.getAbsolutePath();
                            final long finalCopied = copied;
                            post(new Runnable() {
                                @Override
                                public void run() {
                                    importBusy = false;
                                    importPct = 100;
                                    importStage = "Imported to C:";
                                    importDetail = destName + " • "
                                            + ShellFiles.formatSize(finalCopied);
                                    refreshC();
                                    refreshLive(true);
                                    note("import exe name=" + destName
                                            + " bytes=" + finalCopied);
                                    showDialog("Installer ready",
                                            destName + " is ready ("
                                                    + ShellFiles.formatSize(finalCopied)
                                                    + "). Tap Install Now to run it in Windows mode. If Windows apps aren't set up yet, we'll help you set them up first.",
                                            "Install Now", "launch:" + destPath,
                                            "Close");
                                    invalidate();
                                }
                            });
                        }
                    } catch (final Exception e) {
                        String msg = e.getMessage();
                        if (msg == null || msg.isEmpty()) {
                            msg = e.getClass().getSimpleName();
                        }
                        onImportFailed(useKind, msg);
                    }
                }
            }, "saf-import").start();
        }

        void handleFileTap(File f, String name, long size) {
            if (f == null) return;
            String lower = name == null ? "" : name.toLowerCase(Locale.US);
            if (lower.endsWith(".exe") || lower.endsWith(".msi")) {
                launchExe(f.getAbsolutePath(), name);
                return;
            }
            if (f.isDirectory()) return;
            note("files open_with name=" + name);
            host.openWith(f.getAbsolutePath(), "", name == null ? f.getName()
                    : name);
        }

        // ---------------------------------------------------------------
        // M3 launch runner + Launch Log streaming
        // ---------------------------------------------------------------

        void postLaunchExe(final String path, final String label) {
            post(new Runnable() {
                @Override
                public void run() {
                    launchExe(path, label);
                }
            });
        }

        boolean runtimeReady() {
            refreshLive(true);
            return "1".equals(info("m3_bundle", "0"))
                    && "1".equals(info("m3_runtime", "0"));
        }

        File driveCRootDir() {
            ensureFilesInit();
            return cRoot != null ? cRoot : new File(getContext().getFilesDir(),
                    "drive_c");
        }

        File findFileRecursive(File dir, String targetLower, int depth) {
            if (dir == null || !dir.isDirectory() || depth > 7) return null;
            File[] list = dir.listFiles();
            if (list == null) return null;
            for (File f : list) {
                if (f == null) continue;
                if (f.isFile()
                        && f.getName().toLowerCase(Locale.US).equals(targetLower)) {
                    return f;
                }
            }
            for (File f : list) {
                if (f == null || !f.isDirectory()) continue;
                File hit = findFileRecursive(f, targetLower, depth + 1);
                if (hit != null) return hit;
            }
            return null;
        }

        String findInstalledChrome() {
            File f = findFileRecursive(driveCRootDir(), "chrome.exe", 0);
            return f == null ? "" : f.getAbsolutePath();
        }

        String findInstalledExeFor(ProgramEntry p) {
            if (p == null) return "";
            String id = p.id == null ? "" : p.id.toLowerCase(Locale.US);
            if ("chrome".equals(id)) return findInstalledChrome();
            String[] hints;
            if ("7zip".equals(id)) hints = new String[]{"7zfm.exe", "7z.exe"};
            else if ("libreoffice".equals(id)) hints = new String[]{"soffice.exe"};
            else if ("notepadpp".equals(id)) hints = new String[]{"notepad++.exe"};
            else if ("git".equals(id)) hints = new String[]{"git-bash.exe", "git.exe"};
            else if ("winscp".equals(id)) hints = new String[]{"winscp.exe"};
            else if ("python".equals(id)) hints = new String[]{"python.exe"};
            else if ("firefox".equals(id)) hints = new String[]{"firefox.exe"};
            else hints = new String[]{id + ".exe"};
            File root = driveCRootDir();
            for (String hint : hints) {
                File f = findFileRecursive(root, hint, 0);
                if (f != null) return f.getAbsolutePath();
            }
            return "";
        }

        void openChromeShortcut() {
            refreshLive(true);
            String installed = findInstalledChrome();
            boolean ready = runtimeReady();
            host.logShell("shell: chrome shortcut installed="
                    + (installed.isEmpty() ? "0" : "1") + " runtime="
                    + (ready ? "1" : "0"));
            if (!installed.isEmpty()) {
                launchExe(installed, "Google Chrome");
                return;
            }
            if (!ready) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_SETUP);
                host.logShell("shell: chrome setup required");
                showDialog("Set up Windows apps first",
                        "Chrome needs Windows apps before it can run. One tap gets everything ready for this phone, then tap Chrome again.",
                        "Set Up Everything", "runtime_setup", "Close");
                return;
            }
            // Runtime is ready, Chrome is not installed: reuse a previously
            // downloaded official installer if present, otherwise open the
            // official page inside the in-app WebView download handler.
            File[] files = ProgramDownloader.downloadsDir(getContext())
                    .listFiles();
            if (files != null) {
                for (File f : files) {
                    if (f == null || !f.isFile()) continue;
                    String n = f.getName().toLowerCase(Locale.US);
                    if (n.contains("chrome") && (n.endsWith(".exe")
                            || n.endsWith(".msi"))) {
                        showDialog("Chrome is ready to install",
                                "Downloaded " + f.getName()
                                        + " to Downloads. Tap Install Now to run it in Windows mode.",
                                "Install Now", "launch:" + f.getAbsolutePath(),
                                "Close");
                        return;
                    }
                }
            }
            host.logShell("shell: chrome downloader opening official page in-app");
            host.openWebPage("https://www.google.com/chrome/",
                    "Google Chrome — official download");
        }

        void startWebDownload(final String url, final String fileName) {
            if (url == null || !url.startsWith("https://")) {
                showInfoDialog("Download",
                        "This download link is not secure, so it was not started.",
                        "Close");
                return;
            }
            final String id = "web_" + SystemClock.uptimeMillis();
            final String name = ProgramDownloader.fileNameFor(id, url);
            final String safeName = ShellFiles.sanitizeName(
                    fileName != null && !fileName.isEmpty() ? fileName : name);
            pendingWebUrl = url;
            pendingWebName = safeName;
            webDownloadActive = true;
            webDownloadPct = 0;
            webDownloadText = "Downloading " + safeName + "…";
            host.logShell("shell: web download start name=" + safeName);
            invalidate();
            downloader.startDynamic(id, url, safeName,
                    new ProgramDownloader.Listener() {
                        @Override
                        public void onProgress(String jid, long received,
                                               long total, final int pct) {
                            post(new Runnable() {
                                @Override
                                public void run() {
                                    webDownloadPct = clampInt(pct, 0, 100);
                                    webDownloadText = "Downloading "
                                            + safeName + "… "
                                            + webDownloadPct + "%";
                                    invalidate();
                                }
                            });
                        }

                        @Override
                        public void onDone(final String jid, final boolean ok,
                                           final String message,
                                           final String path) {
                            post(new Runnable() {
                                @Override
                                public void run() {
                                    webDownloadActive = false;
                                    webDownloadText = "";
                                    if (ok) {
                                        host.logShell("shell: web download saved name="
                                                + safeName + " path=" + path);
                                        note("download saved to Downloads: "
                                                + safeName);
                                        allAppsStale = true;
                                        if (runtimeReady()) {
                                            showDialog("Ready to install",
                                                    "Downloaded " + safeName
                                                            + " to Downloads. Tap Install Now to run it in Windows mode.",
                                                    "Install Now", "launch:" + path,
                                                    "Close");
                                        } else {
                                            showDialog("Set up Windows apps first",
                                                    "Downloaded " + safeName
                                                            + " to Downloads. Windows apps aren't set up yet — set them up, then open Downloads in Files.",
                                                    "Set Up Everything", "runtime_setup",
                                                    "Close");
                                        }
                                    } else if ("Cancelled".equals(message)) {
                                        host.logShell("shell: web download cancelled");
                                        showInfoDialog("Download stopped",
                                                "The download was stopped. You can start it again from the official page.",
                                                "Close");
                                    } else {
                                        host.logShell("shell: web download error="
                                                + message);
                                        showDialog("Download didn't finish",
                                                "Check your internet connection and try again.",
                                                "Retry", "retry_web_download",
                                                "Close");
                                    }
                                    invalidate();
                                }
                            });
                        }
                    });
        }

        void drawWebDownloadToast(Canvas c) {
            if (!webDownloadActive) return;
            float w = Math.min(dp(300f), W - insetL - insetR - dp(60f));
            float h = dp(34f);
            float left = (W - w) * 0.5f;
            float top = insetT + dp(10f);
            RectF r = new RectF(left, top, left + w, top + h);
            fillRound(c, r, dp(10f), 0xF21A2033);
            strokeRound(c, r, dp(10f), Math.max(1f, dp(0.8f)), 0x556C5CE7);
            textEllipsis(c, webDownloadText, r.left + dp(12f),
                    r.top + dp(15f), w - dp(56f), 9.2f, C_TEXT, medium,
                    Paint.Align.LEFT);
            text(c, webDownloadPct + "%", r.right - dp(12f), r.top + dp(15f),
                    9.2f, C_CYAN, bold, Paint.Align.RIGHT);
            float barY = r.bottom - dp(6f);
            fillRound(c, r.left + dp(12f), barY, r.right - dp(12f),
                    barY + dp(2.5f), dp(1.2f), 0x33FFFFFF);
            float f = clampInt(webDownloadPct, 0, 100) / 100f;
            if (f > 0f) {
                fillRound(c, r.left + dp(12f), barY,
                        r.left + dp(12f)
                                + (r.width() - dp(24f)) * f,
                        barY + dp(2.5f), dp(1.2f), C_ACCENT);
            }
        }

        void launchExe(final String path, final String label) {
            if (path == null || path.isEmpty()) return;
            String name = label == null || label.isEmpty()
                    ? new File(path).getName() : label;
            final String exeName = name;
            refreshLive(true);
            if (!runtimeReady()) {
                launchStatus = "Setup needed";
                launchDetail = exeName;
                appendLaunch("> launch paused: Windows apps are not set up yet");
                host.logShell("shell: launch blocked setup_missing exe="
                        + exeName);
                openWindow("setup", true, true);
                showDialog("Set up Windows apps first",
                        "Windows apps aren't set up yet. Set Up Everything in one tap, then open "
                                + exeName + ".",
                        "Set Up Everything", "runtime_setup", "Close");
                invalidate();
                return;
            }
            launchStatus = "Launching…";
            launchDetail = exeName;
            launchHasExit = false;
            launchExitCode = Integer.MIN_VALUE;
            launchLogPath = "";
            launchLogOffset = 0L;
            launchRunning = false;
            launchLines.clear();
            removeCallbacks(launchPollRunnable);
            appendLaunch("> launch " + exeName);
            appendLaunch("path: " + path);
            refreshLive(true);
            openWindow("launchlog", true, true);
            note("launch requested exe=" + exeName);
            invalidate();
            new Thread(new Runnable() {
                @Override
                public void run() {
                    final String raw = host.launchM3(path);
                    post(new Runnable() {
                        @Override
                        public void run() {
                            onLaunchResult(exeName, raw);
                        }
                    });
                }
            }, "m3-launch").start();
        }

        void onLaunchResult(String exeName, String raw) {
            Map<String, String> m = parseKv(raw);
            int rc = kvInt(m, "rc", -1);
            boolean setup = "1".equals(m.get("setup_prompt"));
            boolean spawned = "1".equals(m.get("spawned"));
            String status = kv(m, "status", "unknown");
            appendLaunch("rc=" + rc + " setup_prompt=" + (setup ? 1 : 0)
                    + " spawned=" + (spawned ? 1 : 0) + " prepared="
                    + kv(m, "prepared", "0"));
            appendLaunch("safe_mode=" + kv(m, "safe_mode", "?")
                    + " registry_valid=" + kv(m, "registry_valid", "?")
                    + " no_hodll64=" + kv(m, "no_hodll64", "?")
                    + " pipe_flags=" + kv(m, "pipe_flags", "?"));
            appendLaunch("dxvk=" + kv(m, "dxvk", "?")
                    + " vkd3d=" + kv(m, "vkd3d", "?")
                    + " audio_ready=" + kv(m, "audio_ready", "?")
                    + " net_ready=" + kv(m, "net_ready", "?"));
            appendLaunch("status: " + status);
            if (rc == 0 && spawned) {
                launchStatus = "Running";
                launchDetail = exeName;
                launchRunning = true;
                launchLogPath = kv(m, "stdout_log", "");
                launchLogOffset = 0L;
                launchHasExit = false;
                note("launch spawned exe=" + exeName + " pid="
                        + kv(m, "child_pid", "?"));
                if (!launchLogPath.isEmpty()) {
                    appendLaunch("stdout_log: " + launchLogPath);
                } else {
                    appendLaunch("(no stdout log path reported)");
                }
                postDelayed(launchPollRunnable, 300L);
            } else if (rc == 0 && !setup) {
                launchStatus = "Prepared — not spawned";
                launchDetail = status + " • " + exeName;
                appendLaunch("No process spawned: " + status);
                appendLaunch("A real .exe run needs an ARM64 CPU gate pass plus the installed M3 bundle/runtime. No Windows output is faked.");
                note("launch prepared exe=" + exeName + " spawned=0");
            } else if (setup) {
                launchStatus = "Setup needed";
                launchDetail = exeName;
                appendLaunch("SETUP REQUIRED: " + status);
                note("launch setup_prompt=1 exe=" + exeName);
                openWindow("setup", true, true);
                showDialog("Set up Windows apps first",
                        "Windows apps aren't set up yet. Set Up Everything in one tap to run "
                                + exeName + ".",
                        "Set Up Everything", "runtime_setup", "Close");
            } else {
                launchStatus = "Could not open";
                launchDetail = exeName;
                appendLaunch("LAUNCH ERROR rc=" + rc + ": " + status);
                note("launch failed rc=" + rc + " exe=" + exeName);
                showDialog("Could not open " + exeName,
                        "Something stopped this app from opening. You can try again in Safe Mode, which turns off graphics add-ons.",
                        "Open in Safe Mode", "open_safe_mode", "Close");
            }
            invalidate();
        }

        void pollLaunch() {
            if (!launchRunning) return;
            if (!launchLogPath.isEmpty()) {
                RandomAccessFile raf = null;
                try {
                    raf = new RandomAccessFile(launchLogPath, "r");
                    if (raf.length() > launchLogOffset) {
                        raf.seek(launchLogOffset);
                        int want = (int) Math.min(8192L,
                                raf.length() - launchLogOffset);
                        byte[] buf = new byte[want];
                        int n = raf.read(buf);
                        if (n > 0) {
                            launchLogOffset += n;
                            String chunk = new String(buf, 0, n, "UTF-8");
                            String[] parts = chunk.split("\n");
                            for (String line : parts) {
                                String clean = line.replace("\r", "");
                                if (!clean.isEmpty()) {
                                    appendLaunch("stdout| " + clean);
                                }
                            }
                        }
                    }
                } catch (Exception ignored) {
                } finally {
                    if (raf != null) {
                        try {
                            raf.close();
                        } catch (Exception ignored) {
                        }
                    }
                }
            }
            Map<String, String> p = parseKv(host.pollM3Launch());
            if ("1".equals(p.get("running"))) {
                removeCallbacks(launchPollRunnable);
                postDelayed(launchPollRunnable, 350L);
                invalidate();
                return;
            }
            launchRunning = false;
            int code = kvInt(p, "exit_code", -1);
            launchHasExit = true;
            launchExitCode = code;
            if ("1".equals(p.get("started")) && code != -1) {
                launchStatus = "Exited code " + code;
                appendLaunch("[process exited with code " + code + "]");
                note("launch exit code=" + code);
            } else {
                launchStatus = "Session ended (no child)";
                appendLaunch("[session ended exit_code=" + code + "]");
            }
            invalidate();
        }

        // ---------------------------------------------------------------
        // Get Programs HTTPS downloader state
        // ---------------------------------------------------------------

        void startDownload(ProgramEntry p) {
            if (p == null) return;
            if (!ProgramDownloader.validSha(p.sha256) || p.sizeBytes <= 0) {
                showInfoDialog("SHA-256 not pinned",
                        p.name
                                + " has no pinned SHA-256 and size in config/get-programs.json. Downloads stay disabled; use Open site for the official page.",
                        "Close");
                return;
            }
            DownloadJob existing = downloads.get(p.id);
            if (existing != null && "downloading".equals(existing.state)) {
                return;
            }
            final String id = p.id;
            final String programName = p.name;
            final String url = p.downloadUrl;
            final long expected = p.sizeBytes;
            final String sha = p.sha256;
            DownloadJob job = new DownloadJob();
            job.state = "downloading";
            job.total = expected;
            job.pct = 0;
            job.message = "Starting…";
            downloads.put(id, job);
            note("download start id=" + id + " url=" + url);
            String fileName = ProgramDownloader.fileNameFor(p.id, url);
            downloader.start(id, url, sha, expected, fileName,
                    new ProgramDownloader.Listener() {
                        @Override
                        public void onProgress(String jid, long received,
                                               long total, int pct) {
                            final long fRec = received;
                            final long fTot = total;
                            final int fPct = pct;
                            post(new Runnable() {
                                @Override
                                public void run() {
                                    DownloadJob j = downloads.get(id);
                                    if (j == null || !"downloading".equals(j.state)) return;
                                    j.received = fRec;
                                    if (fTot > 0) j.total = fTot;
                                    j.pct = clampInt(fPct, 0, 100);
                                    j.message = "Downloading " + j.pct + "%";
                                    allAppsStale = true;
                                    invalidate();
                                }
                            });
                        }

                        @Override
                        public void onDone(String jid, final boolean ok,
                                           final String message,
                                           final String path) {
                            post(new Runnable() {
                                @Override
                                public void run() {
                                    DownloadJob j = downloads.get(id);
                                    if (j == null) {
                                        j = new DownloadJob();
                                        downloads.put(id, j);
                                    }
                                    j.message = message == null ? "" : message;
                                    j.path = path == null ? "" : path;
                                    if (ok) {
                                        j.state = "verified";
                                        j.pct = 100;
                                        j.received = j.total;
                                    } else if ("Cancelled".equals(message)) {
                                        j.state = "cancelled";
                                    } else {
                                        j.state = "error";
                                    }
                                    note("download " + id + (ok ? " verified"
                                            : " failed") + ": "
                                            + j.message);
                                    if (ok) {
                                        // Auto-refresh Desktop & Start Menu, then
                                        // run the verified installer in the
                                        // active runtime (smart setup check).
                                        pinProgramId(id);
                                        host.logShell("shell: program verified id="
                                                + id + " auto_run=1");
                                        launchExe(j.path, programName);
                                    }
                                    // Instant Start menu / search refresh.
                                    allAppsStale = true;
                                    searchIndexStale = true;
                                    rebuildSearchResults();
                                    invalidate();
                                }
                            });
                        }
                    });
            invalidate();
        }

        void scanDownloaded() {
            if (downloadedScanned) return;
            downloadedScanned = true;
            File dir = ProgramDownloader.downloadsDir(getContext());
            for (ProgramEntry p : programs) {
                if (!ProgramDownloader.validSha(p.sha256) || p.sizeBytes <= 0) {
                    continue;
                }
                final String id = p.id;
                final String sha = p.sha256;
                final long size = p.sizeBytes;
                final File f = new File(dir,
                        ProgramDownloader.fileNameFor(p.id, p.downloadUrl));
                if (!f.isFile()) continue;
                DownloadJob job = new DownloadJob();
                job.state = "verifying";
                job.message = "Verifying saved file…";
                job.total = size;
                job.path = f.getAbsolutePath();
                downloads.put(id, job);
                new Thread(new Runnable() {
                    @Override
                    public void run() {
                        final boolean ok = ProgramDownloader.verifyFile(f, sha,
                                size);
                        post(new Runnable() {
                            @Override
                            public void run() {
                                DownloadJob j = downloads.get(id);
                                if (j == null) return;
                                if (ok) {
                                    j.state = "verified";
                                    j.pct = 100;
                                    j.received = f.length();
                                    j.message = "SHA-256 verified";
                                } else {
                                    j.state = "idle";
                                    j.message = "Saved file failed verification";
                                }
                                invalidate();
                            }
                        });
                    }
                }, "verify-" + id).start();
            }
        }

        // ---------------------------------------------------------------
        // Gamepad, trackpad pointer and scroll
        // ---------------------------------------------------------------

        void onGamepadKey(int keycode, boolean down) {
            String raw = host.gamepadKey(keycode, down);
            padInfo.putAll(parseKv(raw));
            if (down) {
                padEvents++;
                padLast = kv(padInfo, "pad_last", "KEY");
                appendConsole("gamepad down key=" + keycode + " (" + padLast
                        + ")");
            }
            invalidate();
        }

        boolean onGamepadMotion(MotionEvent e) {
            int source = e.getSource();
            if ((source & InputDevice.SOURCE_JOYSTICK) == 0
                    && (source & InputDevice.SOURCE_GAMEPAD) == 0) {
                return false;
            }
            boolean changed = false;
            int[] axes = {
                    MotionEvent.AXIS_X, MotionEvent.AXIS_Y,
                    MotionEvent.AXIS_RX, MotionEvent.AXIS_RY,
                    MotionEvent.AXIS_LTRIGGER, MotionEvent.AXIS_RTRIGGER,
                    MotionEvent.AXIS_GAS, MotionEvent.AXIS_BRAKE
            };
            for (int axis : axes) {
                float v = e.getAxisValue(axis);
                int map = -1;
                if (axis == MotionEvent.AXIS_X) map = 0;
                else if (axis == MotionEvent.AXIS_Y) map = 1;
                else if (axis == MotionEvent.AXIS_RX) map = 2;
                else if (axis == MotionEvent.AXIS_RY) map = 3;
                else if (axis == MotionEvent.AXIS_LTRIGGER
                        || axis == MotionEvent.AXIS_GAS) map = 4;
                else if (axis == MotionEvent.AXIS_RTRIGGER
                        || axis == MotionEvent.AXIS_BRAKE) map = 5;
                if (map < 0) continue;
                if (map >= 4) v = clampFloat(v, 0f, 1f);
                else v = clampFloat(v, -1f, 1f);
                String raw = host.gamepadAxis(map, v);
                padInfo.putAll(parseKv(raw));
                if (Math.abs(v) > 0.01f) changed = true;
            }
            float hatX = e.getAxisValue(MotionEvent.AXIS_HAT_X);
            float hatY = e.getAxisValue(MotionEvent.AXIS_HAT_Y);
            if (hatX != 0f || hatY != 0f) {
                padInfo.putAll(parseKv(host.gamepadKey(
                        hatX < -0.5f ? KeyEvent.KEYCODE_DPAD_LEFT
                                : hatX > 0.5f ? KeyEvent.KEYCODE_DPAD_RIGHT
                                : KeyEvent.KEYCODE_DPAD_LEFT, hatX < -0.5f)));
                if (hatX > 0.5f) {
                    padInfo.putAll(parseKv(host.gamepadKey(
                            KeyEvent.KEYCODE_DPAD_RIGHT, true)));
                }
                if (hatY < -0.5f) {
                    padInfo.putAll(parseKv(host.gamepadKey(
                            KeyEvent.KEYCODE_DPAD_UP, true)));
                }
                if (hatY > 0.5f) {
                    padInfo.putAll(parseKv(host.gamepadKey(
                            KeyEvent.KEYCODE_DPAD_DOWN, true)));
                }
                changed = true;
            }
            if (changed) {
                padEvents++;
                padLast = "AXIS";
                invalidate();
            }
            return changed || source != 0;
        }

        void applyScroll(float dy) {
            if (dy == 0f) return;
            int step = dy > 0 ? 1 : -1;
            if (startMenuOpen) {
                int maxRows = Math.max(1, startAppsLastMaxRows);
                int totalRows = (visibleApps.size() + 1) / 2;
                int maxScroll = Math.max(0, totalRows - maxRows);
                startAppsScroll = clampInt(startAppsScroll + step, 0,
                        maxScroll);
                invalidate();
                return;
            }
            if (focusedWindow.equals("search")) {
                searchScroll = clampInt(searchScroll + step * 2, 0,
                        Math.max(0, searchMaxScroll));
                invalidate();
                return;
            }
            if (focusedWindow.equals("programs")) {
                programScroll = clampInt(programScroll + step * Math.round(dp(46f)),
                        0, Math.max(0, programMaxScroll));
                invalidate();
                return;
            }
            if (focusedWindow.equals("files")) {
                if (pointerX < W * 0.5f) {
                    cScroll = clampInt(cScroll + step, 0,
                            Math.max(0, cEntries.size() - 1));
                } else {
                    dScroll = clampInt(dScroll + step, 0,
                            Math.max(0, dEntries.size() - 1));
                }
                invalidate();
            } else if (focusedWindow.equals("terminal")) {
                consoleScroll = clampInt(consoleScroll + step, 0,
                        Math.max(0, consoleLines.size() - 1));
                invalidate();
            }
        }

        void persistScaleIfChanged(int before) {
            if (displayScale == before) return;
            SharedPreferences prefs = getContext().getSharedPreferences(
                    "pocket_shell", Context.MODE_PRIVATE);
            prefs.edit().putInt("display_scale", displayScale).apply();
            host.logShell("shell: display_scale=" + displayScale);
            appendConsole("display_scale=" + displayScale);
        }

        boolean handleTrackpadTouch(MotionEvent e) {
            int action = e.getActionMasked();
            long t = SystemClock.uptimeMillis();
            float x0 = e.getX();
            float y0 = e.getY();
            float x1 = e.getPointerCount() > 1 ? e.getX(1) : x0;
            float y1 = e.getPointerCount() > 1 ? e.getY(1) : y0;
            switch (action) {
                case MotionEvent.ACTION_DOWN:
                    tpMode = 1;
                    tpMoved = false;
                    tpLongFired = false;
                    tpDownX = x0;
                    tpDownY = y0;
                    tpLastX = x0;
                    tpLastY = y0;
                    removeCallbacks(tpLongPressRunnable);
                    postDelayed(tpLongPressRunnable, 520L);
                    host.trackpadEvent(0, 1, x0, y0, x1, y1, t);
                    return true;
                case MotionEvent.ACTION_POINTER_DOWN:
                    removeCallbacks(tpLongPressRunnable);
                    tpMode = 2;
                    tpStartScale = displayScale;
                    tpStartDist = (float) Math.hypot(x1 - x0, y1 - y0);
                    tpLastMidY = (y0 + y1) * 0.5f;
                    tpLastEvent = "pinch / scroll";
                    host.trackpadEvent(2, 2, x0, y0, x1, y1, t);
                    invalidate();
                    return true;
                case MotionEvent.ACTION_MOVE:
                    if (tpMode == 1) {
                        float dx = x0 - tpLastX;
                        float dy = y0 - tpLastY;
                        tpLastX = x0;
                        tpLastY = y0;
                        if (!tpMoved && Math.hypot(x0 - tpDownX, y0 - tpDownY)
                                > dp(9f)) {
                            tpMoved = true;
                            removeCallbacks(tpLongPressRunnable);
                        }
                        if (tpMoved) {
                            float speed = clampInt(pointerSpeed, 40, 300)
                                    / 100f;
                            if (!oneFingerDraws) {
                                applyScroll(dy * speed);
                                tpLastEvent = "1F scroll";
                            } else if (capturedMouse) {
                                float workL = insetL + dp(4f);
                                float workR = W - insetR - dp(8f);
                                float workT = insetT + dp(4f);
                                float workB = taskbarTop() - dp(8f);
                                pointerX += dx * 1.35f * speed;
                                pointerY += dy * 1.35f * speed;
                                if (pointerX > workR) {
                                    pointerX = workL + (pointerX - workR);
                                }
                                if (pointerX < workL) {
                                    pointerX = workR - (workL - pointerX);
                                }
                                if (pointerY > workB) {
                                    pointerY = workT + (pointerY - workB);
                                }
                                if (pointerY < workT) {
                                    pointerY = workB - (workT - pointerY);
                                }
                                pointerX = clampFloat(pointerX, workL, workR);
                                pointerY = clampFloat(pointerY, workT, workB);
                                tpLastEvent = "captured move";
                            } else {
                                pointerX = clampFloat(
                                        pointerX + dx * 1.35f * speed,
                                        insetL + dp(4f), W - insetR - dp(8f));
                                pointerY = clampFloat(
                                        pointerY + dy * 1.35f * speed,
                                        insetT + dp(4f),
                                        taskbarTop() - dp(8f));
                                tpLastEvent = "move";
                            }
                            host.trackpadEvent(2, 1, x0, y0, x1, y1, t);
                            invalidate();
                        }
                    } else if (tpMode == 2) {
                        float dist = (float) Math.hypot(x1 - x0, y1 - y0);
                        float midY = (y0 + y1) * 0.5f;
                        if (tpStartDist > dp(20f) && dist > dp(10f)) {
                            float ratio = dist / tpStartDist;
                            if (Math.abs(ratio - 1f) > 0.04f) {
                                int newScale = clampInt(
                                        Math.round(tpStartScale * ratio / 5f) * 5,
                                        100, 350);
                                if (newScale != displayScale) {
                                    displayScale = newScale;
                                    tpLastEvent = "zoom " + displayScale + "%";
                                    invalidate();
                                }
                            }
                            float dy = midY - tpLastMidY;
                            tpLastMidY = midY;
                            if (Math.abs(ratio - 1f) <= 0.04f
                                    && Math.abs(dy) > dp(4f)) {
                                applyScroll(dy * 0.6f);
                                tpLastEvent = "scroll";
                            }
                        }
                        host.trackpadEvent(2, 2, x0, y0, x1, y1, t);
                    }
                    return true;
                case MotionEvent.ACTION_POINTER_UP:
                    if (tpMode == 2) {
                        int keep = e.getActionIndex() == 0 ? 1 : 0;
                        if (keep < e.getPointerCount()) {
                            tpMode = 1;
                            tpLastX = e.getX(keep);
                            tpLastY = e.getY(keep);
                        }
                        tpStartDist = 0f;
                        persistScaleIfChanged(tpStartScale);
                    }
                    return true;
                case MotionEvent.ACTION_UP:
                    removeCallbacks(tpLongPressRunnable);
                    if (tpMode == 1 && !tpMoved && !tpLongFired) {
                        tpLastEvent = "click";
                        ripple(pointerX, pointerY);
                        Hit hit = findHit(pointerX, pointerY);
                        handleTap(hit, pointerX, pointerY);
                        note("trackpad click at " + Math.round(pointerX) + ","
                                + Math.round(pointerY));
                        host.trackpadEvent(1, 1, x0, y0, x1, y1, t);
                    } else if (tpMode == 2) {
                        persistScaleIfChanged(tpStartScale);
                        host.trackpadEvent(1, 2, x0, y0, x1, y1, t);
                    } else {
                        host.trackpadEvent(1, 1, x0, y0, x1, y1, t);
                    }
                    tpMode = 0;
                    tpStartDist = 0f;
                    invalidate();
                    return true;
                case MotionEvent.ACTION_CANCEL:
                    removeCallbacks(tpLongPressRunnable);
                    tpMode = 0;
                    tpStartDist = 0f;
                    host.trackpadEvent(3, 1, x0, y0, x1, y1, t);
                    invalidate();
                    return true;
                default:
                    return true;
            }
        }

        void updatePointerSpeedFromX(String kind, float x, boolean persist) {
            if (dragTrackRect.width() <= 0f) return;
            float f = (x - dragTrackRect.left) / dragTrackRect.width();
            if (f < 0f) f = 0f;
            if (f > 1f) f = 1f;
            int pct = Math.round((40f + f * 260f) / 10f) * 10;
            pct = clampInt(pct, 40, 300);
            if (pct != pointerSpeed) {
                pointerSpeed = pct;
                invalidate();
            }
            if (persist) {
                getContext().getSharedPreferences("pocket_shell",
                        Context.MODE_PRIVATE).edit()
                        .putInt("pointer_speed", pointerSpeed).apply();
                host.logShell("shell: pointer_speed=" + pointerSpeed);
            }
        }

        void handleTrackpadControl(Hit h) {
            SharedPreferences prefs = getContext().getSharedPreferences(
                    "pocket_shell", Context.MODE_PRIVATE);
            if ("tp_captured".equals(h.kind)) {
                capturedMouse = !capturedMouse;
                prefs.edit().putBoolean("captured_mouse", capturedMouse)
                        .apply();
                host.logShell("shell: captured_mouse="
                        + (capturedMouse ? 1 : 0));
                invalidate();
            } else if ("tp_onefinger".equals(h.kind)) {
                oneFingerDraws = !oneFingerDraws;
                prefs.edit().putBoolean("one_finger_draws", oneFingerDraws)
                        .apply();
                host.logShell("shell: one_finger_draws="
                        + (oneFingerDraws ? 1 : 0));
                invalidate();
            } else if ("tp_speed".equals(h.kind)) {
                if (tpSpeedTrackRect.width() > 0f) {
                    float x = clampFloat(downX, tpSpeedTrackRect.left,
                            tpSpeedTrackRect.right);
                    dragTrackRect.set(tpSpeedTrackRect);
                    updatePointerSpeedFromX(h.kind, x, true);
                    note("trackpad speed " + pointerSpeed + "%");
                }
            }
        }

        void handleMouseRightClick(float x, float y) {
            if (screen != SCREEN_DESKTOP || dialog != null) return;
            if (x < 0f || y < 0f) {
                x = pointerX >= 0f ? pointerX : W * 0.5f;
                y = pointerY >= 0f ? pointerY : H * 0.42f;
            }
            note("mouse right-click (Back suppressed) at "
                    + Math.round(x) + "," + Math.round(y));
            Hit hit = findHit(x, y);
            if (hit != null && "shortcut".equals(hit.kind)) {
                contextShortcut = hit.index;
                contextAnchor.set(hit.r);
                contextDesktop = false;
            } else {
                contextShortcut = -1;
                contextDesktop = true;
                contextAnchor.set(x, y, x, y);
            }
            contextX = x;
            contextY = y;
            startMenuOpen = false;
            quickMenuOpen = false;
            syncSearchEditState();
            invalidate();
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
            removeCallbacks(tpLongPressRunnable);
            removeCallbacks(launchPollRunnable);
            removeCallbacks(hideAltTabRunnable);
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
                if (oldw > 0 && oldh > 0 && (oldw != W || oldh != H)) {
                    for (WinInfo win : windows) {
                        if (win.placed) {
                            win.placed = false;
                            win.maximized = false;
                        }
                    }
                }
                ensureWindowsPlaced();
                if (tpGesture) {
                    pointerX = clampFloat(pointerX, insetL + dp(4f),
                            W - insetR - dp(8f));
                    pointerY = clampFloat(pointerY, insetT + dp(4f),
                            taskbarTop() - dp(8f));
                }
                if (pendingWindow != null) {
                    String pw = pendingWindow;
                    pendingWindow = null;
                    openWindow(pw, true, false);
                }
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
            float cardW = Math.min(dp(660f), W - insetL - insetR - dp(24f));
            if (cardW < dp(360f)) cardW = Math.max(dp(300f),
                    W - insetL - insetR - dp(8f));
            float cardH = Math.min(dp(440f), Math.max(dp(200f), avail));
            float left = rtl ? W - insetR - dp(12f) - cardW
                    : insetL + dp(12f);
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

        void applyWindowDrag(WinInfo w, float x, float y) {
            RectF work = workRect();
            float nl = x - dragOffX;
            float nt = y - dragOffY;
            nl = clampFloat(nl, work.left,
                    Math.max(work.left, work.right - w.rect.width()));
            nt = clampFloat(nt, work.top,
                    Math.max(work.top, work.bottom - w.rect.height()));
            if (Math.abs(nl - w.rect.left) > 0.2f
                    || Math.abs(nt - w.rect.top) > 0.2f) {
                w.rect.offsetTo(nl, nt);
                invalidate();
            }
        }

        void applyWindowResize(WinInfo w, float x, float y) {
            float nw = Math.max(dp(300f),
                    resizeStartW + (x - resizeStartX));
            float nh = Math.max(dp(170f),
                    resizeStartH + (y - resizeStartY));
            RectF work = workRect();
            nw = Math.min(nw, work.right - w.rect.left);
            nh = Math.min(nh, work.bottom - w.rect.top);
            w.rect.right = w.rect.left + nw;
            w.rect.bottom = w.rect.top + nh;
            invalidate();
        }

        boolean handleTouch(MotionEvent e) {
            float x = e.getX();
            float y = e.getY();
            int action = e.getActionMasked();
            float slop = dp(10f);
            boolean tpActive = trackpadMode && screen == SCREEN_DESKTOP
                    && dialog == null && !startMenuOpen && !quickMenuOpen
                    && contextShortcut < 0 && !contextDesktop && bootDone;
            if (tpGesture || tpActive) {
                if (action == MotionEvent.ACTION_DOWN) tpGesture = true;
                boolean handled = handleTrackpadTouch(e);
                if (action == MotionEvent.ACTION_UP
                        || action == MotionEvent.ACTION_CANCEL) {
                    tpGesture = false;
                }
                return handled;
            }
            switch (action) {
                case MotionEvent.ACTION_DOWN:
                    downX = x;
                    downY = y;
                    longPressFired = false;
                    draggingScaleKind = null;
                    dragWinId = null;
                    resizeWinId = null;
                    if (screen == SCREEN_SPLASH) return true;
                    Hit downHit = findHit(x, y);
                    if (downHit != null && ("quick_scale".equals(downHit.kind)
                            || "settings_scale".equals(downHit.kind)
                            || "settings_tp_speed".equals(downHit.kind)
                            || "tp_scale".equals(downHit.kind))) {
                        draggingScaleKind = downHit.kind;
                        dragTrackRect.set(downHit.r);
                        if ("settings_tp_speed".equals(draggingScaleKind)) {
                            updatePointerSpeedFromX(draggingScaleKind, x, false);
                        } else {
                            updateScaleFromX(draggingScaleKind, x, false);
                        }
                        return true;
                    }
                    if (downHit != null && "win_title".equals(downHit.kind)) {
                        WinInfo w = findWindow(downHit.data);
                        if (w != null) {
                            focusWindowInternal(w, true);
                            if (!w.maximized) {
                                dragWinId = w.id;
                                dragOffX = x - w.rect.left;
                                dragOffY = y - w.rect.top;
                            }
                            return true;
                        }
                    }
                    if (downHit != null && "win_resize".equals(downHit.kind)) {
                        WinInfo w = findWindow(downHit.data);
                        if (w != null && !w.maximized) {
                            focusWindowInternal(w, true);
                            resizeWinId = w.id;
                            resizeStartW = w.rect.width();
                            resizeStartH = w.rect.height();
                            resizeStartX = x;
                            resizeStartY = y;
                            return true;
                        }
                    }
                    if (downHit != null && "shortcut".equals(downHit.kind)
                            && dialog == null && !quickMenuOpen
                            && !startMenuOpen && contextShortcut < 0
                            && !contextDesktop) {
                        pendingLongPress = downHit;
                        removeCallbacks(longPressRunnable);
                        postDelayed(longPressRunnable, 550L);
                    }
                    return true;
                case MotionEvent.ACTION_MOVE:
                    if (draggingScaleKind != null) {
                        if ("settings_tp_speed".equals(draggingScaleKind)) {
                            updatePointerSpeedFromX(draggingScaleKind, x, false);
                        } else {
                            updateScaleFromX(draggingScaleKind, x, false);
                        }
                        return true;
                    }
                    if (dragWinId != null) {
                        WinInfo w = findWindow(dragWinId);
                        if (w != null) applyWindowDrag(w, x, y);
                        return true;
                    }
                    if (resizeWinId != null) {
                        WinInfo w = findWindow(resizeWinId);
                        if (w != null) applyWindowResize(w, x, y);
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
                        if ("settings_tp_speed".equals(draggingScaleKind)) {
                            updatePointerSpeedFromX(draggingScaleKind, x, true);
                        } else {
                            updateScaleFromX(draggingScaleKind, x, true);
                        }
                        draggingScaleKind = null;
                        return true;
                    }
                    if (dragWinId != null) {
                        WinInfo w = findWindow(dragWinId);
                        if (w != null) applyWindowDrag(w, x, y);
                        dragWinId = null;
                        if (w != null) {
                            logWindowRect(w);
                            note("window moved id=" + w.id);
                        }
                        return true;
                    }
                    if (resizeWinId != null) {
                        WinInfo w = findWindow(resizeWinId);
                        if (w != null) applyWindowResize(w, x, y);
                        resizeWinId = null;
                        if (w != null) {
                            logWindowRect(w);
                            note("window resized id=" + w.id);
                        }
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
                    dragWinId = null;
                    resizeWinId = null;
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
            if (h != null && h.kind.startsWith("tp_")) {
                handleTrackpadControl(h);
                return;
            }
            if (contextShortcut >= 0 || contextDesktop) {
                if (h != null && h.kind.startsWith("ctx_")) {
                    handleContextHit(h);
                } else {
                    contextShortcut = -1;
                    contextDesktop = false;
                    syncSearchEditState();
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
                    allAppsStale = true;
                    startAppsScroll = 0;
                    syncSearchEditState();
                    invalidate();
                } else {
                    quickMenuOpen = false;
                    syncSearchEditState();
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
            if (h.kind.startsWith("win_")) {
                handleWindowHit(h);
            } else if ("task_win".equals(h.kind)) {
                handleTaskbarWindow(h);
            } else if (h.kind.startsWith("files_")) {
                handleFilesHit(h);
            } else if (h.kind.startsWith("terminal_")) {
                handleTerminalHit(h);
            } else if (h.kind.startsWith("launchlog_")) {
                handleLaunchLogHit(h);
            } else if (h.kind.startsWith("search_")) {
                handleSearchHit(h);
            } else if ("shortcut".equals(h.kind)) {
                Shortcut s = getDesktopShortcut(h.index);
                if (s != null) performShortcut(s);
            } else if ("desktop_install_all".equals(h.kind)) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_SETUP);
                startRuntimeDownload();
            } else if ("start_btn".equals(h.kind)) {
                if (screen != SCREEN_DESKTOP) {
                    goScreen(SCREEN_DESKTOP);
                }
                setStartMenuOpen(true);
            } else if ("taskview_btn".equals(h.kind)) {
                if (screen == SCREEN_HOME) goScreen(SCREEN_DESKTOP);
                else goScreen(SCREEN_HOME);
            } else if ("menu_btn".equals(h.kind)) {
                quickMenuOpen = true;
                syncSearchEditState();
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

        void handleWindowHit(Hit h) {
            WinInfo w = findWindow(h.data);
            if (w == null) return;
            if ("win_min".equals(h.kind)) {
                minimizeWindow(w.id);
            } else if ("win_max".equals(h.kind)) {
                toggleMaximize(w);
            } else if ("win_close".equals(h.kind)) {
                closeWindow(w.id);
            } else {
                focusWindowById(w.id);
            }
        }

        void handleTaskbarWindow(Hit h) {
            if (h.index < 0 || h.index >= windows.size()) return;
            WinInfo w = windows.get(h.index);
            if (w == null || !w.open) return;
            if (w.minimized) {
                w.minimized = false;
                focusWindowById(w.id);
            } else if (w.id.equals(focusedWindow)) {
                minimizeWindow(w.id);
            } else {
                focusWindowById(w.id);
            }
            invalidate();
        }

        void handleFilesHit(Hit h) {
            switch (h.kind) {
                case "files_saf":
                    host.startSafPicker();
                    return;
                case "files_import_exe":
                case "files_install_any":
                    host.logShell("shell: install any exe requested from Files");
                    host.startSafFilePicker("exe");
                    return;
                case "files_downloads_toggle":
                    filesDownloadsView = !filesDownloadsView;
                    refreshDownloadsPane();
                    host.logShell("shell: files downloads view="
                            + (filesDownloadsView ? "1" : "0"));
                    invalidate();
                    return;
                case "files_dl_scrollup":
                    dlScroll = Math.max(0, dlScroll - 1);
                    invalidate();
                    return;
                case "files_dl_scrolldown":
                    dlScroll = Math.min(Math.max(0,
                            dlEntries.size() - dlLastMaxRows), dlScroll + 1);
                    invalidate();
                    return;
                case "files_dl_item":
                    refreshDownloadsPane();
                    if (h.index >= 0 && h.index < dlEntries.size()) {
                        File f = dlEntries.get(h.index);
                        if (f != null && f.isFile()) {
                            if (isWindowsExeName(f.getName())) {
                                launchExe(f.getAbsolutePath(), f.getName());
                            } else {
                                host.openWith(f.getAbsolutePath(), "",
                                        f.getName());
                            }
                        }
                        invalidate();
                    }
                    return;
                case "files_import_wcp":
                    host.startSafFilePicker("wcp");
                    return;
                case "files_c_up":
                    popC();
                    invalidate();
                    return;
                case "files_d_up":
                    popD();
                    invalidate();
                    return;
                case "files_c_scrollup":
                    cScroll = Math.max(0, cScroll - 1);
                    invalidate();
                    return;
                case "files_c_scrolldown":
                    cScroll = Math.min(
                            Math.max(0, cEntries.size() - cLastMaxRows),
                            cScroll + 1);
                    invalidate();
                    return;
                case "files_d_scrollup":
                    dScroll = Math.max(0, dScroll - 1);
                    invalidate();
                    return;
                case "files_d_scrolldown":
                    dScroll = Math.min(
                            Math.max(0, dEntries.size() - dLastMaxRows),
                            dScroll + 1);
                    invalidate();
                    return;
                case "files_c_item":
                    if (h.index >= 0 && h.index < cEntries.size()) {
                        ShellFiles.Entry en = cEntries.get(h.index);
                        if (en.dir) {
                            pushC(en.file);
                        } else {
                            handleFileTap(en.file, en.name, en.size);
                        }
                        invalidate();
                    }
                    return;
                case "files_d_item":
                    if (h.index >= 0 && h.index < dEntries.size()) {
                        ShellFiles.Entry en = dEntries.get(h.index);
                        if (en.dir) {
                            pushD(en.docId);
                        } else {
                            String uri = "";
                            try {
                                uri = DocumentsContract.buildDocumentUriUsingTree(
                                        Uri.parse(dTreeUri), en.docId).toString();
                            } catch (Exception ignored) {
                            }
                            if (en.isWindowsExecutable()) {
                                startSafImport("exe", uri);
                            } else if (en.isWcp()) {
                                startSafImport("wcp", uri);
                            } else if (!en.dir) {
                                note("files open_with name=" + en.name);
                                host.openWith("", uri, en.name);
                            }
                        }
                        invalidate();
                    }
                    return;
                default:
            }
        }

        void handleTerminalHit(Hit h) {
            switch (h.kind) {
                case "terminal_log":
                    openWindow("launchlog", true, true);
                    return;
                case "terminal_setup":
                    openWindow("setup", true, true);
                    return;
                case "terminal_clear":
                    consoleLines.clear();
                    invalidate();
                    return;
                case "terminal_scrollup":
                    consoleScroll = Math.max(0, consoleScroll - 1);
                    invalidate();
                    return;
                case "terminal_scrolldown":
                    consoleScroll++;
                    invalidate();
                    return;
                default:
            }
        }

        void handleLaunchLogHit(Hit h) {
            switch (h.kind) {
                case "launchlog_setup":
                    openWindow("setup", true, true);
                    return;
                case "launchlog_terminal":
                    openWindow("terminal", true, true);
                    return;
                case "launchlog_files":
                    openWindow("files", true, true);
                    return;
                default:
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
            if (contextShortcut >= 0 || contextDesktop) {
                contextShortcut = -1;
                contextDesktop = false;
                invalidate();
                return true;
            }
            if (quickMenuOpen) {
                quickMenuOpen = false;
                syncSearchEditState();
                invalidate();
                return true;
            }
            if (startMenuOpen) {
                setStartMenuOpen(false);
                return true;
            }
            if (screen != SCREEN_DESKTOP) {
                goScreen(SCREEN_DESKTOP);
                return true;
            }
            if (!focusedWindow.isEmpty()) {
                minimizeWindow(focusedWindow);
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
            contextDesktop = false;
            syncSearchEditState();
            invalidate();
        }

        void setStartMenuOpen(boolean open) {
            startMenuOpen = open;
            if (open) {
                quickMenuOpen = false;
                contextShortcut = -1;
                contextDesktop = false;
                dialog = null;
                allAppsStale = true;
                startAppsScroll = 0;
            }
            syncSearchEditState();
            invalidate();
        }

        void goScreen(int next) {
            if (next == SCREEN_FILES) {
                startMenuOpen = false;
                quickMenuOpen = false;
                contextShortcut = -1;
                contextDesktop = false;
                dialog = null;
                screen = SCREEN_DESKTOP;
                panelBackScreen = SCREEN_DESKTOP;
                syncSearchEditState();
                refreshLive(true);
                openWindow("files", true, true);
                return;
            }
            if (next == SCREEN_SETUP) {
                startMenuOpen = false;
                quickMenuOpen = false;
                contextShortcut = -1;
                contextDesktop = false;
                dialog = null;
                screen = SCREEN_DESKTOP;
                panelBackScreen = SCREEN_DESKTOP;
                syncSearchEditState();
                refreshLive(true);
                openWindow("setup", true, true);
                return;
            }
            if (next == SCREEN_PROGRAMS) {
                startMenuOpen = false;
                quickMenuOpen = false;
                contextShortcut = -1;
                contextDesktop = false;
                dialog = null;
                screen = SCREEN_DESKTOP;
                panelBackScreen = SCREEN_DESKTOP;
                syncSearchEditState();
                refreshLive(true);
                openWindow("programs", true, true);
                return;
            }
            if (next == SCREEN_TERMINAL) {
                startMenuOpen = false;
                quickMenuOpen = false;
                contextShortcut = -1;
                contextDesktop = false;
                dialog = null;
                screen = SCREEN_DESKTOP;
                panelBackScreen = SCREEN_DESKTOP;
                syncSearchEditState();
                refreshLive(true);
                openWindow("terminal", true, true);
                return;
            }
            if (next == SCREEN_LAUNCHLOG) {
                startMenuOpen = false;
                quickMenuOpen = false;
                contextShortcut = -1;
                contextDesktop = false;
                dialog = null;
                screen = SCREEN_DESKTOP;
                panelBackScreen = SCREEN_DESKTOP;
                syncSearchEditState();
                refreshLive(true);
                openWindow("launchlog", true, true);
                return;
            }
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
            contextDesktop = false;
            dialog = null;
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
                PocketShellView.this.updateBrowserOverlay(null);
                return;
            }

            drawWallpaper(c);
            if (screen == SCREEN_DESKTOP) {
                drawDesktopContent(c, true);
                ensureWindowsPlaced();
                drawWindows(c);
                drawTaskbar(c, true);
                if (trackpadMode) drawTrackpadPointer(c);
                if (showHud) drawHud(c);
                if (startMenuOpen) drawStartMenu(c);
                if (quickMenuOpen) drawQuickMenu(c);
                if (contextShortcut >= 0 || contextDesktop) drawContextMenu(c);
                if (altTabVisible) drawAltTab(c);
            } else {
                drawPanel(c);
                drawTaskbar(c, true);
                if (showHud) drawHud(c);
                if (quickMenuOpen) drawQuickMenu(c);
                if (altTabVisible) drawAltTab(c);
            }
            drawWebDownloadToast(c);
            if (dialog != null) drawDialog(c);
            PocketShellView.this.updateBrowserOverlay(browserOverlayRect());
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
            text(c, "v0.3.1-alpha  •  original Android shell  •  M3 Blocked",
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
            } else if ("chrome".equals(icon)) {
                c.drawCircle(0f, 0f, s * 0.22f, sp);
                c.drawLine(0f, -s * 0.22f, 0f, s * 0.22f, sp);
                c.drawLine(-s * 0.22f, 0f, s * 0.22f, 0f, sp);
                c.drawOval(new RectF(-s * 0.14f, -s * 0.22f,
                        s * 0.14f, s * 0.22f), sp);
                c.drawCircle(0f, 0f, s * 0.075f, sp);
            } else if ("download".equals(icon)) {
                c.drawLine(0f, -s * 0.22f, 0f, s * 0.08f, sp);
                c.drawLine(-s * 0.10f, -s * 0.02f, 0f, s * 0.08f, sp);
                c.drawLine(s * 0.10f, -s * 0.02f, 0f, s * 0.08f, sp);
                c.drawLine(-s * 0.20f, s * 0.16f, s * 0.20f, s * 0.16f, sp);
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
            // Built-in tools use short labels and no shortcut badge.
            desktopShortcuts.add(new Shortcut("files", "Files", "files",
                    "files", 0xFF3D7DFF, 0xFF4FD6F0, null, false));
            desktopShortcuts.add(new Shortcut("search", "Search", "search",
                    "search", 0xFF2D6CB5, 0xFF58D7EB, null, false));
            desktopShortcuts.add(new Shortcut("terminal", "Terminal",
                    "terminal", "terminal", 0xFF1E8E6E, 0xFF57D68D, null,
                    false));
            desktopShortcuts.add(new Shortcut("setup", "Setup", "setup",
                    "setup", 0xFF6C5CE7, 0xFFB388FF, null, false));
            desktopShortcuts.add(new Shortcut("programs", "Programs",
                    "programs", "programs", 0xFFE8613C, 0xFFFFB05C, null,
                    false));
            // Chrome is an external app shortcut: corner badge is reserved for
            // external/user-added app shortcuts like this one.
            desktopShortcuts.add(new Shortcut("chrome", "Chrome", "chrome",
                    "chrome", 0xFF2D6CB5, 0xFFFFC266, null, true));
            desktopShortcuts.add(new Shortcut("settings", "Settings", "settings",
                    "settings", 0xFF3E6DD6, 0xFF7A8CFF, null, false));
            desktopShortcuts.add(new Shortcut("trash", "Trash", "trash", "trash",
                    0xFFC24568, 0xFFFF7D94, null, false));
            loadPrograms();
            Set<String> pinned = pinnedProgramIds();
            if (!pinned.isEmpty()) {
                for (int i = 0; i < programs.size(); ++i) {
                    ProgramEntry p = programs.get(i);
                    if (!pinned.contains(p.id)) continue;
                    int ci = i % programC1.length;
                    desktopShortcuts.add(new Shortcut("prog_" + p.id, p.name,
                            "program", "program:" + p.id, programC1[ci],
                            programC2[ci], p.id, true));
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
            float iconScale = 0.90f + 0.22f * scalePercent;
            float labelScale = 0.90f + 0.14f * scalePercent;
            float icon = Math.min(dp(34f) * iconScale, dp(64f));
            float labelSp = 10.4f * labelScale;
            float labelH = spx(labelSp) * 1.28f;
            float cellW = Math.max(dp(84f), icon + dp(28f));
            float cellH = icon + dp(5f) + labelH + dp(9f);
            float margin = dp(16f);
            float availH = taskbarTop() - insetT - dp(18f);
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
            float y0 = insetT + dp(14f);
            for (int i = 0; i < count; ++i) {
                Shortcut s = desktopShortcuts.get(i);
                int col = i / rows;
                int row = i % rows;
                if (col >= cols) {
                    col = i % cols;
                    row = i / cols;
                }
                float cellL = rtl
                        ? (W - insetR - margin - (col + 1) * cellW)
                        : (x0 + col * cellW);
                float cellT = y0 + row * cellH;
                float cx = cellL + cellW * 0.5f;
                float cy = cellT + dp(4f) + icon * 0.5f;
                if (interactive) {
                    String gl = Math.round(cx) + "," + Math.round(cy);
                    if (!gl.equals(lastShortcutLog.get(s.id))) {
                        lastShortcutLog.put(s.id, gl);
                        host.logShell("shell: desktop shortcut " + s.id
                                + " cx=" + Math.round(cx) + " cy="
                                + Math.round(cy));
                    }
                }
                drawAppIcon(c, cx, cy, icon, s.icon, s.c1, s.c2, s.badge,
                        s.programId);
                String label = ellipsize(s.label, cellW - dp(8f), labelSp,
                        medium);
                float tw = measure(label, labelSp, medium);
                float pillW = tw + dp(10f);
                float pillH = spx(labelSp) + dp(5f);
                float pillT = cellT + dp(4f) + icon + dp(5f);
                fillRound(c, cx - pillW / 2f, pillT, cx + pillW / 2f,
                        pillT + pillH, dp(5f), 0x88101320);
                text(c, label, cx, pillT + pillH * 0.5f + spx(labelSp) * 0.35f,
                        labelSp, 0xFFF8FAFF, medium, Paint.Align.CENTER);
                if (interactive) {
                    addHit(cellL + dp(4f), cellT, cellL + cellW - dp(4f),
                            cellT + cellH - dp(4f), "shortcut", i, null);
                }
            }
            if (interactive) drawFirstRunBanner(c, x0 + cols * cellW);
        }

        void drawFirstRunBanner(Canvas c, float iconsRight) {
            boolean setupReady = "1".equals(info("m3_bundle", "0"))
                    && "1".equals(info("m3_runtime", "0"));
            if (setupReady) return;
            float left = iconsRight + dp(10f);
            float right = W - insetR - dp(16f);
            float width = right - left;
            if (width < dp(190f)) return;
            float top = insetT + dp(16f);
            float h = dp(62f);
            RectF r = new RectF(left, top, right, top + h);
            fillRound(c, r, dp(13f), 0xE61D2236);
            strokeRound(c, r, dp(13f), Math.max(1f, dp(0.9f)), 0x556C5CE7);
            fillRound(c, r.left + dp(10f), r.top + dp(11f),
                    r.left + dp(12.5f), r.bottom - dp(11f), dp(1.4f),
                    C_ACCENT);
            float btnW = Math.min(dp(150f), width * 0.48f);
            float textW = width - btnW - dp(34f);
            textEllipsis(c, "Windows apps aren't set up yet",
                    r.left + dp(20f), r.top + dp(20f), textW, 11.5f, C_TEXT,
                    bold, Paint.Align.LEFT);
            textEllipsis(c, "One tap gets everything ready for this phone.",
                    r.left + dp(20f), r.top + dp(36f), textW, 8.8f, C_DIM,
                    regular, Paint.Align.LEFT);
            textEllipsis(c, "Nothing is bundled with the app.",
                    r.left + dp(20f), r.top + dp(49f), textW, 8.2f, C_DIM2,
                    regular, Paint.Align.LEFT);
            RectF btn = new RectF(r.right - dp(10f) - btnW,
                    r.centerY() - dp(15f), r.right - dp(10f),
                    r.centerY() + dp(15f));
            drawPillButton(c, btn, "Install All Resources", true, true);
            addHit(btn, "desktop_install_all", 0, null);
        }

        void drawTaskbar(Canvas c, boolean interactive) {
            float top = taskbarTop();
            float h = dp(48f);
            float cy = top + h * 0.5f;
            fillRect(c, 0, top, W, H, 0xE60C101B);
            fillRect(c, 0, top, W, top + dp(1f), 0x26FFFFFF);

            float sz = dp(38f);
            float startL;
            float tvL;
            float menuL;
            if (rtl) {
                startL = W - insetR - dp(10f) - sz;
                tvL = startL - sz - dp(6f);
                menuL = tvL - sz - dp(6f);
            } else {
                startL = insetL + dp(10f);
                tvL = startL + sz + dp(6f);
                menuL = tvL + sz + dp(6f);
            }
            drawStartGlyph(c, startL + sz * 0.5f, cy, sz * 0.62f);
            if (interactive) {
                addHit(startL - dp(2f), top + dp(3f), startL + sz + dp(2f),
                        top + h - dp(3f), "start_btn", 0, null);
            }
            drawTaskViewGlyph(c, tvL + sz * 0.5f, cy, sz * 0.44f, C_DIM);
            if (interactive) {
                addHit(tvL - dp(2f), top + dp(3f), tvL + sz + dp(2f),
                        top + h - dp(3f), "taskview_btn", 0, null);
            }
            for (int i = -1; i <= 1; ++i) {
                line(c, menuL + sz * 0.28f, cy + i * sz * 0.20f,
                        menuL + sz * 0.72f, cy + i * sz * 0.20f, dp(2.2f),
                        C_TEXT);
            }
            if (interactive) {
                addHit(menuL - dp(2f), top + dp(3f), menuL + sz + dp(2f),
                        top + h - dp(3f), "menu_btn", 0, null);
            }

            // Tray: clock/date, network, runtime M3 chip, battery.
            float timeSp = 13.5f;
            float dateSp = 9.5f;
            float clockW = Math.max(measure(timeText, timeSp, bold),
                    measure(dateText, dateSp, regular));
            float x;
            if (rtl) {
                float left = insetL + dp(12f);
                text(c, timeText, left, cy - dp(1.5f), timeSp, C_TEXT, bold,
                        Paint.Align.LEFT);
                text(c, dateText, left, cy + dp(12f), dateSp, C_DIM, regular,
                        Paint.Align.LEFT);
                x = left + clockW + dp(12f);
            } else {
                float right = W - insetR - dp(12f);
                text(c, timeText, right, cy - dp(1.5f), timeSp, C_TEXT, bold,
                        Paint.Align.RIGHT);
                text(c, dateText, right, cy + dp(12f), dateSp, C_DIM, regular,
                        Paint.Align.RIGHT);
                x = right - clockW - dp(12f);
            }

            // M3 runtime chip.
            float chipW = dp(38f);
            float chipH = dp(19f);
            float chipL = rtl ? x : x - chipW;
            float chipR = chipL + chipW;
            fillRound(c, chipL, cy - chipH * 0.5f, chipR, cy + chipH * 0.5f,
                    dp(6f), 0xCC141A2B);
            strokeRound(c, chipL, cy - chipH * 0.5f, chipR, cy + chipH * 0.5f,
                    dp(6f), Math.max(1f, dp(0.8f)), 0x33FFFFFF);
            boolean m3Ready = "1".equals(info("m3_runtime", "0"))
                    && "1".equals(info("m3_bundle", "0"));
            resetShape();
            sp.setColor(m3Ready ? C_GREEN : C_AMBER);
            c.drawCircle(chipL + dp(8f), cy, dp(2.6f), sp);
            text(c, "M3", chipL + dp(14f), cy + spx(3.2f), 8.5f,
                    m3Ready ? C_TEXT : C_AMBER, bold, Paint.Align.LEFT);
            x = rtl ? chipR + dp(8f) : chipL - dp(8f);

            // Network glyph.
            float ns = dp(18f);
            drawNetworkGlyph(c, rtl ? x + ns * 0.5f : x - ns * 0.5f, cy,
                    ns * 0.44f, networkConnected ? C_CYAN : 0xFF6B7490,
                    networkConnected);
            x = rtl ? x + ns + dp(7f) : x - ns - dp(7f);

            // Battery glyph + percent.
            float bs = dp(21f);
            if (rtl) {
                drawBatteryGlyph(c, x, cy, bs, batteryPct);
                if (batteryPct >= 0) {
                    text(c, batteryPct + "%", x + bs + dp(4f),
                            cy + spx(3.2f), 8.5f, C_DIM, regular,
                            Paint.Align.LEFT);
                    x += bs + measure(batteryPct + "%", 8.5f, regular)
                            + dp(10f);
                } else {
                    x += bs + dp(6f);
                }
            } else {
                drawBatteryGlyph(c, x - bs, cy, bs, batteryPct);
                if (batteryPct >= 0) {
                    text(c, batteryPct + "%", x - bs - dp(4f),
                            cy + spx(3.2f), 8.5f, C_DIM, regular,
                            Paint.Align.RIGHT);
                    x -= bs + measure(batteryPct + "%", 8.5f, regular)
                            + dp(10f);
                } else {
                    x -= bs + dp(6f);
                }
            }
            if (showHud) {
                resetShape();
                sp.setColor(C_ACCENT);
                c.drawCircle(x, cy, dp(2.5f), sp);
            }

            // Open window buttons between the menu block and the tray.
            float winAreaL;
            float winAreaR;
            if (rtl) {
                winAreaL = x + dp(8f);
                winAreaR = menuL - dp(8f);
            } else {
                winAreaL = menuL + sz + dp(8f);
                winAreaR = x - dp(8f);
            }
            int openCount = 0;
            for (WinInfo w : windows) {
                if (w.open) openCount++;
            }
            StringBuilder tl = new StringBuilder("shell: taskbar");
            tl.append(" taskview cx=").append(Math.round(tvL + sz * 0.5f))
                    .append(" cy=").append(Math.round(cy))
                    .append(" start cx=").append(Math.round(startL + sz * 0.5f))
                    .append(" cy=").append(Math.round(cy))
                    .append(" menu cx=").append(Math.round(menuL + sz * 0.5f))
                    .append(" cy=").append(Math.round(cy));
            if (openCount > 0 && winAreaR - winAreaL > dp(36f)) {
                float gap = dp(4f);
                float bw = (winAreaR - winAreaL - gap * (openCount - 1))
                        / openCount;
                if (bw > dp(108f)) bw = dp(108f);
                if (bw < dp(36f)) bw = dp(36f);
                float bx = rtl ? winAreaR - bw : winAreaL;
                for (int i = 0; i < windows.size(); ++i) {
                    WinInfo w = windows.get(i);
                    if (!w.open) continue;
                    boolean active = w.id.equals(focusedWindow)
                            && !w.minimized;
                    RectF r = new RectF(bx, top + dp(5f), bx + bw,
                            top + h - dp(5f));
                    fillRound(c, r, dp(8f), active ? 0x33FFFFFF
                            : (w.minimized ? 0x12FFFFFF : 0x1CFFFFFF));
                    if (active) {
                        fillRound(c, bx + dp(6f), top + h - dp(4f),
                                bx + bw - dp(6f), top + h - dp(1.5f),
                                dp(1f), C_ACCENT);
                    }
                    float isz = Math.min(dp(20f), bw - dp(8f));
                    if (isz < dp(8f)) isz = dp(8f);
                    if (rtl) {
                        drawAppIcon(c, bx + bw - dp(6f) - isz * 0.5f, cy,
                                isz, w.icon, w.c1, w.c2, false, null);
                        if (bw >= dp(72f)) {
                            float tx = bx + dp(6f);
                            textEllipsis(c, w.title, bx + bw - dp(8f) - isz
                                    - dp(5f), cy + spx(3.4f),
                                    bw - isz - dp(19f), 9.5f,
                                    active ? C_TEXT : C_DIM, medium,
                                    Paint.Align.RIGHT);
                        }
                    } else {
                        drawAppIcon(c, bx + dp(6f) + isz * 0.5f, cy, isz,
                                w.icon, w.c1, w.c2, false, null);
                        if (bw >= dp(72f)) {
                            float tx = bx + dp(8f) + isz + dp(5f);
                            textEllipsis(c, w.title, tx, cy + spx(3.4f),
                                    bx + bw - tx - dp(6f), 9.5f,
                                    active ? C_TEXT : C_DIM, medium,
                                    Paint.Align.LEFT);
                        }
                    }
                    if (interactive) addHit(r, "task_win", i, w.id);
                    tl.append(" win=").append(w.id)
                            .append(" cx=").append(Math.round(r.centerX()))
                            .append(" cy=").append(Math.round(r.centerY()));
                    bx += rtl ? -(bw + gap) : (bw + gap);
                }
            }
            String tls = tl.toString();
            if (!tls.equals(lastTaskbarLog)) {
                lastTaskbarLog = tls;
                host.logShell(tls);
            }
        }

        // ---------------------------------------------------------------
        // Floating windows
        // ---------------------------------------------------------------

        void drawWindows(Canvas c) {
            for (WinInfo w : windows) {
                if (w.open && !w.minimized
                        && !w.id.equals(focusedWindow)) {
                    drawWindow(c, w, false);
                }
            }
            WinInfo f = findWindow(focusedWindow);
            if (f != null && f.open && !f.minimized) {
                drawWindow(c, f, true);
            }
        }

        void drawWindow(Canvas c, WinInfo w, boolean focused) {
            RectF b = winBounds(w);
            float rad = dp(12f);
            float th = winTitleH();
            fillRound(c, b.left + dp(3f), b.top + dp(6f),
                    b.right + dp(3f), b.bottom + dp(6f), rad, 0x66000000);
            resetShape();
            sp.setShader(new LinearGradient(b.left, b.top, b.right, b.bottom,
                    new int[]{0xFC20243A, 0xFC121627}, null,
                    Shader.TileMode.CLAMP));
            c.drawRoundRect(b, rad, rad, sp);
            strokeRound(c, b, rad, Math.max(1f, dp(focused ? 1.3f : 0.8f)),
                    focused ? 0x66FFFFFF : 0x30FFFFFF);
            boolean resizing = w.id.equals(resizeWinId);
            if (resizing) {
                // Edge-resize indicator highlight: accent border + corner brackets.
                strokeRound(c, b, rad, Math.max(2f, dp(2.2f)), C_ACCENT);
                float br = dp(13f);
                float bx0 = b.left + dp(2f);
                float by0 = b.top + dp(2f);
                float bx1 = b.right - dp(2f);
                float by1 = b.bottom - dp(2f);
                float bw = Math.max(2f, dp(2.4f));
                line(c, bx0, by0, bx0 + br, by0, bw, C_CYAN);
                line(c, bx0, by0, bx0, by0 + br, bw, C_CYAN);
                line(c, bx1, by0, bx1 - br, by0, bw, C_CYAN);
                line(c, bx1, by0, bx1, by0 + br, bw, C_CYAN);
                line(c, bx0, by1, bx0 + br, by1, bw, C_CYAN);
                line(c, bx0, by1, bx0, by1 - br, bw, C_CYAN);
                line(c, bx1, by1, bx1 - br, by1, bw, C_CYAN);
                line(c, bx1, by1, bx1, by1 - br, bw, C_CYAN);
            }
            addHit(b, "win_focus", 0, w.id);
            fillRound(c, b.left + dp(1f), b.top + dp(1f),
                    b.right - dp(1f), b.top + th, rad * 0.8f,
                    focused ? 0x26FFFFFF : 0x14FFFFFF);
            line(c, b.left + dp(1f), b.top + th, b.right - dp(1f),
                    b.top + th, Math.max(1f, dp(0.8f)), 0x22FFFFFF);
            float isz = Math.min(dp(18f), th - dp(8f));
            drawAppIcon(c, b.left + dp(10f) + isz * 0.5f, b.top + th * 0.5f,
                    isz, w.icon, w.c1, w.c2, false, null);
            float btnW = dp(28f);
            float titleMax = b.width() - dp(16f) - isz - btnW * 3f - dp(6f);
            textEllipsis(c, w.title, b.left + dp(10f) + isz + dp(7f),
                    b.top + th * 0.5f + spx(3.6f),
                    Math.max(dp(50f), titleMax), 10.5f,
                    focused ? C_TEXT : C_DIM, medium, Paint.Align.LEFT);
            float bcy = b.top + th * 0.5f;
            float closeCx = b.right - dp(18f);
            float maxCx = closeCx - btnW;
            float minCx = maxCx - btnW;
            line(c, minCx - dp(5f), bcy, minCx + dp(5f), bcy, dp(1.6f), C_DIM);
            if (w.maximized) {
                strokeRound(c, maxCx - dp(5f), bcy - dp(5f),
                        maxCx + dp(3f), bcy + dp(3f), dp(1.5f),
                        Math.max(1.3f, dp(1.4f)), C_DIM);
                strokeRound(c, maxCx - dp(3f), bcy - dp(3f),
                        maxCx + dp(5f), bcy + dp(5f), dp(1.5f),
                        Math.max(1.3f, dp(1.4f)), C_DIM);
            } else {
                strokeRound(c, maxCx - dp(5f), bcy - dp(5f),
                        maxCx + dp(5f), bcy + dp(5f), dp(1.5f),
                        Math.max(1.3f, dp(1.4f)), C_DIM);
            }
            line(c, closeCx - dp(4.5f), bcy - dp(4.5f),
                    closeCx + dp(4.5f), bcy + dp(4.5f), dp(1.6f),
                    0xFFFF9AA6);
            line(c, closeCx - dp(4.5f), bcy + dp(4.5f),
                    closeCx + dp(4.5f), bcy - dp(4.5f), dp(1.6f),
                    0xFFFF9AA6);
            addHit(minCx - dp(13f), bcy - dp(13f), minCx + dp(13f),
                    bcy + dp(13f), "win_min", 0, w.id);
            addHit(maxCx - dp(13f), bcy - dp(13f), maxCx + dp(13f),
                    bcy + dp(13f), "win_max", 0, w.id);
            addHit(closeCx - dp(13f), bcy - dp(13f), closeCx + dp(13f),
                    bcy + dp(13f), "win_close", 0, w.id);
            addHit(b.left, b.top, b.right - btnW * 3f - dp(8f),
                    b.top + th, "win_title", 0, w.id);
            RectF content = new RectF(b.left + dp(2f), b.top + th + dp(2f),
                    b.right - dp(2f), b.bottom - dp(2f));
            c.save();
            c.clipRect(content);
            if ("files".equals(w.id)) {
                drawFiles(c, content);
            } else if ("setup".equals(w.id)) {
                drawSetup(c, content);
            } else if ("programs".equals(w.id)) {
                drawPrograms(c, content);
            } else if ("terminal".equals(w.id)) {
                drawTerminal(c, content);
            } else if ("launchlog".equals(w.id)) {
                drawLaunchLog(c, content);
            } else if ("search".equals(w.id)) {
                drawSearch(c, content);
            } else if ("browser".equals(w.id)) {
                drawBrowserPlaceholder(c, content);
            }
            c.restore();
            if (!w.maximized) {
                float gx = b.right - dp(5f);
                float gy = b.bottom - dp(5f);
                for (int i = 0; i < 2; ++i) {
                    line(c, gx - dp(4f) - i * dp(5f), gy - dp(2f),
                            gx - dp(2f), gy - dp(4f) - i * dp(5f),
                            dp(1.4f), 0x66FFFFFF);
                }
                addHit(b.right - dp(40f), b.bottom - dp(40f), b.right,
                        b.bottom, "win_resize", 0, w.id);
            }
        }

        void drawBrowserPlaceholder(Canvas c, RectF content) {
            fillRound(c, content.left + dp(2f), content.top + dp(2f),
                    content.right - dp(2f), content.bottom - dp(2f), dp(6f),
                    0xFF121627);
            textEllipsis(c,
                    "In-app Browser — open an official page from Get Programs",
                    content.centerX(), content.centerY(),
                    Math.max(dp(60f), content.width() - dp(24f)), 9.5f, C_DIM,
                    regular, Paint.Align.CENTER);
        }

        void drawTrackpadPointer(Canvas c) {
            if (pointerX < 0f || pointerY < 0f) {
                pointerX = W * 0.60f;
                pointerY = H * 0.42f;
            }
            float cardW = Math.min(dp(420f), W - insetL - insetR - dp(16f));
            float cardL = rtl ? W - insetR - dp(8f) - cardW
                    : insetL + dp(8f);
            float cardT = insetT + dp(8f);
            float cardH = dp(74f);
            float l = cardL + dp(10f);
            float r = cardL + cardW - dp(10f);
            fillRound(c, cardL, cardT, cardL + cardW, cardT + cardH, dp(12f),
                    0xCC141A2B);
            strokeRound(c, cardL, cardT, cardL + cardW, cardT + cardH,
                    dp(12f), Math.max(1f, dp(0.8f)), 0x3AFFFFFF);
            resetShape();
            sp.setColor(capturedMouse ? C_AMBER : C_CYAN);
            c.drawCircle(l + dp(2f), cardT + dp(11f), dp(2.4f), sp);
            String hint = capturedMouse
                    ? "TRACKPAD • CAPTURED DELTA • tap click • hold right-click"
                    : "TRACKPAD MOUSE MODE • tap click • hold right-click • 2F scroll";
            textEllipsis(c, hint, l + dp(8f), cardT + dp(14f),
                    r - l - dp(8f), 8.2f, C_TEXT, medium,
                    Paint.Align.LEFT);

            // Pointer speed slider (40%..300%).
            text(c, "Pointer speed", l, cardT + dp(35f), 8.4f, C_DIM, medium,
                    Paint.Align.LEFT);
            float trackL = l + dp(64f);
            float trackR = Math.min(r - dp(44f), trackL + dp(190f));
            float barY = cardT + dp(32f);
            float barH = dp(4.5f);
            float f = (clampInt(pointerSpeed, 40, 300) - 40) / 260f;
            fillRound(c, trackL, barY, trackR, barY + barH, barH * 0.5f,
                    0x33FFFFFF);
            gradientRound(c, trackL, barY,
                    trackL + Math.max(dp(5f), (trackR - trackL) * f),
                    barY + barH, barH * 0.5f, C_ACCENT, C_PINK);
            resetShape();
            sp.setColor(0xFFFFFFFF);
            c.drawCircle(trackL + (trackR - trackL) * f,
                    barY + barH * 0.5f, barH * 1.3f, sp);
            text(c, pointerSpeed + "%", trackR + dp(7f), cardT + dp(35f),
                    8.4f, C_ACCENT, bold, Paint.Align.LEFT);
            tpSpeedTrackRect.set(trackL, barY - dp(8f), trackR,
                    barY + barH + dp(8f));
            addHit(tpSpeedTrackRect, "tp_speed", 0, null);

            // Row 3: captured delta and one-finger-draws toggles.
            float cy3 = cardT + dp(57f);
            float half = (r - l) * 0.5f;
            text(c, "Captured delta", l + dp(2f), cy3 + spx(3.4f), 8.4f,
                    capturedMouse ? C_TEXT : C_DIM, medium,
                    Paint.Align.LEFT);
            drawToggle(c, l + half - dp(10f), cy3, capturedMouse);
            addHit(l, cy3 - dp(13f), l + half - dp(10f), cy3 + dp(13f),
                    "tp_captured", 0, null);
            float l2 = l + half;
            text(c, "One finger draws", l2 + dp(2f), cy3 + spx(3.4f), 8.4f,
                    oneFingerDraws ? C_TEXT : C_DIM, medium,
                    Paint.Align.LEFT);
            drawToggle(c, r, cy3, oneFingerDraws);
            addHit(l2, cy3 - dp(13f), r, cy3 + dp(13f),
                    "tp_onefinger", 0, null);
            String tlog = "shell: trackpad overlay speed="
                    + Math.round(tpSpeedTrackRect.centerX()) + ","
                    + Math.round(tpSpeedTrackRect.centerY())
                    + " captured=" + Math.round(l + half - dp(29f)) + ","
                    + Math.round(cy3) + " onefinger="
                    + Math.round(r - dp(19f)) + "," + Math.round(cy3);
            if (!tlog.equals(lastTrackpadLog)) {
                lastTrackpadLog = tlog;
                host.logShell(tlog);
            }

            long now = SystemClock.uptimeMillis();
            if (tpRippleX >= 0f && now - tpRippleAt < 260L) {
                float ff = (now - tpRippleAt) / 260f;
                float rr = dp(8f + ff * 14f);
                strokeRound(c, tpRippleX - rr, tpRippleY - rr,
                        tpRippleX + rr, tpRippleY + rr, dp(6f),
                        Math.max(1f, dp(1.6f)),
                        (int) ((1f - ff) * 0xCC58D7EB));
            }
            if (capturedMouse) {
                resetShape();
                sp.setStyle(Paint.Style.STROKE);
                sp.setStrokeWidth(Math.max(1.4f, dp(1.5f)));
                sp.setColor(0xFFFFFFFF);
                c.drawCircle(pointerX, pointerY, dp(6.5f), sp);
                sp.setColor(0xFF0B1020);
                sp.setStrokeWidth(Math.max(1f, dp(1f)));
                c.drawCircle(pointerX, pointerY, dp(7.8f), sp);
                line(c, pointerX - dp(10f), pointerY, pointerX - dp(3f),
                        pointerY, dp(1.4f), C_AMBER);
                line(c, pointerX + dp(3f), pointerY, pointerX + dp(10f),
                        pointerY, dp(1.4f), C_AMBER);
                line(c, pointerX, pointerY - dp(10f), pointerX,
                        pointerY - dp(3f), dp(1.4f), C_AMBER);
                line(c, pointerX, pointerY + dp(3f), pointerX,
                        pointerY + dp(10f), dp(1.4f), C_AMBER);
            } else {
                Path p = new Path();
                p.moveTo(pointerX, pointerY);
                p.lineTo(pointerX, pointerY + dp(17f));
                p.lineTo(pointerX + dp(4.6f), pointerY + dp(12.6f));
                p.lineTo(pointerX + dp(8.2f), pointerY + dp(20f));
                p.lineTo(pointerX + dp(11.2f), pointerY + dp(18.6f));
                p.lineTo(pointerX + dp(7.6f), pointerY + dp(11.2f));
                p.lineTo(pointerX + dp(13.6f), pointerY + dp(10.8f));
                p.close();
                c.save();
                c.translate(dp(1.4f), dp(1.4f));
                resetShape();
                sp.setColor(0x99000000);
                c.drawPath(p, sp);
                c.restore();
                resetShape();
                sp.setColor(0xFFFFFFFF);
                c.drawPath(p, sp);
                resetShape();
                sp.setStyle(Paint.Style.STROKE);
                sp.setStrokeWidth(Math.max(1f, dp(1.1f)));
                sp.setColor(0xFF0B1020);
                c.drawPath(p, sp);
            }
            if (!tpLastEvent.isEmpty()) {
                float lx = Math.min(pointerX + dp(14f), W - dp(110f));
                text(c, tpLastEvent, lx, pointerY + dp(25f), 8f, C_CYAN,
                        medium, Paint.Align.LEFT);
            }
        }

        void drawAltTab(Canvas c) {
            ArrayList<WinInfo> list = new ArrayList<>();
            for (WinInfo w : windows) {
                if (w.open && !w.minimized) list.add(w);
            }
            if (list.isEmpty()) return;
            float tileW = dp(118f);
            float tileH = dp(74f);
            float gap = dp(8f);
            float pad = dp(12f);
            float maxW = W - insetL - insetR - dp(24f);
            float cardW = Math.min(maxW, list.size() * (tileW + gap)
                    - gap + pad * 2f);
            float cardH = tileH + pad * 2f + dp(20f);
            float left = (W - cardW) * 0.5f;
            float top = taskbarTop() - cardH - dp(16f);
            fillRound(c, left, top, left + cardW, top + cardH, dp(14f),
                    0xEE141828);
            strokeRound(c, left, top, left + cardW, top + cardH, dp(14f),
                    Math.max(1f, dp(1f)), 0x44FFFFFF);
            text(c, "Alt+Tab — switch window", left + pad, top + dp(15f),
                    9f, C_DIM, medium, Paint.Align.LEFT);
            float bx = left + pad;
            float by = top + dp(22f);
            for (int i = 0; i < list.size(); ++i) {
                WinInfo w = list.get(i);
                boolean active = w.id.equals(altTabId);
                RectF r = new RectF(bx, by, bx + tileW, by + tileH);
                fillRound(c, r, dp(10f),
                        active ? 0x336C5CE7 : 0x1AFFFFFF);
                strokeRound(c, r, dp(10f),
                        Math.max(1f, dp(active ? 1.6f : 0.8f)),
                        active ? C_ACCENT : 0x22FFFFFF);
                drawAppIcon(c, r.centerX(), r.top + dp(24f), dp(22f),
                        w.icon, w.c1, w.c2, false, null);
                textEllipsis(c, w.title, r.centerX(), r.bottom - dp(11f),
                        tileW - dp(12f), 9.5f,
                        active ? C_TEXT : C_DIM, medium,
                        Paint.Align.CENTER);
                addHit(r, "task_win", windows.indexOf(w), w.id);
                bx += tileW + gap;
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
            float iconCx = rtl ? sr.right - dp(18f) : sr.left + dp(18f);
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
            float contentTop = y;
            float contentBottom = footerTop - dp(6f);

            // Live filter across pinned, recent, and the full Apps A-Z list.
            visiblePinned.clear();
            visibleRecent.clear();
            for (AppEntry e : pinnedEntries) {
                if (matches(e.label, e.sub, searchQuery)) visiblePinned.add(e);
            }
            for (AppEntry e : recentEntries) {
                if (matches(e.label, e.sub, searchQuery)) visibleRecent.add(e);
            }
            if (allAppsStale) {
                buildAllApps();
                allAppsStale = false;
            }
            visibleApps.clear();
            for (AppEntry e : allApps) {
                if (matches(e.label, e.sub, searchQuery)) visibleApps.add(e);
            }

            // Two panes: Pinned + Recently added, and scrollable Apps A-Z.
            float gap = dp(12f);
            float innerW = right - left;
            float leftW = Math.min(dp(250f), innerW * 0.44f);
            if (leftW < dp(150f)) leftW = innerW * 0.44f;
            float pinnedL;
            float pinnedR;
            float appsL;
            float appsR;
            if (rtl) {
                appsL = left;
                appsR = left + innerW - leftW - gap;
                pinnedL = appsR + gap;
                pinnedR = right;
            } else {
                pinnedL = left;
                pinnedR = left + leftW;
                appsL = pinnedR + gap;
                appsR = right;
            }
            float divX = rtl ? appsR + gap * 0.5f : pinnedR + gap * 0.5f;
            fillRect(c, divX, contentTop + dp(2f), divX + Math.max(1f, dp(0.8f)),
                    contentBottom, 0x1FFFFFFF);

            // ---- Left pane: Pinned grid (4 cols x 2 rows) ----
            text(c, "Pinned", pinnedL + dp(2f), contentTop + dp(11f), 11.5f,
                    C_DIM, medium, Paint.Align.LEFT);
            if (!searchQuery.trim().isEmpty()) {
                text(c, visiblePinned.size() + " match"
                                + (visiblePinned.size() == 1 ? "" : "es"),
                        pinnedR - dp(2f), contentTop + dp(11f), 9f, C_DIM2,
                        regular, Paint.Align.RIGHT);
            }
            float gridTop = contentTop + dp(20f);
            float recentH = dp(64f);
            float recentTop = Math.max(gridTop + dp(84f),
                    contentBottom - recentH);
            float gridBottom = recentTop - dp(6f);
            if (visiblePinned.isEmpty()) {
                text(c, "No pinned matches for \"" + searchQuery + "\"",
                        (pinnedL + pinnedR) * 0.5f,
                        (gridTop + gridBottom) * 0.5f, 10.5f, C_DIM, regular,
                        Paint.Align.CENTER);
            } else {
                int cols = 4;
                int totalSlots = 8;
                float gridH = Math.max(dp(40f), gridBottom - gridTop);
                float rowH = gridH / 2f;
                float cellW = (pinnedR - pinnedL) / cols;
                float iconSize = Math.max(dp(18f), Math.min(dp(32f), rowH
                        - spx(9.5f) - dp(12f)));
                float labelSp = 9.5f;
                for (int i = 0; i < visiblePinned.size() && i < totalSlots; ++i) {
                    AppEntry e = visiblePinned.get(i);
                    int col = i % cols;
                    int row = i / cols;
                    float cellL = rtl
                            ? pinnedR - (col + 1) * cellW
                            : pinnedL + col * cellW;
                    float cellT = gridTop + row * rowH;
                    float cx = cellL + cellW * 0.5f;
                    float cy = cellT + dp(2f) + iconSize * 0.5f;
                    drawAppIcon(c, cx, cy, iconSize, e.icon, e.c1, e.c2,
                            false, null);
                    String label = ellipsize(e.label, cellW - dp(4f), labelSp,
                            regular);
                    text(c, label, cx, cy + iconSize * 0.5f + dp(4f)
                                    + spx(labelSp),
                            labelSp, C_TEXT, regular, Paint.Align.CENTER);
                    addHit(cellL, cellT, cellL + cellW, cellT + rowH,
                            "start_pinned", i, null);
                }
            }

            // Recently added compact 2-column list.
            text(c, "Recently added", pinnedL + dp(2f), recentTop + dp(11f),
                    11.5f, C_DIM, medium, Paint.Align.LEFT);
            if (visibleRecent.isEmpty()) {
                text(c, "No recent matches", (pinnedL + pinnedR) * 0.5f,
                        recentTop + dp(38f), 10f, C_DIM2, regular,
                        Paint.Align.CENTER);
            } else {
                int rCols = 2;
                float rRowH = Math.max(dp(15f), Math.min(dp(20f),
                        (contentBottom - (recentTop + dp(17f)) - dp(2f)) / 2f));
                float rCellW = (pinnedR - pinnedL) / rCols;
                float listTop = recentTop + dp(16f);
                float dotSize = Math.min(dp(11f), rRowH - dp(4f));
                for (int i = 0; i < visibleRecent.size() && i < 4; ++i) {
                    AppEntry e = visibleRecent.get(i);
                    int col = i % rCols;
                    int row = i / rCols;
                    float cellL = rtl
                            ? pinnedR - (col + 1) * rCellW
                            : pinnedL + col * rCellW;
                    float cellT = listTop + row * rRowH;
                    drawTinyIcon(c, cellL + dp(8f), cellT + rRowH * 0.5f,
                            dotSize, e.icon, e.c1, e.c2);
                    String label = ellipsize(e.label, rCellW - dp(24f), 10f,
                            regular);
                    text(c, label, cellL + dp(18f), cellT + rRowH * 0.5f
                                    + spx(10f) * 0.35f,
                            10f, C_TEXT, regular, Paint.Align.LEFT);
                    addHit(cellL, cellT, cellL + rCellW, cellT + rRowH,
                            "start_recent", i, null);
                }
            }

            // ---- Right pane: scrollable 2-column Apps A-Z ----
            text(c, "Apps A–Z", appsL + dp(2f), contentTop + dp(11f), 11.5f,
                    C_DIM, medium, Paint.Align.LEFT);
            text(c, visibleApps.size() + (searchQuery.trim().isEmpty()
                            ? " apps" : " matches"),
                    appsR - dp(54f), contentTop + dp(11f), 9f, C_DIM2,
                    regular, Paint.Align.RIGHT);
            float arrowSz = dp(22f);
            float arrowT = contentTop;
            RectF up = new RectF(appsR - arrowSz * 2f - dp(2f), arrowT,
                    appsR - arrowSz - dp(2f), arrowT + arrowSz);
            RectF down = new RectF(appsR - arrowSz, arrowT, appsR,
                    arrowT + arrowSz);
            fillRound(c, up, dp(6f), 0x1AFFFFFF);
            fillRound(c, down, dp(6f), 0x1AFFFFFF);
            text(c, "▲", up.centerX(), up.centerY() + spx(7f), 8.5f,
                    startAppsScroll > 0 ? C_TEXT : C_DIM2, medium,
                    Paint.Align.CENTER);
            text(c, "▼", down.centerX(), down.centerY() + spx(7f), 8.5f,
                    C_TEXT, medium, Paint.Align.CENTER);
            addHit(up, "start_apps_up", 0, null);
            addHit(down, "start_apps_down", 0, null);

            float listTop = contentTop + dp(20f);
            float listBottom = contentBottom;
            float rowH = dp(30f);
            int maxRows = Math.max(1,
                    (int) Math.floor((listBottom - listTop) / rowH));
            startAppsLastMaxRows = maxRows;
            int totalRows = (visibleApps.size() + 1) / 2;
            int maxScroll = Math.max(0, totalRows - maxRows);
            startAppsScroll = clampInt(startAppsScroll, 0, maxScroll);
            if (visibleApps.isEmpty()) {
                text(c, searchQuery.trim().isEmpty()
                                ? "No apps available"
                                : "No apps match \"" + searchQuery + "\"",
                        (appsL + appsR) * 0.5f, (listTop + listBottom) * 0.5f,
                        10.5f, C_DIM2, regular, Paint.Align.CENTER);
            } else {
                float colW = (appsR - appsL) / 2f;
                for (int r = 0; r < maxRows; ++r) {
                    int rowIndex = startAppsScroll + r;
                    if (rowIndex >= totalRows) break;
                    for (int col = 0; col < 2; ++col) {
                        int idx = rowIndex * 2 + col;
                        if (idx >= visibleApps.size()) break;
                        AppEntry e = visibleApps.get(idx);
                        float cellL = rtl ? appsR - (col + 1) * colW
                                : appsL + col * colW;
                        float cellT = listTop + r * rowH;
                        fillRound(c, cellL + dp(1f), cellT + dp(1f),
                                cellL + colW - dp(3f), cellT + rowH - dp(2f),
                                dp(6f), 0x0FFFFFFF);
                        float isz = dp(20f);
                        drawAppIcon(c, cellL + dp(13f),
                                cellT + rowH * 0.5f, isz, e.icon, e.c1, e.c2,
                                false, null);
                        float tx = cellL + dp(27f);
                        float tw = colW - dp(33f);
                        String label = ellipsize(e.label, tw, 10f, medium);
                        text(c, label, tx, cellT + dp(12.5f), 10f, C_TEXT,
                                medium, Paint.Align.LEFT);
                        String sub = ellipsize(e.sub, tw, 8f, regular);
                        text(c, sub, tx, cellT + dp(23f), 8f, C_DIM,
                                regular, Paint.Align.LEFT);
                        addHit(cellL, cellT, cellL + colW, cellT + rowH,
                                "start_app", idx, null);
                    }
                }
                // Slim scrollbar on the pane's outer edge.
                if (maxScroll > 0) {
                    float trackH = listBottom - listTop;
                    float thumbH = Math.max(dp(18f), trackH * maxRows
                            / (float) totalRows);
                    float thumbT = listTop + (trackH - thumbH)
                            * (startAppsScroll / (float) maxScroll);
                    float sbX = rtl ? appsL - dp(1f) : appsR + dp(1f);
                    fillRound(c, sbX, thumbT, sbX + Math.max(dp(2f), dp(2.5f)),
                            thumbT + thumbH, dp(2f), 0x66FFFFFF);
                }
            }

            // Footer: avatar/label and Power button, mirrored on RTL.
            RectF fr = startFooterRect;
            fillRect(c, fr.left, fr.top, fr.right, fr.top + dp(1f),
                    0x1FFFFFFF);
            float fcy = (fr.top + dp(1f) + fr.bottom) * 0.5f;
            float avatarR = dp(11f);
            float avatarX = rtl ? fr.right - avatarR : fr.left + avatarR;
            resetShape();
            sp.setShader(new LinearGradient(avatarX - avatarR,
                    fcy - avatarR, avatarX + avatarR, fcy + avatarR,
                    new int[]{C_ACCENT, C_PINK}, null, Shader.TileMode.CLAMP));
            c.drawCircle(avatarX, fcy, avatarR, sp);
            resetShape();
            sp.setColor(0xFFFFFFFF);
            c.drawCircle(avatarX, fcy - dp(2.6f), dp(3.2f), sp);
            c.drawRoundRect(new RectF(avatarX - dp(5.6f),
                    fcy + dp(1.8f), avatarX + dp(5.6f),
                    fcy + dp(7.8f)), dp(3.2f), dp(3.2f), sp);
            float nameX = rtl ? fr.right - avatarR * 2f - dp(9f)
                    : fr.left + avatarR * 2f + dp(9f);
            Paint.Align nameAlign = rtl ? Paint.Align.RIGHT
                    : Paint.Align.LEFT;
            text(c, "Local user", nameX, fcy - dp(1f), 11.5f, C_TEXT, medium,
                    nameAlign);
            text(c, "PocketNT Lab  •  M3 Blocked", nameX, fcy + dp(9.5f),
                    8.5f, C_DIM, regular, nameAlign);
            float instW = Math.min(dp(122f), fr.width() * 0.28f);
            float instCx = (fr.left + fr.right) * 0.5f;
            RectF inst = new RectF(instCx - instW * 0.5f, fr.top + dp(6f),
                    instCx + instW * 0.5f, fr.bottom - dp(6f));
            fillRound(c, inst, dp(8f), 0x24FFFFFF);
            strokeRound(c, inst, dp(8f), Math.max(1f, dp(0.7f)),
                    0x3DFFFFFF);
            text(c, "Install .exe / .msi", inst.centerX(),
                    inst.centerY() + spx(3.4f), 9.4f, C_TEXT, medium,
                    Paint.Align.CENTER);
            addHit(inst, "start_install_any", 0, null);
            float powerR = dp(12f);
            float pcx = rtl ? fr.left + powerR + dp(2f)
                    : fr.right - powerR - dp(2f);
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
            if (rtl) {
                addHit(fr.left, fcy - dp(16f), pcx + dp(18f),
                        fcy + dp(16f), "start_power", 0, null);
                addHit(fr.right - dp(170f), fr.top, fr.right, fr.bottom,
                        "start_avatar", 0, null);
            } else {
                addHit(pcx - dp(18f), fcy - dp(16f), fr.right,
                        fcy + dp(16f), "start_power", 0, null);
                addHit(fr.left, fr.top, fr.left + dp(170f), fr.bottom,
                        "start_avatar", 0, null);
            }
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
                case "start_app":
                    if (h.index >= 0 && h.index < visibleApps.size()) {
                        setStartMenuOpen(false);
                        performEntry(visibleApps.get(h.index));
                    }
                    return;
                case "start_apps_up":
                    startAppsScroll = Math.max(0, startAppsScroll - 1);
                    invalidate();
                    return;
                case "start_apps_down":
                    startAppsScroll += 1;
                    invalidate();
                    return;
                case "start_avatar":
                    setStartMenuOpen(false);
                    goScreen(SCREEN_SETTINGS);
                    return;
                case "start_install_any":
                    setStartMenuOpen(false);
                    host.logShell("shell: install any exe requested");
                    host.startSafFilePicker("exe");
                    syncSearchEditState();
                    invalidate();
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
            float cardH = dp(12f) + dp(22f) + rowH + dp(54f) + rowH * 4
                    + dp(16f);
            float left = rtl ? W - insetR - dp(12f) - cardW
                    : insetL + dp(12f);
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
            String qlog = "shell: quickmenu trackpad cx="
                    + Math.round((l + r) * 0.5f) + " cy="
                    + Math.round(rowCy);
            if (!qlog.equals(lastQuickMenuLog)) {
                lastQuickMenuLog = qlog;
                host.logShell(qlog);
            }
            text(c, "Trackpad Mouse Mode", l, y + dp(11f), 10.8f,
                    C_TEXT, medium, Paint.Align.LEFT);
            text(c, "Use your finger like a laptop touchpad", l, y + dp(23f),
                    7.8f, C_DIM, regular, Paint.Align.LEFT);
            drawToggle(c, r, y + dp(13f), trackpadMode);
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
            text(c, "Install Any .exe / .msi", l, y + dp(11f), 10.8f, C_TEXT,
                    medium, Paint.Align.LEFT);
            text(c, "Pick a file and install it in one tap", l, y + dp(23f),
                    7.8f, C_DIM, regular, Paint.Align.LEFT);
            text(c, "Browse  \u203A", r, y + dp(15f), 10f, C_CYAN, medium,
                    Paint.Align.RIGHT);
            addHit(l, y, r, y + rowH, "quick_install_any", 0, null);
            y += rowH;
            rowCy = y + rowH * 0.5f;
            text(c, "Setup & Updates", l, rowCy + spx(3.5f), 11.5f, C_TEXT,
                    medium, Paint.Align.LEFT);
            text(c, "Checks  ›", r, rowCy + spx(3.5f), 10.5f, C_DIM, regular,
                    Paint.Align.RIGHT);
            addHit(l, y, r, y + rowH, "quick_setup", 0, null);
            y += rowH;

            rowCy = y + rowH * 0.5f;
            text(c, "Performance HUD", l, y + dp(11f), 10.8f, C_TEXT,
                    medium, Paint.Align.LEFT);
            text(c, "Show a small speed overlay in the corner", l, y + dp(23f),
                    7.8f, C_DIM, regular, Paint.Align.LEFT);
            drawToggle(c, r, y + dp(13f), showHud);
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
                    syncSearchEditState();
                    invalidate();
                    return;
                case "quick_setup":
                    quickMenuOpen = false;
                    goScreen(SCREEN_SETUP);
                    return;
                case "quick_install_any":
                    quickMenuOpen = false;
                    host.logShell("shell: install any exe requested");
                    host.startSafFilePicker("exe");
                    syncSearchEditState();
                    invalidate();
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
            if (s == null && !contextDesktop) {
                contextShortcut = -1;
                return;
            }
            boolean desk = s == null;
            float w = dp(204f);
            float pad = dp(10f);
            float titleH = dp(28f);
            float rowH = dp(31f);
            String[] labels;
            String[] kinds;
            if (desk) {
                labels = new String[]{"Open own window",
                        "Pin desktop to Home", "Dismiss"};
                kinds = new String[]{"ctx_own", "ctx_pin", "ctx_dismiss"};
            } else {
                labels = new String[]{"Open", "Open in own window",
                        "Pin to Home screen", "Properties", "Dismiss"};
                kinds = new String[]{"ctx_open", "ctx_own", "ctx_pin",
                        "ctx_props", "ctx_dismiss"};
            }
            float h = titleH + rowH * labels.length + pad * 2f;
            float barTop = taskbarTop();
            float left;
            float top;
            if (desk) {
                left = rtl ? contextX - w - dp(8f) : contextX + dp(8f);
                top = contextY + dp(8f);
                if (rtl && left < insetL + dp(8f)) left = contextX + dp(8f);
                if (!rtl && left + w > W - insetR - dp(10f)) {
                    left = contextX - w - dp(8f);
                }
            } else {
                left = rtl ? contextAnchor.left - w - dp(6f)
                        : contextAnchor.right + dp(6f);
                top = contextAnchor.top;
                if (rtl && left < insetL + dp(8f)) {
                    left = contextAnchor.right + dp(6f);
                }
                if (!rtl && left + w > W - insetR - dp(10f)) {
                    left = contextAnchor.left - w - dp(6f);
                }
            }
            if (left + w > W - insetR - dp(10f)) {
                left = W - insetR - dp(10f) - w;
            }
            if (left < insetL + dp(8f)) left = insetL + dp(8f);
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
            textEllipsis(c, desk ? "Pocket desktop" : s.label, left + pad,
                    top + pad + dp(12f), w - pad * 2f, 11.5f, C_TEXT, bold,
                    Paint.Align.LEFT);
            float y = top + pad + titleH;
            line(c, left + pad, y, left + w - pad, y, Math.max(1f, dp(0.8f)),
                    0x1FFFFFFF);
            for (int i = 0; i < labels.length; ++i) {
                float cy = y + rowH * 0.5f;
                text(c, labels[i], left + pad, cy + spx(3.6f), 11.5f,
                        "ctx_dismiss".equals(kinds[i]) ? C_DIM : C_TEXT,
                        regular, Paint.Align.LEFT);
                addHit(left, y, left + w, y + rowH, kinds[i], 0, null);
                y += rowH;
            }
        }

        void handleContextHit(Hit h) {
            Shortcut s = getDesktopShortcut(contextShortcut);
            boolean desk = contextShortcut < 0 && contextDesktop;
            contextShortcut = -1;
            contextDesktop = false;
            syncSearchEditState();
            if ("ctx_open".equals(h.kind) && s != null) {
                performShortcut(s);
            } else if ("ctx_own".equals(h.kind)) {
                host.requestOwnWindow(null);
                note("own_window requested from context menu");
                invalidate();
            } else if ("ctx_pin".equals(h.kind)) {
                String id = s == null ? "desktop" : ("sc_" + s.id);
                String label = s == null ? "Pocket desktop" : s.label;
                host.requestPinShortcut(id, label, null);
                note("pin_shortcut requested label=" + label);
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

        void drawTerminal(Canvas c, RectF content) {
            float pad = dp(8f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            fillRound(c, inner, dp(9f), 0xFF070B14);
            strokeRound(c, inner, dp(9f), Math.max(1f, dp(0.8f)),
                    0x33FFFFFF);
            float topBar = inner.top + dp(22f);
            text(c, "PocketNT Terminal / Console", inner.left + dp(10f),
                    inner.top + dp(14f), 8.8f, C_GREEN, bold,
                    Paint.Align.LEFT);
            float bH = dp(17f);
            float bGap = dp(5f);
            String[] labels = {"Launch Log", "Setup", "Clear"};
            String[] kinds = {"terminal_log", "terminal_setup",
                    "terminal_clear"};
            float bx = inner.right - dp(8f);
            for (int i = labels.length - 1; i >= 0; --i) {
                float bw = measure(labels[i], 8f, medium) + dp(14f);
                RectF b = new RectF(bx - bw, inner.top + dp(4f), bx,
                        inner.top + dp(4f) + bH);
                drawPillButton(c, b, labels[i], false, true);
                addHit(b, kinds[i], 0, null);
                bx -= bw + bGap;
            }
            line(c, inner.left + dp(8f), topBar, inner.right - dp(8f), topBar,
                    Math.max(1f, dp(0.8f)), 0x22FFFFFF);
            float linesTop = topBar + dp(6f);
            float linesBottom = inner.bottom - dp(8f);
            float width = inner.width() - dp(20f);
            int maxScroll = Math.max(0, consoleLines.size() / 2);
            consoleScroll = clampInt(consoleScroll, 0, maxScroll);
            StringBuilder sb2 = new StringBuilder();
            for (int i = 0; i < consoleLines.size(); ++i) {
                sb2.append(consoleLines.get(i)).append('\n');
            }
            if (sb2.length() == 0) sb2.append("(no shell events yet)\n");
            TextPaint monoPaint = new TextPaint(Paint.ANTI_ALIAS_FLAG
                    | Paint.SUBPIXEL_TEXT_FLAG);
            monoPaint.setTypeface(Typeface.MONOSPACE);
            monoPaint.setTextSize(spx(8.6f));
            monoPaint.setColor(0xFFB9F5D0);
            StaticLayout sl = new StaticLayout(sb2.toString(), monoPaint,
                    Math.max(1, Math.round(width)),
                    Layout.Alignment.ALIGN_NORMAL, 1.12f, 0f, false);
            c.save();
            c.translate(inner.left + dp(10f), linesTop);
            c.clipRect(0, 0, width + dp(2f),
                    Math.max(0f, linesBottom - linesTop));
            float visH = linesBottom - linesTop;
            float offset = Math.max(0f, sl.getHeight() - visH)
                    - consoleScroll * spx(9.8f);
            if (offset < 0f) offset = 0f;
            c.translate(0f, -offset);
            sl.draw(c);
            c.restore();
            if (consoleLines.size() > 8) {
                RectF up = new RectF(inner.right - dp(52f),
                        inner.bottom - dp(19f), inner.right - dp(30f),
                        inner.bottom - dp(4f));
                RectF dn = new RectF(inner.right - dp(27f),
                        inner.bottom - dp(19f), inner.right - dp(5f),
                        inner.bottom - dp(4f));
                drawPillButton(c, up, "▲", false, consoleScroll > 0);
                drawPillButton(c, dn, "▼", false, consoleScroll < maxScroll);
                addHit(up, "terminal_scrollup", 0, null);
                addHit(dn, "terminal_scrolldown", 0, null);
            }
        }
        void drawLaunchLog(Canvas c, RectF content) {
            float pad = dp(8f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            fillRound(c, inner, dp(9f), 0xFF070B14);
            strokeRound(c, inner, dp(9f), Math.max(1f, dp(0.8f)),
                    0x33FFFFFF);
            float topBar = inner.top + dp(22f);
            text(c, "M3 LAUNCH LOG", inner.left + dp(10f),
                    inner.top + dp(14f), 8.8f, C_CYAN, bold,
                    Paint.Align.LEFT);
            float bH = dp(17f);
            float bGap = dp(5f);
            String[] labels = {"Setup", "Terminal", "Files"};
            String[] kinds = {"launchlog_setup", "launchlog_terminal",
                    "launchlog_files"};
            float bx = inner.right - dp(8f);
            for (int i = labels.length - 1; i >= 0; --i) {
                float bw = measure(labels[i], 8f, medium) + dp(14f);
                RectF b = new RectF(bx - bw, inner.top + dp(4f), bx,
                        inner.top + dp(4f) + bH);
                drawPillButton(c, b, labels[i], false, true);
                addHit(b, kinds[i], 0, null);
                bx -= bw + bGap;
            }
            String stateTxt = launchStatus
                    + (launchHasExit ? " • exit " + launchExitCode : "");
            textEllipsis(c, stateTxt, inner.left + dp(98f),
                    inner.top + dp(14f),
                    Math.max(dp(60f), inner.width() - dp(98f) - dp(214f)),
                    8.8f, launchRunning ? C_GREEN : C_DIM, medium,
                    Paint.Align.LEFT);
            line(c, inner.left + dp(8f), topBar, inner.right - dp(8f), topBar,
                    Math.max(1f, dp(0.8f)), 0x22FFFFFF);
            float linesTop = topBar + dp(6f);
            float linesBottom = inner.bottom - dp(8f);
            float width = inner.width() - dp(20f);
            StringBuilder sb2 = new StringBuilder();
            if (launchLines.isEmpty()) {
                sb2.append("No launch yet.\n");
                sb2.append("Tap a .exe/.msi in Files, a downloaded program, or a pinned app.\n");
                sb2.append("When setup is missing, Setup opens with Set Up Everything.\n");
                sb2.append("No Windows output is faked; M3 stays Blocked until a real ARM64 phone proves stdout.\n");
            } else {
                for (int i = 0; i < launchLines.size(); ++i) {
                    sb2.append(launchLines.get(i)).append('\n');
                }
            }
            TextPaint monoPaint = new TextPaint(Paint.ANTI_ALIAS_FLAG
                    | Paint.SUBPIXEL_TEXT_FLAG);
            monoPaint.setTypeface(Typeface.MONOSPACE);
            monoPaint.setTextSize(spx(8.6f));
            monoPaint.setColor(0xFFD8E4FF);
            StaticLayout sl = new StaticLayout(sb2.toString(), monoPaint,
                    Math.max(1, Math.round(width)),
                    Layout.Alignment.ALIGN_NORMAL, 1.14f, 0f, false);
            c.save();
            c.translate(inner.left + dp(10f), linesTop);
            c.clipRect(0, 0, width + dp(2f),
                    Math.max(0f, linesBottom - linesTop));
            float visH = linesBottom - linesTop;
            float offset = Math.max(0f, sl.getHeight() - visH);
            c.translate(0f, -offset);
            sl.draw(c);
            c.restore();
        }

        RectF setupCell(RectF col, float top, float h) {
            return new RectF(col.left, top, col.right, top + h);
        }
        String yesNo(int v) {
            return v == 1 ? "YES" : "NO";
        }
        void setupCard(Canvas c, RectF r, String label, String value,
                       String sub, int accent) {
            fillRound(c, r, dp(9f), 0x14FFFFFF);
            strokeRound(c, r, dp(9f), Math.max(1f, dp(0.7f)), 0x1BFFFFFF);
            fillRound(c, r.left + dp(7f), r.top + dp(8f), r.left + dp(9.2f),
                    r.bottom - dp(8f), dp(1.2f), accent);
            textEllipsis(c, label, r.left + dp(15f), r.top + dp(11f),
                    r.width() - dp(22f), 7.6f, C_DIM, medium,
                    Paint.Align.LEFT);
            textEllipsis(c, value, r.left + dp(15f), r.top + dp(23.5f),
                    r.width() - dp(22f), 10.2f, C_TEXT, medium,
                    Paint.Align.LEFT);
            if (sub != null && !sub.isEmpty()) {
                textEllipsis(c, sub, r.left + dp(15f), r.top + dp(35f),
                        r.width() - dp(22f), 7.4f, C_DIM2, regular,
                        Paint.Align.LEFT);
            }
        }
        void setupButtons(Canvas c, RectF r, String labelA, String kindA,
                          String labelB, String kindB, boolean primaryA) {
            fillRound(c, r, dp(9f), 0x14FFFFFF);
            strokeRound(c, r, dp(9f), Math.max(1f, dp(0.7f)), 0x1BFFFFFF);
            float bh = Math.min(dp(24f), r.height() - dp(10f));
            float gap = dp(5f);
            float bw = (r.width() - dp(12f) - gap) * 0.5f;
            float by = r.centerY() - bh * 0.5f;
            RectF a = new RectF(r.left + dp(6f), by, r.left + dp(6f) + bw,
                    by + bh);
            RectF b = new RectF(a.right + gap, by, r.right - dp(6f),
                    by + bh);
            drawPillButton(c, a, labelA, primaryA, true);
            addHit(a, kindA, 0, null);
            drawPillButton(c, b, labelB, false, true);
            addHit(b, kindB, 0, null);
        }
        void drawFilePane(Canvas c, RectF pane, boolean isC) {
            fillRound(c, pane, dp(10f), 0x14FFFFFF);
            strokeRound(c, pane, dp(10f), Math.max(1f, dp(0.8f)),
                    0x1FFFFFFF);
            float pad = dp(8f);
            String title = isC ? "C: APP-PRIVATE" : "D: PHONE STORAGE (SAF)";
            int accent = isC ? C_CYAN : C_GREEN;
            text(c, title, pane.left + pad + dp(2f), pane.top + dp(14f), 8.6f,
                    accent, bold, Paint.Align.LEFT);
            if (!isC) {
                String btnLabel = "Choose D:";
                float btnW = measure(btnLabel, 8.6f, medium) + dp(16f);
                float btnH = dp(18f);
                RectF btn = new RectF(pane.right - pad - btnW,
                        pane.top + dp(6f), pane.right - pad,
                        pane.top + dp(6f) + btnH);
                drawPillButton(c, btn, btnLabel, false, true);
                addHit(btn, "files_saf", 0, null);
            }
            float row2 = pane.top + dp(36f);
            float upW = dp(34f);
            RectF up = new RectF(pane.right - pad - upW, row2 - dp(10f),
                    pane.right - pad, row2 + dp(9f));
            boolean canUp = isC ? cStack.size() > 1 : dDocStack.size() > 1;
            drawPillButton(c, up, "Up", false, canUp);
            if (canUp) addHit(up, isC ? "files_c_up" : "files_d_up", 0, null);
            String path = isC ? cPathLabel() : dPathLabel();
            textEllipsis(c, path, pane.left + pad + dp(2f), row2 + spx(2.5f),
                    pane.width() - pad * 2f - upW - dp(8f), 8.8f, C_DIM,
                    regular, Paint.Align.LEFT);
            RectF listArea = new RectF(pane.left + pad, pane.top + dp(53f),
                    pane.right - pad, pane.bottom - dp(7f));
            List<ShellFiles.Entry> entries = isC ? cEntries : dEntries;
            int scroll = isC ? cScroll : dScroll;
            if (!isC) {
                if (dTreeUri.isEmpty()) {
                    text(c, "D: is not mapped", listArea.centerX(),
                            listArea.centerY() - dp(20f), 11.5f, C_TEXT,
                            medium, Paint.Align.CENTER);
                    text(c, "Pick one phone folder with the system SAF picker.",
                            listArea.centerX(), listArea.centerY() - dp(4f),
                            8.8f, C_DIM, regular, Paint.Align.CENTER);
                    text(c, "Persists across restarts; no broad storage permission.",
                            listArea.centerX(), listArea.centerY() + dp(8f),
                            8.8f, C_DIM, regular, Paint.Align.CENTER);
                    RectF choose = new RectF(listArea.centerX() - dp(88f),
                            listArea.centerY() + dp(24f),
                            listArea.centerX() + dp(88f),
                            listArea.centerY() + dp(24f) + dp(26f));
                    drawPillButton(c, choose, "Choose phone folder (D:)",
                            true, true);
                    addHit(choose, "files_saf", 0, null);
                    return;
                }
                if (dLoading) {
                    text(c, "Reading SAF folder…", listArea.centerX(),
                            listArea.centerY(), 10.5f, C_DIM, regular,
                            Paint.Align.CENTER);
                    return;
                }
                if (!dError.isEmpty()) {
                    textEllipsis(c, "SAF error: " + dError,
                            listArea.centerX(), listArea.centerY(),
                            listArea.width() - dp(10f), 9.5f, C_AMBER,
                            regular, Paint.Align.CENTER);
                    return;
                }
            }
            if (entries.isEmpty()) {
                text(c, isC ? "Empty \u2014 use Install Any .exe / .msi above"
                        : "This folder is empty", listArea.centerX(),
                        listArea.centerY(), 10.5f, C_DIM, regular,
                        Paint.Align.CENTER);
                if (isC) cLastMaxRows = 1;
                else dLastMaxRows = 1;
                return;
            }
            float rowH = dp(22f);
            boolean scrollable = entries.size() * rowH
                    > listArea.height() + dp(1f);
            float bottomReserve = scrollable ? dp(18f) : 0f;
            int maxRows = Math.max(1, (int) ((listArea.height()
                    - bottomReserve) / rowH));
            if (isC) cLastMaxRows = maxRows;
            else dLastMaxRows = maxRows;
            int maxScroll = Math.max(0, entries.size() - maxRows);
            if (scroll > maxScroll) {
                scroll = maxScroll;
                if (isC) cScroll = scroll;
                else dScroll = scroll;
            }
            float y = listArea.top;
            for (int i = 0; i < maxRows && scroll + i < entries.size(); ++i) {
                final int idx = scroll + i;
                ShellFiles.Entry e = entries.get(idx);
                RectF rr = new RectF(listArea.left, y, listArea.right,
                        y + rowH);
                boolean exe = e.isWindowsExecutable();
                float gx = rr.left + dp(8f);
                float gy = rr.centerY();
                if (e.dir) {
                    fillRound(c, gx - dp(6f), gy - dp(4.5f), gx + dp(6f),
                            gy + dp(5f), dp(2f), 0xCCFFC266);
                    fillRound(c, gx - dp(6f), gy - dp(6f), gx - dp(0.5f),
                            gy - dp(2.5f), dp(1.5f), 0xCCFFC266);
                } else {
                    fillRound(c, gx - dp(4.5f), gy - dp(6f), gx + dp(4.5f),
                            gy + dp(6f), dp(1.8f),
                            exe ? 0xCCFF9F5A : 0xCCAFB8D0);
                    line(c, gx - dp(2f), gy - dp(2f), gx + dp(2f), gy - dp(2f),
                            dp(1f), 0xAA0B1020);
                    line(c, gx - dp(2f), gy + dp(1.2f), gx + dp(1f),
                            gy + dp(1.2f), dp(1f), 0xAA0B1020);
                }
                String sizeTxt = e.dir ? "Folder"
                        : (e.size >= 0 ? ShellFiles.formatSize(e.size) : "");
                float sizeW = sizeTxt.isEmpty() ? 0f
                        : measure(sizeTxt, 7.8f, regular) + dp(4f);
                textEllipsis(c, e.name, rr.left + dp(18f),
                        rr.centerY() + spx(3.2f),
                        rr.width() - dp(18f) - sizeW - dp(8f), 9.6f,
                        exe ? C_ORANGE : C_TEXT, medium, Paint.Align.LEFT);
                if (!sizeTxt.isEmpty()) {
                    text(c, sizeTxt, rr.right - dp(4f),
                            rr.centerY() + spx(3f), 7.8f, C_DIM2, regular,
                            Paint.Align.RIGHT);
                }
                addHit(rr, isC ? "files_c_item" : "files_d_item", idx, null);
                y += rowH;
            }
            if (scrollable) {
                float sy = pane.bottom - dp(17f);
                RectF dwn = new RectF(pane.right - pad - dp(30f), sy,
                        pane.right - pad, sy + dp(15f));
                RectF upB = new RectF(dwn.left - dp(32f), sy, dwn.left - dp(2f),
                        sy + dp(15f));
                drawPillButton(c, upB, "▲", false, scroll > 0);
                drawPillButton(c, dwn, "▼", false, scroll < maxScroll);
                if (scroll > 0) {
                    addHit(upB, isC ? "files_c_scrollup"
                            : "files_d_scrollup", 0, null);
                }
                if (scroll < maxScroll) {
                    addHit(dwn, isC ? "files_c_scrolldown"
                            : "files_d_scrolldown", 0, null);
                }
            }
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
                    drawPanelHeader(c, "Task View",
                            "Open windows, device checks and quick actions");
                    drawHome(c, content);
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
            float pad = dp(12f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            float w = inner.width();
            if (w < dp(200f)) return;
            ArrayList<WinInfo> open = new ArrayList<>();
            for (WinInfo win : windows) {
                if (win.open) open.add(win);
            }
            float cardsH = dp(72f);
            RectF cards = new RectF(inner.left, inner.top, inner.right,
                    inner.top + cardsH);
            fillRound(c, cards, dp(12f), 0x14FFFFFF);
            strokeRound(c, cards, dp(12f), Math.max(1f, dp(0.8f)),
                    0x1FFFFFFF);
            text(c, "OPEN WINDOWS", cards.left + dp(12f), cards.top + dp(15f),
                    8.8f, C_CYAN, bold, Paint.Align.LEFT);
            if (open.isEmpty()) {
                text(c, "No open windows — open Files, Setup & Checks, Get Programs, Terminal or Launch Log from the desktop.",
                        cards.left + dp(12f), cards.top + dp(42f), 10f, C_DIM,
                        regular, Paint.Align.LEFT);
            } else {
                float gap = dp(8f);
                int n = Math.min(open.size(), 5);
                float cw = (cards.width() - dp(24f) - gap * (n - 1)) / n;
                float bx = cards.left + dp(12f);
                float by = cards.top + dp(22f);
                for (int i = 0; i < n; ++i) {
                    WinInfo win = open.get(i);
                    RectF r = new RectF(bx, by, bx + cw, by + dp(43f));
                    boolean active = win.id.equals(focusedWindow);
                    fillRound(c, r, dp(9f),
                            active ? 0x336C5CE7 : 0x1AFFFFFF);
                    strokeRound(c, r, dp(9f),
                            Math.max(1f, dp(active ? 1.4f : 0.8f)),
                            active ? C_ACCENT : 0x22FFFFFF);
                    drawTinyIcon(c, r.left + dp(19f), r.centerY(), dp(21f),
                            win.icon, win.c1, win.c2);
                    textEllipsis(c, win.title, r.left + dp(34f),
                            r.centerY() - dp(2f), cw - dp(40f), 9.8f, C_TEXT,
                            medium, Paint.Align.LEFT);
                    String st = win.minimized ? "Minimized"
                            : (win.maximized ? "Maximized"
                                    : (active ? "Active" : "Open"));
                    text(c, st, r.left + dp(34f), r.centerY() + dp(11f),
                            8f, active ? C_GREEN : C_DIM2, regular,
                            Paint.Align.LEFT);
                    addHit(r, "home_win", i, win.id);
                    bx += cw + gap;
                }
            }
            float gap = dp(10f);
            float statH = dp(58f);
            float statW = (w - gap * 3f) / 4f;
            float statTop = cards.bottom + gap;
            String page = info("page", "0") + " B";
            String gpu = info("gpu_family", "unknown");
            String m3 = "1".equals(info("m3_runtime", "0"))
                    && "1".equals(info("m3_bundle", "0"))
                    ? "Bundle staged" : "Bundle missing";
            drawStatCard(c, new RectF(inner.left, statTop,
                    inner.left + statW, statTop + statH), "PAGE SIZE", page,
                    "shim " + ("1".equals(info("shim", "0")) ? "needed"
                            : "not needed"), C_CYAN);
            drawStatCard(c, new RectF(inner.left + statW + gap, statTop,
                    inner.left + statW * 2f + gap, statTop + statH),
                    "GPU / VULKAN", gpu, info("vk_status", "checking"),
                    C_ACCENT);
            drawStatCard(c, new RectF(inner.left + (statW + gap) * 2f,
                    statTop, inner.left + statW * 3f + gap * 2f,
                    statTop + statH), "RUNTIME", "M3 Blocked", m3, C_AMBER);
            drawStatCard(c, new RectF(inner.left + (statW + gap) * 3f,
                    statTop, inner.right, statTop + statH), "NETWORK",
                    networkName, networkConnected ? "online" : "offline",
                    networkConnected ? C_GREEN : C_DIM2);

            float qTop = statTop + statH + gap;
            float qH = Math.min(dp(58f), inner.bottom - qTop - dp(4f));
            if (qH > dp(34f)) {
                String[] labels = {"Desktop", "Setup & Checks", "Get Programs",
                        "Files", "Terminal"};
                String[] icons = {"home", "setup", "programs", "files",
                        "terminal"};
                String[] actions = {"desktop", "setup", "programs", "files",
                        "terminal"};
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
                    fillRound(c, r, dp(11f), 0x16FFFFFF);
                    strokeRound(c, r, dp(11f), Math.max(1f, dp(0.8f)),
                            0x1FFFFFFF);
                    float is = Math.min(dp(24f), qH - dp(20f));
                    drawTinyIcon(c, r.centerX(), r.top + dp(6f) + is * 0.5f,
                            is, icons[i], cols[i][0], cols[i][1]);
                    textEllipsis(c, labels[i], r.centerX(), r.bottom - dp(7f),
                            qW - dp(8f), 9.5f, C_TEXT, medium,
                            Paint.Align.CENTER);
                    addHit(r, "home_" + actions[i], i, null);
                }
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

        void loadRuntimeManifest() {
            runtimeManifest = RuntimeDownloader.loadManifest(getContext());
            if (!runtimeManifestLogged) {
                runtimeManifestLogged = true;
                if (runtimeManifest.ok()) {
                    host.logShell("shell: runtime-manifest loaded parts="
                            + runtimeManifest.parts + " files="
                            + runtimeManifest.files.size() + " on16k="
                            + runtimeManifest.requiredOn16k
                            + " source=assets/config/runtime-manifest.json");
                } else {
                    host.logShell("shell: runtime-manifest error="
                            + runtimeManifest.error);
                }
            }
        }

        String friendlyRuntimeError(String raw) {
            String r = raw == null ? "" : raw.toLowerCase(Locale.US);
            runtimeRecoveryLabel = "Retry";
            runtimeRecoveryAction = "setup_runtime_download";
            if (r.contains("free space") || r.contains("storage")
                    || r.contains("no space")) {
                return "There isn't enough free space to finish setup. "
                        + "Free up at least 2 GB, then tap Retry.";
            }
            if (r.contains("sha") || r.contains("size mismatch")
                    || r.contains("larger than pinned")
                    || r.contains("safety")) {
                return "A downloaded file did not pass its safety check. "
                        + "Tap Retry to download it again.";
            }
            if (r.contains("http") || r.contains("connect")
                    || r.contains("timeout") || r.contains("network")
                    || r.contains("socket") || r.contains("unknownhost")
                    || r.contains("interrupted")) {
                return "The download was interrupted. Check your internet "
                        + "connection, then tap Retry.";
            }
            if (r.contains("bootstrap") || r.contains("extract")
                    || r.contains("preloader") || r.contains("registry")) {
                runtimeRecoveryLabel = "Repair Cache";
                runtimeRecoveryAction = "setup_repair_cache";
                return "Windows apps could not finish setting up. "
                        + "Tap Repair Cache to check the saved files, "
                        + "then try again.";
            }
            return "Setup did not finish. Tap Retry to try again.";
        }

        String runtimeStepTitle(int step) {
            if (step <= 1) return "Downloading the Windows base";
            if (step == 2) return "Downloading 64-bit helpers";
            return "Downloading the phone helper";
        }

        void startRuntimeDownload() {
            if (runtimeDownloader == null || runtimeSetupRunning
                    || runtimeDownloader.isRunning()) return;
            if (runtimeManifest == null) loadRuntimeManifest();
            final RuntimeDownloader.Manifest m = runtimeManifest;
            if (m == null || !m.ok()) {
                runtimeDetail = "manifest error: "
                        + (m == null ? "missing" : m.error);
                runtimeState = "error";
                runtimeMessage = friendlyRuntimeError("manifest "
                        + runtimeDetail);
                host.logShell("shell: runtime download error manifest="
                        + (m == null ? "missing" : m.error));
                invalidate();
                return;
            }
            runtimeFileCount = m.files.size();
            runtimeFileIndex = 0;
            runtimeFileName = m.files.get(0).name;
            runtimeReceived = 0L;
            runtimeTotal = 0L;
            for (RuntimeDownloader.FileSpec f : m.files) {
                runtimeTotal += f.sizeBytes;
            }
            runtimePct = 0;
            runtimeSteps = Math.max(1, m.parts);
            runtimeStep = 1;
            runtimeDetail = "";
            runtimeRecoveryLabel = "Retry";
            runtimeRecoveryAction = "setup_runtime_download";
            runtimeState = "downloading";
            runtimeMessage = "Starting setup for this phone…";
            host.logShell("shell: runtime download start parts=" + m.parts
                    + " files=" + m.files.size()
                    + " http=https sha256=pinned on16k=" + m.requiredOn16k);
            boolean started = runtimeDownloader.start(m.files,
                    new RuntimeDownloader.Listener() {
                        @Override
                        public void onState(final String state,
                                            final String msg) {
                            post(new Runnable() {
                                @Override
                                public void run() {
                                    if (!msg.isEmpty()) {
                                        runtimeDetail = (runtimeDetail.isEmpty()
                                                ? "" : runtimeDetail + "\n")
                                                + state + ": " + msg;
                                    }
                                    if ("downloading".equals(state)) {
                                        runtimeState = "downloading";
                                    } else if ("verifying".equals(state)) {
                                        runtimeState = "verifying";
                                    } else if ("verified".equals(state)) {
                                        runtimeState = "downloading";
                                        host.logShell(
                                                "shell: runtime file verified "
                                                        + msg);
                                    } else if ("done".equals(state)) {
                                        runtimeState = "done";
                                        runtimeStep = runtimeSteps;
                                    } else if ("cancelled".equals(state)) {
                                        runtimeState = "cancelled";
                                    } else if ("error".equals(state)) {
                                        runtimeState = "error";
                                        runtimeMessage = friendlyRuntimeError(msg);
                                    }
                                    invalidate();
                                }
                            });
                        }

                        @Override
                        public void onProgress(final int step,
                                               final int steps,
                                               final int index,
                                               final int count,
                                               final String fileName,
                                               final long received,
                                               final long total,
                                               final int pct) {
                            post(new Runnable() {
                                @Override
                                public void run() {
                                    runtimeSteps = Math.max(1, steps);
                                    if (step > 0) runtimeStep = step;
                                    runtimeFileIndex = index;
                                    runtimeFileCount = count;
                                    runtimeFileName = fileName;
                                    runtimeReceived = received;
                                    runtimeTotal = total;
                                    runtimePct = pct;
                                    invalidate();
                                }
                            });
                        }

                        @Override
                        public void onDone(final boolean ok,
                                           final boolean cancelled,
                                           final String msg) {
                            post(new Runnable() {
                                @Override
                                public void run() {
                                    if (ok) {
                                        runtimeState = "extracting";
                                        runtimeStep = runtimeSteps;
                                        runtimeMessage = "Almost done — "
                                                + "finishing setup…";
                                        host.logShell(
                                                "shell: runtime download complete files="
                                                        + runtimeFileCount
                                                        + " sha256=verified");
                                        startRuntimeBootstrap();
                                    } else if (cancelled) {
                                        runtimeState = "cancelled";
                                        runtimeMessage = "Setup was stopped. "
                                                + "Your finished files are safe — tap Retry.";
                                        host.logShell(
                                                "shell: runtime download cancelled "
                                                        + "files_verified_kept=1");
                                    } else {
                                        runtimeState = "error";
                                        if (!msg.isEmpty()) {
                                            runtimeDetail = (runtimeDetail.isEmpty()
                                                    ? "" : runtimeDetail + "\n")
                                                    + "done: " + msg;
                                        }
                                        runtimeMessage = friendlyRuntimeError(msg);
                                        host.logShell(
                                                "shell: runtime download error="
                                                        + msg);
                                    }
                                    invalidate();
                                }
                            });
                        }
                    });
            if (!started) {
                runtimeState = "error";
                runtimeDetail = "downloader did not start";
                runtimeMessage = friendlyRuntimeError("downloader did not start");
            }
            invalidate();
        }

        void cancelRuntimeDownload() {
            if (runtimeDownloader == null || !runtimeDownloader.isRunning()) {
                return;
            }
            runtimeMessage = "Canceling download…";
            host.logShell("shell: runtime download cancel requested");
            runtimeDownloader.cancel();
            invalidate();
        }

        void startRuntimeBootstrap() {
            if (runtimeSetupRunning) return;
            runtimeSetupRunning = true;
            runtimeState = "extracting";
            runtimeMessage = "Extracting runtime and prefix atomically "
                    + "(m3_bootstrap/rollback)…";
            invalidate();
            new Thread(new Runnable() {
                @Override
                public void run() {
                    final int rc = host.runM3Bootstrap();
                    final String rep = host.getBootstrapReport();
                    post(new Runnable() {
                        @Override
                        public void run() {
                            runtimeSetupRunning = false;
                            Map<String, String> rmap = parseKv(rep);
                            refreshLive(true);
                            allAppsStale = true;
                            String pre = rmap.containsKey("preloader")
                                    ? rmap.get("preloader")
                                    : rmap.getOrDefault("m3_preloader",
                                            "staged");
                            String err = rmap.containsKey("error")
                                    ? rmap.get("error")
                                    : rmap.getOrDefault("m3_bootstrap_error",
                                            "");
                            runtimeDetail = (runtimeDetail.isEmpty() ? ""
                                    : runtimeDetail + "\n")
                                    + "bootstrap rc=" + rc
                                    + (err.isEmpty() ? "" : " error=" + err);
                            if (rc == 0) {
                                runtimeState = "done";
                                runtimeMessage = "Windows apps are set up. "
                                        + "You can install and open programs now.";
                                host.logShell("shell: runtime bootstrap rc=0 "
                                        + "preloader=" + pre
                                        + " m3_blocked=1");
                            } else if (rc == 1) {
                                runtimeState = "blocked";
                                runtimeMessage = "Your files are ready and "
                                        + "will finish setting up on a real "
                                        + "ARM64 phone.";
                                host.logShell("shell: runtime bootstrap rc=1 "
                                        + "skipped=1 files_verified=1 m3_bundle="
                                        + info("m3_bundle", "0"));
                            } else {
                                runtimeState = "error";
                                runtimeMessage = friendlyRuntimeError(
                                        "bootstrap " + err);
                                host.logShell("shell: runtime bootstrap rc="
                                        + rc + " error=" + err);
                            }
                            invalidate();
                        }
                    });
                }
            }, "runtime-bootstrap").start();
        }

        void drawRuntimeStripLegacy(Canvas c, RectF r) {
            if (runtimeManifest == null) loadRuntimeManifest();
            boolean downloading = "downloading".equals(runtimeState);
            boolean verifying = "verifying".equals(runtimeState);
            boolean extracting = "extracting".equals(runtimeState);
            boolean busy = downloading || verifying || extracting;
            int accent = "done".equals(runtimeState) ? C_GREEN
                    : ("error".equals(runtimeState) ? C_RED
                    : ("blocked".equals(runtimeState)
                            || "cancelled".equals(runtimeState) ? C_AMBER
                    : C_CYAN));
            fillRound(c, r, dp(10f), 0x1C6C5CE7);
            strokeRound(c, r, dp(10f), Math.max(1f, dp(0.8f)),
                    busy ? 0x886C5CE7 : 0x44FFFFFF);
            fillRound(c, r.left + dp(9f), r.top + dp(8f), r.left + dp(11.2f),
                    r.bottom - dp(8f), dp(1.2f), accent);
            text(c, "M3 RUNTIME DOWNLOADER • 3 PINNED HTTPS PARTS",
                    r.left + dp(18f), r.top + dp(12f), 8.2f, C_CYAN, bold,
                    Paint.Align.LEFT);
            String mainLabel;
            if (downloading) {
                mainLabel = "Downloading " + runtimePct + "%";
            } else if (verifying) {
                mainLabel = "Verifying…";
            } else if (extracting) {
                mainLabel = "Setting up…";
            } else if ("cancelled".equals(runtimeState)
                    || "error".equals(runtimeState)
                    || "blocked".equals(runtimeState)) {
                mainLabel = "Retry Download & Setup";
            } else if ("done".equals(runtimeState)) {
                mainLabel = "Re-run Setup";
            } else {
                mainLabel = "Download & Set Up Runtime";
            }
            float bw = measure(mainLabel, 10f, medium) + dp(24f);
            bw = Math.max(dp(124f), Math.min(bw, r.width() * 0.48f));
            float bh = Math.min(dp(25f), r.height() - dp(13f));
            float by = r.centerY() - bh * 0.5f;
            boolean showCancel = downloading || verifying;
            float cancelW = showCancel ? dp(60f) : 0f;
            float cancelGap = showCancel ? dp(5f) : 0f;
            RectF mainBtn = new RectF(
                    r.right - dp(7f) - bw - cancelW - cancelGap, by,
                    r.right - dp(7f) - cancelW - cancelGap, by + bh);
            if (showCancel) {
                RectF cancelBtn = new RectF(mainBtn.right + cancelGap, by,
                        r.right - dp(7f), by + bh);
                drawPillButton(c, cancelBtn, "Cancel", false, true);
                addHit(cancelBtn, "setup_runtime_cancel", 0, null);
            }
            drawPillButton(c, mainBtn, mainLabel, true, !busy);
            if (!busy) addHit(mainBtn, "setup_runtime_download", 0, null);
            String status;
            if (downloading) {
                String nm = runtimeFileName.isEmpty() ? "runtime"
                        : runtimeFileName;
                status = "File " + (runtimeFileIndex + 1) + "/"
                        + Math.max(1, runtimeFileCount) + " • " + nm
                        + " • " + runtimePct + "% • "
                        + ShellFiles.formatSize(runtimeReceived) + " / "
                        + ShellFiles.formatSize(runtimeTotal);
            } else {
                status = runtimeMessage;
            }
            float textW = Math.max(dp(80f), mainBtn.left - r.left - dp(24f));
            textEllipsis(c, status, r.left + dp(18f), r.top + dp(27f),
                    textW, 8.4f, C_TEXT, medium, Paint.Align.LEFT);
            if (busy) {
                float barL = r.left + dp(18f);
                float barR = r.right - dp(9f);
                float barY = r.bottom - dp(5.5f);
                fillRound(c, barL, barY, barR, barY + dp(2.2f), dp(1.1f),
                        0x33FFFFFF);
                float f = verifying ? 1f : clampInt(runtimePct, 0, 100) / 100f;
                if (f > 0f) {
                    fillRound(c, barL, barY,
                            barL + Math.max(dp(2f), (barR - barL) * f),
                            barY + dp(2.2f), dp(1.1f), C_ACCENT);
                }
            }
        }

        void setupButtons4(Canvas c, RectF r, String[] labels, String[] kinds,
                           boolean[] primary) {
            fillRound(c, r, dp(9f), 0x14FFFFFF);
            strokeRound(c, r, dp(9f), Math.max(1f, dp(0.7f)), 0x1BFFFFFF);
            float pad = dp(5f);
            float gap = dp(3f);
            float bw = (r.width() - pad * 2f - gap) / 2f;
            float bh = Math.max(dp(12f),
                    (r.height() - pad * 2f - gap) / 2f);
            float topY = r.centerY() - bh - gap * 0.5f;
            for (int i = 0; i < 4 && i < labels.length; ++i) {
                int ci = i % 2;
                int ri = i / 2;
                float l = r.left + pad + ci * (bw + gap);
                float t = topY + ri * (bh + gap);
                RectF b = new RectF(l, t, l + bw, t + bh);
                boolean pri = primary != null && i < primary.length
                        && primary[i];
                if (pri) {
                    gradientRound(c, b.left, b.top, b.right, b.bottom,
                            bh * 0.5f, 0xFF6C5CE7, 0xFF8C7BFF);
                    strokeRound(c, b, bh * 0.5f, 0f, 0x00000000);
                } else {
                    fillRound(c, b, bh * 0.5f, 0x24FFFFFF);
                    strokeRound(c, b, bh * 0.5f, Math.max(1f, dp(0.7f)),
                            0x3DFFFFFF);
                }
                text(c, labels[i], b.centerX(), b.centerY() + spx(2.9f),
                        8.4f, pri ? 0xFFFFFFFF : C_TEXT, medium,
                        Paint.Align.CENTER);
                addHit(b, kinds[i], 0, null);
            }
        }

        String setupPageLabel() {
            long page = 0;
            try {
                page = Long.parseLong(info("page", "0"));
            } catch (Exception ignored) {
            }
            if (page >= 16384L || "1".equals(info("shim", "0"))) {
                return "16 KB";
            }
            if (page > 0) return "4 KB";
            return "16 KB";
        }

        String[] setupStorageText() {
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
            if (totalMb <= 0) return new String[]{"Storage not reported", "0"};
            return new String[]{
                    String.format(Locale.US, "%.1f GB free", freeMb / 1024f),
                    String.valueOf(freeMb)};
        }

        void drawSetupMiniCard(Canvas c, RectF r, String label, String value,
                               String sub, int accent) {
            fillRound(c, r, dp(11f), 0x14FFFFFF);
            strokeRound(c, r, dp(11f), Math.max(1f, dp(0.7f)), 0x1BFFFFFF);
            fillRound(c, r.left + dp(9f), r.top + dp(9f),
                    r.left + dp(11.2f), r.top + dp(24f), dp(1.2f), accent);
            text(c, label, r.left + dp(17f), r.top + dp(14f), 8.2f, C_DIM,
                    medium, Paint.Align.LEFT);
            textEllipsis(c, value, r.left + dp(17f), r.top + dp(30f),
                    r.width() - dp(25f), 11.8f, C_TEXT, bold,
                    Paint.Align.LEFT);
            if (sub != null && r.height() >= dp(48f)) {
                textEllipsis(c, sub, r.left + dp(17f), r.top + dp(43f),
                        r.width() - dp(25f), 8.2f, C_DIM2, regular,
                        Paint.Align.LEFT);
            }
        }

        void addSetupLaunchLogHit(RectF b) {
            addHit(b, "setup_launchlog", 0, null);
            String gl = Math.round(b.centerX()) + "," + Math.round(b.centerY());
            if (!gl.equals(lastSetupLogBtn)) {
                lastSetupLogBtn = gl;
                host.logShell("shell: setup launchlog cx="
                        + Math.round(b.centerX()) + " cy="
                        + Math.round(b.centerY()));
            }
        }

        void drawAdvancedSetup(Canvas c, RectF inner) {
            RectF card = new RectF(inner.left, inner.top, inner.right, inner.bottom);
            fillRound(c, card, dp(12f), 0x16FFFFFF);
            strokeRound(c, card, dp(12f), Math.max(1f, dp(0.8f)),
                    0x2BFFFFFF);
            float pad = dp(12f);
            text(c, "Advanced / Details", card.left + pad,
                    card.top + dp(17f), 12.5f, C_TEXT, bold,
                    Paint.Align.LEFT);
            RectF back = new RectF(card.right - pad - dp(96f),
                    card.top + dp(5f), card.right - pad, card.top + dp(25f));
            drawPillButton(c, back, "Simple view", false, true);
            addHit(back, "setup_advanced", 0, null);
            float gap = dp(8f);
            float colW = (card.width() - pad * 2f - gap) * 0.58f;
            RectF left = new RectF(card.left + pad, card.top + dp(31f),
                    card.left + pad + colW, card.bottom - pad);
            RectF right = new RectF(left.right + gap, left.top, card.right - pad,
                    card.bottom - pad);
            fillRound(c, left, dp(9f), 0x14000000);
            String details = "Windows apps setup details\n"
                    + "State: " + runtimeState + "\n"
                    + "Page size: " + info("page", "0") + " B"
                    + " • shim: "
                    + ("1".equals(info("shim", "0")) ? "needed" : "not needed")
                    + "\nCPU: " + info("abi", "?") + " " + info("bits", "?")
                    + "-bit • gate " + info("cpu_gate", "n/a") + "\n"
                    + "GPU: " + info("gpu_family", "unknown") + " • "
                    + info("vk_status", "checking") + "\n"
                    + "Runtime: " + info("m3_status", "unknown")
                    + " • bundle=" + info("m3_bundle", "0")
                    + " • runtime=" + info("m3_runtime", "0") + "\n"
                    + "Import: " + importStage + " • " + importDetail + "\n"
                    + "Last launch: " + launchStatus + " " + launchDetail + "\n\n"
                    + "Technical log\n"
                    + (runtimeDetail.isEmpty() ? "(no setup errors yet)"
                    : runtimeDetail) + "\n\n"
                    + "M3 launch stays Blocked until a real ARM64 phone "
                    + "proves x64/i386 .exe stdout.\n"
                    + "Original Canvas vector artwork. No Microsoft icons "
                    + "or wallpapers. No copied PocketNT GPL-3.0 code.";
            StaticLayout sl = makeLayout(details, left.width() - dp(16f), 8.6f,
                    C_DIM);
            c.save();
            c.translate(left.left + dp(8f), left.top + dp(8f));
            c.clipRect(0, 0, left.width() - dp(12f),
                    Math.max(0f, left.height() - dp(16f)));
            sl.draw(c);
            c.restore();

            float y = right.top;
            float btnH = dp(26f);
            String[] labels = {"Import file manually (.wcp)",
                    "Import .exe / .msi file", "Check again",
                    "Repair Cache", "Run setup check"};
            String[] kinds = {"setup_import_wcp", "setup_import_exe",
                    "setup_recheck", "setup_repair_cache", "setup_bootstrap"};
            for (int i = 0; i < labels.length; ++i) {
                RectF b = new RectF(right.left, y, right.right, y + btnH);
                if (y + btnH > right.bottom) break;
                drawPillButton(c, b, labels[i], i == 0, true);
                addHit(b, kinds[i], 0, null);
                y += btnH + dp(5f);
            }
            if (y + btnH <= right.bottom) {
                RectF b = new RectF(right.left, y, right.right, y + btnH);
                drawPillButton(c, b, "Open Launch Log", false, true);
                addSetupLaunchLogHit(b);
            }
        }

        void drawSetup(Canvas c, RectF content) {
            if (runtimeManifest == null) loadRuntimeManifest();
            float pad = dp(8f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            if (inner.width() < dp(200f) || inner.height() < dp(120f)) return;
            if (advancedSetupOpen) {
                drawAdvancedSetup(c, inner);
                return;
            }
            boolean downloading = "downloading".equals(runtimeState);
            boolean verifying = "verifying".equals(runtimeState);
            boolean extracting = "extracting".equals(runtimeState);
            boolean busy = downloading || verifying || extracting
                    || runtimeSetupRunning;
            boolean failed = "error".equals(runtimeState);
            boolean cancelled = "cancelled".equals(runtimeState);
            boolean readyByLive = "1".equals(info("m3_bundle", "0"))
                    && "1".equals(info("m3_runtime", "0"));
            boolean wasSetUp = "done".equals(runtimeState)
                    || "blocked".equals(runtimeState) || readyByLive;
            float gap = dp(8f);
            float leftW = (inner.width() - gap) * 0.58f;
            RectF left = new RectF(inner.left, inner.top,
                    inner.left + leftW, inner.bottom);
            RectF right = new RectF(left.right + gap, inner.top, inner.right,
                    inner.bottom);

            int accent = busy ? C_CYAN
                    : (failed ? C_RED : (cancelled ? C_AMBER
                    : (wasSetUp ? C_GREEN : C_ACCENT)));
            fillRound(c, left, dp(13f), 0x1C6C5CE7);
            strokeRound(c, left, dp(13f), Math.max(1f, dp(0.9f)),
                    busy ? 0x886C5CE7 : 0x446C5CE7);
            fillRound(c, left.left + dp(12f), left.top + dp(12f),
                    left.left + dp(15f), left.top + dp(34f), dp(1.5f), accent);
            text(c, wasSetUp && !busy ? "Windows apps are ready"
                            : "Set up Windows apps",
                    left.left + dp(23f), left.top + dp(20f), 14.5f, C_TEXT,
                    bold, Paint.Align.LEFT);
            String pageLabel = setupPageLabel();
            String[] storage = setupStorageText();
            text(c, "Your phone: " + pageLabel + " pages \u2022 "
                            + storage[0],
                    left.left + dp(23f), left.top + dp(37f), 8.8f, C_DIM,
                    medium, Paint.Align.LEFT);
            text(c, "Best match: " + pageLabel + " mode \u2014 chosen "
                            + "automatically for this phone.",
                    left.left + dp(23f), left.top + dp(50f), 8.6f, C_DIM2,
                    regular, Paint.Align.LEFT);

            float cardPad = dp(14f);
            float btnH = dp(34f);
            float bottomRowH = dp(22f);
            float btnBottom = left.bottom - cardPad - bottomRowH - dp(6f);
            float btnTop = btnBottom - btnH;
            float textTop = left.top + dp(61f);
            float textW = left.width() - cardPad * 2f;
            float textMaxH = Math.max(dp(28f), btnTop - textTop - dp(4f));
            String headline;
            String body;
            int bodyColor = C_DIM;
            if (busy) {
                int step = clampInt(verifying || extracting ? runtimeStep : runtimeStep,
                        1, Math.max(1, runtimeSteps));
                headline = "Step " + step + " of " + Math.max(1, runtimeSteps)
                        + " \u2014 " + runtimeStepTitle(step);
                body = ShellFiles.formatSize(runtimeReceived) + " of "
                        + ShellFiles.formatSize(runtimeTotal > 0
                        ? runtimeTotal : 124L * 1024L * 1024L)
                        + " \u2022 " + clampInt(runtimePct, 0, 100) + "%"
                        + " \u2022 secure download, checked before use";
                bodyColor = C_CYAN;
            } else if (failed) {
                headline = "Setup needs one more try";
                body = runtimeMessage;
                bodyColor = C_TEXT;
            } else if (cancelled) {
                headline = "Setup paused";
                body = runtimeMessage;
                bodyColor = C_AMBER;
            } else if (wasSetUp) {
                headline = "You're all set";
                body = "Windows apps are ready to use. Open Get Programs to "
                        + "install apps, or tap Chrome on the desktop. "
                        + "App launches are still being tested on real phones.";
                bodyColor = C_GREEN;
            } else {
                headline = "One tap sets everything up";
                body = "We download 3 official files (about 124 MB) over a "
                        + "secure connection and check every file before use. "
                        + "Nothing is bundled with this app.";
            }
            textEllipsis(c, headline, left.left + cardPad, textTop, textW,
                    10.8f, C_TEXT, bold, Paint.Align.LEFT);
            StaticLayout sl = makeLayout(body, textW, 9.2f, bodyColor);
            c.save();
            c.translate(left.left + cardPad, textTop + dp(8f));
            c.clipRect(0, 0, textW, textMaxH);
            sl.draw(c);
            c.restore();
            if (busy) {
                float barL = left.left + cardPad;
                float barR = left.right - cardPad;
                float barY = btnTop - dp(12f);
                fillRound(c, barL, barY, barR, barY + dp(4f), dp(2f),
                        0x33FFFFFF);
                float f = clampInt(runtimePct, 0, 100) / 100f;
                if (f > 0f) {
                    gradientRound(c, barL, barY,
                            barL + Math.max(dp(4f), (barR - barL) * f),
                            barY + dp(4f), dp(2f), C_ACCENT, C_CYAN);
                }
            }
            String actionKinds;
            if (busy) {
                actionKinds = "setup_runtime_cancel";
            } else if (failed && "setup_repair_cache".equals(runtimeRecoveryAction)) {
                actionKinds = "setup_repair_cache";
            } else if (wasSetUp) {
                actionKinds = "setup_programs";
            } else {
                actionKinds = "setup_runtime_download";
            }
            if (busy) {
                float cancelW = dp(86f);
                RectF cancel = new RectF(left.right - cardPad - cancelW,
                        btnTop, left.right - cardPad, btnBottom);
                String lbl = extracting ? "Setting up\u2026 "
                        : (verifying ? "Checking\u2026 "
                        : "Downloading " + clampInt(runtimePct, 0, 100) + "%");
                drawPillButton(c, cancel, lbl, true, false);
                addHit(cancel, "setup_runtime_cancel", 0, null);
                RectF cancel2 = new RectF(left.left + cardPad, btnTop,
                        cancel.left - dp(6f), btnBottom);
                drawPillButton(c, cancel2, "Stop setup", false, true);
                addHit(cancel2, "setup_runtime_cancel", 0, null);
            } else {
                RectF main = new RectF(left.left + cardPad, btnTop,
                        left.right - cardPad, btnBottom);
                String lbl;
                if (failed) {
                    lbl = runtimeRecoveryLabel;
                } else if (cancelled) {
                    lbl = "Retry";
                } else if (wasSetUp) {
                    lbl = "Open Get Programs";
                } else {
                    lbl = "Set Up Everything";
                }
                drawPillButton(c, main, lbl, true, true);
                addHit(main, actionKinds, 0, null);
            }
            // Bottom row: Advanced / Details toggle plus Terminal and Launch Log.
            float rowT = left.bottom - cardPad - bottomRowH;
            RectF adv = new RectF(left.left + cardPad, rowT,
                    left.left + cardPad + dp(128f), rowT + bottomRowH);
            fillRound(c, adv, dp(6f), 0x1FFFFFFF);
            strokeRound(c, adv, dp(6f), Math.max(1f, dp(0.6f)), 0x33FFFFFF);
            text(c, "Advanced / Details \u25BE", adv.centerX(),
                    adv.centerY() + spx(3.1f), 8.2f, C_DIM, medium,
                    Paint.Align.CENTER);
            addHit(adv, "setup_advanced", 0, null);
            float logR = left.right - cardPad;
            float logW = measure("Launch Log", 8.2f, medium) + dp(14f);
            RectF logB = new RectF(logR - logW, rowT, logR, rowT + bottomRowH);
            fillRound(c, logB, dp(6f), 0x1FFFFFFF);
            text(c, "Launch Log", logB.centerX(),
                    logB.centerY() + spx(3.1f), 8.2f, C_DIM, medium,
                    Paint.Align.CENTER);
            addSetupLaunchLogHit(logB);
            float termW = measure("Terminal", 8.2f, medium) + dp(14f);
            RectF termB = new RectF(logB.left - dp(5f) - termW, rowT,
                    logB.left - dp(5f), rowT + bottomRowH);
            fillRound(c, termB, dp(6f), 0x1FFFFFFF);
            text(c, "Terminal", termB.centerX(),
                    termB.centerY() + spx(3.1f), 8.2f, C_DIM, medium,
                    Paint.Align.CENTER);
            addHit(termB, "setup_terminal", 0, null);

            // Right column: plain-language phone summary and friendly toggles.
            float rcGap = dp(5f);
            float topH = dp(64f);
            RectF phone = new RectF(right.left, right.top, right.right,
                    right.top + topH);
            boolean online = networkConnected;
            String setupState = busy ? "Setting up\u2026"
                    : (failed ? "Needs attention"
                    : (wasSetUp ? "Ready" : "Not set up yet"));
            int setupColor = busy ? C_CYAN
                    : (failed ? C_AMBER : (wasSetUp ? C_GREEN : C_AMBER));
            drawSetupMiniCard(c, phone, "YOUR PHONE",
                    pageLabel + " pages \u2022 " + storage[0],
                    "Best match: " + pageLabel + " mode \u2022 "
                            + (online ? "Online" : "Offline"), setupColor);
            float y = phone.bottom + rcGap;
            float toggleH = dp(42f);
            RectF safeR = new RectF(right.left, y, right.right, y + toggleH);
            drawToggleRow(c, safeR, "Safe Mode", safeMode,
                    "Turns off extras if a game looks wrong",
                    "setup_safe");
            y += toggleH + rcGap;
            RectF thermR = new RectF(right.left, y, right.right, y + toggleH);
            drawToggleRow(c, thermR, "Thermal Guard", thermalGuard,
                    "Slows down when your phone gets hot", "setup_thermal");
            y += toggleH + rcGap;
            float statusH = Math.max(dp(32f), right.bottom - y);
            if (statusH >= dp(30f)) {
                RectF status = new RectF(right.left, y, right.right,
                        right.bottom);
                drawSetupMiniCard(c, status, "WINDOWS APPS", setupState,
                        "Not tested on a real phone yet", setupColor);
                RectF recheck = new RectF(status.right - dp(62f),
                        status.top + dp(7f), status.right - dp(7f),
                        status.top + dp(22f));
                drawPillButton(c, recheck, "Re-check", false, true);
                addHit(recheck, "setup_recheck", 0, null);
            }
        }

        void drawSetupLegacy(Canvas c, RectF content) {
            float pad = dp(8f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            float gap = dp(7f);
            float colW = (inner.width() - gap * 2f) / 3f;
            RectF strip = new RectF(inner.left, inner.top, inner.right,
                    inner.top + dp(40f));
            drawRuntimeStripLegacy(c, strip);
            float gridTop = strip.bottom + dp(6f);
            int rows = 5;
            float rowGap = dp(4f);
            float rowH = Math.max(dp(34f),
                    (inner.bottom - gridTop - rowGap * (rows - 1)) / rows);
            RectF[] col = new RectF[3];
            for (int i = 0; i < 3; ++i) {
                float l = inner.left + i * (colW + gap);
                col[i] = new RectF(l, gridTop, l + colW,
                        gridTop + rowH * rows + rowGap * (rows - 1));
            }
            float y = gridTop;
            String page = info("page", "0") + " B";
            String cpu = info("abi", "?") + " " + info("bits", "?")
                    + "-bit • gate " + info("cpu_gate", "n/a");
            setupCard(c, setupCell(col[0], y, rowH), "CPU / PAGE SIZE", cpu,
                    page + " pages • 16 KB shim: "
                            + ("1".equals(info("shim", "0")) ? "needed"
                                    : "not needed") + " • games "
                            + info("games", "0"),
                    infoInt("cpu_ok", 0) == 1 ? C_GREEN : C_AMBER);
            y += rowH + rowGap;
            String gpu = info("gpu_family", "unknown") + " • "
                    + info("vk_status", "checking");
            setupCard(c, setupCell(col[0], y, rowH), "GPU / VULKAN", gpu,
                    info("provider", "provider ?") + " • "
                            + info("driver", "driver unknown"),
                    "0".equals(info("vk_rc", "ok")) ? C_ACCENT : C_RED);
            y += rowH + rowGap;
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
            setupCard(c, setupCell(col[0], y, rowH), "STORAGE (APP-PRIVATE)",
                    storage, "No broad storage permission", C_GREEN);
            y += rowH + rowGap;
            RectF safR = setupCell(col[0], y, rowH);
            boolean safMapped = "1".equals(info("saf_selected", "0"));
            setupCard(c, safR, "SAF D: PHONE FOLDER",
                    info("d_label", "Not mapped"),
                    "Persists across restarts • no broad storage",
                    safMapped ? C_GREEN : C_DIM2);
            RectF safBtn = new RectF(safR.right - dp(56f), safR.top + dp(6f),
                    safR.right - dp(6f), safR.top + dp(21f));
            drawPillButton(c, safBtn, "Choose", false, true);
            addHit(safBtn, "setup_saf", 0, null);
            y += rowH + rowGap;
            boolean bundle = "1".equals(info("m3_bundle", "0"));
            boolean runtime = "1".equals(info("m3_runtime", "0"));
            String m3val = bundle && runtime ? "STAGED — LAUNCH BLOCKED"
                    : (bundle ? "BUNDLE PRESENT — RUNTIME MISSING"
                            : "BUNDLE MISSING — INSTALL IN SETUP");
            setupCard(c, setupCell(col[0], y, rowH),
                    "M3 BUNDLE STATUS (BLOCKED)", m3val,
                    info("m3_status", "M3 BUNDLE MISSING - APP-PRIVATE m3-bundle/"),
                    C_AMBER);

            // Column 2: import/bootstrap grid, status, controller, toggles.
            y = gridTop;
            setupButtons4(c, setupCell(col[1], y, rowH),
                    new String[]{"Import .wcp", "Import .exe",
                            "Run bootstrap", "Re-check"},
                    new String[]{"setup_import_wcp", "setup_import_exe",
                            "setup_bootstrap", "setup_recheck"},
                    new boolean[]{false, false, true, false});
            y += rowH + rowGap;
            RectF impR = setupCell(col[1], y, rowH);
            String impVal = importBusy ? (importStage + " " + importPct + "%")
                    : importStage;
            int impAccent = importBusy ? C_ACCENT
                    : ("Idle".equals(importStage) || "Canceled".equals(importStage)
                            ? C_DIM2 : C_GREEN);
            setupCard(c, impR, "IMPORT STATUS", impVal, importDetail,
                    impAccent);
            if (importBusy || importPct > 0) {
                float barL = impR.left + dp(15f);
                float barR = impR.right - dp(9f);
                float barY = impR.bottom - dp(5f);
                fillRound(c, barL, barY, barR, barY + dp(2.4f), dp(1.2f),
                        0x33FFFFFF);
                float f = clampInt(importPct, 0, 100) / 100f;
                if (f > 0f) {
                    fillRound(c, barL, barY,
                            barL + Math.max(dp(2f), (barR - barL) * f),
                            barY + dp(2.4f), dp(1.2f), C_ACCENT);
                }
            }
            y += rowH + rowGap;
            String padVal = padEvents > 0 ? ("Last: " + padLast)
                    : "Press a gamepad button";
            String padSub = padEvents > 0
                    ? ("events " + padEvents + " • buttons 0x"
                            + Integer.toHexString(kvInt(padInfo, "pad_buttons", 0))
                            + " • WinGI 0x"
                            + Integer.toHexString(kvInt(padInfo, "pad_win_buttons", 0)))
                    : "Live KeyEvent/MotionEvent normalization";
            setupCard(c, setupCell(col[1], y, rowH), "CONTROLLER TESTER",
                    padVal, padSub, padEvents > 0 ? C_GREEN : C_DIM2);
            y += rowH + rowGap;
            drawToggleRow(c, setupCell(col[1], y, rowH), "SAFE MODE", safeMode,
                    "Disables DXVK/VKD3D overrides when M3 launches",
                    "setup_safe");
            y += rowH + rowGap;
            drawToggleRow(c, setupCell(col[1], y, rowH), "THERMAL GUARD",
                    thermalGuard, "Thermal status: " + thermalText(thermalStatus),
                    "setup_thermal");

            // Column 3: audio/network probes, last launch, window actions.
            y = gridTop;
            String audioVal = "AAudio " + yesNo(kvInt(probe, "aaudio", 0))
                    + " • OpenSL " + yesNo(kvInt(probe, "opensles", 0))
                    + " • SDL3 " + yesNo(kvInt(probe, "sdl3", 0));
            String audioSub = "backend " + kv(probe, "audio_backend", "?")
                    + " • integration " + kvInt(probe, "audio_integration", 0)
                    + " (stub)";
            setupCard(c, setupCell(col[2], y, rowH), "AUDIO PROBE", audioVal,
                    audioSub, kvInt(probe, "audio_platform", 0) == 1
                            ? C_GREEN : C_AMBER);
            y += rowH + rowGap;
            String netVal = "TCP " + yesNo(kvInt(probe, "net_tcp", 0))
                    + " • UDP " + yesNo(kvInt(probe, "net_udp", 0))
                    + " • queued " + yesNo(kvInt(probe, "net_queued", 0));
            String netSub = "ports TCP " + kvInt(probe, "net_tcp_port", 0)
                    + " / UDP " + kvInt(probe, "net_udp_port", 0)
                    + " • loopback only";
            setupCard(c, setupCell(col[2], y, rowH), "TCP / UDP LOOPBACK",
                    netVal, netSub, kvInt(probe, "net_ready", 0) == 1
                            ? C_GREEN : C_AMBER);
            y += rowH + rowGap;
            String activeDns = kv(probe, "net_active_dns_state",
                    "NO ACTIVE DNS");
            String dnsServers = kv(probe, "net_active_dns", "");
            String stackVal = activeDns + " • "
                    + kv(probe, "net_stack_state", "?");
            String stackSub = (dnsServers.isEmpty()
                    ? kv(probe, "net_status", "no external traffic")
                    : dnsServers)
                    + " • DNS " + kv(probe, "net_dns_state", "?");
            setupCard(c, setupCell(col[2], y, rowH), "ACTIVE DNS / STACK",
                    stackVal, stackSub, C_CYAN);
            y += rowH + rowGap;
            String exitTxt = launchHasExit ? (" • exit " + launchExitCode) : "";
            int launchAccent = launchRunning ? C_GREEN
                    : (launchStatus.startsWith("Launch failed")
                            || launchStatus.startsWith("Setup") ? C_AMBER
                                    : C_DIM2);
            setupCard(c, setupCell(col[2], y, rowH), "LAST M3 LAUNCH",
                    launchStatus + exitTxt,
                    launchDetail.isEmpty() ? "No .exe launched yet"
                            : launchDetail, launchAccent);
            y += rowH + rowGap;
            setupButtons4(c, setupCell(col[2], y, rowH),
                    new String[]{"Terminal", "Launch Log",
                            "Own window", "Pin to Home"},
                    new String[]{"setup_terminal", "setup_launchlog",
                            "setup_ownwindow", "setup_pin"},
                    new boolean[]{false, false, false, false});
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

        void runtimeSystemErrorDialog() {
            runtimeRecoveryLabel = "Repair Cache";
            runtimeRecoveryAction = "setup_repair_cache";
            runtimeMessage = friendlyRuntimeError("bootstrap");
            panelBackScreen = SCREEN_DESKTOP;
            goScreen(SCREEN_SETUP);
            showDialog("Setup needs attention",
                    "Windows apps could not finish setting up. Repair Cache checks the saved files and tries again.",
                    "Repair Cache", "repair_cache", "Close");
        }

        void repairRuntimeSetup() {
            host.logShell("shell: runtime repair cache requested");
            try {
                File dir = RuntimeDownloader.bundleDir(getContext());
                File[] list = dir.listFiles();
                int removed = 0;
                if (list != null) {
                    for (File f : list) {
                        if (f != null && f.getName().endsWith(".part")
                                && f.delete()) removed++;
                    }
                }
                runtimeDetail = (runtimeDetail.isEmpty() ? ""
                        : runtimeDetail + "\n") + "repair cache removed_parts="
                        + removed;
                host.logShell("shell: runtime repair cache removed_parts="
                        + removed);
            } catch (Exception ignored) {
            }
            runtimeRecoveryLabel = "Retry";
            runtimeRecoveryAction = "setup_runtime_download";
            startRuntimeDownload();
        }

        void handleSetupHit(Hit h) {
            SharedPreferences prefs = getContext().getSharedPreferences(
                    "pocket_shell", Context.MODE_PRIVATE);
            switch (h.kind) {
                case "setup_runtime_download":
                    host.logShell("shell: runtime download button tapped");
                    startRuntimeDownload();
                    return;
                case "setup_runtime_cancel":
                    cancelRuntimeDownload();
                    return;
                case "setup_repair_cache":
                    repairRuntimeSetup();
                    return;
                case "setup_programs":
                    host.logShell("shell: setup open programs");
                    goScreen(SCREEN_PROGRAMS);
                    return;
                case "setup_advanced":
                    advancedSetupOpen = !advancedSetupOpen;
                    host.logShell("shell: setup advanced="
                            + (advancedSetupOpen ? "1" : "0"));
                    invalidate();
                    return;
                case "setup_saf":
                    host.logShell("shell: SAF picker requested from Setup");
                    host.startSafPicker();
                    return;
                case "setup_import_wcp":
                    host.logShell("shell: import picker requested kind=wcp");
                    host.startSafFilePicker("wcp");
                    return;
                case "setup_import_exe":
                    host.logShell("shell: import picker requested kind=exe");
                    host.startSafFilePicker("exe");
                    return;
                case "setup_terminal":
                    openWindow("terminal", true, true);
                    return;
                case "setup_launchlog":
                    openWindow("launchlog", true, true);
                    return;
                case "setup_ownwindow":
                    host.requestOwnWindow(null);
                    note("own_window requested from Setup");
                    return;
                case "setup_pin":
                    host.requestPinShortcut("setup_checks",
                            "Setup & Checks", null);
                    note("pin_shortcut requested label=Setup & Checks");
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
                    probe.putAll(parseKv(host.getProbeInfo()));
                    padInfo = parseKv(host.getProbeInfo());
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
                                    String rep = host.getBootstrapReport();
                                    Map<String, String> rmap = parseKv(rep);
                                    if (rc == 0) {
                                        runtimeState = "done";
                                        runtimeMessage = "Windows apps are set up. You can install and open programs now.";
                                        showInfoDialog("Setup complete",
                                                "Windows apps are ready to use.",
                                                "Close");
                                    } else {
                                        runtimeState = "error";
                                        runtimeDetail = (runtimeDetail.isEmpty()
                                                ? "" : runtimeDetail + "\n")
                                                + "manual bootstrap rc=" + rc
                                                + (rmap.containsKey("m3_bootstrap_error")
                                                        ? " " + rmap.get("m3_bootstrap_error")
                                                        : "");
                                        runtimeSystemErrorDialog();
                                    }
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
            float rg = dp(4f);
            float rowH = Math.max(dp(27f),
                    Math.min(dp(36f), (left.height() - rg * 5f) / 6f));
            float y = left.top;
            RectF r = new RectF(left.left, y, left.right, y + rowH);
            drawToggleRow(c, r, "TRACKPAD MOUSE MODE", trackpadMode,
                    "Use your finger like a laptop touchpad",
                    "settings_trackpad");
            y += rowH + rg;
            r.set(left.left, y, left.right, y + rowH);
            drawToggleRow(c, r, "CAPTURED MOUSE DELTA", capturedMouse,
                    "Keep moving the pointer at the screen edge",
                    "settings_captured");
            y += rowH + rg;
            r.set(left.left, y, left.right, y + rowH);
            drawToggleRow(c, r, "ONE FINGER DRAWS", oneFingerDraws,
                    "One finger moves the pointer instead of scrolling",
                    "settings_onefinger");
            y += rowH + rg;
            r.set(left.left, y, left.right, y + rowH);
            drawToggleRow(c, r, "PERFORMANCE HUD", showHud,
                    "Show a small speed overlay in the corner",
                    "settings_hud");
            y += rowH + rg;
            r.set(left.left, y, left.right, y + rowH);
            drawToggleRow(c, r, "SAFE MODE", safeMode,
                    "Turns off extras if a game looks wrong",
                    "settings_safe");
            y += rowH + rg;
            r.set(left.left, y, left.right, y + rowH);
            drawToggleRow(c, r, "THERMAL GUARD", thermalGuard,
                    "Slows down when your phone gets hot",
                    "settings_thermal");

            float ry = right.top;
            float cardH = Math.max(dp(50f),
                    Math.min(dp(64f), right.height() * 0.29f));
            RectF scaleCard = new RectF(right.left, ry, right.right,
                    ry + cardH);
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
            ry += cardH + dp(6f);

            // Pointer speed card for Trackpad Mouse Mode.
            RectF speedCard = new RectF(right.left, ry, right.right,
                    ry + cardH);
            fillRound(c, speedCard, dp(10f), 0x14FFFFFF);
            strokeRound(c, speedCard, dp(10f), Math.max(1f, dp(0.7f)),
                    0x1BFFFFFF);
            text(c, "POINTER SPEED", speedCard.left + dp(11f),
                    speedCard.top + dp(15f), 9f, C_TEXT, bold,
                    Paint.Align.LEFT);
            text(c, pointerSpeed + "%", speedCard.right - dp(11f),
                    speedCard.top + dp(15f), 10.5f, C_ACCENT, bold,
                    Paint.Align.RIGHT);
            float spL = speedCard.left + dp(15f);
            float spR = speedCard.right - dp(15f);
            float spBarT = speedCard.top + dp(26f);
            float spBarB = spBarT + dp(4.5f);
            float spF = (clampInt(pointerSpeed, 40, 300) - 40) / 260f;
            fillRound(c, spL, spBarT, spR, spBarB, dp(2.5f), 0x33FFFFFF);
            gradientRound(c, spL, spBarT,
                    spL + Math.max(dp(4f), (spR - spL) * spF), spBarB,
                    dp(2.5f), C_ACCENT, C_PINK);
            resetShape();
            sp.setColor(0xFFFFFFFF);
            c.drawCircle(spL + (spR - spL) * spF, (spBarT + spBarB) * 0.5f,
                    dp(6f), sp);
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(Math.max(1f, dp(1.4f)));
            sp.setColor(C_ACCENT);
            c.drawCircle(spL + (spR - spL) * spF, (spBarT + spBarB) * 0.5f,
                    dp(6f), sp);
            if (speedCard.height() >= dp(58f)) {
                float tickY = spBarB + spx(8f) + dp(8f);
                text(c, "40", spL, tickY, 8f, C_DIM2, regular,
                        Paint.Align.LEFT);
                text(c, "170", (spL + spR) * 0.5f, tickY, 8f, C_DIM2,
                        regular, Paint.Align.CENTER);
                text(c, "300%", spR, tickY, 8f, C_DIM2, regular,
                        Paint.Align.RIGHT);
            }
            settingsTpSpeedTrackRect.set(spL - dp(8f), spBarT - dp(12f),
                    spR + dp(8f), spBarB + dp(18f));
            addHit(settingsTpSpeedTrackRect, "settings_tp_speed", 0, null);
            ry += cardH + gap;

            RectF info = new RectF(right.left, ry, right.right, right.bottom);
            fillRound(c, info, dp(10f), 0x14FFFFFF);
            strokeRound(c, info, dp(10f), Math.max(1f, dp(0.7f)), 0x1BFFFFFF);
            text(c, "ABOUT / ADVANCED", info.left + dp(11f), info.top + dp(16f),
                    9f, C_ACCENT, bold, Paint.Align.LEFT);
            String facts = "PocketNT Lab " + info("version", "0.3.1-alpha")
                    + "\nLandscape desktop • immersive fullscreen • cutout insets"
                    + "\nOriginal Canvas vector artwork • system fonts"
                    + "\nNo Microsoft icons or wallpapers. No copied PocketNT "
                    + "GPL-3.0 code."
                    + "\nM3 launch is Blocked until a real ARM64 phone proves "
                    + "x64/i386 .exe stdout.";
            StaticLayout sl = makeLayout(facts, info.width() - dp(22f), 8.4f,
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
                case "settings_captured":
                    capturedMouse = !capturedMouse;
                    prefs.edit().putBoolean("captured_mouse", capturedMouse)
                            .apply();
                    host.logShell("shell: captured_mouse="
                            + (capturedMouse ? 1 : 0));
                    invalidate();
                    return;
                case "settings_onefinger":
                    oneFingerDraws = !oneFingerDraws;
                    prefs.edit().putBoolean("one_finger_draws", oneFingerDraws)
                            .apply();
                    host.logShell("shell: one_finger_draws="
                            + (oneFingerDraws ? 1 : 0));
                    invalidate();
                    return;
                case "settings_tp_speed":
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

        void refreshDownloadsPane() {
            dlEntries.clear();
            File[] list = ProgramDownloader.downloadsDir(getContext())
                    .listFiles();
            if (list != null) {
                for (File f : list) {
                    if (f != null && f.isFile() && !f.getName().endsWith(".part")) {
                        dlEntries.add(f);
                    }
                }
            }
            Collections.sort(dlEntries, new Comparator<File>() {
                @Override
                public int compare(File a, File b) {
                    return Long.compare(b.lastModified(), a.lastModified());
                }
            });
        }

        void drawDownloadsPane(Canvas c, RectF pane) {
            fillRound(c, pane, dp(10f), 0x14FFFFFF);
            strokeRound(c, pane, dp(10f), Math.max(1f, dp(0.8f)),
                    0x1FFFFFFF);
            float pad = dp(8f);
            text(c, "DOWNLOADS (IN-APP)", pane.left + pad + dp(2f),
                    pane.top + dp(14f), 8.6f, C_CYAN, bold,
                    Paint.Align.LEFT);
            text(c, "Downloads from Chrome and official pages appear here.",
                    pane.left + pad + dp(2f), pane.top + dp(28f), 8f, C_DIM,
                    regular, Paint.Align.LEFT);
            refreshDownloadsPane();
            RectF listArea = new RectF(pane.left + pad, pane.top + dp(38f),
                    pane.right - pad, pane.bottom - dp(7f));
            if (dlEntries.isEmpty()) {
                text(c, "Nothing downloaded yet.", listArea.centerX(),
                        listArea.centerY() - dp(8f), 10.5f, C_TEXT, medium,
                        Paint.Align.CENTER);
                text(c, "Tap Install Any .exe / .msi above to pick a file.",
                        listArea.centerX(), listArea.centerY() + dp(8f),
                        8.8f, C_DIM, regular, Paint.Align.CENTER);
                dlLastMaxRows = 1;
                return;
            }
            float rowH = dp(26f);
            int maxRows = Math.max(1, (int) (listArea.height() / rowH));
            dlLastMaxRows = maxRows;
            int maxScroll = Math.max(0, dlEntries.size() - maxRows);
            if (dlScroll > maxScroll) dlScroll = maxScroll;
            float y = listArea.top;
            for (int i = 0; i < maxRows && dlScroll + i < dlEntries.size(); ++i) {
                final int idx = dlScroll + i;
                File f = dlEntries.get(idx);
                RectF rr = new RectF(listArea.left, y, listArea.right,
                        y + rowH);
                boolean exe = isWindowsExeName(f.getName());
                fillRound(c, rr, dp(5f), 0x14000000);
                fillRound(c, rr.left + dp(4f), rr.centerY() - dp(6f),
                        rr.left + dp(13f), rr.centerY() + dp(6f), dp(2f),
                        exe ? 0xCCFF9F5A : 0xCCAFB8D0);
                String sizeTxt = ShellFiles.formatSize(f.length());
                float sizeW = measure(sizeTxt, 7.8f, regular) + dp(6f);
                textEllipsis(c, f.getName(), rr.left + dp(19f),
                        rr.centerY() + spx(3.2f),
                        rr.width() - dp(19f) - sizeW - dp(8f), 9.4f,
                        exe ? C_ORANGE : C_TEXT, medium, Paint.Align.LEFT);
                text(c, sizeTxt, rr.right - dp(4f),
                        rr.centerY() + spx(3f), 7.8f, C_DIM2, regular,
                        Paint.Align.RIGHT);
                addHit(rr, "files_dl_item", idx, null);
                y += rowH;
            }
            if (dlEntries.size() > maxRows) {
                RectF up = new RectF(pane.right - pad - dp(58f),
                        pane.bottom - dp(22f), pane.right - pad - dp(30f),
                        pane.bottom - dp(8f));
                RectF dn = new RectF(pane.right - pad - dp(28f),
                        pane.bottom - dp(22f), pane.right - pad,
                        pane.bottom - dp(8f));
                drawPillButton(c, up, "▲", false, dlScroll > 0);
                drawPillButton(c, dn, "▼", false, dlScroll < maxScroll);
                if (dlScroll > 0) addHit(up, "files_dl_scrollup", 0, null);
                if (dlScroll < maxScroll) addHit(dn, "files_dl_scrolldown", 0, null);
            }
        }

        void drawFiles(Canvas c, RectF content) {
            ensureFilesInit();
            float pad = dp(7f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            float barH = dp(27f);
            RectF bar = new RectF(inner.left, inner.top, inner.right,
                    inner.top + barH);
            float btnW = Math.min(dp(190f), (bar.width() - dp(8f)) * 0.56f);
            RectF install = new RectF(bar.left, bar.top,
                    bar.left + btnW, bar.bottom);
            drawPillButton(c, install, "Install Any .exe / .msi", true, true);
            addHit(install, "files_install_any", 0, null);
            float dlW = Math.min(dp(128f), (bar.width() - dp(8f)) * 0.34f);
            RectF dl = new RectF(bar.right - dlW, bar.top, bar.right,
                    bar.bottom);
            drawPillButton(c, dl,
                    filesDownloadsView ? "Downloads ✓" : "Downloads",
                    false, true);
            addHit(dl, "files_downloads_toggle", 0, null);
            float hintL = install.right + dp(8f);
            float hintR = dl.left - dp(8f);
            if (hintR - hintL > dp(80f)) {
                textEllipsis(c,
                        filesDownloadsView ? "Tap an installer to open it"
                                : "One-tap installers \u2022 saved to Downloads",
                        hintL, bar.centerY() + spx(3f), hintR - hintL, 8.2f,
                        C_DIM2, regular, Paint.Align.LEFT);
            }
            float gap = dp(8f);
            float top = bar.bottom + dp(5f);
            float colW = (inner.width() - gap) * 0.5f;
            RectF left = new RectF(inner.left, top, inner.left + colW,
                    inner.bottom);
            RectF right = new RectF(inner.left + colW + gap, top,
                    inner.right, inner.bottom);
            if (filesDownloadsView) {
                drawDownloadsPane(c, left);
            } else {
                drawFilePane(c, left, true);
            }
            drawFilePane(c, right, false);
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
                        p.group = o.optString("group", "");
                        if (p.group.isEmpty()) {
                            p.group = o.optString("category", "");
                        }
                        p.category = o.optString("category", "");
                        p.officialUrl = o.optString("official_url", "");
                        p.downloadUrl = o.optString("download_url", "");
                        p.license = o.optString("license", "");
                        p.notes = o.optString("notes", "");
                        p.sha256 = o.optString("sha256", "");
                        p.sizeBytes = o.optLong("size_bytes", 0);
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

        void pinProgramId(String id) {
            if (id == null || id.isEmpty()) return;
            Set<String> pinned = pinnedProgramIds();
            if (!pinned.add(id)) return;
            StringBuilder sb = new StringBuilder();
            for (String s : pinned) {
                if (sb.length() > 0) sb.append(',');
                sb.append(s);
            }
            getContext().getSharedPreferences("pocket_shell",
                    Context.MODE_PRIVATE).edit()
                    .putString("pinned_programs", sb.toString()).apply();
            allAppsStale = true;
            host.logShell("shell: program pinned id=" + id);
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
            allAppsStale = true;
            searchIndexStale = true;
            invalidate();
        }

        void drawSearch(Canvas c, RectF content) {
            if (searchIndexStale && !searchIndexing) refreshSearchIndex();
            float pad = dp(8f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            float fieldH = dp(28f);
            float refreshW = dp(64f);
            float fieldR = inner.right - refreshW - dp(6f);
            fileSearchRect.set(inner.left, inner.top, fieldR,
                    inner.top + fieldH);
            fillRound(c, fileSearchRect, dp(8f), 0x1FFFFFFF);
            strokeRound(c, fileSearchRect, dp(8f), Math.max(1f, dp(0.9f)),
                    0x44FFFFFF);
            addHit(fileSearchRect, "search_field", 0, null);
            resetShape();
            sp.setStyle(Paint.Style.STROKE);
            sp.setStrokeWidth(Math.max(1.4f, dp(1.5f)));
            sp.setColor(C_DIM);
            float icx = inner.left + dp(13f);
            float icy = inner.top + fieldH * 0.5f;
            c.drawCircle(icx - dp(1f), icy - dp(1f), dp(4.6f), sp);
            c.drawLine(icx + dp(2.6f), icy + dp(2.6f), icx + dp(6f),
                    icy + dp(6f), sp);
            RectF rb = new RectF(fieldR + dp(6f), inner.top,
                    inner.right, inner.top + fieldH);
            drawPillButton(c, rb, searchIndexing ? "Indexing" : "Refresh",
                    searchIndexing, true);
            addHit(rb, "search_refresh", 0, null);

            float headTop = inner.top + fieldH + dp(6f);
            float headH = dp(22f);
            float[] cw = {0.36f, 0.34f, 0.14f, 0.16f};
            float[] colL = new float[4];
            float[] colR = new float[4];
            float avail = inner.width();
            float offset = 0f;
            for (int i = 0; i < 4; ++i) {
                float w = avail * cw[i];
                if (rtl) {
                    colR[i] = inner.right - offset;
                    colL[i] = colR[i] - w;
                } else {
                    colL[i] = inner.left + offset;
                    colR[i] = colL[i] + w;
                }
                offset += w;
            }
            String[] headers = {"Name", "Path", "Size", "Date Modified"};
            Paint.Align colAlign = rtl ? Paint.Align.RIGHT : Paint.Align.LEFT;
            for (int i = 0; i < 4; ++i) {
                RectF hr = new RectF(colL[i], headTop, colR[i],
                        headTop + headH);
                boolean active = searchSortCol == i;
                fillRound(c, hr, dp(5f), active ? 0x336C5CE7 : 0x14FFFFFF);
                String lbl = headers[i] + (active
                        ? (searchSortAsc ? " ▲" : " ▼") : "");
                float tx = rtl ? hr.right - dp(6f) : hr.left + dp(6f);
                textEllipsis(c, lbl, tx, hr.centerY() + spx(3f),
                        hr.width() - dp(12f), 8.8f,
                        active ? C_CYAN : C_DIM, medium, colAlign);
                addHit(hr, "search_sort", i, null);
            }
            float listTop = headTop + headH + dp(3f);
            float listBottom = inner.bottom - dp(20f);
            float rowH = dp(23f);
            int maxRows = Math.max(1,
                    (int) Math.floor((listBottom - listTop) / rowH));
            searchLastMaxRows = maxRows;
            int total = searchResults.size();
            searchMaxScroll = Math.max(0, total - maxRows);
            searchScroll = clampInt(searchScroll, 0, searchMaxScroll);
            Date date = new Date();
            for (int r = 0; r < maxRows; ++r) {
                int idx = searchScroll + r;
                if (idx >= total) break;
                SearchItem it = searchResults.get(idx);
                float top = listTop + r * rowH;
                RectF rr = new RectF(inner.left, top, inner.right,
                        top + rowH - dp(1f));
                fillRound(c, rr, dp(5f),
                        (r & 1) == 0 ? 0x14FFFFFF : 0x0BFFFFFF);
                float icz = dp(14f);
                drawTinyIcon(c, inner.left + dp(10f), rr.centerY(), icz,
                        it.dir ? "files" : "search",
                        it.dir ? 0xFF3D7DFF : 0xFF2D6CB5,
                        it.dir ? 0xFF4FD6F0 : 0xFF58D7EB);
                float baseY = rr.centerY() + spx(3f);
                String nameLbl = ellipsize(it.name, colR[0] - colL[0]
                        - dp(22f), 9.2f, medium);
                float nameX = rtl ? colR[0] - dp(4f) : colL[0] + dp(18f);
                textEllipsis(c, nameLbl, nameX, baseY,
                        colR[0] - colL[0] - dp(8f), 9.2f, C_TEXT, medium,
                        colAlign);
                float tx1 = rtl ? colR[1] - dp(4f) : colL[1] + dp(4f);
                textEllipsis(c, it.path, tx1, baseY,
                        colR[1] - colL[1] - dp(8f), 8.4f, C_DIM, regular,
                        colAlign);
                String sz = it.dir ? "Folder" : ShellFiles.formatSize(it.size);
                float tx2 = rtl ? colR[2] - dp(4f) : colL[2] + dp(4f);
                textEllipsis(c, sz, tx2, baseY, colR[2] - colL[2] - dp(8f),
                        8.4f, C_DIM, regular, colAlign);
                String dt = "";
                if (it.modified > 0) {
                    date.setTime(it.modified);
                    dt = searchDateFmt.format(date);
                }
                float tx3 = rtl ? colR[3] - dp(4f) : colL[3] + dp(4f);
                textEllipsis(c, dt, tx3, baseY, colR[3] - colL[3] - dp(8f),
                        8.2f, C_DIM2, regular, colAlign);
                addHit(rr, "search_item", idx, null);
            }
            if (total == 0) {
                String msg = searchIndexing
                        ? "Indexing C: and D: files…"
                        : (searchIndex.isEmpty()
                                ? "Index is empty — tap Refresh"
                                : "No objects match \"" + fileSearchQuery + "\"");
                text(c, msg, (inner.left + inner.right) * 0.5f,
                        (listTop + listBottom) * 0.5f, 10f, C_DIM2,
                        regular, Paint.Align.CENTER);
            }
            if (searchMaxScroll > 0) {
                float trackH = listBottom - listTop;
                float thumbH = Math.max(dp(16f), trackH * maxRows
                        / (float) total);
                float thumbT = listTop + (trackH - thumbH)
                        * (searchScroll / (float) searchMaxScroll);
                float sbX = rtl ? inner.left : inner.right - dp(3f);
                fillRound(c, sbX, thumbT, sbX + dp(2.5f), thumbT + thumbH,
                        dp(2f), 0x66FFFFFF);
            }
            String status = total + " objects"
                    + (searchIndexing ? " • Indexing…"
                            : " • " + searchStatus + " (C: " + searchCcount
                                    + " • D: " + searchDcount + ")");
            textEllipsis(c, status, inner.left + dp(2f),
                    inner.bottom + spx(8.2f) - dp(3f), inner.width() - dp(4f),
                    8.2f, C_DIM, regular, Paint.Align.LEFT);
        }

        void handleSearchHit(Hit h) {
            switch (h.kind) {
                case "search_refresh":
                    refreshSearchIndex();
                    return;
                case "search_sort":
                    if (h.index == searchSortCol) {
                        searchSortAsc = !searchSortAsc;
                    } else {
                        searchSortCol = clampInt(h.index, 0, 3);
                        searchSortAsc = true;
                    }
                    rebuildSearchResults();
                    searchScroll = 0;
                    invalidate();
                    return;
                case "search_field":
                    PocketShellView.this.focusFileSearchEdit();
                    return;
                case "search_item":
                    if (h.index < 0 || h.index >= searchResults.size()) return;
                    SearchItem it = searchResults.get(h.index);
                    if (it.dir) {
                        if ("c".equals(it.kind) && it.file != null) {
                            ensureFilesInit();
                            cStack.clear();
                            ArrayList<File> chain = new ArrayList<>();
                            File f = it.file;
                            while (f != null) {
                                chain.add(0, f);
                                if (f.equals(cRoot)) break;
                                f = f.getParentFile();
                            }
                            cStack.addAll(chain);
                            cCurrent = it.file;
                        } else if ("d".equals(it.kind)
                                && !it.docId.isEmpty()
                                && !dTreeUri.isEmpty()) {
                            ensureFilesInit();
                            dDocStack.clear();
                            dDocStack.add(dRootDocId);
                            if (!it.docId.equals(dRootDocId)) {
                                dDocStack.add(it.docId);
                            }
                            refreshD(it.docId);
                        }
                        goScreen(SCREEN_FILES);
                        return;
                    }
                    if (it.windowsExecutable) {
                        if ("c".equals(it.kind) && it.file != null) {
                            launchExe(it.file.getAbsolutePath(), it.name);
                        } else if ("d".equals(it.kind)
                                && !it.contentUri.isEmpty()) {
                            startSafImport("exe", it.contentUri);
                        }
                        return;
                    }
                    note("search open_with name=" + it.name);
                    if ("c".equals(it.kind) && it.file != null) {
                        host.openWith(it.file.getAbsolutePath(), "", it.name);
                    } else {
                        host.openWith("", it.contentUri, it.name);
                    }
                    return;
                default:
            }
        }

        String programGroupOf(ProgramEntry p) {
            if (p == null) return "Other";
            if (p.group != null && !p.group.isEmpty()) return p.group;
            if (p.category != null && !p.category.isEmpty()) return p.category;
            return "Other";
        }

        void drawProgramRow(Canvas c, RectF r, int i, Set<String> pinned) {
            ProgramEntry p = programs.get(i);
            int ci = i % programC1.length;
            float rowH = r.height();
            fillRound(c, r, dp(9f), 0x14FFFFFF);
            strokeRound(c, r, dp(9f), Math.max(1f, dp(0.7f)), 0x1BFFFFFF);
            float iconSize = Math.min(dp(26f), rowH - dp(12f));
            drawAppIcon(c, r.left + dp(8f) + iconSize * 0.5f,
                    r.top + dp(15f) + iconSize * 0.5f, iconSize, "program",
                    programC1[ci], programC2[ci], false, p.id);
            DownloadJob job = downloads.get(p.id);
            String state = job == null ? "idle" : job.state;
            boolean pinnedHash = ProgramDownloader.validSha(p.sha256)
                    && p.sizeBytes > 0;
            boolean installed = !findInstalledExeFor(p).isEmpty();
            String btnLbl;
            String btnKind;
            if ("downloading".equals(state)) {
                btnLbl = "Downloading " + (job == null ? 0 : job.pct) + "%";
                btnKind = "program_cancel";
            } else if ("verifying".equals(state)) {
                btnLbl = "Checking…";
                btnKind = "program_checking";
            } else if ("verified".equals(state)) {
                btnLbl = pinned.contains(p.id) ? "Open" : "Pin to Home";
                btnKind = "program_action";
            } else if (installed) {
                btnLbl = "Open";
                btnKind = "program_action";
            } else {
                btnLbl = "Install";
                btnKind = "program_action";
            }
            float bPad = dp(9f);
            float btnW = measure(btnLbl, 8.8f, medium) + bPad * 2f;
            btnW = Math.max(dp(58f), Math.min(btnW, dp(120f)));
            float btnH = dp(24f);
            float by = r.top + (rowH - btnH) * 0.5f;
            RectF action = new RectF(r.right - dp(8f) - btnW, by,
                    r.right - dp(8f), by + btnH);
            float textL = r.left + iconSize + dp(16f);
            float textW = Math.max(dp(80f), action.left - textL - dp(8f));
            textEllipsis(c, p.name, textL, r.top + dp(16f), textW, 11f,
                    C_TEXT, bold, Paint.Align.LEFT);
            String line2 = p.vendor + " • " + programGroupOf(p) + " • "
                    + p.category;
            textEllipsis(c, line2, textL, r.top + dp(28f), textW, 8.2f,
                    C_DIM, regular, Paint.Align.LEFT);
            String line3;
            int line3Color = C_DIM2;
            if ("downloading".equals(state)) {
                int pct = job == null ? 0 : job.pct;
                long rec = job == null ? 0 : job.received;
                line3 = "Downloading " + pct + "% • "
                        + ShellFiles.formatSize(rec) + " of "
                        + ShellFiles.formatSize(job == null ? 0 : job.total)
                        + " — tap to cancel";
                line3Color = C_CYAN;
            } else if ("verifying".equals(state)) {
                line3 = "Checking the file safely…";
                line3Color = C_CYAN;
            } else if ("verified".equals(state)) {
                line3 = "Installed • Ready to open";
                line3Color = C_GREEN;
            } else if (installed) {
                line3 = "Installed on this phone • Ready to open";
                line3Color = C_GREEN;
            } else if ("error".equals(state)) {
                line3 = "Something went wrong — tap to try again.";
                line3Color = C_AMBER;
            } else if ("cancelled".equals(state)) {
                line3 = "Stopped — tap Install to try again.";
                line3Color = C_AMBER;
            } else if (pinnedHash) {
                line3 = "Official installer • "
                        + ShellFiles.formatSize(p.sizeBytes)
                        + " • checked before use";
            } else {
                line3 = "Official page opens in the app • saved to Downloads";
            }
            textEllipsis(c, line3, textL, r.top + dp(46f), textW, 8.1f,
                    line3Color, regular, Paint.Align.LEFT);
            drawPillButton(c, action, btnLbl,
                    !"program_cancel".equals(btnKind), true);
            if (!"program_checking".equals(btnKind)) {
                addHit(action, btnKind, i, null);
            }
            String openLogKey = p.id + ":" + Math.round(action.centerX())
                    + "," + Math.round(action.centerY());
            if (!openLogKey.equals(lastProgramOpenLog.get(p.id))) {
                lastProgramOpenLog.put(p.id, openLogKey);
                host.logShell("shell: programs open id=" + p.id
                        + " cx=" + Math.round(action.centerX())
                        + " cy=" + Math.round(action.centerY()));
            }
            // Small secondary pin affordance stays out of the main action.
            if (("verified".equals(state) || installed)
                    && !pinned.contains(p.id)) {
                float pw = dp(42f);
                RectF pin = new RectF(action.left - dp(5f) - pw,
                        action.top + dp(2f), action.left - dp(5f),
                        action.bottom - dp(2f));
                fillRound(c, pin, dp(6f), 0x22FFFFFF);
                text(c, "Pin", pin.centerX(), pin.centerY() + spx(3f),
                        7.8f, C_DIM, medium, Paint.Align.CENTER);
                addHit(pin, "program_pin", i, null);
            }
            if ("downloading".equals(state) && job != null) {
                float barL = textL;
                float barR = action.left - dp(8f);
                float barY = r.bottom - dp(4f);
                fillRound(c, barL, barY, barR, barY + dp(2f), dp(1f),
                        0x22FFFFFF);
                float f = clampInt(job.pct, 0, 100) / 100f;
                if (f > 0f) {
                    gradientRound(c, barL, barY,
                            barL + Math.max(dp(3f), (barR - barL) * f),
                            barY + dp(2f), dp(1f), C_ACCENT, C_CYAN);
                }
            }
        }

        void drawProgramRowLegacy(Canvas c, RectF r, int i, Set<String> pinned) {
            ProgramEntry p = programs.get(i);
            int ci = i % programC1.length;
            float rowH = r.height();
            fillRound(c, r, dp(9f), 0x14FFFFFF);
            strokeRound(c, r, dp(9f), Math.max(1f, dp(0.7f)), 0x1BFFFFFF);
            float iconSize = Math.min(dp(26f), rowH - dp(12f));
            drawAppIcon(c, r.left + dp(8f) + iconSize * 0.5f,
                    r.top + dp(15f) + iconSize * 0.5f, iconSize, "program",
                    programC1[ci], programC2[ci], false, p.id);
            DownloadJob job = downloads.get(p.id);
            String state = job == null ? "idle" : job.state;
            boolean pinnedHash = ProgramDownloader.validSha(p.sha256)
                    && p.sizeBytes > 0;
            String pinLbl = pinned.contains(p.id) ? "Pinned" : "Pin";
            String rightLbl;
            String midLbl = null;
            if ("downloading".equals(state)) {
                rightLbl = "Cancel";
            } else if ("verified".equals(state)) {
                rightLbl = "Launch";
                midLbl = "Open site";
            } else if (pinnedHash) {
                rightLbl = "Download";
                midLbl = "Open site";
            } else {
                rightLbl = "Open site";
            }
            float btnH = dp(22f);
            float by = r.top + dp(7f);
            float bPad = dp(9f);
            float pinW = measure(pinLbl, 8.6f, medium) + bPad * 2f;
            float rightW = measure(rightLbl, 8.6f, medium) + bPad * 2f;
            float midW = midLbl == null ? 0f
                    : measure(midLbl, 8.6f, medium) + bPad * 2f;
            float gapB = dp(4f);
            float pinR = r.right - dp(7f);
            float pinL2 = pinR - pinW;
            float rightR = pinL2 - gapB;
            float rightL2 = rightR - rightW;
            float midR = rightL2 - gapB;
            float midL2 = midR - midW;
            float textL = r.left + iconSize + dp(15f);
            float textR = (midLbl != null ? midL2 : rightL2) - dp(8f);
            float textW = Math.max(dp(90f), textR - textL);
            textEllipsis(c, p.name, textL, r.top + dp(15f), textW, 11f,
                    C_TEXT, bold, Paint.Align.LEFT);
            String line2 = p.vendor + " • " + programGroupOf(p) + " • "
                    + p.license;
            textEllipsis(c, line2, textL, r.top + dp(27f), textW, 8.2f,
                    C_DIM, regular, Paint.Align.LEFT);
            String line3;
            int line3Color = C_DIM2;
            if ("downloading".equals(state)) {
                int pct = job == null ? 0 : job.pct;
                long rec = job == null ? 0 : job.received;
                line3 = "Downloading " + pct + "% • "
                        + ShellFiles.formatSize(rec) + " / "
                        + ShellFiles.formatSize(p.sizeBytes)
                        + " — tap Cancel";
                line3Color = C_CYAN;
            } else if ("verifying".equals(state)) {
                line3 = "Verifying saved file SHA-256…";
                line3Color = C_CYAN;
            } else if ("verified".equals(state)) {
                line3 = "Installed • Ready to run • SHA-256 verified";
                line3Color = C_GREEN;
            } else if ("error".equals(state)) {
                line3 = "Failed: " + (job == null ? "" : job.message);
                line3Color = C_RED;
            } else if ("cancelled".equals(state)) {
                line3 = "Canceled — tap Download to retry";
                line3Color = C_AMBER;
            } else if (pinnedHash) {
                line3 = "Not installed • SHA-256 pinned • "
                        + ShellFiles.formatSize(p.sizeBytes) + " • "
                        + p.notes;
            } else {
                line3 = "Official download page • " + p.notes;
            }
            textEllipsis(c, line3, textL, r.top + dp(46f),
                    r.width() - iconSize - dp(22f), 8.1f, line3Color,
                    regular, Paint.Align.LEFT);
            RectF pinB = new RectF(pinL2, by, pinR, by + btnH);
            drawPillButton(c, pinB, pinLbl, false, true);
            addHit(pinB, "program_pin", i, null);
            RectF rightB = new RectF(rightL2, by, rightR, by + btnH);
            if ("downloading".equals(state)) {
                drawPillButton(c, rightB, "Cancel", true, true);
                addHit(rightB, "program_cancel", i, null);
            } else if ("verified".equals(state)) {
                drawPillButton(c, rightB, "Launch", true, true);
                addHit(rightB, "program_launch", i, null);
            } else if (pinnedHash) {
                drawPillButton(c, rightB, "Download", true, true);
                addHit(rightB, "program_download", i, null);
            } else {
                drawPillButton(c, rightB, "Open site", false, true);
                addHit(rightB, "program_open", i, null);
            }
            if (midLbl != null) {
                RectF midB = new RectF(midL2, by, midR, by + btnH);
                drawPillButton(c, midB, midLbl, false, true);
                addHit(midB, "program_open", i, null);
            }
            RectF openB = null;
            if (midLbl != null) {
                openB = new RectF(midL2, by, midR, by + btnH);
            } else if (!"downloading".equals(state)
                    && !"verified".equals(state)) {
                openB = rightB;
            }
            if (openB != null) {
                String logKey = p.id + ":" + Math.round(openB.centerX())
                        + "," + Math.round(openB.centerY());
                if (!logKey.equals(lastProgramOpenLog.get(p.id))) {
                    lastProgramOpenLog.put(p.id, logKey);
                    host.logShell("shell: programs open id=" + p.id
                            + " cx=" + Math.round(openB.centerX())
                            + " cy=" + Math.round(openB.centerY()));
                }
            }
            if ("downloading".equals(state) && job != null) {
                float barL = textL;
                float barR = r.right - dp(7f);
                float barY = r.bottom - dp(4f);
                fillRound(c, barL, barY, barR, barY + dp(2f), dp(1f),
                        0x22FFFFFF);
                float f = clampInt(job.pct, 0, 100) / 100f;
                if (f > 0f) {
                    gradientRound(c, barL, barY,
                            barL + Math.max(dp(3f), (barR - barL) * f),
                            barY + dp(2f), dp(1f), C_ACCENT, C_CYAN);
                }
            }
        }

        void drawPrograms(Canvas c, RectF content) {
            loadPrograms();
            scanDownloaded();
            float pad = dp(8f);
            RectF inner = new RectF(content.left + pad, content.top + pad,
                    content.right - pad, content.bottom - pad);
            if (programs.isEmpty()) {
                text(c, "Get Programs manifest unavailable", content.centerX(),
                        content.centerY(), 12f, C_TEXT, medium,
                        Paint.Align.CENTER);
                return;
            }
            RectF note = new RectF(inner.left, inner.top, inner.right,
                    inner.top + dp(22f));
            fillRound(c, note, dp(8f), 0x1FFFC266);
            strokeRound(c, note, dp(8f), Math.max(1f, dp(0.7f)), 0x33FFC266);
            textEllipsis(c, programs.size()
                            + " official programs • one-tap Install → Open • SHA-256 checked when pinned • pages open inside the app",
                    note.left + dp(9f), note.centerY() + spx(3f),
                    note.width() - dp(18f), 8.6f, C_AMBER, medium,
                    Paint.Align.LEFT);

            // Build grouped display list in fixed category order.
            programRows.clear();
            String[] order = {"Basics", "Everyday Tools", "Gaming",
                    "Dev & Coding", "Media & Creative", "Productivity"};
            Set<String> usedGroups = new HashSet<>();
            for (String g : order) {
                boolean any = false;
                for (int i = 0; i < programs.size(); ++i) {
                    if (!g.equals(programGroupOf(programs.get(i)))) continue;
                    if (!any) {
                        programRows.add("H:" + g);
                        any = true;
                    }
                    programRows.add(i);
                }
                if (any) usedGroups.add(g);
            }
            for (int i = 0; i < programs.size(); ++i) {
                String g = programGroupOf(programs.get(i));
                if (usedGroups.contains(g)) continue;
                programRows.add("H:" + g);
                usedGroups.add(g);
                for (int j = 0; j < programs.size(); ++j) {
                    if (g.equals(programGroupOf(programs.get(j)))) {
                        programRows.add(j);
                    }
                }
            }

            float listTop = note.bottom + dp(5f);
            float listBottom = inner.bottom - dp(28f);
            float headH = dp(24f);
            float rowH = dp(62f);
            float gap = dp(4f);
            float totalH = 0f;
            for (Object o : programRows) {
                totalH += (o instanceof String ? headH : rowH) + gap;
            }
            if (totalH > 0f) totalH -= gap;
            float viewH = Math.max(dp(40f), listBottom - listTop);
            programMaxScroll = Math.max(0, Math.round(totalH - viewH));
            programScroll = clampInt(programScroll, 0, programMaxScroll);

            Set<String> pinned = pinnedProgramIds();
            c.save();
            c.clipRect(inner.left, listTop, inner.right, listBottom);
            float y = listTop - programScroll;
            for (Object o : programRows) {
                if (o instanceof String) {
                    String g = ((String) o).substring(2);
                    String up = g.toUpperCase(Locale.US);
                    float tw = measure(up, 9f, bold);
                    text(c, up, inner.left + dp(4f), y + dp(16f), 9f,
                            C_CYAN, bold, Paint.Align.LEFT);
                    float lx = inner.left + dp(12f) + tw;
                    if (lx < inner.right) {
                        line(c, lx, y + dp(13f), inner.right, y + dp(13f),
                                Math.max(1f, dp(0.8f)), 0x33FFFFFF);
                    }
                    y += headH + gap;
                } else {
                    int idx = (Integer) o;
                    RectF r = new RectF(inner.left, y, inner.right,
                            y + rowH);
                    if (r.bottom > listTop && r.top < listBottom) {
                        drawProgramRow(c, r, idx, pinned);
                    }
                    y += rowH + gap;
                }
            }
            c.restore();

            // Scroll controls + status footer.
            float footCy = inner.bottom - dp(9f);
            String foot = "Showing " + programs.size() + " programs"
                    + (programMaxScroll > 0 ? " • scroll ▲▼ or drag" : "");
            textEllipsis(c, foot, inner.left + dp(2f), footCy + spx(3f),
                    inner.width() - dp(100f), 8.4f, C_DIM, regular,
                    Paint.Align.LEFT);
            float aw = dp(34f);
            float ah = dp(20f);
            float downR = inner.right;
            float downL = downR - aw;
            float upR = downL - dp(4f);
            float upL = upR - aw;
            RectF upB = new RectF(upL, footCy - ah * 0.5f, upR,
                    footCy + ah * 0.5f);
            RectF dnB = new RectF(downL, footCy - ah * 0.5f, downR,
                    footCy + ah * 0.5f);
            fillRound(c, upB, dp(6f), 0x24FFFFFF);
            fillRound(c, dnB, dp(6f), 0x24FFFFFF);
            text(c, "▲", upB.centerX(), upB.centerY() + spx(7f), 8f,
                    programScroll > 0 ? C_TEXT : C_DIM2, medium,
                    Paint.Align.CENTER);
            text(c, "▼", dnB.centerX(), dnB.centerY() + spx(7f), 8f,
                    programScroll < programMaxScroll ? C_TEXT : C_DIM2,
                    medium, Paint.Align.CENTER);
            addHit(upB, "program_scroll_up", 0, null);
            addHit(dnB, "program_scroll_down", 0, null);
            if (programMaxScroll > 0) {
                float trackH = listBottom - listTop;
                float thumbH = Math.max(dp(18f), trackH * viewH
                        / Math.max(viewH, totalH));
                float thumbT = listTop + (trackH - thumbH)
                        * (programScroll / (float) programMaxScroll);
                float sbX = inner.right - dp(4f);
                fillRound(c, sbX, thumbT, sbX + dp(2.5f), thumbT + thumbH,
                        dp(2f), 0x66FFFFFF);
            }
        }

        void handleProgramAction(ProgramEntry p) {
            DownloadJob job = downloads.get(p.id);
            String state = job == null ? "idle" : job.state;
            if ("downloading".equals(state)) {
                if (downloader != null) downloader.cancel(p.id);
                if (job != null) {
                    job.state = "cancelled";
                    job.message = "Stopped";
                }
                allAppsStale = true;
                host.logShell("shell: download cancel " + p.id);
                invalidate();
                return;
            }
            if ("verifying".equals(state)) return;
            if ("verified".equals(state)) {
                if (!pinnedProgramIds().contains(p.id)) {
                    pinProgramId(p.id);
                    invalidate();
                    return;
                }
                launchInstalledOrInstaller(p, job);
                return;
            }
            if (!findInstalledExeFor(p).isEmpty()) {
                launchInstalledOrInstaller(p, job);
                return;
            }
            if (ProgramDownloader.validSha(p.sha256) && p.sizeBytes > 0) {
                if (!p.downloadUrl.startsWith("https://")) {
                    showInfoDialog("Get Programs",
                            "This app doesn't have a secure download link. Open its official page in the app instead.",
                            "Close");
                    return;
                }
                startDownload(p);
            } else {
                openProgramInApp(p);
            }
        }

        void openProgramInApp(ProgramEntry p) {
            String url = p.officialUrl.startsWith("https://")
                    ? p.officialUrl : p.downloadUrl;
            if (url == null || !url.startsWith("https://")) {
                showInfoDialog("Get Programs",
                        "This app doesn't have an official HTTPS page.",
                        "Close");
                return;
            }
            host.logShell("shell: program open in_app=1 id=" + p.id);
            host.logShell("shell: program page in-app id=" + p.id);
            host.openWebPage(url, p.name + " — official page");
        }

        void launchInstalledOrInstaller(ProgramEntry p, DownloadJob job) {
            String installed = findInstalledExeFor(p);
            if (!installed.isEmpty()) {
                launchExe(installed, p.name);
                return;
            }
            if (job != null && "verified".equals(job.state)
                    && !job.path.isEmpty()) {
                launchExe(job.path, p.name);
                return;
            }
            showInfoDialog("Not installed yet",
                    p.name + " isn't installed yet. Tap Install to get it.",
                    "Close");
        }

        void handleProgramHit(Hit h) {
            if ("program_scroll_up".equals(h.kind)) {
                programScroll = Math.max(0,
                        programScroll - Math.round(dp(140f)));
                invalidate();
                return;
            }
            if ("program_scroll_down".equals(h.kind)) {
                programScroll += Math.round(dp(140f));
                invalidate();
                return;
            }
            if (h.index < 0 || h.index >= programs.size()) return;
            ProgramEntry p = programs.get(h.index);
            if ("program_pin".equals(h.kind)) {
                if (pinnedProgramIds().contains(p.id)) {
                    togglePinnedProgram(p.id);
                } else {
                    pinProgramId(p.id);
                    invalidate();
                }
                return;
            }
            if ("program_checking".equals(h.kind)) return;
            if ("program_cancel".equals(h.kind)) {
                DownloadJob job = downloads.get(p.id);
                if (downloader != null) downloader.cancel(p.id);
                if (job != null) {
                    job.state = "cancelled";
                    job.message = "Stopped";
                }
                allAppsStale = true;
                host.logShell("shell: download cancel " + p.id);
                invalidate();
                return;
            }
            if ("program_launch".equals(h.kind)) {
                launchInstalledOrInstaller(p, downloads.get(p.id));
                return;
            }
            if ("program_open".equals(h.kind)) {
                openProgramInApp(p);
                return;
            }
            if ("program_download".equals(h.kind)) {
                if (ProgramDownloader.validSha(p.sha256) && p.sizeBytes > 0) {
                    startDownload(p);
                } else {
                    openProgramInApp(p);
                }
                return;
            }
            if ("program_action".equals(h.kind)) {
                handleProgramAction(p);
                return;
            }
        }

        void handleProgramHitLegacy(Hit h) {
            if ("program_scroll_up".equals(h.kind)) {
                programScroll = Math.max(0,
                        programScroll - Math.round(dp(140f)));
                invalidate();
                return;
            }
            if ("program_scroll_down".equals(h.kind)) {
                programScroll += Math.round(dp(140f));
                invalidate();
                return;
            }
            if (h.index < 0 || h.index >= programs.size()) return;
            ProgramEntry p = programs.get(h.index);
            if ("program_open".equals(h.kind)) {
                if (p.officialUrl.startsWith("https://")) {
                    host.logShell("shell: program open in_app=1 id=" + p.id);
                    host.openInAppBrowser(p.officialUrl);
                }
            } else if ("program_pin".equals(h.kind)) {
                togglePinnedProgram(p.id);
            } else if ("program_download".equals(h.kind)) {
                if (!ProgramDownloader.validSha(p.sha256) || p.sizeBytes <= 0) {
                    showInfoDialog("Get Programs",
                            p.name + " has no pinned SHA-256 in the manifest, so the downloader refuses to fetch it. Use Open site for the official page.",
                            "Close");
                    return;
                }
                if (!p.downloadUrl.startsWith("https://")) {
                    showInfoDialog("Get Programs",
                            p.name + " download URL is not HTTPS. Use Open site.",
                            "Close");
                    return;
                }
                startDownload(p);
            } else if ("program_cancel".equals(h.kind)) {
                DownloadJob job = downloads.get(p.id);
                if (downloader != null) downloader.cancel(p.id);
                if (job != null) {
                    job.state = "cancelled";
                    job.message = "Canceled by user";
                }
                host.logShell("shell: download cancel " + p.id);
                invalidate();
            } else if ("program_launch".equals(h.kind)) {
                DownloadJob job = downloads.get(p.id);
                if (job == null || !"verified".equals(job.state)
                        || job.path.isEmpty()) {
                    showInfoDialog("Get Programs",
                            p.name + " is not verified yet. Download and verify its SHA-256 first.",
                            "Close");
                    return;
                }
                launchExe(job.path, p.name);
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

        void showDialog(String title, String body, String primaryLabel,
                        String primaryAction, String secondaryLabel,
                        String secondaryAction) {
            dialog = new DialogState(title, body, primaryLabel, primaryAction,
                    secondaryLabel, secondaryAction);
            syncSearchEditState();
            invalidate();
        }

        void showQuickGuide() {
            showDialog("Welcome to PocketNT Lab",
                    "Everything you need is on this desktop.\n\n"
                            + "\u2022 Tap Start to open apps and search.\n"
                            + "\u2022 Tap Chrome to install or open Google Chrome.\n"
                            + "\u2022 Files \u2192 Downloads keeps every installer one tap away.\n"
                            + "\u2022 Tap Menu (\u2261) for Quick Actions like Display Scaling and Trackpad Mouse Mode.\n"
                            + "\u2022 Tap Programs to install apps in one tap \u2014 the button then becomes Open.\n\n"
                            + "You can change these anytime in Settings. Technical and license notes are in Settings \u2192 About / Advanced.",
                    "Set Up Everything", "runtime_setup", "Got it");
        }

        void handleDialogAction(String action) {
            DialogState d = dialog;
            if (d == null) return;
            dialog = null;
            if (action != null && action.startsWith("launch:")) {
                String path = action.substring("launch:".length());
                launchExe(path, new File(path).getName());
                syncSearchEditState();
                invalidate();
                return;
            }
            if ("import_bundle".equals(action)) {
                openWindow("setup", true, true);
                host.startSafFilePicker("wcp");
                note("import_bundle requested from launch prompt");
                syncSearchEditState();
                invalidate();
                return;
            }
            if ("runtime_setup".equals(action)) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_SETUP);
                startRuntimeDownload();
                return;
            }
            if ("open_guide".equals(action)) {
                showQuickGuide();
                return;
            }
            if ("chrome".equals(action)) {
                openChromeShortcut();
                return;
            }
            if ("install_any".equals(action)) {
                host.logShell("shell: install any exe requested");
                host.startSafFilePicker("exe");
                return;
            }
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
            if ("open_files".equals(action)) {
                goScreen(SCREEN_FILES);
                return;
            }
            if ("open_terminal".equals(action)) {
                goScreen(SCREEN_TERMINAL);
                return;
            }
            if ("open_log".equals(action)) {
                goScreen(SCREEN_LAUNCHLOG);
                return;
            }
            if ("retry_web_download".equals(action)) {
                if (!pendingWebUrl.isEmpty()) {
                    startWebDownload(pendingWebUrl, pendingWebName);
                }
                return;
            }
            if ("repair_cache".equals(action)) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_SETUP);
                repairRuntimeSetup();
                return;
            }
            if ("open_safe_mode".equals(action)) {
                safeMode = true;
                getContext().getSharedPreferences("pocket_shell",
                        Context.MODE_PRIVATE).edit()
                        .putBoolean("safe_mode", true).apply();
                host.setShellSafeMode(true);
                host.logShell("shell: safe_mode=on");
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_SETUP);
                showDialog("Safe Mode is on",
                        "Graphics add-ons are turned off. Try opening the app again.",
                        "Open Programs", "open_programs", "Close");
                return;
            }
            if ("open_advanced_setup".equals(action)) {
                panelBackScreen = SCREEN_DESKTOP;
                advancedSetupOpen = true;
                goScreen(SCREEN_SETUP);
                return;
            }
            if (action != null && action.startsWith("program_install:")) {
                String pid = action.substring("program_install:".length());
                loadPrograms();
                for (ProgramEntry p : programs) {
                    if (pid.equals(p.id)) {
                        handleProgramAction(p);
                        break;
                    }
                }
                syncSearchEditState();
                invalidate();
                return;
            }
            if ("open_search".equals(action)) {
                goScreen(SCREEN_DESKTOP);
                openWindow("search", true, true);
                return;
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
            // Card is cleanly rounded: no stray accent strip over the corner.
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
                    addHit(sr, "dialog_btn", 0,
                            d.secondaryAction == null ? "close"
                                    : d.secondaryAction);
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
                goScreen(SCREEN_FILES);
            } else if ("terminal".equals(s.action)) {
                goScreen(SCREEN_TERMINAL);
            } else if ("setup".equals(s.action)) {
                goScreen(SCREEN_SETUP);
            } else if ("programs".equals(s.action)) {
                goScreen(SCREEN_PROGRAMS);
            } else if ("settings".equals(s.action)) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_SETTINGS);
            } else if ("trash".equals(s.action)) {
                panelBackScreen = SCREEN_DESKTOP;
                goScreen(SCREEN_TRASH);
            } else if ("search".equals(s.action)) {
                goScreen(SCREEN_DESKTOP);
                openWindow("search", true, true);
            } else if ("chrome".equals(s.action)) {
                openChromeShortcut();
            } else if ("downloads".equals(s.action)) {
                filesDownloadsView = true;
                goScreen(SCREEN_FILES);
            } else if (s.action != null && s.action.startsWith("program:")) {
                String pid = s.action.substring("program:".length());
                ProgramEntry found = null;
                for (ProgramEntry p : programs) {
                    if (pid.equals(p.id)) {
                        found = p;
                        break;
                    }
                }
                DownloadJob job = downloads.get(pid);
                if ("chrome".equals(pid)) {
                    openChromeShortcut();
                } else if (job != null && "verified".equals(job.state)
                        && !job.path.isEmpty()
                        && (found == null || !pinnedProgramIds().contains(pid))) {
                    launchExe(job.path, s.label);
                } else if (found != null
                        && ("verified".equals(job == null ? "" : job.state)
                        || !findInstalledExeFor(found).isEmpty())) {
                    launchInstalledOrInstaller(found, job);
                } else if (found != null) {
                    showDialog("Install " + s.label + "?",
                            s.label + " isn't installed yet. Install it now and it will appear on your Desktop and Start menu.",
                            "Install", "program_install:" + pid, "Close");
                } else {
                    showInfoDialog("Not available",
                            s.label + " isn't available right now. Open Programs to see the catalog.",
                            "Close");
                }
            } else if (s.action != null && s.action.startsWith("exe:")) {
                String path = s.action.substring("exe:".length());
                launchExe(path, new File(path).getName());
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
                    goScreen(SCREEN_TERMINAL);
                    return;
                case "launchlog":
                    goScreen(SCREEN_LAUNCHLOG);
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
                    showQuickGuide();
                    return;
                case "chrome":
                    openChromeShortcut();
                    return;
                case "downloads":
                    filesDownloadsView = true;
                    goScreen(SCREEN_FILES);
                    return;
                case "installany":
                    host.logShell("shell: install any exe requested");
                    host.startSafFilePicker("exe");
                    return;
                case "saf":
                    host.startSafPicker();
                    return;
                case "search":
                    goScreen(SCREEN_DESKTOP);
                    openWindow("search", true, true);
                    return;
                case "ps":
                    consoleLines.add("PowerShell-style Console (notes)");
                    consoleLines.add("PS C:\\> Get-ChildItem C:\\");
                    consoleLines.add("Console is a local note buffer; real .exe output requires M3 on a real ARM64 phone (Blocked).");
                    goScreen(SCREEN_TERMINAL);
                    return;
                case "run":
                    showDialog("Run",
                            "Launch a file from app-private C: or SAF D:.\\n\\nUse File Search to find any .exe/.msi by name. M3 launch stays Blocked until a real ARM64 phone proves x64/i386 .exe stdout; other files open with the Android chooser.",
                            "Open File Search", "open_search", "Close");
                    return;
                case "hud":
                    showHud = !showHud;
                    hudOverride = false;
                    getContext().getSharedPreferences("pocket_shell",
                            Context.MODE_PRIVATE).edit()
                            .putBoolean("perf_hud", showHud).apply();
                    host.logShell("shell: perf_hud="
                            + (showHud ? "on" : "off"));
                    note("hud " + (showHud ? "on" : "off"));
                    invalidate();
                    return;
                case "cleanup":
                    cleanupCaches();
                    return;
                case "services":
                    servicesStatusDialog();
                    return;
                case "sshnotes":
                    sshNotesDialog();
                    return;
                default:
                    if (e.action != null && e.action.startsWith("program:")) {
                        String pid = e.action.substring("program:".length());
                        if ("chrome".equals(pid)) {
                            openChromeShortcut();
                            return;
                        }
                        ProgramEntry found = null;
                        for (ProgramEntry p : programs) {
                            if (pid.equals(p.id)) {
                                found = p;
                                break;
                            }
                        }
                        DownloadJob job = downloads.get(pid);
                        if (found != null && ("verified".equals(job == null
                                ? "" : job.state)
                                || !findInstalledExeFor(found).isEmpty())) {
                            launchInstalledOrInstaller(found, job);
                        } else if (found != null) {
                            showDialog("Install " + e.label + "?",
                                    e.label + " isn't installed yet. Install it now and it will appear on your Desktop and Start menu.",
                                    "Install", "program_install:" + pid,
                                    "Close");
                        } else {
                            showInfoDialog("Not available",
                                    e.label + " isn't available right now. Open Programs to see the catalog.",
                                    "Close");
                        }
                        return;
                    }
                    if (e.action != null && e.action.startsWith("exe:")) {
                        String path = e.action.substring("exe:".length());
                        launchExe(path, new File(path).getName());
                        return;
                    }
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
                    + "Version: " + info("version", "0.3.1-alpha");
            showDialog("Device report", body, "Open Setup & Checks",
                    "open_setup", "Close");
        }

        void handleHomeHit(Hit h) {
            if ("home_win".equals(h.kind)) {
                WinInfo w = findWindow(h.data);
                if (w != null) {
                    w.minimized = false;
                    screen = SCREEN_DESKTOP;
                    panelBackScreen = SCREEN_DESKTOP;
                    host.logShell("shell: taskview window=" + w.id);
                    openWindow(w.id, true, true);
                    invalidate();
                }
                return;
            }
            String action = h.kind.substring("home_".length());
            if ("desktop".equals(action)) {
                goScreen(SCREEN_DESKTOP);
            } else if ("setup".equals(action)) {
                goScreen(SCREEN_SETUP);
            } else if ("programs".equals(action)) {
                goScreen(SCREEN_PROGRAMS);
            } else if ("files".equals(action)) {
                goScreen(SCREEN_FILES);
            } else if ("terminal".equals(action)) {
                goScreen(SCREEN_TERMINAL);
            } else if ("saf".equals(action)) {
                host.startSafPicker();
            }
        }
    }
}
