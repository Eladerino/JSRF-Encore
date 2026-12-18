package io.github.eladerino.jsrfencore;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;

/**
 * The Encore menu on a phone: the same tabs, rows, values, dialogs and rules as the Switch's menu (the core in
 * src/nv2a_dk/nv2a_dk_menu.c), drawn with Android's own views so a finger gets big rows, real scrolling with a fling,
 * and lists that open as their own page. Docked to the right, the game beside it under a scrim, as Phantom Tracks'
 * Android menu sits. Tapping beside it, the close button or Back closes it.
 *
 * The core stays on the game's thread: this panel reads a snapshot of the open page (nativeState, JSON) and sends
 * each tap as an action (nativeAct); encore_menu_gl.cpp applies them there with the ImGui menu's own rules.
 *
 * A controller works too: Up / Down move between rows, Left / Right change a value, A chooses, B goes back, L / R
 * change tabs, Start closes.
 */
final class EncoreMenu {
    /* encore_menu_gl.cpp (nm::OP_*) */
    private static final int OP_PAGE = 1, OP_CHECK = 2, OP_CHOOSE = 3, OP_RUN = 4, OP_SLIDE = 5, OP_MODAL = 6,
            OP_CLOSE = 7, OP_STEP = 8;
    /* nv2a_dk_menu_state.h row kinds */
    private static final int R_SECTION = 0, R_INFO = 1, R_CHECK = 2, R_CHOICE = 3, R_BUTTON = 4, R_SLIDER = 5;
    private static final int ACT_CHEAT_WARNING = 1;

    static native boolean nativeAvailable();
    static native void nativeInCharge(boolean on);
    static native void nativeAct(int op, int page, int row, int ival, float fval);
    static native String nativeState();
    static native void nativeResync();

    /* Encore's palette (nv2a_dk_menu_imgui.cpp) */
    private static final int SCRIM = 0x61000000, PANEL = 0xF50D1418, EDGE = 0xFF5C6673, ORANGE = 0xFFE4572E,
            MAGENTA = 0xFFE93A8C, AMBER = 0xFFFFCE6B, TEXT = 0xFFEDF1F3, HELP = 0xFFC3CED4, MUTED = 0xFF93A3AD,
            INK = 0xFF14100C, BAND = 0xFF0B3D47, CHIP = 0xFF060A0C, CHIP_EDGE = 0xFF46545E, RULE = 0xFF38182A,
            DISABLED = 0xFF707C87, TAB = 0xFF141E24, PRESSED = 0xFF12303A;

    interface Listener { void onMenuShown(boolean shown); }

    private final Activity activity;
    private final ViewGroup host;
    private final Listener listener;
    private final float dp;
    private final Handler ui = new Handler(Looper.getMainLooper());

    private FrameLayout root;          // scrim + panel, while shown
    private LinearLayout panel, tabStrip, list;
    private HorizontalScrollView tabScroll;
    private ScrollView scroll;
    private FrameLayout body;          // the rows, or a list being picked from
    private View modalView;
    private TextView titleText;

    private JSONObject state;
    private String layoutKey = "";     // page + rows: rebuild when it changes, else update in place
    private int page = -1;
    private final List<Row> rows = new ArrayList<>();
    private int choosing = -1;         // the row whose list is open, or -1
    private boolean inCharge;

    /** A row on screen and the views that show its value. */
    private final class Row {
        int index, kind;
        boolean enabled;
        View view;
        TextView label, value, tip;
        View box;                       // a check row's box
        JSONObject data;
    }

    EncoreMenu(Activity activity, ViewGroup host, Listener listener) {
        this.activity = activity;
        this.host = host;
        this.listener = listener;
        this.dp = activity.getResources().getDisplayMetrics().density;
    }

    static boolean available() {
        try {
            return nativeAvailable();
        } catch (UnsatisfiedLinkError e) {
            return false;
        }
    }

    /** Take charge of the menu (from the activity's onCreate): poll the core from now on. */
    void start() {
        if (inCharge) return;
        inCharge = true;
        nativeInCharge(true);
        nativeResync();
        ui.post(poll);
    }

    void stop() {
        ui.removeCallbacks(poll);
        if (inCharge) nativeInCharge(false);
        inCharge = false;
        hide();
    }

    boolean isShown() { return root != null; }

    /** The gear: ask the core to open the menu (it shows at the next snapshot). */
    void open() {
        JsrfActivity.nativeMenuOpen(true);
    }

    private final Runnable poll = new Runnable() {
        @Override public void run() {
            String s = nativeState();
            if (s != null) {
                try {
                    apply(new JSONObject(s));
                } catch (Exception e) {
                    JsrfActivity.nativeLog("[MENU] phone menu: could not read the menu state: " + e);
                }
            }
            ui.postDelayed(this, root != null ? 40 : 150);
        }
    };

    private void act(int op, int row, int ival, float fval) {
        nativeAct(op, page, row, ival, fval);
    }

    /* ---- state in ---- */

    private void apply(JSONObject s) throws Exception {
        state = s;
        if (s.optInt("open") == 0) {
            hide();
            return;
        }
        if (root == null) show();
        int p = s.optInt("page");
        JSONArray rs = s.optJSONArray("rows");
        StringBuilder key = new StringBuilder().append(p).append('|');
        for (int i = 0; rs != null && i < rs.length(); i++) {
            JSONObject r = rs.getJSONObject(i);
            key.append(r.optInt("i")).append(':').append(r.optInt("k")).append(':').append(r.optString("l"))
               .append(':').append(r.optJSONArray("c") != null ? r.optJSONArray("c").length() : -1).append(';');
        }
        boolean newPage = p != page;
        page = p;
        buildTabs(s.optJSONArray("pages"));
        if (newPage) choosing = -1;
        if (!key.toString().equals(layoutKey)) {
            layoutKey = key.toString();
            int y = newPage ? 0 : scroll.getScrollY();
            buildRows(rs);
            if (newPage) scroll.scrollTo(0, 0);
            else scroll.post(() -> scroll.scrollTo(0, y));
        } else {
            updateRows(rs);
        }
        if (choosing >= 0) {
            Row r = rowAt(choosing);
            if (r == null || !r.enabled) closeChooser();
            else refreshChooser(r);
        }
        showModal(s.optJSONObject("modal"));
    }

    /* ---- the panel ---- */

    private int px(float v) { return Math.round(v * dp); }

    private TextView text(float sp, int color, boolean bold) {
        TextView t = new TextView(activity);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        t.setTextColor(color);
        t.setTypeface(bold ? Typeface.create("sans-serif-condensed", Typeface.BOLD)
                           : Typeface.create("sans-serif", Typeface.NORMAL));
        t.setIncludeFontPadding(false);
        return t;
    }

    private GradientDrawable fill(int color, int stroke, float radiusDp) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(color);
        if (stroke != 0) g.setStroke(Math.max(1, px(1)), stroke);
        g.setCornerRadius(radiusDp * dp);
        return g;
    }

    private void show() {
        int w = host.getWidth(), h = host.getHeight();
        if (w <= 0 || h <= 0) {
            w = activity.getResources().getDisplayMetrics().widthPixels;
            h = activity.getResources().getDisplayMetrics().heightPixels;
        }
        int pw = w;
        if (w > h) pw = Math.min(w, Math.max(Math.round(w * 0.58f), Math.round(h * 0.95f)));

        root = new FrameLayout(activity);
        root.setBackgroundColor(SCRIM);
        root.setClickable(true);
        root.setOnClickListener(v -> act(OP_CLOSE, -1, 0, 0));   // a tap beside the panel

        panel = new LinearLayout(activity);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setBackgroundColor(PANEL);
        panel.setClickable(true);                                 // taps on the panel stay on it
        FrameLayout.LayoutParams plp = new FrameLayout.LayoutParams(pw, ViewGroup.LayoutParams.MATCH_PARENT,
                Gravity.END);
        root.addView(panel, plp);
        View edge = new View(activity);
        edge.setBackgroundColor(EDGE);
        FrameLayout.LayoutParams elp = new FrameLayout.LayoutParams(Math.max(1, px(1.5f)),
                ViewGroup.LayoutParams.MATCH_PARENT, Gravity.END);
        elp.rightMargin = pw;
        if (pw < w) root.addView(edge, elp);

        /* Header: the title and the close button. */
        LinearLayout head = new LinearLayout(activity);
        head.setOrientation(LinearLayout.HORIZONTAL);
        head.setGravity(Gravity.CENTER_VERTICAL);
        head.setPadding(px(18), px(6), px(6), 0);
        titleText = text(20, TEXT, true);
        titleText.setText("SETTINGS");
        titleText.setLetterSpacing(0.08f);
        head.addView(titleText, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        TextView close = text(22, TEXT, true);
        close.setText("\u2715");
        close.setGravity(Gravity.CENTER);
        close.setBackground(fill(CHIP, CHIP_EDGE, 6));
        close.setContentDescription("Close the menu");
        close.setOnClickListener(v -> act(OP_CLOSE, -1, 0, 0));
        head.addView(close, new LinearLayout.LayoutParams(px(52), px(52)));
        panel.addView(head, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, px(64)));

        /* Tabs: a strip that scrolls sideways when the pages do not fit. */
        tabScroll = new HorizontalScrollView(activity);
        tabScroll.setHorizontalScrollBarEnabled(false);
        tabScroll.setFillViewport(true);
        tabStrip = new LinearLayout(activity);
        tabStrip.setOrientation(LinearLayout.HORIZONTAL);
        tabStrip.setPadding(px(12), px(4), px(12), px(4));
        tabScroll.addView(tabStrip);
        panel.addView(tabScroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, px(60)));
        View rule = new View(activity);
        rule.setBackgroundColor(RULE);
        panel.addView(rule, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, px(2)));

        /* The rows, or a list being picked from, with a dialog over them. */
        body = new FrameLayout(activity);
        scroll = new ScrollView(activity);
        scroll.setFillViewport(true);
        scroll.setVerticalScrollBarEnabled(true);
        list = new LinearLayout(activity);
        list.setOrientation(LinearLayout.VERTICAL);
        list.setPadding(px(10), px(6), px(10), px(24));
        scroll.addView(list);
        body.addView(scroll);
        panel.addView(body, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));

        TextView foot = text(13, MUTED, false);
        foot.setText("Tap a row to change it. Tap beside the menu, \u2715 or Back to close it.");
        foot.setPadding(px(18), px(8), px(18), px(10));
        panel.addView(foot);

        host.addView(root, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));
        page = -1;
        layoutKey = "";
        choosing = -1;
        if (listener != null) listener.onMenuShown(true);
    }

    private void hide() {
        if (root == null) return;
        ((ViewGroup) root.getParent()).removeView(root);
        root = null;
        rows.clear();
        choosing = -1;
        modalView = null;
        page = -1;
        layoutKey = "";
        if (listener != null) listener.onMenuShown(false);
    }

    private void buildTabs(JSONArray names) {
        if (names == null) return;
        if (tabStrip.getChildCount() != names.length()) {
            tabStrip.removeAllViews();
            for (int i = 0; i < names.length(); i++) {
                final int p = i;
                TextView t = text(15, TEXT, true);
                t.setText(names.optString(i).toUpperCase(java.util.Locale.ROOT));
                t.setLetterSpacing(0.06f);
                t.setGravity(Gravity.CENTER);
                t.setPadding(px(16), 0, px(16), 0);
                t.setMinWidth(px(64));
                t.setOnClickListener(v -> act(OP_PAGE, p, p, 0));
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                        ViewGroup.LayoutParams.MATCH_PARENT);
                lp.rightMargin = px(6);
                tabStrip.addView(t, lp);
            }
        }
        for (int i = 0; i < tabStrip.getChildCount(); i++) {
            TextView t = (TextView) tabStrip.getChildAt(i);
            boolean on = i == page;
            t.setTextColor(on ? INK : TEXT);
            t.setBackground(fill(on ? ORANGE : TAB, on ? 0 : CHIP_EDGE, 4));
        }
        final View sel = page >= 0 && page < tabStrip.getChildCount() ? tabStrip.getChildAt(page) : null;
        if (sel != null) tabScroll.post(() -> {
            int l = sel.getLeft() - px(24), r = sel.getRight() + px(24);
            int x = tabScroll.getScrollX(), w = tabScroll.getWidth();
            if (l < x) tabScroll.smoothScrollTo(l, 0);
            else if (r > x + w) tabScroll.smoothScrollTo(r - w, 0);
        });
        if (titleText != null && page >= 0 && page < names.length())
            titleText.setText(names.optString(page).toUpperCase(java.util.Locale.ROOT));
    }

    /* ---- rows ---- */

    private Row rowAt(int index) {
        for (Row r : rows) if (r.index == index) return r;
        return null;
    }

    private void buildRows(JSONArray rs) throws Exception {
        list.removeAllViews();
        rows.clear();
        for (int i = 0; rs != null && i < rs.length(); i++) {
            JSONObject d = rs.getJSONObject(i);
            Row r = new Row();
            r.index = d.optInt("i");
            r.kind = d.optInt("k");
            r.data = d;
            if (r.kind == R_SECTION) {
                list.addView(sectionView(d.optString("l")));
                continue;
            }
            r.view = rowView(r, d);
            rows.add(r);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.bottomMargin = px(4);
            list.addView(r.view, lp);
            paint(r, d);
        }
    }

    private void updateRows(JSONArray rs) throws Exception {
        for (int i = 0; rs != null && i < rs.length(); i++) {
            JSONObject d = rs.getJSONObject(i);
            Row r = rowAt(d.optInt("i"));
            if (r != null) {
                r.data = d;
                paint(r, d);
            }
        }
    }

    private View sectionView(String name) {
        LinearLayout v = new LinearLayout(activity);
        v.setOrientation(LinearLayout.VERTICAL);
        v.setPadding(px(8), px(18), px(8), px(6));
        TextView t = text(14, MAGENTA, true);
        t.setText(name.toUpperCase(java.util.Locale.ROOT));
        t.setLetterSpacing(0.1f);
        v.addView(t);
        View line = new View(activity);
        line.setBackgroundColor(RULE);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, px(2));
        lp.topMargin = px(6);
        v.addView(line, lp);
        return v;
    }

    private View rowView(final Row r, JSONObject d) {
        LinearLayout v = new LinearLayout(activity);
        v.setOrientation(LinearLayout.VERTICAL);
        v.setPadding(px(14), px(10), px(12), px(10));
        v.setMinimumHeight(px(64));
        v.setGravity(Gravity.CENTER_VERTICAL);
        v.setFocusable(true);
        v.setOnFocusChangeListener((view, has) -> paint(r, r.data));

        LinearLayout line = new LinearLayout(activity);
        line.setOrientation(LinearLayout.HORIZONTAL);
        line.setGravity(Gravity.CENTER_VERTICAL);
        r.label = text(17, TEXT, false);
        r.label.setText(d.optString("l"));
        line.addView(r.label, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));

        switch (r.kind) {
        case R_CHECK: {
            r.box = new View(activity);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(px(52), px(30));
            lp.leftMargin = px(12);
            line.addView(r.box, lp);
            v.setOnClickListener(x -> {
                if (r.enabled) act(OP_CHECK, r.index, r.data.optInt("v") != 0 ? 0 : 1, 0);
            });
            break;
        }
        case R_CHOICE: {
            r.value = text(16, AMBER, true);
            r.value.setGravity(Gravity.CENTER_VERTICAL);
            r.value.setPadding(px(12), px(8), px(12), px(8));
            r.value.setMaxWidth(px(220));
            r.value.setSingleLine(true);
            r.value.setEllipsize(TextUtils.TruncateAt.END);
            r.value.setBackground(fill(CHIP, CHIP_EDGE, 4));
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.leftMargin = px(12);
            line.addView(r.value, lp);
            v.setOnClickListener(x -> { if (r.enabled) openChooser(r); });
            break;
        }
        case R_BUTTON: {
            r.label.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
            r.label.setLetterSpacing(0.04f);
            if (d.has("x")) {
                r.value = text(15, AMBER, false);
                line.addView(r.value);
            }
            v.setOnClickListener(x -> { if (r.enabled) act(OP_RUN, r.index, 0, 0); });
            break;
        }
        case R_SLIDER: {
            r.value = text(17, AMBER, true);
            line.addView(r.value);
            break;
        }
        default: {   // INFO
            if (d.has("x")) {
                r.value = text(15, AMBER, false);
                r.value.setGravity(Gravity.END);
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                        ViewGroup.LayoutParams.WRAP_CONTENT);
                lp.leftMargin = px(12);
                line.addView(r.value, lp);
            }
            v.setFocusable(false);
            break;
        }
        }
        v.addView(line);

        if (r.kind == R_SLIDER) v.addView(sliderButtons(r));

        String tip = d.optString("t", "");
        if (d.optInt("ns") != 0) tip = tip.isEmpty() ? "Takes hold from the next start." : tip + " Takes hold from the next start.";
        if (!tip.isEmpty()) {
            r.tip = text(13, HELP, false);
            r.tip.setText(tip);
            r.tip.setPadding(0, px(4), 0, 0);
            r.tip.setMaxLines(3);
            r.tip.setEllipsize(TextUtils.TruncateAt.END);
            v.addView(r.tip);
        }
        return v;
    }

    /** −10 −1 +1 +10, each repeating while held, faster the longer it is held. */
    private View sliderButtons(final Row r) {
        LinearLayout b = new LinearLayout(activity);
        b.setOrientation(LinearLayout.HORIZONTAL);
        b.setPadding(0, px(8), 0, 0);
        float[] steps = { -10, -1, 1, 10 };
        String[] names = { "\u2212 10", "\u2212 1", "+ 1", "+ 10" };
        for (int i = 0; i < steps.length; i++) {
            TextView t = text(16, TEXT, true);
            t.setText(names[i]);
            t.setGravity(Gravity.CENTER);
            t.setBackground(fill(CHIP, CHIP_EDGE, 4));
            holdToRepeat(t, r, steps[i]);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, px(48), 1);
            if (i > 0) lp.leftMargin = px(8);
            b.addView(t, lp);
        }
        return b;
    }

    private void holdToRepeat(final View v, final Row r, final float step) {
        v.setOnTouchListener(new View.OnTouchListener() {
            long down;
            final Runnable again = new Runnable() {
                @Override public void run() {
                    long held = System.currentTimeMillis() - down;
                    float mult = Math.abs(step) >= 10 ? (held > 1500 ? 16 : held > 660 ? 4 : 1) : 1;
                    if (r.enabled) act(OP_SLIDE, r.index, 0, step * mult);
                    ui.postDelayed(this, 90);
                }
            };
            @Override public boolean onTouch(View view, MotionEvent e) {
                switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    down = System.currentTimeMillis();
                    view.setBackground(fill(PRESSED, ORANGE, 4));
                    if (r.enabled) act(OP_SLIDE, r.index, 0, step);
                    ui.postDelayed(again, 380);
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    ui.removeCallbacks(again);
                    view.setBackground(fill(CHIP, CHIP_EDGE, 4));
                    return true;
                default:
                    return true;
                }
            }
        });
    }

    private void paint(Row r, JSONObject d) {
        if (d == null || r.view == null) return;
        r.enabled = d.optInt("e", 1) != 0;
        boolean focused = r.view.hasFocus() || r.view.isFocused();
        boolean live = r.kind != R_INFO;
        r.view.setBackground(focused ? fill(BAND, ORANGE, 4) : live ? fill(0x22000000, 0, 4) : null);
        r.view.setAlpha(r.enabled ? 1f : 0.55f);
        r.label.setTextColor(r.enabled ? TEXT : DISABLED);
        r.view.setClickable(live && r.enabled);
        switch (r.kind) {
        case R_CHECK: {
            boolean on = d.optInt("v") != 0;
            GradientDrawable g = fill(on ? ORANGE : CHIP, on ? 0 : CHIP_EDGE, 15);
            r.box.setBackground(g);
            r.box.setContentDescription(on ? "On" : "Off");
            break;
        }
        case R_CHOICE: {
            JSONArray c = d.optJSONArray("c");
            int cur = d.optInt("v");
            String val = c != null && cur >= 0 && cur < c.length() ? c.optString(cur) : "";
            r.value.setText(val + "  \u25B8");
            r.value.setTextColor(r.enabled ? AMBER : DISABLED);
            break;
        }
        case R_SLIDER:
            r.value.setText(d.optString("f"));
            r.value.setTextColor(r.enabled ? AMBER : DISABLED);
            break;
        default:
            if (r.value != null) r.value.setText(d.optString("x"));
            break;
        }
        if (r.tip != null) r.tip.setTextColor(r.enabled ? HELP : DISABLED);
    }

    /* ---- a list to pick from: its own page over the rows ---- */

    private ScrollView chooserScroll;
    private LinearLayout chooserList;

    private void openChooser(Row r) {
        closeChooser();
        choosing = r.index;
        LinearLayout v = new LinearLayout(activity);
        v.setOrientation(LinearLayout.VERTICAL);
        v.setBackgroundColor(PANEL);
        v.setClickable(true);

        LinearLayout head = new LinearLayout(activity);
        head.setOrientation(LinearLayout.HORIZONTAL);
        head.setGravity(Gravity.CENTER_VERTICAL);
        head.setPadding(px(6), px(6), px(14), px(6));
        TextView back = text(22, TEXT, true);
        back.setText("\u2039");
        back.setGravity(Gravity.CENTER);
        back.setBackground(fill(CHIP, CHIP_EDGE, 6));
        back.setContentDescription("Back to the settings");
        back.setOnClickListener(x -> closeChooser());
        head.addView(back, new LinearLayout.LayoutParams(px(52), px(52)));
        TextView t = text(18, TEXT, true);
        t.setText(r.data.optString("l"));
        t.setPadding(px(14), 0, 0, 0);
        t.setSingleLine(true);
        t.setEllipsize(TextUtils.TruncateAt.END);
        head.addView(t, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        v.addView(head);

        chooserScroll = new ScrollView(activity);
        chooserList = new LinearLayout(activity);
        chooserList.setOrientation(LinearLayout.VERTICAL);
        chooserList.setPadding(px(10), px(4), px(10), px(24));
        chooserScroll.addView(chooserList);
        v.addView(chooserScroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        body.addView(v, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));

        final JSONArray c = r.data.optJSONArray("c");
        final int sel = r.data.optInt("s", r.data.optInt("v"));
        View selView = null;
        for (int j = 0; c != null && j < c.length(); j++) {
            final int pick = j;
            TextView o = text(17, TEXT, false);
            o.setText(c.optString(j));
            o.setGravity(Gravity.CENTER_VERTICAL);
            o.setPadding(px(16), 0, px(16), 0);
            o.setMinHeight(px(56));
            o.setFocusable(true);
            o.setOnClickListener(x -> {
                act(OP_CHOOSE, r.index, pick, 0);
                closeChooser();
            });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.bottomMargin = px(4);
            chooserList.addView(o, lp);
            if (j == sel) selView = o;
        }
        refreshChooser(r);
        final View target = selView;
        chooserScroll.post(() -> {
            if (target == null) return;
            int y = target.getTop() - (chooserScroll.getHeight() - target.getHeight()) / 2;
            chooserScroll.scrollTo(0, Math.max(0, y));
            target.requestFocus();
        });
        scroll.setVisibility(View.INVISIBLE);
    }

    private void refreshChooser(Row r) {
        if (chooserList == null) return;
        int sel = r.data.optInt("s", r.data.optInt("v"));
        for (int j = 0; j < chooserList.getChildCount(); j++) {
            TextView o = (TextView) chooserList.getChildAt(j);
            boolean on = j == sel;
            o.setTextColor(on ? INK : TEXT);
            o.setTypeface(Typeface.create("sans-serif", on ? Typeface.BOLD : Typeface.NORMAL));
            o.setBackground(on ? fill(ORANGE, 0, 4) : fill(0x22000000, o.isFocused() ? ORANGE : 0, 4));
        }
    }

    private void closeChooser() {
        if (chooserScroll != null) {
            View v = (View) chooserScroll.getParent();
            body.removeView(v);
        }
        chooserScroll = null;
        chooserList = null;
        if (scroll != null) scroll.setVisibility(View.VISIBLE);
        int was = choosing;
        choosing = -1;
        Row r = rowAt(was);
        if (r != null && r.view != null) r.view.requestFocus();
    }

    /* ---- the core's dialogs (the cheat warning, a map jump, ...) ---- */

    private int modalShown = 0;

    private void showModal(JSONObject m) {
        int a = m == null ? 0 : m.optInt("a");
        if (a == modalShown && (a == 0 || modalView != null)) return;
        if (modalView != null) body.removeView(modalView);
        modalView = null;
        modalShown = a;
        if (a == 0) return;
        FrameLayout dim = new FrameLayout(activity);
        dim.setBackgroundColor(0xB0000000);
        dim.setClickable(true);
        LinearLayout card = new LinearLayout(activity);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(px(20), px(18), px(20), px(18));
        card.setBackground(fill(0xFF101A20, EDGE, 6));
        TextView t = text(19, TEXT, true);
        t.setText(m.optString("t"));
        card.addView(t);
        TextView b = text(15, HELP, false);
        b.setText(m.optString("b"));
        b.setPadding(0, px(10), 0, px(16));
        ScrollView bs = new ScrollView(activity);
        bs.addView(b);
        card.addView(bs, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        boolean cheat = a == ACT_CHEAT_WARNING;
        TextView ok = text(17, INK, true);
        ok.setText(cheat ? "I UNDERSTAND" : "CONFIRM");
        ok.setGravity(Gravity.CENTER);
        ok.setBackground(fill(ORANGE, 0, 4));
        ok.setFocusable(true);
        ok.setOnClickListener(x -> act(OP_MODAL, -1, 1, 0));
        card.addView(ok, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, px(56)));
        TextView no = text(17, TEXT, true);
        no.setText(cheat ? "GO BACK" : "CANCEL");
        no.setGravity(Gravity.CENTER);
        no.setBackground(fill(CHIP, CHIP_EDGE, 4));
        no.setFocusable(true);
        no.setOnClickListener(x -> act(OP_MODAL, -1, 0, 0));
        LinearLayout.LayoutParams nlp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, px(56));
        nlp.topMargin = px(10);
        card.addView(no, nlp);
        FrameLayout.LayoutParams clp = new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.CENTER);
        clp.leftMargin = clp.rightMargin = px(16);
        clp.topMargin = clp.bottomMargin = px(16);
        dim.addView(card, clp);
        modalView = dim;
        body.addView(dim, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));
        ok.requestFocus();
    }

    /* ---- Back and the controller ---- */

    /** Back: a list goes back to its rows, a dialog cancels, else the menu closes. */
    void back() {
        if (root == null) return;
        if (modalView != null) act(OP_MODAL, -1, 0, 0);
        else if (choosing >= 0) closeChooser();
        else act(OP_CLOSE, -1, 0, 0);
    }

    /** A key while the menu is shown; true when the menu took it. */
    boolean onKey(KeyEvent e) {
        if (root == null) return false;
        int k = e.getKeyCode();
        boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
        switch (k) {
        case KeyEvent.KEYCODE_BACK:
        case KeyEvent.KEYCODE_BUTTON_B:
        case KeyEvent.KEYCODE_ESCAPE:
            if (down && e.getRepeatCount() == 0) back();
            return true;
        case KeyEvent.KEYCODE_BUTTON_START:
        case KeyEvent.KEYCODE_BUTTON_SELECT:
        case KeyEvent.KEYCODE_BUTTON_MODE:
        case KeyEvent.KEYCODE_MENU:
            if (down && e.getRepeatCount() == 0) act(OP_CLOSE, -1, 0, 0);
            return true;
        case KeyEvent.KEYCODE_BUTTON_L1:
        case KeyEvent.KEYCODE_BUTTON_R1: {
            if (down && e.getRepeatCount() == 0 && modalView == null) {
                int n = tabStrip.getChildCount();
                if (choosing >= 0) closeChooser();
                if (n > 0) act(OP_PAGE, (page + (k == KeyEvent.KEYCODE_BUTTON_R1 ? 1 : n - 1)) % n, 0, 0);
            }
            return true;
        }
        case KeyEvent.KEYCODE_BUTTON_A:
        case KeyEvent.KEYCODE_DPAD_CENTER:
        case KeyEvent.KEYCODE_ENTER: {
            View f = root.findFocus();
            if (down && e.getRepeatCount() == 0 && f != null) f.performClick();
            return true;
        }
        case KeyEvent.KEYCODE_DPAD_LEFT:
        case KeyEvent.KEYCODE_DPAD_RIGHT: {
            if (!down || modalView != null || choosing >= 0) return true;
            Row r = focusedRow();
            if (r == null || !r.enabled) return true;
            int d = k == KeyEvent.KEYCODE_DPAD_LEFT ? -1 : 1;
            if (r.kind == R_CHOICE) act(OP_STEP, r.index, d, 0);
            else if (r.kind == R_CHECK) act(OP_CHECK, r.index, d > 0 ? 1 : 0, 0);
            else if (r.kind == R_SLIDER) {
                int held = e.getRepeatCount();
                act(OP_SLIDE, r.index, 0, d * (held > 20 ? 160 : held > 8 ? 40 : 10));
            }
            return true;
        }
        case KeyEvent.KEYCODE_DPAD_UP:
        case KeyEvent.KEYCODE_DPAD_DOWN: {
            if (root.findFocus() == null && down) {
                View first = choosing >= 0 && chooserList != null && chooserList.getChildCount() > 0
                        ? chooserList.getChildAt(0) : rows.isEmpty() ? null : rows.get(0).view;
                if (first != null) first.requestFocus();
                return true;
            }
            return false;   // Android moves the focus between rows
        }
        default:
            return false;
        }
    }

    private Row focusedRow() {
        View f = root == null ? null : root.findFocus();
        for (Row r : rows) if (r.view == f) return r;
        return null;
    }
}
