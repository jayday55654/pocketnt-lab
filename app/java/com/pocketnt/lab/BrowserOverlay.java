package com.pocketnt.lab;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.net.http.SslError;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.view.inputmethod.EditorInfo;
import android.webkit.CookieManager;
import android.webkit.DownloadListener;
import android.webkit.PermissionRequest;
import android.webkit.SslErrorHandler;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.util.Locale;

/**
 * Native Android WebView hosted inside the floating Desktop shell Browser
 * window. The Canvas shell draws the title bar (drag/min/max/close) and the
 * resize grip; this overlay fills the window content with Back/Forward/Reload
 * controls, a URL bar, the WebView, and an in-app download progress/action bar.
 * All navigation stays in the app: external schemes are blocked, and downloads
 * are captured by a DownloadListener into app-private downloads/.
 */
public class BrowserOverlay extends LinearLayout {
    public interface Callbacks {
        void onBrowserLog(String msg);

        void onBrowserExternalIntentBlocked(String scheme);

        void onBrowserDownloadAction(String path, String fileName);
    }

    private static final int C_TEXT = 0xFFF4F6FF;
    private static final int C_DIM = 0xFFAFB8D0;
    private static final int C_CYAN = 0xFF58D7EB;
    private static final int C_AMBER = 0xFFFFC266;
    private static final int C_RED = 0xFFFF6B7A;

    private final Callbacks callbacks;
    private final WebView webView;
    private final EditText urlBar;
    private final TextView backBtn;
    private final TextView forwardBtn;
    private final TextView reloadBtn;
    private final LinearLayout downloadBar;
    private final TextView downloadStatus;
    private final TextView downloadAction;
    private BrowserDownloader downloader;
    private int downloadState = 0; /* 0 hidden, 1 downloading, 2 done, 3 error */
    private String currentFileName = "";
    private String currentFilePath = "";
    private String lastLoggedPct = "";

    public BrowserOverlay(Context context, Callbacks callbacks) {
        super(context);
        this.callbacks = callbacks;
        setOrientation(VERTICAL);
        setBackgroundColor(0xFF121627);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(0xFF121627);
        bg.setCornerRadius(dp(6f));
        setBackground(bg);
        setClickable(true);
        setFocusable(false);

        LinearLayout toolbar = new LinearLayout(context);
        toolbar.setOrientation(HORIZONTAL);
        toolbar.setGravity(Gravity.CENTER_VERTICAL);
        toolbar.setPadding(dp(4f), dp(3f), dp(4f), dp(3f));
        GradientDrawable tbg = new GradientDrawable();
        tbg.setColor(0xFF1A2036);
        tbg.setCornerRadii(new float[]{dp(6f), dp(6f), dp(6f), dp(6f),
                0f, 0f, 0f, 0f});
        toolbar.setBackground(tbg);

        backBtn = makeButton(context, "Back", "Browser back");
        forwardBtn = makeButton(context, "Fwd", "Browser forward");
        reloadBtn = makeButton(context, "Reload", "Browser reload");
        toolbar.addView(backBtn, buttonParams(3f));
        toolbar.addView(forwardBtn, buttonParams(3f));
        toolbar.addView(reloadBtn, buttonParams(4f));

        urlBar = new EditText(context);
        urlBar.setSingleLine(true);
        urlBar.setHint("https://…");
        urlBar.setHintTextColor(0xFF8892AE);
        urlBar.setTextColor(C_TEXT);
        urlBar.setTextSize(11.5f);
        urlBar.setPadding(dp(8f), dp(4f), dp(8f), dp(4f));
        urlBar.setInputType(InputType.TYPE_CLASS_TEXT
                | InputType.TYPE_TEXT_VARIATION_URI
                | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        urlBar.setImeOptions(EditorInfo.IME_ACTION_GO
                | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        GradientDrawable ubg = new GradientDrawable();
        ubg.setColor(0xFF0D1220);
        ubg.setCornerRadius(dp(5f));
        ubg.setStroke(Math.max(1, dp(0.7f)), 0x33FFFFFF);
        urlBar.setBackground(ubg);
        LinearLayout.LayoutParams urlLp = new LinearLayout.LayoutParams(0,
                LayoutParams.WRAP_CONTENT, 1f);
        urlLp.setMargins(0, 0, dp(4f), 0);
        toolbar.addView(urlBar, urlLp);
        urlBar.setOnEditorActionListener(new TextView.OnEditorActionListener() {
            @Override
            public boolean onEditorAction(TextView v, int actionId,
                                          android.view.KeyEvent event) {
                loadFromUrlBar();
                return true;
            }
        });

        TextView goBtn = makeButton(context, "Go", "Browser go");
        goBtn.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                loadFromUrlBar();
            }
        });
        toolbar.addView(goBtn, buttonParams(0f));

        backBtn.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                if (webView.canGoBack()) {
                    webView.goBack();
                    callbacks.onBrowserLog("browser: back");
                }
            }
        });
        forwardBtn.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                if (webView.canGoForward()) {
                    webView.goForward();
                    callbacks.onBrowserLog("browser: forward");
                }
            }
        });
        reloadBtn.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                if (webView.getUrl() != null) {
                    webView.reload();
                    callbacks.onBrowserLog("browser: reload");
                }
            }
        });

        addView(toolbar, new LayoutParams(LayoutParams.MATCH_PARENT,
                LayoutParams.WRAP_CONTENT));

        downloadBar = new LinearLayout(context);
        downloadBar.setOrientation(HORIZONTAL);
        downloadBar.setGravity(Gravity.CENTER_VERTICAL);
        downloadBar.setPadding(dp(6f), dp(4f), dp(4f), dp(4f));
        GradientDrawable dbg = new GradientDrawable();
        dbg.setColor(0xFF1D2540);
        downloadBar.setBackground(dbg);
        downloadStatus = new TextView(context);
        downloadStatus.setTextColor(C_TEXT);
        downloadStatus.setTextSize(10f);
        downloadStatus.setSingleLine(true);
        downloadStatus.setEllipsize(android.text.TextUtils.TruncateAt.END);
        LinearLayout.LayoutParams dsLp = new LinearLayout.LayoutParams(0,
                LayoutParams.WRAP_CONTENT, 1f);
        downloadBar.addView(downloadStatus, dsLp);
        downloadAction = makeButton(context, "Cancel", "Browser download action");
        downloadAction.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                if (downloadState == 1) {
                    callbacks.onBrowserLog("browser: download cancel name="
                            + currentFileName);
                    if (downloader != null) downloader.cancel();
                } else if (downloadState == 2) {
                    if (!currentFilePath.isEmpty()) {
                        callbacks.onBrowserLog("browser: download install name="
                                + currentFileName);
                        callbacks.onBrowserDownloadAction(currentFilePath,
                                currentFileName);
                    }
                } else {
                    downloadState = 0;
                    downloadBar.setVisibility(GONE);
                }
            }
        });
        downloadBar.addView(downloadAction, buttonParams(0f));
        downloadBar.setVisibility(GONE);
        addView(downloadBar, new LayoutParams(LayoutParams.MATCH_PARENT,
                LayoutParams.WRAP_CONTENT));

        webView = new WebView(context);
        webView.setBackgroundColor(0xFF0B1020);
        WebSettings ws = webView.getSettings();
        ws.setJavaScriptEnabled(true);
        ws.setDomStorageEnabled(true);
        ws.setDatabaseEnabled(false);
        ws.setAllowFileAccess(false);
        ws.setAllowContentAccess(false);
        ws.setMixedContentMode(WebSettings.MIXED_CONTENT_NEVER_ALLOW);
        ws.setSupportMultipleWindows(false);
        ws.setJavaScriptCanOpenWindowsAutomatically(false);
        ws.setMediaPlaybackRequiresUserGesture(true);
        ws.setSafeBrowsingEnabled(true);
        ws.setUserAgentString(ws.getUserAgentString()
                + " PocketNT-Lab/0.3.1-alpha");
        CookieManager.getInstance().setAcceptCookie(true);
        CookieManager.getInstance().setAcceptThirdPartyCookies(webView, true);

        webView.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view,
                                                    WebResourceRequest request) {
                return handleNavigation(request == null ? null
                        : request.getUrl());
            }

            @Override
            public boolean shouldOverrideUrlLoading(WebView view, String url) {
                return handleNavigation(url == null ? null : Uri.parse(url));
            }

            @Override
            public void onPageStarted(WebView view, String url, Bitmap favicon) {
                if (url != null && !url.startsWith("about:")) {
                    urlBar.setText(url);
                    urlBar.setSelection(urlBar.getText().length());
                }
                callbacks.onBrowserLog("browser: page start url="
                        + safeLogUrl(url));
                updateNav();
            }

            @Override
            public void onPageFinished(WebView view, String url) {
                callbacks.onBrowserLog("browser: page finished url="
                        + safeLogUrl(url));
                updateNav();
            }

            @Override
            public void onReceivedError(WebView view,
                                        WebResourceRequest request,
                                        WebResourceError error) {
                if (request != null && request.isForMainFrame()) {
                    String desc = error == null ? "error"
                            : String.valueOf(error.getDescription());
                    callbacks.onBrowserLog("browser: load error="
                            + desc.replace('\n', ' '));
                }
            }

            @Override
            public void onReceivedSslError(WebView view,
                                           SslErrorHandler handler,
                                           SslError error) {
                handler.cancel();
                callbacks.onBrowserLog("browser: ssl error canceled");
            }
        });

        webView.setWebChromeClient(new WebChromeClient() {
            @Override
            public void onProgressChanged(WebView view, int newProgress) {
                if (newProgress == 100) {
                    callbacks.onBrowserLog("browser: progress=100");
                }
            }

            @Override
            public void onPermissionRequest(PermissionRequest request) {
                if (request != null) request.deny();
                callbacks.onBrowserLog("browser: permission request denied");
            }
        });

        webView.setDownloadListener(new DownloadListener() {
            @Override
            public void onDownloadStart(String url, String userAgent,
                                        String contentDisposition,
                                        String mimetype,
                                        long contentLength) {
                startDownload(url, userAgent, contentDisposition, mimetype,
                        contentLength);
            }
        });

        addView(webView, new LayoutParams(LayoutParams.MATCH_PARENT, 0, 1f));
        updateNav();
    }

    private int dp(float value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private TextView makeButton(Context context, String label,
                                String description) {
        TextView b = new TextView(context);
        b.setText(label);
        b.setContentDescription(description);
        b.setTextColor(C_TEXT);
        b.setTextSize(10.5f);
        b.setGravity(Gravity.CENTER);
        b.setPadding(dp(8f), dp(4f), dp(8f), dp(4f));
        b.setClickable(true);
        b.setFocusable(true);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(0xFF2A3350);
        bg.setCornerRadius(dp(5f));
        b.setBackground(bg);
        return b;
    }

    private LinearLayout.LayoutParams buttonParams(float marginEndDp) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT);
        lp.setMargins(0, 0, dp(marginEndDp), 0);
        return lp;
    }

    private static String safeLogUrl(String url) {
        if (url == null) return "";
        return url.replace('\n', ' ').replace('\r', ' ').trim();
    }

    private boolean handleNavigation(Uri uri) {
        if (uri == null) return true;
        String scheme = uri.getScheme();
        if (scheme == null) return true;
        scheme = scheme.toLowerCase(Locale.US);
        if ("http".equals(scheme) || "https".equals(scheme)
                || "about".equals(scheme)) {
            return false;
        }
        callbacks.onBrowserLog("browser: blocked external scheme=" + scheme);
        callbacks.onBrowserExternalIntentBlocked(scheme);
        return true;
    }

    private String normalizeUrl(String raw) {
        String s = raw == null ? "" : raw.trim();
        if (s.isEmpty()) return "";
        if (!s.contains("://")) s = "https://" + s;
        try {
            Uri uri = Uri.parse(s);
            String scheme = uri.getScheme();
            if (scheme == null) return "";
            scheme = scheme.toLowerCase(Locale.US);
            if (!"https".equals(scheme) && !"http".equals(scheme)) {
                callbacks.onBrowserLog("browser: blocked external scheme="
                        + scheme);
                callbacks.onBrowserExternalIntentBlocked(scheme);
                return "";
            }
            return s;
        } catch (Exception e) {
            return "";
        }
    }

    private void loadFromUrlBar() {
        String normalized = normalizeUrl(urlBar.getText() == null ? ""
                : urlBar.getText().toString());
        if (!normalized.isEmpty()) navigateTo(normalized);
    }

    private void navigateTo(String url) {
        String normalized = normalizeUrl(url);
        if (normalized.isEmpty()) return;
        urlBar.setText(normalized);
        urlBar.setSelection(urlBar.getText().length());
        callbacks.onBrowserLog("browser: load url=" + safeLogUrl(normalized));
        webView.loadUrl(normalized);
    }

    public void loadUrl(String url) {
        navigateTo(url);
    }

    public boolean canGoBack() {
        return webView.canGoBack();
    }

    public boolean goBack() {
        if (!webView.canGoBack()) return false;
        webView.goBack();
        callbacks.onBrowserLog("browser: back");
        return true;
    }

    private void updateNav() {
        backBtn.setAlpha(webView.canGoBack() ? 1f : 0.4f);
        forwardBtn.setAlpha(webView.canGoForward() ? 1f : 0.4f);
        reloadBtn.setAlpha(webView.getUrl() == null ? 0.4f : 1f);
    }

    private void startDownload(final String url, final String userAgent,
                               final String contentDisposition,
                               final String mimetype,
                               final long contentLength) {
        String scheme = "";
        try {
            scheme = Uri.parse(url == null ? "" : url).getScheme();
        } catch (Exception ignored) {
        }
        if (url == null || scheme == null
                || !("https".equalsIgnoreCase(scheme)
                || "http".equalsIgnoreCase(scheme))) {
            callbacks.onBrowserLog("browser: download blocked scheme="
                    + (scheme == null ? "none" : scheme));
            return;
        }
        if (downloader == null) downloader = new BrowserDownloader(getContext());
        downloader.cancel();
        final String initialName = BrowserDownloader.fileNameFrom(url,
                contentDisposition, mimetype);
        currentFileName = initialName;
        currentFilePath = "";
        lastLoggedPct = "";
        downloadState = 1;
        downloadStatus.setTextColor(C_TEXT);
        downloadStatus.setText("Downloading " + initialName + "… 0%");
        downloadAction.setText("Cancel");
        downloadBar.setVisibility(VISIBLE);
        callbacks.onBrowserLog("browser: download start name=" + initialName
                + " url=" + safeLogUrl(url));
        String cookie = "";
        try {
            cookie = CookieManager.getInstance().getCookie(url);
        } catch (Exception ignored) {
        }
        String referer = webView.getUrl();
        downloader.start(url, userAgent, contentDisposition, mimetype, referer,
                cookie, contentLength, new BrowserDownloader.Listener() {
                    @Override
                    public void onProgress(final String fileName,
                                           final long received,
                                           final long total, final int pct) {
                        post(new Runnable() {
                            @Override
                            public void run() {
                                if (downloadState != 1) return;
                                if (fileName != null && !fileName.isEmpty()) {
                                    currentFileName = fileName;
                                }
                                String pctText = pct >= 0 ? pct + "%" : "…";
                                String text = "Downloading " + currentFileName
                                        + " • " + pctText + " • "
                                        + ShellFiles.formatSize(received)
                                        + (total > 0 ? " / "
                                        + ShellFiles.formatSize(total) : "");
                                downloadStatus.setText(text);
                                String bucket = pct >= 0
                                        ? String.valueOf(pct / 25) : "";
                                if (!bucket.equals(lastLoggedPct)) {
                                    lastLoggedPct = bucket;
                                    callbacks.onBrowserLog(
                                            "browser: download progress name="
                                                    + currentFileName
                                                    + " pct=" + pct);
                                }
                            }
                        });
                    }

                    @Override
                    public void onDone(final boolean ok,
                                       final String message,
                                       final String path,
                                       final String fileName) {
                        post(new Runnable() {
                            @Override
                            public void run() {
                                if (downloadState != 1) return;
                                if (fileName != null && !fileName.isEmpty()) {
                                    currentFileName = fileName;
                                }
                                if (ok) {
                                    downloadState = 2;
                                    currentFilePath = path == null ? "" : path;
                                    File f = new File(currentFilePath);
                                    downloadStatus.setTextColor(C_TEXT);
                                    downloadStatus.setText("Downloaded "
                                            + currentFileName + " • "
                                            + ShellFiles.formatSize(
                                            f.length())
                                            + " • app-private downloads/");
                                    downloadAction.setText("Install / Launch");
                                    callbacks.onBrowserLog(
                                            "browser: download done name="
                                                    + currentFileName
                                                    + " path="
                                                    + currentFilePath);
                                } else if ("Cancelled".equals(message)) {
                                    downloadState = 0;
                                    downloadBar.setVisibility(GONE);
                                    callbacks.onBrowserLog(
                                            "browser: download cancelled name="
                                                    + currentFileName);
                                } else {
                                    downloadState = 3;
                                    currentFilePath = "";
                                    downloadStatus.setTextColor(C_RED);
                                    downloadStatus.setText("Download failed: "
                                            + (message == null ? "error"
                                            : message));
                                    downloadAction.setText("Dismiss");
                                    callbacks.onBrowserLog(
                                            "browser: download failed name="
                                                    + currentFileName
                                                    + " error=" + message);
                                }
                            }
                        });
                    }
                });
    }

    public void onWindowClosed() {
        if (downloader != null) downloader.cancel();
        if (downloadState == 1) {
            downloadState = 0;
            downloadBar.setVisibility(GONE);
            callbacks.onBrowserLog("browser: download cancelled name="
                    + currentFileName);
        }
        webView.stopLoading();
    }

    public void destroy() {
        if (downloader != null) downloader.cancel();
        try {
            webView.stopLoading();
            webView.setWebViewClient(null);
            webView.setWebChromeClient(null);
            webView.setDownloadListener(null);
            webView.removeAllViews();
            webView.destroy();
        } catch (Exception ignored) {
        }
    }
}
