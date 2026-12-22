package dev.beans745.meinjector;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ApplicationInfo;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputType;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.io.OutputStreamWriter;
import java.io.Writer;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * ME Universal Menu v5.0.0 - on-device root wrapper.
 *
 * The app itself is unprivileged. When START is pressed it asks the su
 * manager for root once, then a single root shell installs the bundled
 * arm64 payload into /data/local/tmp/me and runs me.sh on a pipe. The
 * interactive menu reads/writes over that pipe, so the user can press
 * actions, type a package name or pick a running game from the panel.
 *
 * Root managers that hide su from apps without a grant (for example the
 * ReBalance SU Hider module on some Quest setups) cannot show their
 * prompt until the app is granted manually. The Root help button opens
 * the installed root manager and the error text explains the fix.
 */
public class MainActivity extends Activity {

    private static final int COLOR_BG = 0xFF0B0F14;
    private static final int COLOR_PANEL = 0xFF121821;
    private static final int COLOR_PANEL_2 = 0xFF1A2432;
    private static final int COLOR_BORDER = 0xFF263447;
    private static final int COLOR_TERMINAL_BG = 0xFF05070A;
    private static final int COLOR_TERMINAL_FG = 0xFFC7F9D4;
    private static final int COLOR_TEXT = 0xFFE5EDF5;
    private static final int COLOR_MUTED = 0xFF93A4B8;
    private static final int COLOR_GREEN = 0xFF22C55E;
    private static final int COLOR_GREEN_PRESSED = 0xFF16A34A;
    private static final int COLOR_GREEN_TEXT = 0xFF052E16;
    private static final int COLOR_BLUE = 0xFF2563EB;
    private static final int COLOR_BLUE_PRESSED = 0xFF1D4ED8;
    private static final int COLOR_RED_BG = 0xFF3B1D24;
    private static final int COLOR_RED_PRESSED = 0xFF55262F;
    private static final int COLOR_RED_TEXT = 0xFFFCA5A5;
    private static final int COLOR_DISABLED_BG = 0xFF161D27;
    private static final int COLOR_DISABLED_TEXT = 0xFF5B6675;

    private static final String PREFS_NAME = "me_injector_prefs";
    private static final String PREF_HANDHELD = "handheld_menu";

    private static final String DEFAULT_HINT =
            "Type a menu number (e.g. 6), package name, or response, then press Send";
    private static final String PACKAGE_HINT = "Enter package name (e.g. com.AnotherAxiom.GorillaTag), then press Send";
    private static final String NUMBER_HINT = "Enter the number from the list above, then press Send";

    private static final String[] SU_CANDIDATES = new String[]{
            "su", "/system/bin/su", "/system/xbin/su", "/sbin/su",
            "/debug_ramdisk/su", "/data/adb/ksu/bin/su", "/data/adb/magisk/su"
    };

    private static final String[] ROOT_MANAGER_PACKAGES = new String[]{
            "com.sukisu.nova", "me.weishu.kernelsu", "com.rifsxd.ksunext",
            "com.topjohnwu.magisk", "io.github.vvb2060.magisk"
    };

    private enum UiState {
        NOT_STARTED,
        WAITING_ROOT,
        MENU,
        WORKING,
        AWAIT_PACKAGE,
        AWAIT_NUMBER,
        ENDED
    }

    private final Handler main = new Handler(Looper.getMainLooper());
    private final Object writeLock = new Object();
    private final List<Button> commandButtons = new ArrayList<>();

    private TextView terminalView;
    private TextView statusView;
    private ScrollView terminalScroll;
    private EditText input;
    private Button sendButton;
    private Button startButton;
    private Button handheldButton;

    private boolean handheldMenuOn = true;

    private Process rootProc;
    private Writer rootWriter;
    private volatile boolean rootReady = false;
    private volatile boolean destroyed = false;
    private volatile boolean rootPrepRunning = false;
    private volatile String payloadPrepError = "";

    private static final String[] BUNDLED_PAYLOAD_FILES = new String[]{
            "me.sh", "frida-inject", "libIIUniversalMenu.so",
            "me_dlopen.js.in", "me_onload.js.in", "README.txt"
    };
    private static final long MAX_PAYLOAD_ENTRY_BYTES = 128L * 1024L * 1024L;
    private UiState uiState = UiState.NOT_STARTED;

    // Last characters of output, used to detect prompts split across reads.
    private String outputTail = "";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().setStatusBarColor(COLOR_BG);
        getWindow().setNavigationBarColor(COLOR_BG);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        SharedPreferences prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE);
        handheldMenuOn = prefs.getBoolean(PREF_HANDHELD, true);
        setContentView(buildUi());
        showIntro();
        setUiState(UiState.NOT_STARTED);
    }

    @Override
    protected void onDestroy() {
        destroyed = true;
        main.removeCallbacksAndMessages(null);
        Process p = rootProc;
        Writer w = rootWriter;
        boolean wasRunningRoot = rootReady;
        rootReady = false;
        if (w != null) {
            try {
                w.close();
            } catch (IOException ignored) {
            }
        }
        if (p != null && !wasRunningRoot) {
            // Still waiting on the su prompt: tear the pending request down.
            try {
                p.destroy();
            } catch (Exception ignored) {
            }
        }
        super.onDestroy();
    }

    // ------------------------------------------------------------------
    // UI construction
    // ------------------------------------------------------------------

    private int dp(float value) {
        return (int) TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, value, getResources().getDisplayMetrics());
    }

    private View buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(COLOR_BG);
        root.setPadding(dp(18), dp(14), dp(18), dp(14));

        // Header ---------------------------------------------------------
        LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);

        ImageView logo = new ImageView(this);
        logo.setImageResource(R.mipmap.ic_launcher);
        logo.setScaleType(ImageView.ScaleType.FIT_CENTER);
        LinearLayout.LayoutParams logoLp = new LinearLayout.LayoutParams(dp(48), dp(48));
        logoLp.setMargins(0, 0, dp(12), 0);
        logo.setLayoutParams(logoLp);
        header.addView(logo);

        LinearLayout titleBox = new LinearLayout(this);
        titleBox.setOrientation(LinearLayout.VERTICAL);
        titleBox.setLayoutParams(new LinearLayout.LayoutParams(
                0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        TextView title = new TextView(this);
        title.setText("ME Universal Injector");
        title.setTextColor(COLOR_TEXT);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 24);
        title.setTypeface(Typeface.create("sans-serif", Typeface.BOLD));
        titleBox.addView(title);

        TextView subtitle = new TextView(this);
        subtitle.setText("ME Menu v" + BuildConfig.MENU_VERSION
                + "  •  Injector v" + BuildConfig.APP_VERSION
                + "  •  arm64 Unity IL2CPP  •  root (su)");
        subtitle.setTextColor(COLOR_MUTED);
        subtitle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        subtitle.setPadding(0, dp(2), 0, 0);
        titleBox.addView(subtitle);
        header.addView(titleBox);

        statusView = new TextView(this);
        statusView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        statusView.setTypeface(Typeface.create("sans-serif", Typeface.BOLD));
        statusView.setPadding(dp(12), dp(8), dp(12), dp(8));
        statusView.setBackground(roundRect(COLOR_PANEL_2, COLOR_BORDER, 20, 1));
        header.addView(statusView);
        root.addView(header);

        TextView info = new TextView(this);
        info.setText("Press START and approve the superuser prompt on your headset. "
                + "Handheld menu is ON by default (left-hand touch panel); tap the toggle below to start world-locked instead. "
                + "Then open / launch your Unity IL2CPP game and inject. "
                + "OFFLINE / PRIVATE LOBBIES ONLY — TDiB is blocked; Pavlov/UE is not supported.");
        info.setTextColor(COLOR_MUTED);
        info.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        info.setPadding(0, dp(8), 0, dp(10));
        root.addView(info);

        // Terminal -------------------------------------------------------
        terminalScroll = new ScrollView(this);
        terminalScroll.setBackground(roundRect(COLOR_TERMINAL_BG, COLOR_BORDER, 12, 1));
        terminalScroll.setFillViewport(true);
        LinearLayout.LayoutParams termLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f);
        termLp.bottomMargin = dp(12);
        terminalScroll.setLayoutParams(termLp);

        terminalView = new TextView(this);
        terminalView.setTypeface(Typeface.MONOSPACE);
        terminalView.setTextColor(COLOR_TERMINAL_FG);
        terminalView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        terminalView.setLineSpacing(0, 1.05f);
        terminalView.setPadding(dp(14), dp(12), dp(14), dp(12));
        terminalScroll.addView(terminalView, new ScrollView.LayoutParams(
                ScrollView.LayoutParams.MATCH_PARENT, ScrollView.LayoutParams.WRAP_CONTENT));
        root.addView(terminalScroll);

        // START row ------------------------------------------------------
        LinearLayout startRow = new LinearLayout(this);
        startRow.setOrientation(LinearLayout.HORIZONTAL);
        startRow.setLayoutParams(new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        startButton = makeButton("START  —  grant root (su)", COLOR_GREEN,
                COLOR_GREEN_PRESSED, COLOR_GREEN_TEXT, 16);
        LinearLayout.LayoutParams startLp = new LinearLayout.LayoutParams(
                0, dp(58), 1f);
        startLp.rightMargin = dp(6);
        startButton.setLayoutParams(startLp);
        startButton.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                startRootSession();
            }
        });
        startRow.addView(startButton);

        Button rootHelpButton = makeButton("Root help", COLOR_PANEL_2,
                COLOR_BORDER, COLOR_TEXT, 13);
        LinearLayout.LayoutParams helpLp = new LinearLayout.LayoutParams(
                dp(145), dp(58));
        helpLp.leftMargin = dp(6);
        rootHelpButton.setLayoutParams(helpLp);
        rootHelpButton.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                openRootManager();
            }
        });
        startRow.addView(rootHelpButton);

        Button clearButton = makeButton("Clear output", COLOR_PANEL_2,
                COLOR_BORDER, COLOR_TEXT, 13);
        LinearLayout.LayoutParams clearLp = new LinearLayout.LayoutParams(
                dp(150), dp(58));
        clearLp.leftMargin = dp(6);
        clearButton.setLayoutParams(clearLp);
        clearButton.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                terminalView.setText("");
            }
        });
        startRow.addView(clearButton);
        root.addView(startRow);
        addSpacer(root, 8);

        // Handheld menu toggle (applies to the next START) ----------------
        handheldButton = makeButton("", COLOR_PANEL_2, COLOR_BORDER, COLOR_TEXT, 14);
        LinearLayout.LayoutParams handheldLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(50));
        handheldLp.bottomMargin = dp(6);
        handheldButton.setLayoutParams(handheldLp);
        handheldButton.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                handheldMenuOn = !handheldMenuOn;
                getSharedPreferences(PREFS_NAME, MODE_PRIVATE).edit()
                        .putBoolean(PREF_HANDHELD, handheldMenuOn).apply();
                refreshHandheldButton();
            }
        });
        root.addView(handheldButton);
        refreshHandheldButton();

        // Actions rows ---------------------------------------------------
        LinearLayout actions1 = new LinearLayout(this);
        actions1.setOrientation(LinearLayout.HORIZONTAL);
        actions1.setLayoutParams(new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        addCommandButton(actions1, "a  Auto-inject", "a", 1.65f, COLOR_GREEN,
                COLOR_GREEN_PRESSED, COLOR_GREEN_TEXT, 15);
        addCommandButton(actions1, "p  Package", "p", 1.15f, COLOR_PANEL_2,
                COLOR_BORDER, COLOR_TEXT, 14);
        addCommandButton(actions1, "s  Status", "s", 1.05f, COLOR_PANEL_2,
                COLOR_BORDER, COLOR_TEXT, 14);
        addCommandButton(actions1, "l  Logs", "l", 0.9f, COLOR_PANEL_2,
                COLOR_BORDER, COLOR_TEXT, 14);
        root.addView(actions1);
        addSpacer(root, 6);

        LinearLayout actions2 = new LinearLayout(this);
        actions2.setOrientation(LinearLayout.HORIZONTAL);
        actions2.setLayoutParams(new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        addCommandButton(actions2, "u  Update payload", "u", 1.35f, COLOR_BLUE,
                COLOR_BLUE_PRESSED, COLOR_TEXT, 14);
        addCommandButton(actions2, "r  Reload menu", "r", 1.25f, COLOR_PANEL_2,
                COLOR_BORDER, COLOR_TEXT, 14);
        addCommandButton(actions2, "0  Exit", "0", 0.9f, COLOR_RED_BG,
                COLOR_RED_PRESSED, COLOR_RED_TEXT, 14);
        root.addView(actions2);
        addSpacer(root, 6);

        // Known games row ------------------------------------------------
        LinearLayout games = new LinearLayout(this);
        games.setOrientation(LinearLayout.HORIZONTAL);
        games.setGravity(Gravity.CENTER_VERTICAL);
        games.setLayoutParams(new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        TextView gamesLabel = new TextView(this);
        gamesLabel.setText("Known games:");
        gamesLabel.setTextColor(COLOR_MUTED);
        gamesLabel.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        gamesLabel.setPadding(0, 0, dp(4), 0);
        games.addView(gamesLabel);

        addGameButton(games, "1  Fearing", "1");
        addGameButton(games, "2  Gorilla Tag", "2");
        addGameButton(games, "3  Animal Co.", "3");
        addGameButton(games, "4  Dumb Fun", "4");
        addGameButton(games, "5  Kord", "5");
        addGameButton(games, "6  Lethal Ape", "6");
        root.addView(games);
        addSpacer(root, 8);

        // Input row ------------------------------------------------------
        LinearLayout inputRow = new LinearLayout(this);
        inputRow.setOrientation(LinearLayout.HORIZONTAL);
        inputRow.setGravity(Gravity.CENTER_VERTICAL);
        inputRow.setLayoutParams(new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));

        input = new EditText(this);
        input.setHint(DEFAULT_HINT);
        input.setHintTextColor(0xFF6B7A8F);
        input.setTextColor(0xFFF1F5F9);
        input.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        input.setTypeface(Typeface.create("sans-serif", Typeface.NORMAL));
        input.setSingleLine(true);
        input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        input.setImeOptions(EditorInfo.IME_ACTION_SEND);
        input.setBackground(roundRect(0xFF111A24, 0xFF3B82F6, 10, 1));
        input.setPadding(dp(14), 0, dp(14), 0);
        LinearLayout.LayoutParams inputLp = new LinearLayout.LayoutParams(
                0, dp(56), 1f);
        inputLp.rightMargin = dp(6);
        input.setLayoutParams(inputLp);
        input.setOnEditorActionListener(new TextView.OnEditorActionListener() {
            @Override
            public boolean onEditorAction(TextView v, int actionId, KeyEvent event) {
                if (actionId == EditorInfo.IME_ACTION_SEND
                        || actionId == EditorInfo.IME_ACTION_DONE
                        || (event != null && event.getKeyCode() == KeyEvent.KEYCODE_ENTER
                        && event.getAction() == KeyEvent.ACTION_DOWN)) {
                    sendFromInput();
                    return true;
                }
                return false;
            }
        });
        inputRow.addView(input);

        sendButton = makeButton("Send", COLOR_BLUE, COLOR_BLUE_PRESSED,
                0xFFFFFFFF, 15);
        LinearLayout.LayoutParams sendLp = new LinearLayout.LayoutParams(
                dp(130), dp(56));
        sendLp.leftMargin = dp(6);
        sendButton.setLayoutParams(sendLp);
        sendButton.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                sendFromInput();
            }
        });
        inputRow.addView(sendButton);
        root.addView(inputRow);

        return root;
    }

    private void refreshHandheldButton() {
        if (handheldButton == null) {
            return;
        }
        handheldButton.setText(handheldMenuOn
                ? "Handheld menu: ON  (left hand touch — tap to turn OFF)"
                : "Handheld menu: OFF  (tap to turn ON — left hand touch)");
        handheldButton.setTextColor(textStateList(handheldMenuOn ? COLOR_GREEN_TEXT : COLOR_TEXT));
        handheldButton.setBackground(buttonBackground(
                handheldMenuOn ? COLOR_GREEN : COLOR_PANEL_2,
                handheldMenuOn ? COLOR_GREEN_PRESSED : COLOR_BORDER));
    }

    private void addSpacer(LinearLayout parent, int heightDp) {
        View spacer = new View(this);
        spacer.setLayoutParams(new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(heightDp)));
        parent.addView(spacer);
    }

    private void addCommandButton(LinearLayout row, String label, final String command,
                                  float weight, int bg, int bgPressed, int fg, float textSp) {
        Button b = makeButton(label, bg, bgPressed, fg, textSp);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dp(60), weight);
        lp.setMargins(dp(3), 0, dp(3), 0);
        b.setLayoutParams(lp);
        b.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                sendUserCommand(command);
            }
        });
        row.addView(b);
        commandButtons.add(b);
    }

    private void addGameButton(LinearLayout row, String label, final String command) {
        Button b = makeButton(label, COLOR_PANEL_2, COLOR_BORDER, COLOR_TEXT, 13);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dp(50), 1f);
        lp.setMargins(dp(3), 0, dp(3), 0);
        b.setLayoutParams(lp);
        b.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                sendUserCommand(command);
            }
        });
        row.addView(b);
        commandButtons.add(b);
    }

    private Button makeButton(String text, int bg, int bgPressed, int fg, float textSp) {
        Button b = new Button(this);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, textSp);
        b.setTextColor(textStateList(fg));
        b.setTypeface(Typeface.create("sans-serif", Typeface.NORMAL));
        b.setMinHeight(0);
        b.setMinimumHeight(0);
        b.setMinWidth(0);
        b.setMinimumWidth(0);
        b.setPadding(dp(10), dp(6), dp(10), dp(6));
        b.setBackground(buttonBackground(bg, bgPressed));
        b.setStateListAnimator(null);
        return b;
    }

    private GradientDrawable roundRect(int fill, int stroke, int radiusDp, int strokeDp) {
        GradientDrawable gd = new GradientDrawable();
        gd.setColor(fill);
        gd.setCornerRadius(dp(radiusDp));
        if (strokeDp > 0) {
            gd.setStroke(dp(strokeDp), stroke);
        }
        return gd;
    }

    private StateListDrawable buttonBackground(int normal, int pressed) {
        StateListDrawable states = new StateListDrawable();
        states.addState(new int[]{android.R.attr.state_pressed, android.R.attr.state_enabled},
                roundRect(pressed, 0, 10, 0));
        states.addState(new int[]{android.R.attr.state_enabled},
                roundRect(normal, 0, 10, 0));
        states.addState(new int[]{},
                roundRect(COLOR_DISABLED_BG, 0, 10, 0));
        return states;
    }

    private ColorStateList textStateList(int enabled) {
        return new ColorStateList(
                new int[][]{new int[]{android.R.attr.state_enabled}, new int[]{}},
                new int[]{enabled, COLOR_DISABLED_TEXT});
    }

    private void showIntro() {
        terminalView.setText(
                "ME Universal Injector (root wrapper for ME Universal Menu v" + BuildConfig.MENU_VERSION + ")\n"
                        + "Payload bundle: " + BuildConfig.BUNDLE_MD5 + "\n"
                        + "----------------------------------------------------------------------\n"
                        + "1. Press START. Approve the superuser (su) prompt on your headset.\n"
                        + "   If no prompt appears or su is not found: press Root help and\n"
                        + "   grant ME Injector in SukiSU / KernelSU / Magisk. If the app is\n"
                        + "   not listed, a su-hiding module (e.g. ReBalance SU Hider) is\n"
                        + "   blocking the request - disable it temporarily, grant the app,\n"
                        + "   then press START again.\n"
                        + "2. The bundled arm64 stealth payload is installed to /data/local/tmp/me\n"
                        + "   (root-only) and the interactive injector menu opens here.\n"
                        + "3. Open your Unity IL2CPP game first, then press 'a' (or its number).\n"
                        + "4. In the game, press Y on the left controller to open the ME menu.\n\n"
                        + "Works only on rooted arm64 Quest/Android with a 64-bit Unity IL2CPP\n"
                        + "game. No PC, Frida server, listening port or ADB forward is used.\n"
                        + "WARNING: private/offline lobbies only. Modding online games can get\n"
                        + "your account banned. TDiB is blocked. Pavlov / standalone UE is not\n"
                        + "supported.\n"
                        + "----------------------------------------------------------------------\n");
    }

    // ------------------------------------------------------------------
    // Root session
    // ------------------------------------------------------------------

    private static String shellSingleQuote(String s) {
        return "'" + s.replace("'", "'\\''") + "'";
    }

    private static void deleteRecursively(File f) {
        if (f == null || !f.exists()) {
            return;
        }
        if (f.isDirectory()) {
            File[] kids = f.listFiles();
            if (kids != null) {
                for (File k : kids) {
                    deleteRecursively(k);
                }
            }
        }
        f.delete();
    }

    private static String hex(byte[] data) {
        StringBuilder sb = new StringBuilder(data.length * 2);
        for (byte b : data) {
            sb.append(String.format("%02x", b & 0xff));
        }
        return sb.toString();
    }

    private static String md5Hex(File file) throws IOException {
        MessageDigest md;
        try {
            md = MessageDigest.getInstance("MD5");
        } catch (Exception e) {
            throw new IOException("MD5 unavailable");
        }
        try (InputStream in = new FileInputStream(file)) {
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) != -1) {
                md.update(buf, 0, n);
            }
        }
        return hex(md.digest());
    }

    private static String readSmallText(File file, int maxBytes) throws IOException {
        if (!file.isFile() || file.length() > maxBytes) {
            return null;
        }
        byte[] data = new byte[(int) file.length()];
        try (InputStream in = new FileInputStream(file)) {
            int off = 0;
            while (off < data.length) {
                int n = in.read(data, off, data.length - off);
                if (n < 0) {
                    break;
                }
                off += n;
            }
            if (off != data.length) {
                return null;
            }
        }
        return new String(data, StandardCharsets.UTF_8);
    }

    private static boolean meShHasAssignment(String script, String key, String expected) {
        if (script == null || expected == null || expected.isEmpty()) {
            return false;
        }
        String wanted = key + "=\"" + expected + "\"";
        for (String raw : script.split("\n", -1)) {
            if (raw.trim().equals(wanted)) {
                return true;
            }
        }
        return false;
    }

    private static String payloadVerifiedMarker() {
        return BuildConfig.BUNDLE_MD5 + ":" + BuildConfig.LIB_SIZE + ":" + BuildConfig.FRIDA_SIZE
                + ":" + BuildConfig.LIB_MD5 + ":" + BuildConfig.FRIDA_MD5;
    }

    private boolean verifyPreparedDir(File dir) {
        if (dir == null || !dir.isDirectory()) {
            return false;
        }
        try {
            String script = readSmallText(new File(dir, "me.sh"), 512 * 1024);
            if (script == null
                    || !meShHasAssignment(script, "VERSION", BuildConfig.MENU_VERSION)
                    || !meShHasAssignment(script, "LIB_MD5", BuildConfig.LIB_MD5)
                    || !meShHasAssignment(script, "FRIDA_MD5", BuildConfig.FRIDA_MD5)) {
                return false;
            }
            File lib = new File(dir, "libIIUniversalMenu.so");
            File frida = new File(dir, "frida-inject");
            if (!lib.isFile() || !frida.isFile()) {
                return false;
            }
            if (lib.length() != BuildConfig.LIB_SIZE || frida.length() != BuildConfig.FRIDA_SIZE) {
                return false;
            }
            boolean fastVerified = false;
            File vmark = new File(dir, ".verified");
            if (vmark.isFile() && vmark.length() <= 512) {
                String vm = readSmallText(vmark, 512);
                if (vm != null && vm.trim().equals(payloadVerifiedMarker())) {
                    fastVerified = true;
                }
            }
            if (!fastVerified) {
                if (!BuildConfig.LIB_MD5.equalsIgnoreCase(md5Hex(lib))) {
                    return false;
                }
                if (!BuildConfig.FRIDA_MD5.equalsIgnoreCase(md5Hex(frida))) {
                    return false;
                }
            }
            for (String name : new String[]{"me_dlopen.js.in", "me_onload.js.in"}) {
                File f = new File(dir, name);
                if (!f.isFile() || f.length() <= 0) {
                    return false;
                }
            }
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    private static void extractBundleZip(File zipFile, File outDir) throws IOException {
        int count = 0;
        try (ZipInputStream zin = new ZipInputStream(
                new BufferedInputStream(new FileInputStream(zipFile)))) {
            ZipEntry entry;
            while ((entry = zin.getNextEntry()) != null) {
                String name = entry.getName();
                if (entry.isDirectory()) {
                    zin.closeEntry();
                    continue;
                }
                boolean allowed = false;
                for (String want : BUNDLED_PAYLOAD_FILES) {
                    if (want.equals(name)) {
                        allowed = true;
                        break;
                    }
                }
                if (!allowed) {
                    zin.closeEntry();
                    continue;
                }
                File out = new File(outDir, name);
                long total = 0;
                try (OutputStream os = new FileOutputStream(out)) {
                    byte[] buf = new byte[65536];
                    int n;
                    while ((n = zin.read(buf)) != -1) {
                        total += n;
                        if (total > MAX_PAYLOAD_ENTRY_BYTES) {
                            throw new IOException("payload entry too large: " + name);
                        }
                        os.write(buf, 0, n);
                    }
                }
                zin.closeEntry();
                count++;
            }
        }
        if (count < 5) {
            throw new IOException("payload archive is incomplete");
        }
    }

    private File prepareBundledPayload() {
        File cacheBase = new File(getCacheDir(), "bundled-payload");
        File target = new File(cacheBase, BuildConfig.BUNDLE_MD5);
        if (verifyPreparedDir(target)) {
            payloadPrepError = "";
            return target;
        }
        if (!cacheBase.isDirectory() && !cacheBase.mkdirs()) {
            payloadPrepError = "cannot create app cache directory";
            return null;
        }
        File[] old = cacheBase.listFiles();
        if (old != null) {
            for (File f : old) {
                deleteRecursively(f);
            }
        }
        File tmp = new File(cacheBase, "tmp-" + System.nanoTime());
        if (!tmp.mkdirs()) {
            payloadPrepError = "cannot create payload staging directory";
            return null;
        }
        File zipFile = new File(tmp, "me-device.zip");
        try {
            MessageDigest md;
            try {
                md = MessageDigest.getInstance("MD5");
            } catch (Exception e) {
                throw new IOException("MD5 unavailable");
            }
            try (InputStream in = new BufferedInputStream(getAssets().open("me-device.zip"));
                 OutputStream out = new FileOutputStream(zipFile)) {
                byte[] buf = new byte[65536];
                int n;
                while ((n = in.read(buf)) != -1) {
                    md.update(buf, 0, n);
                    out.write(buf, 0, n);
                }
            }
            String gotBundle = hex(md.digest());
            if (!BuildConfig.BUNDLE_MD5.equalsIgnoreCase(gotBundle)) {
                payloadPrepError = "bundled asset checksum mismatch";
                deleteRecursively(tmp);
                return null;
            }
            extractBundleZip(zipFile, tmp);
            zipFile.delete();
            if (!verifyPreparedDir(tmp)) {
                payloadPrepError = "extracted payload failed verification";
                deleteRecursively(tmp);
                return null;
            }
            try (OutputStream vm = new FileOutputStream(new File(tmp, ".verified"))) {
                vm.write(payloadVerifiedMarker().getBytes(StandardCharsets.UTF_8));
            }
            deleteRecursively(target);
            if (!tmp.renameTo(target)) {
                payloadPrepError = "could not finalize extracted payload";
                deleteRecursively(tmp);
                return null;
            }
            payloadPrepError = "";
            return target;
        } catch (Exception e) {
            payloadPrepError = e.getMessage() == null ? e.toString() : e.getMessage();
            deleteRecursively(tmp);
            return null;
        }
    }

    private String buildBootstrapCommand(File payloadDir) {
        String apkPath = "";
        ApplicationInfo ai = getApplicationInfo();
        if (ai != null && ai.sourceDir != null) {
            apkPath = ai.sourceDir;
        }
        String apk = shellSingleQuote(apkPath);
        String stage = shellSingleQuote(payloadDir == null ? "" : payloadDir.getAbsolutePath());
        String md5 = BuildConfig.BUNDLE_MD5;
        String libMd5 = BuildConfig.LIB_MD5;
        String fridaMd5 = BuildConfig.FRIDA_MD5;
        String menuVersion = BuildConfig.MENU_VERSION;
        long libSize = BuildConfig.LIB_SIZE;
        long fridaSize = BuildConfig.FRIDA_SIZE;
        String anchorMode = handheldMenuOn ? "3" : "0";
        String url = shellSingleQuote(BuildConfig.BUNDLE_URL);

        return ""
                + "APK=" + apk + "; "
                + "D=/data/local/tmp/me; "
                + "S=" + stage + "; "
                + "M=" + md5 + "; "
                + "L=" + libMd5 + "; "
                + "F=" + fridaMd5 + "; "
                + "V=" + menuVersion + "; "
                + "LS=" + libSize + "; "
                + "FS=" + fridaSize + "; "
                + "A=" + anchorMode + "; "
                + "U=" + url + "; "
                + "BB=$(command -v busybox 2>/dev/null); "
                + "for X in /data/adb/ksu/bin/busybox /data/adb/magisk/busybox /system/bin/busybox /system/xbin/busybox; do "
                +   "[ -n \"$BB\" ] && break; "
                +   "[ -x \"$X\" ] && BB=\"$X\"; "
                + "done; "
                + "md5of() { if command -v md5sum >/dev/null 2>&1; then md5sum \"$1\" 2>/dev/null | cut -d' ' -f1; "
                +   "elif [ -n \"$BB\" ] && [ -x \"$BB\" ]; then \"$BB\" md5sum \"$1\" 2>/dev/null | cut -d' ' -f1; fi; }; "
                + "kill_stale_sessions() { "
                +   "for Q in $(ps -A -o PID,ARGS 2>/dev/null | awk -v self=\"$$\" -v a=\"$D/me.sh\" -v b=\"/data/local/tmp/me/me.sh\" '"
                +     "$1 ~ /^[0-9]+$/ && $1 != self { "
                +       "base=$2; sub(/^.*\\//, \"\", base); "
                +       "if ((base==\"sh\" || base==\"dash\" || base==\"bash\") && ($3==a || $3==b)) print $1; "
                +       "else if ((base==\"sh\" || base==\"dash\" || base==\"bash\") && $3==\"-c\" && index($0, \"D=/data/local/tmp/me; S=\") > 0) print $1; "
                +     "}'); do "
                +     "if kill -9 \"$Q\" 2>/dev/null; then echo \"[app] Stopped stale injector session (pid $Q).\"; fi; "
                +   "done; "
                +   "return 0; }; "
                + "installed_ok() { "
                +   "[ -f \"$D/me.sh\" ] && [ -f \"$D/frida-inject\" ] && [ -f \"$D/libIIUniversalMenu.so\" ] && "
                +   "[ -s \"$D/me_dlopen.js.in\" ] && [ -s \"$D/me_onload.js.in\" ] && "
                +   "grep -q \"^VERSION=\\\"$V\\\"\" \"$D/me.sh\" 2>/dev/null && "
                +   "grep -q \"^LIB_MD5=\\\"$L\\\"\" \"$D/me.sh\" 2>/dev/null && "
                +   "grep -q \"^FRIDA_MD5=\\\"$F\\\"\" \"$D/me.sh\" 2>/dev/null && "
                +   "[ \"$(stat -c %s \"$D/libIIUniversalMenu.so\" 2>/dev/null)\" = \"$LS\" ] && "
                +   "[ \"$(stat -c %s \"$D/frida-inject\" 2>/dev/null)\" = \"$FS\" ]; }; "
                + "write_markers() { "
                +   "printf '%s\\n' \"$M\" > \"$D/.bundle.md5\" && "
                +   "printf '%s\\n' \"$V\" > \"$D/.menu.version\" && "
                +   "printf '%s' \"$V:$L:$F\" > \"$D/.payload.ok\" && "
                +   "chmod 600 \"$D/.bundle.md5\" \"$D/.menu.version\" \"$D/.payload.ok\" 2>/dev/null; }; "
                + "install_from_dir() { "
                +   "SRC=\"$1\"; [ -n \"$SRC\" ] && [ -d \"$SRC\" ] || return 1; "
                +   "for f in me.sh frida-inject libIIUniversalMenu.so me_dlopen.js.in me_onload.js.in; do [ -s \"$SRC/$f\" ] || return 1; done; "
                +   "grep -q \"^VERSION=\\\"$V\\\"\" \"$SRC/me.sh\" 2>/dev/null || return 1; "
                +   "grep -q \"^LIB_MD5=\\\"$L\\\"\" \"$SRC/me.sh\" 2>/dev/null || return 1; "
                +   "grep -q \"^FRIDA_MD5=\\\"$F\\\"\" \"$SRC/me.sh\" 2>/dev/null || return 1; "
                +   "[ \"$(md5of \"$SRC/libIIUniversalMenu.so\")\" = \"$L\" ] || return 1; "
                +   "[ \"$(md5of \"$SRC/frida-inject\")\" = \"$F\" ] || return 1; "
                +   "ST=\"$D/.stage.$$\"; rm -rf \"$ST\" 2>/dev/null; mkdir -p \"$ST\" 2>/dev/null || return 1; "
                +   "for f in me.sh frida-inject libIIUniversalMenu.so me_dlopen.js.in me_onload.js.in README.txt; do "
                +     "if [ -f \"$SRC/$f\" ]; then "
                +       "cp -f \"$SRC/$f\" \"$ST/$f\" 2>/dev/null || cat \"$SRC/$f\" > \"$ST/$f\" 2>/dev/null || { rm -rf \"$ST\"; return 1; }; "
                +     "fi; "
                +   "done; "
                +   "grep -q \"^VERSION=\\\"$V\\\"\" \"$ST/me.sh\" 2>/dev/null || { rm -rf \"$ST\"; return 1; }; "
                +   "grep -q \"^LIB_MD5=\\\"$L\\\"\" \"$ST/me.sh\" 2>/dev/null || { rm -rf \"$ST\"; return 1; }; "
                +   "grep -q \"^FRIDA_MD5=\\\"$F\\\"\" \"$ST/me.sh\" 2>/dev/null || { rm -rf \"$ST\"; return 1; }; "
                +   "[ \"$(md5of \"$ST/libIIUniversalMenu.so\")\" = \"$L\" ] || { rm -rf \"$ST\"; return 1; }; "
                +   "[ \"$(md5of \"$ST/frida-inject\")\" = \"$F\" ] || { rm -rf \"$ST\"; return 1; }; "
                +   "rm -f \"$D/.payload.ok\" \"$D/.menu.version\" \"$D/.bundle.md5\" 2>/dev/null; "
                +   "for f in me.sh frida-inject libIIUniversalMenu.so me_dlopen.js.in me_onload.js.in README.txt; do "
                +     "if [ -f \"$ST/$f\" ]; then mv -f \"$ST/$f\" \"$D/$f\" 2>/dev/null || { rm -rf \"$ST\"; rm -f \"$D/.payload.ok\" \"$D/.menu.version\" \"$D/.bundle.md5\" 2>/dev/null; return 1; }; fi; "
                +   "done; "
                +   "rm -rf \"$ST\" 2>/dev/null; "
                +   "chmod 700 \"$D/me.sh\" \"$D/frida-inject\" 2>/dev/null; "
                +   "chmod 600 \"$D/libIIUniversalMenu.so\" \"$D/me_dlopen.js.in\" \"$D/me_onload.js.in\" \"$D/README.txt\" 2>/dev/null; "
                +   "installed_ok || { rm -f \"$D/.payload.ok\" \"$D/.menu.version\" \"$D/.bundle.md5\" 2>/dev/null; return 1; }; "
                +   "if [ -f \"$D/me-device.zip\" ] && [ \"$(md5of \"$D/me-device.zip\")\" != \"$M\" ]; then rm -f \"$D/me-device.zip\" 2>/dev/null; fi; "
                +   "write_markers || return 1; "
                +   "chmod 700 \"$D\" 2>/dev/null; chown 0:0 \"$D\" 2>/dev/null; "
                +   "return 0; }; "
                + "unpack_zip() { "
                +   "Z=\"$1\"; O=\"$2\"; rm -rf \"$O\" 2>/dev/null; mkdir -p \"$O\" 2>/dev/null || return 1; "
                +   "if command -v unzip >/dev/null 2>&1; then unzip -oq \"$Z\" -d \"$O\" >/dev/null 2>&1 && return 0; fi; "
                +   "if [ -n \"$BB\" ] && [ -x \"$BB\" ]; then \"$BB\" unzip -oq \"$Z\" -d \"$O\" >/dev/null 2>&1 && return 0; fi; "
                +   "return 1; }; "
                + "echo \"[app] Root granted (uid $(id -u)).\"; "
                + "kill_stale_sessions; "
                + "NEED=0; "
                + "[ \"$(cat \"$D/.bundle.md5\" 2>/dev/null)\" = \"$M\" ] || NEED=1; "
                + "[ \"$(cat \"$D/.menu.version\" 2>/dev/null)\" = \"$V\" ] || NEED=1; "
                + "[ \"$(cat \"$D/.payload.ok\" 2>/dev/null)\" = \"$V:$L:$F\" ] || NEED=1; "
                + "installed_ok || NEED=1; "
                + "if [ \"$NEED\" = 0 ]; then "
                +   "echo \"[app] Payload v$V already installed and verified.\"; "
                + "else "
                +   "mkdir -p \"$D\" || { echo \"[app] ERROR: cannot create $D\"; exit 1; }; "
                +   "echo \"[app] Installing bundled ME Universal payload v$V (~40 MB)...\"; "
                +   "if install_from_dir \"$S\"; then "
                +     "echo \"[app] Payload v$V installed from bundled APK assets.\"; "
                +   "else "
                +     "echo \"[app] App-extracted payload unavailable; trying APK asset read...\"; "
                +     "FB=\"$D/.fallback.$$\"; rm -rf \"$FB\" 2>/dev/null; mkdir -p \"$FB\" 2>/dev/null; "
                +     "TZ=\"$FB/me-device.zip\"; got=0; "
                +     "if command -v unzip >/dev/null 2>&1; then unzip -p \"$APK\" assets/me-device.zip > \"$TZ\" 2>/dev/null && got=1; "
                +     "elif [ -n \"$BB\" ] && [ -x \"$BB\" ]; then \"$BB\" unzip -p \"$APK\" assets/me-device.zip > \"$TZ\" 2>/dev/null && got=1; fi; "
                +     "if [ \"$got\" != 1 ] || [ \"$(md5of \"$TZ\")\" != \"$M\" ]; then "
                +       "echo \"[app] Bundled asset read failed; downloading payload from GitHub...\"; "
                +       "rm -f \"$TZ\" 2>/dev/null; "
                +       "if command -v curl >/dev/null 2>&1; then curl -fL --connect-timeout 15 --max-time 600 -o \"$TZ\" \"$U\"; "
                +       "elif [ -n \"$BB\" ] && [ -x \"$BB\" ]; then \"$BB\" wget -q -T 30 -O \"$TZ\" \"$U\"; "
                +       "elif command -v wget >/dev/null 2>&1; then wget -q -T 30 -O \"$TZ\" \"$U\"; "
                +       "else echo \"[app] ERROR: no curl, wget, or busybox available.\"; fi; "
                +     "fi; "
                +     "if [ \"$(md5of \"$TZ\")\" = \"$M\" ] && unpack_zip \"$TZ\" \"$FB/unpacked\" && install_from_dir \"$FB/unpacked\"; then "
                +       "echo \"[app] Payload v$V installed.\"; "
                +     "else "
                +       "rm -rf \"$FB\" 2>/dev/null; "
                +       "rm -f \"$D/.payload.ok\" \"$D/.menu.version\" \"$D/.bundle.md5\" 2>/dev/null; "
                +       "echo \"[app] ERROR: payload v$V could not be installed (app cache, APK asset extraction and GitHub download all failed).\"; "
                +       "echo \"[app] Check Quest free storage and reinstall ME-Injector.apk v$V, then press START again.\"; "
                +       "exit 1; "
                +     "fi; "
                +     "rm -rf \"$FB\" 2>/dev/null; "
                +   "fi; "
                + "fi; "
                + "if [ \"$(cat \"$D/.bundle.md5\" 2>/dev/null)\" = \"$M\" ] && [ \"$(cat \"$D/.menu.version\" 2>/dev/null)\" = \"$V\" ] && installed_ok; then "
                +   "printf '%s\\n' \"$A\" > \"$D/.anchor_mode\" 2>/dev/null; chmod 600 \"$D/.anchor_mode\" 2>/dev/null; "
                +   "exec sh \"$D/me.sh\"; "
                + "else "
                +   "echo \"[app] ERROR: payload v$V is not installed; refusing to run a stale build.\"; "
                +   "echo \"[app] Reinstall ME-Injector.apk v$V or check the Quest's internet connection, then press START again.\"; "
                + "fi";
    }

    private static String findVisibleSu() {
        for (String su : SU_CANDIDATES) {
            if (su.indexOf('/') >= 0) {
                File f = new File(su);
                if (f.isFile() && f.canExecute()) {
                    return su;
                }
            }
        }
        return null;
    }

    private void appendRootHelp() {
        String visibleSu = findVisibleSu();
        if (visibleSu == null) {
            appendTerminal("[app] su is hidden from this app (no visible su binary).\n");
            appendTerminal("[app] This usually means a su-hiding module (for example ReBalance SU Hider)\n"
                    + "is blocking requests until ME Injector is already granted root.\n");
        }
        appendTerminal("[app] To grant root:\n"
                + "  1. Press Root help (or open SukiSU / KernelSU / Magisk manually).\n"
                + "  2. Open Superuser and enable ME Injector (dev.beans745.meinjector).\n"
                + "  3. If ME Injector is not listed, temporarily disable the su-hiding\n"
                + "     module or add ME Injector to the manager's allowlist.\n"
                + "  4. Come back and press START again.\n");
    }

    private void openRootManager() {
        for (String pkg : ROOT_MANAGER_PACKAGES) {
            Intent intent = getPackageManager().getLaunchIntentForPackage(pkg);
            if (intent != null) {
                intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                try {
                    startActivity(intent);
                    appendTerminal("[app] Opened root manager (" + pkg + "). Grant ME Injector superuser access, then press START.\n");
                    return;
                } catch (Exception ignored) {
                }
            }
        }
        appendTerminal("[app] Could not open a root manager automatically. Open SukiSU / KernelSU / Magisk manually and grant ME Injector.\n");
    }

    private void startRootSession() {
        if (rootProc != null || rootPrepRunning) {
            return;
        }
        rootPrepRunning = true;
        setUiState(UiState.WAITING_ROOT);
        appendTerminal("\n[app] Preparing bundled payload v" + BuildConfig.MENU_VERSION + " ...\n");
        Thread prep = new Thread(new Runnable() {
            @Override
            public void run() {
                final File dir = prepareBundledPayload();
                final String err = payloadPrepError;
                main.post(new Runnable() {
                    @Override
                    public void run() {
                        rootPrepRunning = false;
                        if (destroyed) {
                            return;
                        }
                        if (dir == null) {
                            rootReady = false;
                            appendTerminal("[app] ERROR: could not prepare bundled payload v"
                                    + BuildConfig.MENU_VERSION + " (" + err + ").\n");
                            appendTerminal("[app] Reinstall ME-Injector.apk and make sure the Quest has free storage, then press START again.\n");
                            setUiState(UiState.ENDED);
                            return;
                        }
                        launchRootSession(dir);
                    }
                });
            }
        }, "me-payload-prep");
        prep.setDaemon(true);
        prep.start();
    }

    private void launchRootSession(File payloadDir) {
        setUiState(UiState.WAITING_ROOT);
        appendTerminal("[app] Bundled payload v" + BuildConfig.MENU_VERSION + " verified in app cache.\n");
        appendTerminal("\n[app] Requesting root (su). Approve the superuser prompt on your headset if shown...\n");

        String command = buildBootstrapCommand(payloadDir);
        Process process = null;
        IOException lastError = null;
        for (String su : SU_CANDIDATES) {
            try {
                ProcessBuilder pb = new ProcessBuilder(su, "-c", command);
                pb.redirectErrorStream(true);
                process = pb.start();
                break;
            } catch (IOException e) {
                lastError = e;
            }
        }
        if (process == null) {
            rootReady = false;
            String detail = lastError == null ? "su not found" : lastError.getMessage();
            appendTerminal("[app] ERROR: could not start su (" + detail + ").\n");
            appendRootHelp();
            setUiState(UiState.ENDED);
            return;
        }

        final Process p = process;
        rootProc = p;
        rootReady = false;
        outputTail = "";
        try {
            rootWriter = new OutputStreamWriter(p.getOutputStream(), StandardCharsets.UTF_8);
        } catch (Exception e) {
            rootWriter = null;
        }

        Thread reader = new Thread(new Runnable() {
            @Override
            public void run() {
                readProcessOutput(p);
            }
        }, "me-root-stdout");
        reader.setDaemon(true);
        reader.start();

        Thread waiter = new Thread(new Runnable() {
            @Override
            public void run() {
                int code = -1;
                try {
                    code = p.waitFor();
                } catch (InterruptedException ignored) {
                } catch (Exception ignored) {
                }
                final int exitCode = code;
                main.post(new Runnable() {
                    @Override
                    public void run() {
                        onRootExit(p, exitCode);
                    }
                });
            }
        }, "me-root-wait");
        waiter.setDaemon(true);
        waiter.start();
    }

    private void readProcessOutput(Process p) {
        char[] buf = new char[2048];
        try (InputStreamReader reader = new InputStreamReader(
                p.getInputStream(), StandardCharsets.UTF_8)) {
            int n;
            while ((n = reader.read(buf)) != -1) {
                final String chunk = new String(buf, 0, n);
                if (chunk.isEmpty()) {
                    continue;
                }
                main.post(new Runnable() {
                    @Override
                    public void run() {
                        onRootOutput(p, chunk);
                    }
                });
            }
        } catch (IOException ignored) {
        }
    }

    private void onRootOutput(Process p, String rawChunk) {
        if (destroyed || p != rootProc) {
            return;
        }
        String chunk = rawChunk.replace("\r\n", "\n").replace('\r', '\n');
        appendTerminal(chunk);

        String combined = outputTail + chunk;
        int oldLen = outputTail.length();
        outputTail = combined.length() > 160
                ? combined.substring(combined.length() - 160)
                : combined;

        if (containsCompleted(combined, oldLen, "Root granted (uid")) {
            rootReady = true;
            setUiState(UiState.WORKING);
        }

        // The injector menu is ready for its main prompt.
        if (containsCompleted(combined, oldLen, "Select option to inject")) {
            if (rootReady) {
                setUiState(UiState.MENU);
            }
        }

        // Inner prompts that need typed input.
        if (containsCompleted(combined, oldLen, "Package name:")) {
            if (rootReady) {
                input.setText("");
                setUiState(UiState.AWAIT_PACKAGE);
                focusInput(PACKAGE_HINT);
            }
        } else if (containsCompleted(combined, oldLen, "Select number:")) {
            if (rootReady) {
                input.setText("");
                setUiState(UiState.AWAIT_NUMBER);
                focusInput(NUMBER_HINT);
            }
        }

        // me.sh waits for Enter after every action. Send it automatically so
        // the user is returned to the menu without an extra tap.
        if (containsCompleted(combined, oldLen, "Press Enter to return to the menu")) {
            main.postDelayed(new Runnable() {
                @Override
                public void run() {
                    if (!destroyed && rootProc == p && rootReady && rootWriter != null) {
                        appendTerminal("\n");
                        writeRootLine("");
                    }
                }
            }, 250);
        }
    }

    /** True when pattern ends inside the newly received chunk (handles split reads). */
    private static boolean containsCompleted(String combined, int oldLen, String pattern) {
        int from = 0;
        while (true) {
            int idx = combined.indexOf(pattern, from);
            if (idx < 0) {
                return false;
            }
            if (idx + pattern.length() > oldLen) {
                return true;
            }
            from = idx + 1;
        }
    }

    private void onRootExit(Process p, int exitCode) {
        if (p != rootProc) {
            return;
        }
        boolean hadRoot = rootReady;
        rootProc = null;
        rootReady = false;
        rootWriter = null;
        if (!destroyed) {
            if (!hadRoot) {
                appendTerminal("\n[app] Root was not granted or su failed (exit code " + exitCode + ").\n");
                appendRootHelp();
            } else if (exitCode == 0) {
                appendTerminal("\n[app] Root session ended. Press START to launch it again.\n");
            } else {
                appendTerminal("\n[app] Root session ended (exit code " + exitCode
                        + "). Press START to launch it again.\n");
            }
            setUiState(UiState.ENDED);
        }
    }

    // ------------------------------------------------------------------
    // Input / commands
    // ------------------------------------------------------------------

    private void focusInput(String hint) {
        input.setHint(hint);
        input.postDelayed(new Runnable() {
            @Override
            public void run() {
                if (destroyed) {
                    return;
                }
                input.requestFocus();
                InputMethodManager imm = (InputMethodManager)
                        getSystemService(Context.INPUT_METHOD_SERVICE);
                if (imm != null) {
                    imm.showSoftInput(input, InputMethodManager.SHOW_IMPLICIT);
                }
            }
        }, 180);
    }

    private void sendUserCommand(final String command) {
        if (!rootReady || rootProc == null || uiState != UiState.MENU) {
            return;
        }
        appendTerminal(command + "\n");
        setUiState(UiState.WORKING);
        writeRootLine(command);
    }

    private void sendFromInput() {
        if (!rootReady || rootProc == null) {
            return;
        }
        if (uiState != UiState.MENU && uiState != UiState.AWAIT_PACKAGE
                && uiState != UiState.AWAIT_NUMBER) {
            return;
        }
        String text = input.getText().toString().trim();
        if (text.isEmpty()) {
            if (uiState == UiState.AWAIT_PACKAGE) {
                // Empty package cancels the prompt and returns to the menu.
                appendTerminal("\n");
                setUiState(UiState.WORKING);
                writeRootLine("");
            }
            return;
        }
        input.setText("");
        appendTerminal(text + "\n");
        setUiState(UiState.WORKING);
        writeRootLine(text);
    }

    private void writeRootLine(String line) {
        Writer w = rootWriter;
        if (w == null) {
            return;
        }
        synchronized (writeLock) {
            try {
                w.write(line);
                w.write('\n');
                w.flush();
            } catch (IOException ignored) {
                // The reader/wait threads will report the exit soon.
            }
        }
    }

    // ------------------------------------------------------------------
    // State / status
    // ------------------------------------------------------------------

    private void appendTerminal(String text) {
        terminalView.append(text);
        terminalScroll.post(new Runnable() {
            @Override
            public void run() {
                terminalScroll.fullScroll(View.FOCUS_DOWN);
            }
        });
    }

    private void setUiState(UiState state) {
        uiState = state;
        boolean active = rootProc != null && rootReady;
        boolean atMenu = active && state == UiState.MENU;
        boolean awaitInput = active && (state == UiState.AWAIT_PACKAGE || state == UiState.AWAIT_NUMBER);

        for (Button b : commandButtons) {
            b.setEnabled(atMenu);
        }
        if (handheldButton != null) {
            handheldButton.setEnabled(state == UiState.NOT_STARTED || state == UiState.ENDED);
        }
        input.setEnabled(atMenu || awaitInput);
        sendButton.setEnabled(atMenu || awaitInput);

        if (state == UiState.MENU) {
            input.setHint(DEFAULT_HINT);
        } else if (state == UiState.AWAIT_PACKAGE) {
            input.setHint(PACKAGE_HINT);
        } else if (state == UiState.AWAIT_NUMBER) {
            input.setHint(NUMBER_HINT);
        }

        if (state == UiState.NOT_STARTED) {
            startButton.setEnabled(true);
            startButton.setText("START  —  grant root (su)");
            setStatus("NOT STARTED", 0xFF94A3B8, 0xFF1A2432);
        } else if (state == UiState.WAITING_ROOT) {
            startButton.setEnabled(false);
            startButton.setText("WAITING FOR ROOT…");
            setStatus("WAITING FOR su — approve on headset", 0xFFFBBF24, 0xFF3A2E12);
        } else if (state == UiState.MENU) {
            startButton.setEnabled(false);
            startButton.setText("ROOT SESSION ACTIVE");
            setStatus("ROOT ACTIVE — choose an action", 0xFF4ADE80, 0xFF12301F);
        } else if (state == UiState.WORKING) {
            startButton.setEnabled(false);
            startButton.setText("ROOT SESSION ACTIVE");
            setStatus("WORKING…", 0xFF93C5FD, 0xFF16263D);
        } else if (state == UiState.AWAIT_PACKAGE) {
            startButton.setEnabled(false);
            startButton.setText("ROOT SESSION ACTIVE");
            setStatus("TYPE PACKAGE NAME", 0xFF93C5FD, 0xFF16263D);
        } else if (state == UiState.AWAIT_NUMBER) {
            startButton.setEnabled(false);
            startButton.setText("ROOT SESSION ACTIVE");
            setStatus("CHOOSE A NUMBER", 0xFF93C5FD, 0xFF16263D);
        } else { // ENDED
            startButton.setEnabled(true);
            startButton.setText("START  —  grant root (su)");
            setStatus("SESSION ENDED — press START", 0xFFFCA5A5, 0xFF3B1D24);
        }
    }

    private void setStatus(String text, int fg, int bg) {
        statusView.setText(text);
        statusView.setTextColor(fg);
        statusView.setBackground(roundRect(bg, COLOR_BORDER, 20, 1));
    }
}
