// WWE SmackDown vs. Raw 2011 - the launcher on the phone: the PC launcher's
// tabs for a touch screen (InstallActivity opens it once the game is
// installed). Play starts the game as the PC launcher does; Settings and
// Online read and write the game folder's svr2011.toml (the same keys as the
// PC launcher and the game's GRAPHICS page), each change saved at once.

package io.github.kaikoclanworth1.svr2011;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.Switch;
import android.widget.TextView;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

public class LauncherActivity extends Activity {
    static final int kRed = 0xFFC8102E, kBackground = 0xFF101014, kCard = 0xFF1C1C22, kText = 0xFFF2F2F2,
        kDim = 0xFF9A9AA4, kLine = 0xFF2C2C34;

    private GameSettings settings_;
    private Drivers drivers_;
    private final List<Button> tabs_ = new ArrayList<>();
    private final List<View> pages_ = new ArrayList<>();
    private final List<Runnable> onShow_ = new ArrayList<>();
    private final List<String> names_ = new ArrayList<>();
    TextView status_;
    private boolean loading_;  // (filling the controls: no saves)

    int dp(float v) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()));
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        ProblemReport.ctx = getApplicationContext();  // (report.txt's "last exit" lines)
        InstallActivity.init(this);
        NoMedia.ensure(InstallActivity.gameFolder());  // (the movies out of the Gallery: NoMedia.java)
        getWindow().setStatusBarColor(kBackground);
        getWindow().setNavigationBarColor(kBackground);
        settings_ = new GameSettings(InstallActivity.gameFolder());

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(kBackground);

        // Header: the title with the red bar, as the PC launcher's.
        LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setPadding(dp(16), dp(14), dp(16), dp(10));
        View bar = new View(this);
        bar.setBackgroundColor(kRed);
        header.addView(bar, new LinearLayout.LayoutParams(dp(6), ViewGroup.LayoutParams.MATCH_PARENT));
        LinearLayout titles = new LinearLayout(this);
        titles.setOrientation(LinearLayout.VERTICAL);
        titles.setPadding(dp(12), 0, 0, 0);
        TextView title = text("WWE SmackDown vs. Raw 2011", 22, kText);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        titles.addView(title);
        titles.addView(credit());
        // (the titles take the rest of the row, so the credit wraps on the cover screen)
        header.addView(titles, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        root.addView(header);

        // Tabs (scroll sideways on a narrow screen).
        HorizontalScrollView tabScroll = new HorizontalScrollView(this);
        tabScroll.setHorizontalScrollBarEnabled(false);
        LinearLayout tabRow = new LinearLayout(this);
        tabRow.setPadding(dp(8), 0, dp(8), 0);
        tabScroll.addView(tabRow);
        root.addView(tabScroll);
        View line = new View(this);
        line.setBackgroundColor(kLine);
        root.addView(line, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(1)));

        FrameLayout content = new FrameLayout(this);
        root.addView(content, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        status_ = text("", 13, kDim);
        status_.setPadding(dp(16), dp(6), dp(16), dp(10));
        root.addView(status_);

        addPage(tabRow, content, "Play", playPage());
        addPage(tabRow, content, "Settings", settingsPage());
        addPage(tabRow, content, "Online", onlinePage());
        SavesPage saves = new SavesPage(this);
        addPage(tabRow, content, "Saves", saves.view(), saves::refresh);
        PaintPage paint = new PaintPage(this);
        addPage(tabRow, content, "Paint Tool", paint.view(), paint::load);
        DlcPage dlc = new DlcPage(this);
        addPage(tabRow, content, "DLC", dlc.view(), dlc::refresh);
        ModsPage mods = new ModsPage(this);
        addPage(tabRow, content, "Mods", mods.view(), mods::refresh);
        DiscoverPage discover = new DiscoverPage(this, mods);
        addPage(tabRow, content, "Discovery", discover.view(), discover::onShow);
        MoviesPage movies = new MoviesPage(this);
        MusicPage music = new MusicPage(this, false);  // (entrance music, under the movies: suggestion 637eaf)
        MusicPage sounds = new MusicPage(this, true);   // (Story Designer sounds, under it)
        LinearLayout moviesView = (LinearLayout) movies.view();
        music.build(moviesView);
        sounds.build(moviesView);
        addPage(tabRow, content, "Movies & music", moviesView, () -> {
            movies.refresh();
            music.refresh();
            sounds.refresh();
        });
        InstallPage install = new InstallPage(this);
        addPage(tabRow, content, "Install", install.view(), install::refresh);
        String tab = getIntent().getStringExtra("tab");
        select(Math.max(0, tab == null ? 0 : names_.indexOf(tab)));
        // Tests (adb: am start --es svr2011_test 1): reports go only to a test server (ReportSend.refuses);
        // --es report_send <answers file> sends one with no window (ReportForm.testSend).
        ReportSend.testRun = getIntent().getStringExtra("svr2011_test") != null;
        ReportSend.allowLive = "1".equals(getIntent().getStringExtra("svr2011_allow_live"));
        // (--es svr2011_report_server <test server>: Report a problem and My reports use it instead of the
        // settings' online_server - tests only, and still only a server on this phone or its network)
        if (ReportSend.testRun) ReportSend.testServer = getIntent().getStringExtra("svr2011_report_server");
        // (--es svr2011_test_music_import <path>[|<path>...], with svr2011_test: those files copied into Music as a
        // pick on the Movies & music tab would - MusicPage)
        String musicImport = getIntent().getStringExtra("svr2011_test_music_import");
        if (ReportSend.testRun && musicImport != null && !musicImport.isEmpty())
            music.importAll(java.util.Arrays.asList(musicImport.split("\\|")));
        if (getIntent().getBooleanExtra("mm_report", false)) content.post(() -> ModMakerReport.show(this));
        String reportSend = getIntent().getStringExtra("report_send");
        if (reportSend != null) ReportForm.testSend(this, new java.io.File(reportSend));
        // The shaders from this APK into the game folder (when it's newer).
        if (InstallActivity.installed()) background(() -> Shaders.install(this), null);
        if (getPreferences(MODE_PRIVATE).getBoolean("check_updates", true)) checkUpdates(false);
        // A mod's only copy left in Mods/.old-<Kind>-<id> by an install that stopped half-way: put back first
        // (JunkFiles.oldsBack; the PC launcher's olds_clear), then the mods that come with the port, once for each
        // app version (BundledMods).
        if (InstallActivity.installed()) {
            java.io.File modsDir = new java.io.File(InstallActivity.gameFolder(), "Mods");
            JunkFiles.oldsBack(modsDir, said -> ModsPage.installLog(modsDir, said));
        }
        BundledMods.atStart(this);
        ModsPage.entranceCheckAtStart(this);   // (once: mods installed before the entrance check - report 85741e)
        // Edge to edge (Android 15+): keep clear of the status and navigation bars
        // and the camera cut-out.
        if (android.os.Build.VERSION.SDK_INT >= 30) root.setOnApplyWindowInsetsListener((v, insets) -> {
            android.graphics.Insets bars = insets.getInsets(android.view.WindowInsets.Type.systemBars()
                | android.view.WindowInsets.Type.displayCutout());
            v.setPadding(bars.left, bars.top, bars.right, bars.bottom);
            return android.view.WindowInsets.CONSUMED;
        });
        setContentView(root);
    }

    @Override
    protected void onResume() {
        super.onResume();
        // (the game's GRAPHICS page may have changed settings meanwhile)
        settings_.load();
        refresh();
        lowStartResolution();
        if (drivers_ != null) {
            drivers_.checkCrash();
            drivers_.offerBuiltIn();  // (Adreno 710/720/722: once)
        }
    }

    static final String kSite = "github.com/KaikoClanworth1/wwe-svr2011-pc";

    // Who made it and where it's free (above every tab): the link opens the
    // GitHub page in the browser.
    TextView credit() {
        String s = "Launcher - Version " + versionName() + " - By KaikoClanworth - Download free at " + kSite;
        android.text.SpannableString span = new android.text.SpannableString(s);
        int at = s.indexOf(kSite);
        span.setSpan(new android.text.style.URLSpan("https://" + kSite), at, at + kSite.length(),
            android.text.Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        TextView t = text("", 13, kDim);
        t.setText(span);
        t.setLinkTextColor(kText);
        t.setMovementMethod(android.text.method.LinkMovementMethod.getInstance());
        return t;
    }

    String versionName() {
        try {
            PackageInfo info = getPackageManager().getPackageInfo(getPackageName(), 0);
            return info.versionName;
        } catch (Exception e) {
            return "?";
        }
    }

    // ── shared by the pages ──────────────────────────────────────────────

    void status(String s) { status_.setText(s); }

    // Something that changes the saves: not while the game has them open.
    boolean gameClosed() {
        if (!GameActivity.running) return true;
        status("Close the game first: it keeps its save files open while it runs.");
        return false;
    }

    void confirm(String message, String action, Runnable onYes) {
        new AlertDialog.Builder(this, AlertDialog.THEME_DEVICE_DEFAULT_DARK)
            .setMessage(message)
            .setPositiveButton(action, (d, w) -> onYes.run())
            .setNegativeButton("Cancel", null)
            .show();
    }

    // The system file picker and other activities' results, by request code.
    interface Result { void run(int resultCode, Intent data); }
    private final java.util.Map<Integer, Result> results_ = new java.util.HashMap<>();
    private int nextRequest_ = 1000;

    void startForResult(Intent intent, Result onResult) {
        int code = nextRequest_++;
        results_.put(code, onResult);
        try {
            startActivityForResult(intent, code);
        } catch (Exception e) {
            results_.remove(code);
            status("Could not open the file picker: " + e.getMessage());
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        Result r = results_.remove(requestCode);
        if (r != null) r.run(resultCode, data);
        else super.onActivityResult(requestCode, resultCode, data);
    }

    // Work off the UI thread, then `done` on it. (jobs(): how many run - Remove junk files waits for none: what an
    // install or a download has half done looks like junk)
    private final java.util.concurrent.atomic.AtomicInteger jobs_ = new java.util.concurrent.atomic.AtomicInteger();
    int jobs() { return jobs_.get(); }
    void background(Runnable work, Runnable done) {
        jobs_.incrementAndGet();
        new Thread(() -> {
            try {
                work.run();
            } finally {
                jobs_.decrementAndGet();
            }
            if (done != null) runOnUiThread(done);
        }, "launcher").start();
    }

    LinearLayout.LayoutParams fullWidth(int topMargin) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(topMargin);
        return lp;
    }

    // Two buttons side by side.
    LinearLayout pair(Button a, Button b) {
        LinearLayout r = new LinearLayout(this);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1);
        lp.rightMargin = dp(6);
        r.addView(a, lp);
        LinearLayout.LayoutParams lp2 = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1);
        lp2.leftMargin = dp(6);
        r.addView(b, lp2);
        return r;
    }

    // ── building blocks ──────────────────────────────────────────────────

    TextView text(String s, float sp, int color) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        return t;
    }

    GradientDrawable rounded(int color, float radius) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(color);
        d.setCornerRadius(dp(radius));
        return d;
    }

    Button button(String label, int color) {
        Button b = new Button(this);
        b.setText(label);
        b.setAllCaps(false);
        b.setTextColor(Color.WHITE);
        b.setTextSize(16);
        b.setBackground(rounded(color, 10));
        b.setMinHeight(dp(52));
        return b;
    }

    // A page: a scrolling column of cards.
    LinearLayout column() {
        LinearLayout c = new LinearLayout(this);
        c.setOrientation(LinearLayout.VERTICAL);
        c.setPadding(dp(16), dp(12), dp(16), dp(16));
        return c;
    }

    LinearLayout card(LinearLayout column, String heading) {
        TextView h = text(heading.toUpperCase(), 12, kDim);
        h.setTypeface(Typeface.DEFAULT_BOLD);
        h.setLetterSpacing(0.08f);
        h.setPadding(dp(4), dp(10), 0, dp(6));
        column.addView(h);
        LinearLayout c = new LinearLayout(this);
        c.setOrientation(LinearLayout.VERTICAL);
        c.setBackground(rounded(kCard, 12));
        c.setPadding(dp(14), dp(4), dp(14), dp(4));
        column.addView(c);
        return c;
    }

    // A row: the label (and a hint under it) with a control at the right.
    void row(LinearLayout card, String label, String hint, View control) {
        LinearLayout r = new LinearLayout(this);
        r.setGravity(Gravity.CENTER_VERTICAL);
        r.setMinimumHeight(dp(56));
        r.setPadding(0, dp(6), 0, dp(6));
        LinearLayout texts = new LinearLayout(this);
        texts.setOrientation(LinearLayout.VERTICAL);
        texts.addView(text(label, 16, kText));
        if (hint != null) texts.addView(text(hint, 12, kDim));
        r.addView(texts, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        r.addView(control);
        if (card.getChildCount() > 0) {
            View sep = new View(this);
            sep.setBackgroundColor(kLine);
            card.addView(sep, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 1));
        }
        card.addView(r);
    }

    void addPage(LinearLayout tabRow, FrameLayout content, String name, View page) {
        addPage(tabRow, content, name, page, null);
    }

    void addPage(LinearLayout tabRow, FrameLayout content, String name, View page, Runnable onShow) {
        names_.add(name);
        onShow_.add(onShow);
        final int index = tabs_.size();
        Button tab = new Button(this);
        tab.setText(name);
        tab.setAllCaps(false);
        tab.setTextSize(15);
        tab.setBackgroundColor(Color.TRANSPARENT);
        tab.setMinHeight(dp(48));
        tab.setPadding(dp(16), 0, dp(16), 0);
        tab.setOnClickListener(v -> select(index));
        tabRow.addView(tab);
        tabs_.add(tab);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(page);
        content.addView(scroll);
        pages_.add(scroll);
    }

    // The Online page (a report / idea form's Sign in: 2.2.1 sends come from an online account).
    void goOnline() { select(Math.max(0, names_.indexOf("Online"))); }

    void select(int index) {
        for (int i = 0; i < tabs_.size(); i++) {
            boolean on = i == index;
            tabs_.get(i).setTextColor(on ? Color.WHITE : kDim);
            tabs_.get(i).setTypeface(on ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
            tabs_.get(i).setBackground(on ? underline() : null);
            pages_.get(i).setVisibility(on ? View.VISIBLE : View.GONE);
        }
        // The chosen tab centred in the tab bar (its neighbours show there are more).
        Button tab = tabs_.get(index);
        HorizontalScrollView bar = (HorizontalScrollView) tab.getParent().getParent();
        bar.post(() -> bar.smoothScrollTo(tab.getLeft() + tab.getWidth() / 2 - bar.getWidth() / 2, 0));
        if (onShow_.get(index) != null) onShow_.get(index).run();
    }

    android.graphics.drawable.Drawable underline() {
        GradientDrawable d = new GradientDrawable();
        d.setColor(Color.TRANSPARENT);
        android.graphics.drawable.LayerDrawable l = new android.graphics.drawable.LayerDrawable(
            new android.graphics.drawable.Drawable[] {d, new android.graphics.drawable.ColorDrawable(kRed)});
        l.setLayerInset(1, dp(12), dp(44), dp(12), 0);
        return l;
    }

    void saved(String what) {
        if (loading_) return;
        status_.setText(settings_.save() ? what + " saved." : "Could not save the settings.");
        // (the presets: CUSTOM as soon as a row of theirs is moved by hand)
        loading_ = true;
        for (Refresh r : derived_) r.run();
        loading_ = false;
    }

    // ── Play ─────────────────────────────────────────────────────────────

    View playPage() {
        LinearLayout c = column();
        LinearLayout about = card(c, "Game");
        TextView desc = text("The PC port of the 2010 Xbox 360 game, statically recompiled from the original "
            + "game code — on your phone.", 15, kText);
        desc.setPadding(0, dp(10), 0, dp(6));
        about.addView(desc);
        TextView folder = text("Game folder: games/" + InstallActivity.kFolderName, 13, kDim);
        folder.setPadding(0, 0, 0, dp(10));
        about.addView(folder);

        Button play = button("Play", kRed);
        play.setTextSize(22);
        play.setTypeface(Typeface.DEFAULT_BOLD);
        play.setMinHeight(dp(72));
        play.setOnClickListener(v -> play());
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(18);
        c.addView(play, lp);

        // Report a problem: what happened (ReportForm), sent to the online server
        // with the logs, crash reports, settings, a recorded match and pictures.
        Button report = button("Report a problem…", kBackground);
        report.setOnClickListener(v -> ReportForm.show(this));
        LinearLayout.LayoutParams rp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.WRAP_CONTENT);
        rp.topMargin = dp(10);
        c.addView(report, rp);
        // My reports: the ones sent and what became of them (fixed, a question to answer - ReportsList).
        Button mine = button("My reports", kBackground);
        mine.setOnClickListener(v -> ReportsList.show(this));
        c.addView(mine, fullWidth(8));
        // My suggestions: send an idea, and our answers (Sure / No / Done in - SuggestionsList).
        Button ideas = button("My suggestions", kBackground);
        ideas.setOnClickListener(v -> SuggestionsList.show(this));
        c.addView(ideas, fullWidth(8));

        TextView tips = text("Play with a controller or the on-screen touch controls (Settings → Touch "
            + "controls). Display options are also in game: MY WWE → Options → Graphics.", 13, kDim);
        tips.setPadding(dp(4), dp(14), dp(4), 0);
        c.addView(tips);

        // Updates (as the PC launcher's Play tab).
        LinearLayout up = card(c, "Updates");
        updateText_ = text("Version " + versionName() + ".", 15, kText);
        updateText_.setPadding(0, dp(12), 0, dp(6));
        up.addView(updateText_);
        updateProgress_ = new android.widget.ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        updateProgress_.setMax(1000);
        updateProgress_.setVisibility(View.GONE);
        updateProgress_.setProgressTintList(android.content.res.ColorStateList.valueOf(kRed));
        up.addView(updateProgress_);
        Button check = button("Check for updates", kBackground);
        check.setOnClickListener(v -> checkUpdates(true));
        updateButton_ = button("Download and install", kRed);
        updateButton_.setVisibility(View.GONE);
        updateButton_.setOnClickListener(v -> applyUpdate());
        up.addView(check, fullWidth(6));
        up.addView(updateButton_, fullWidth(8));
        Switch auto = new Switch(this);
        auto.setChecked(getPreferences(MODE_PRIVATE).getBoolean("check_updates", true));
        auto.setOnCheckedChangeListener((b, on) -> getPreferences(MODE_PRIVATE).edit().putBoolean("check_updates", on).apply());
        int[][] states = {{android.R.attr.state_checked}, {}};
        auto.setThumbTintList(new android.content.res.ColorStateList(states, new int[] {kRed, 0xFFB0B0B8}));
        auto.setTrackTintList(new android.content.res.ColorStateList(states, new int[] {0x88C8102E, 0xFF4A4A54}));
        row(up, "Check when the launcher opens", null, auto);

        // Remove junk files (JunkPage): old mods and what older versions left, deleted after one question.
        LinearLayout storage = card(c, "Storage");
        TextView junkText = text("Old copies of mods, half-finished downloads, old logs and what older versions left behind. "
            + "It shows the list first; saves, Created Superstars, your music and movies and settings are never touched.", 13, kDim);
        junkText.setPadding(0, dp(10), 0, dp(4));
        storage.addView(junkText);
        Button junk = button("Remove junk files…", kBackground);
        junk.setOnClickListener(v -> JunkPage.show(this));
        storage.addView(junk, fullWidth(6));
        return c;
    }

    // ── updates ──

    private TextView updateText_;
    private Button updateButton_;
    private android.widget.ProgressBar updateProgress_;
    private Updater.Release release_;
    private final java.util.concurrent.atomic.AtomicBoolean updateCancel_ = new java.util.concurrent.atomic.AtomicBoolean();
    private boolean updating_;
    boolean updating() { return updating_; }

    void checkUpdates(boolean asked) {
        updateText_.setText("Checking for updates\u2026");
        final Updater.Release[] rel = new Updater.Release[1];
        final String[] err = new String[1];
        background(() -> {
            try {
                rel[0] = Updater.latest();
            } catch (Exception e) {
                err[0] = e.getMessage();
            }
        }, () -> {
            String mine = versionName();
            if (err[0] != null) {
                updateText_.setText("Version " + mine + ". Couldn't check for updates: " + err[0] + ".");
            } else if (rel[0] == null || !Updater.newer(rel[0].version, mine) || rel[0].assetUrl == null) {
                updateText_.setText("Version " + mine + " \u2014 the newest.");
                updateButton_.setVisibility(View.GONE);
            } else {
                release_ = rel[0];
                updateText_.setText("Version " + rel[0].version + " is out (you have " + mine + ")"
                    + (rel[0].prerelease ? ", a pre-release" : "") + ".");
                updateButton_.setVisibility(View.VISIBLE);
                if (!asked) status("An update is out: Play tab \u2192 Download and install.");
            }
        });
    }

    void applyUpdate() {
        if (release_ == null || updating_) return;
        Updater.Release rel = release_;
        String size = rel.assetSize > 0 ? " (" + FileOps.human(rel.assetSize) + ")" : "";
        confirm("Download version " + rel.version + size + " and install it? Android asks you to confirm; your "
            + "saves and settings stay.", "Download", () -> {
            updating_ = true;
            updateCancel_.set(false);
            updateProgress_.setProgress(0);
            updateProgress_.setVisibility(View.VISIBLE);
            final String[] err = new String[1];
            background(() -> {
                try {
                    java.io.File apk = Updater.download(this, rel, (done, total) -> runOnUiThread(() -> {
                        if (total > 0) updateProgress_.setProgress((int) (done * 1000 / total));
                        updateText_.setText("Downloading\u2026 " + FileOps.human(done)
                            + (total > 0 ? " of " + FileOps.human(total) : ""));
                    }), updateCancel_);
                    Updater.install(this, apk);
                } catch (Exception e) {
                    err[0] = e.getMessage();
                }
            }, () -> {
                updating_ = false;
                updateProgress_.setVisibility(View.GONE);
                updateText_.setText(err[0] != null ? "The update failed: " + err[0] + "." : "Installing version "
                    + rel.version + "\u2026");
            });
        });
    }

    // The package installer's answers (Updater.install).
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        if (intent.getBooleanExtra("mm_report", false)) {   // (the Mod Maker's report, the launcher already open)
            ModMakerReport.show(this);
            return;
        }
        if (!Updater.kInstallAction.equals(intent.getAction())) return;
        int st = intent.getIntExtra(android.content.pm.PackageInstaller.EXTRA_STATUS, -999);
        if (st == android.content.pm.PackageInstaller.STATUS_PENDING_USER_ACTION) {
            Intent confirm = intent.getParcelableExtra(Intent.EXTRA_INTENT);
            if (confirm != null) startActivity(confirm);
        } else if (st != android.content.pm.PackageInstaller.STATUS_SUCCESS) {
            String msg = intent.getStringExtra(android.content.pm.PackageInstaller.EXTRA_STATUS_MESSAGE);
            updateText_.setText("The update wasn't installed" + (msg != null ? ": " + msg : "") + ".");
        }
    }

    void play() {
        if (!InstallActivity.installed()) {
            String incomplete = InstallActivity.incompleteText();
            status_.setText(incomplete != null ? incomplete : "The game isn't installed.");
            startActivity(new Intent(this, InstallActivity.class));
            return;
        }
        if (drivers_ != null && !drivers_.readyToPlay(this::play)) return;  // (Mali: alpha mode first)
        settings_.save();
        String clash = ModsPage.attireGuard(null);  // (two attire mods on one attire: the newer one moves)
        if (!clash.isEmpty()) {
            new android.app.AlertDialog.Builder(this).setTitle("Attire mods").setMessage(clash)
                .setPositiveButton("Play", (dl, w) -> startActivity(new Intent(this, GameActivity.class)))
                .setNegativeButton("Not now", null).show();
            return;
        }
        startActivity(new Intent(this, GameActivity.class));
    }

    // ── Settings ─────────────────────────────────────────────────────────

    interface Refresh { void run(); }
    private final List<Refresh> refreshers_ = new ArrayList<>();
    // (the rows worked out from other rows - pick: read again after every save)
    private final List<Refresh> derived_ = new ArrayList<>();

    void refresh() {
        loading_ = true;
        for (Refresh r : refreshers_) r.run();
        loading_ = false;
    }

    // Texture packs (src/native/texture_packs.h): folders in the game folder's
    // "Texture Packs" with PNG / DDS files named after the game's textures.
    // Switched-on packs are used from the next start, in the order they were
    // switched on (the first wins); "Dump textures" is for pack makers.
    void texturePacks(LinearLayout column) {
        LinearLayout card = card(column, "Texture packs");
        File dir = new File(InstallActivity.gameFolder(), "Texture Packs");
        String[] found = dir.list((d, name) -> new File(d, name).isDirectory() && !name.startsWith("."));
        List<String> names = new ArrayList<>();
        if (found != null) for (String n : found) names.add(n);
        java.util.Collections.sort(names, String.CASE_INSENSITIVE_ORDER);
        if (names.isEmpty()) {
            TextView t = text("Copy pack folders into games/WWE SmackDown vs. Raw 2011/Texture Packs, then switch "
                + "them on here. They replace the game's textures, at any resolution.", 13, kDim);
            t.setPadding(0, dp(10), 0, dp(10));
            card.addView(t);
        }
        for (String name : names) {
            Switch s = new Switch(this);
            int[][] states = {{android.R.attr.state_checked}, {}};
            s.setThumbTintList(new android.content.res.ColorStateList(states, new int[] {kRed, 0xFFB0B0B8}));
            s.setTrackTintList(new android.content.res.ColorStateList(states, new int[] {0x88C8102E, 0xFF4A4A54}));
            s.setOnCheckedChangeListener((b, on) -> {
                if (loading_) return;
                List<String> list = enabledPacks();
                list.remove(name);
                if (on) list.add(name);
                settings_.setString("native_texture_packs", String.join(";", list));
                saved(name);
            });
            refreshers_.add(() -> s.setChecked(enabledPacks().contains(name)));
            row(card, name, null, s);
        }
        toggle(card, "Dump textures", "For pack makers: the game writes the textures it shows to Texture Dumps "
            + "(PNG, named after the game's textures)", "native_dump_textures", false);
    }

    List<String> enabledPacks() {
        List<String> list = new ArrayList<>();
        for (String n : settings_.getString("native_texture_packs", "").split(";")) {
            n = n.trim();
            if (!n.isEmpty() && !list.contains(n)) list.add(n);
        }
        return list;
    }

    // An on/off setting.
    Switch toggle(LinearLayout card, String label, String hint, String key, boolean fallback) {
        return toggle(card, label, hint, key, fallback, null, null);
    }

    // warn_on: a warning to confirm each time it's switched on (Turn on / Cancel; Cancel leaves it off); also_on:
    // what else Turn on does (without warn_on: what else switching it on does).
    Switch toggle(LinearLayout card, String label, String hint, String key, boolean fallback, String warn_on,
                  Runnable also_on) {
        Switch s = new Switch(this);
        // (the theme's own colours left an "on" switch nearly invisible on the dark cards)
        int[][] states = {{android.R.attr.state_checked}, {}};
        s.setThumbTintList(new android.content.res.ColorStateList(states, new int[] {kRed, 0xFFB0B0B8}));
        s.setTrackTintList(new android.content.res.ColorStateList(states, new int[] {0x88C8102E, 0xFF4A4A54}));
        s.setOnCheckedChangeListener((b, on) -> {
            if (loading_ || on == settings_.getBool(key, fallback)) return;
            if (on && warn_on != null) {
                final boolean[] yes = {false};
                new AlertDialog.Builder(this, AlertDialog.THEME_DEVICE_DEFAULT_DARK)
                    .setTitle("\uD83E\uDDEA Experimental").setMessage(warn_on)
                    .setPositiveButton("Turn on", (dlg, w) -> {
                        yes[0] = true;
                        settings_.setBool(key, true);
                        if (also_on != null) also_on.run();
                        saved(label);
                    })
                    .setNegativeButton("Cancel", null)
                    .setOnDismissListener(dlg -> {
                        if (!yes[0]) s.setChecked(false);
                    })
                    .show();
                return;
            }
            settings_.setBool(key, on);
            saved(label);
            if (on && also_on != null) also_on.run();
            if (warn_on != null) refresh();  // (what Turn on locked - big_roster's per-mod switch - unlocks again)
        });
        refreshers_.add(() -> s.setChecked(settings_.getBool(key, fallback)));
        row(card, label, hint, s);
        return s;
    }

    // A choice between labelled values (strings saved quoted, or numbers).
    void choice(LinearLayout card, String label, String hint, String key, String[] labels, String[] values,
                boolean quoted, String fallback) {
        Spinner sp = new Spinner(this, Spinner.MODE_DROPDOWN);
        ArrayAdapter<String> a = new ArrayAdapter<String>(this, android.R.layout.simple_spinner_item, labels) {
            @Override
            public View getView(int position, View convertView, ViewGroup parent) {
                TextView t = (TextView) super.getView(position, convertView, parent);
                t.setTextColor(kText);
                t.setTextSize(15);
                return t;
            }
        };
        a.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        sp.setAdapter(a);
        // (a spinner also reports layouts - its first, the launcher coming back in another
        // orientation: only the player's own choice is saved)
        final boolean[] touched = {false};
        sp.setOnTouchListener((v, e) -> {
            touched[0] = true;
            return false;
        });
        sp.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                if (loading_ || !touched[0] || values[position].equals(current(key, fallback))) return;
                // ("1@0.5": below 720p - native_render_scale, the in-game 360P / 480P)
                String[] low = values[position].split("@");
                String[] v = low[0].split(":");
                if (quoted) settings_.setString(key, values[position]);
                else settings_.setInt(key, Integer.parseInt(v[0]));
                // (the in-game 900P / 1080P choice would win over this one: graphics_page.cpp)
                if (key.equals("native_max_scale")) {
                    settings_.setInt("native_scene_height", v.length > 1 ? Integer.parseInt(v[1]) : 0);
                    settings_.setDouble("native_render_scale", low.length > 1 ? Double.parseDouble(low[1]) : 1.0);
                }
                saved(label);
            }

            @Override
            public void onNothingSelected(AdapterView<?> parent) {}
        });
        refreshers_.add(() -> {
            String v = current(key, fallback);
            int index = 0;
            for (int i = 0; i < values.length; i++) if (values[i].equals(v)) index = i;
            sp.setSelection(index, false);
            sp.requestLayout();  // (as pick: a longer label than the one measured was cut off)
        });
        row(card, label, hint, sp);
    }

    // A choice worked out from more than one setting (ANTI-ALIASING, SHADOW QUALITY, the presets): which label fits
    // the settings now, and what choosing a label writes. The whole page is read again afterwards.
    interface Index { int now(); }
    interface Pick { void set(int index); }

    void pick(LinearLayout card, String label, String hint, String[] labels, Index index, Pick pick) {
        Spinner sp = new Spinner(this, Spinner.MODE_DROPDOWN);
        ArrayAdapter<String> a = new ArrayAdapter<String>(this, android.R.layout.simple_spinner_item, labels) {
            @Override
            public View getView(int position, View convertView, ViewGroup parent) {
                TextView t = (TextView) super.getView(position, convertView, parent);
                t.setTextColor(kText);
                t.setTextSize(15);
                return t;
            }
        };
        a.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        sp.setAdapter(a);
        final boolean[] touched = {false};  // (as choice: only the player's own choice is saved)
        sp.setOnTouchListener((v, e) -> {
            touched[0] = true;
            return false;
        });
        sp.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                if (loading_ || !touched[0] || position == index.now()) return;
                pick.set(position);
                saved(label);
                refresh();  // (a preset moves other rows; CUSTOM chosen by hand goes back to what fits)
            }

            @Override
            public void onNothingSelected(AdapterView<?> parent) {}
        });
        Refresh r = () -> {
            sp.setSelection(Math.max(0, Math.min(labels.length - 1, index.now())), false);
            sp.requestLayout();  // (a longer label set by a preset was cut off: "Leger" - Fold, 23 Nov)
        };
        refreshers_.add(r);
        derived_.add(r);
        row(card, label, hint, sp);
    }

    // ANTI-ALIASING (graphics_page.cpp): native_aa 1 off, 2-4; 0 / not set: the older native_2x_msaa (on = 2x).
    int aaLevel() {
        int aa = settings_.getInt("native_aa", 0);
        if (aa > 0) return Math.min(aa, 4);
        return settings_.getBool("native_2x_msaa", true) ? 2 : 1;
    }

    void setAa(int level) {
        settings_.setInt("native_aa", level);
        settings_.setBool("native_2x_msaa", level >= 2);
    }

    // SHADOW QUALITY: 0 OFF (native_shadows false), 1-3 LOW / MEDIUM / HIGH (native_shadow_size 0.25 / 0.5 / 1).
    int shadowLevel() {
        if (!settings_.getBool("native_shadows", true)) return 0;
        double size = 1.0;
        try {
            size = Double.parseDouble(settings_.getString("native_shadow_size", "1.0"));
        } catch (NumberFormatException e) {
            // (unreadable: the default, HIGH)
        }
        return size < 0.375 ? 1 : size < 0.75 ? 2 : 3;
    }

    void setShadows(int level) {
        settings_.setBool("native_shadows", level > 0);
        if (level > 0) settings_.setDouble("native_shadow_size", level == 1 ? 0.25 : level == 2 ? 0.5 : 1.0);
    }

    // UPSCALING: 0 off, 1-4 FSR 1 ultra quality .. performance (native_upscale_quality 0-3). FSR 2 / DLSS are the
    // PC's; a file saying so reads as FSR 1 here, as the game falls back to it.
    int upscaleLevel() {
        if ("off".equals(settings_.getString("native_upscale", "off"))) return 0;
        return 1 + Math.max(0, Math.min(3, settings_.getInt("native_upscale_quality", 0)));
    }

    void setUpscale(int level) {
        settings_.setString("native_upscale", level == 0 ? "off" : "fsr1");
        if (level > 0) settings_.setInt("native_upscale_quality", level - 1);
    }

    // The game's ADV. GRAPHICS -> PRESET for phones (graphics_page.cpp kPresets: MALI, SNAPDRAGON): crowd, shadows,
    // effect detail, textures, render resolution, anti-aliasing, frame rate - and upscaling off.
    static final String[][] kPresets = {
        // crowd, shadows, textures, resolution, frame rate
        {"off", "0", "low", "1@0.5", "30"},
        {"on", "3", "high", "1", "60"},
    };

    int graphicsPreset() {
        for (int i = 0; i < kPresets.length; i++) {
            String[] p = kPresets[i];
            if (settings_.getString("arena_crowd", "auto").equals(p[0]) && shadowLevel() == Integer.parseInt(p[1])
                && !settings_.getBool("native_scale_effects", false)
                && settings_.getString("native_texture_quality", "high").equals(p[2])
                && current("native_max_scale", "4").equals(p[3]) && aaLevel() == 1
                && settings_.getString("frame_rate", "60").equals(p[4]) && upscaleLevel() == 0) return i + 1;
        }
        return 0;  // (CUSTOM)
    }

    void setGraphicsPreset(int index) {
        if (index < 1 || index > kPresets.length) return;
        String[] p = kPresets[index - 1];
        settings_.setString("arena_crowd", p[0]);
        setShadows(Integer.parseInt(p[1]));
        settings_.setBool("native_scale_effects", false);
        settings_.setString("native_texture_quality", p[2]);
        String[] low = p[3].split("@");
        settings_.setInt("native_max_scale", Integer.parseInt(low[0]));
        settings_.setInt("native_scene_height", 0);
        settings_.setDouble("native_render_scale", low.length > 1 ? Double.parseDouble(low[1]) : 1.0);
        setAa(1);
        settings_.setInt("frame_rate", Integer.parseInt(p[4]));
        setUpscale(0);
    }

    // The game's OPTIONS -> CPU (cpu_difficulty.cpp): -1 AUTO each; LEGEND+ is 200 %, 10, LEGEND x 3.
    static final String[] kCpuKeys = {"cpu_reversal_chance", "cpu_reversal_rates", "cpu_damage_level",
        "cpu_pin_level", "cpu_momentum_level"};
    static final int[] kLegendPlus = {200, 10, 3, 3, 3};

    int cpuPreset() {
        boolean auto = true, legend = true;
        for (int i = 0; i < kCpuKeys.length; i++) {
            int v = settings_.getInt(kCpuKeys[i], -1);
            auto &= v < 0;
            legend &= v == kLegendPlus[i];
        }
        return auto ? 0 : legend ? 1 : 2;  // (AUTO, LEGEND+, CUSTOM)
    }

    void setCpuPreset(int index) {
        if (index > 1) return;
        for (int i = 0; i < kCpuKeys.length; i++) settings_.setInt(kCpuKeys[i], index == 1 ? kLegendPlus[i] : -1);
    }

    // The game's AI rows (cpu_smart.cpp): -1 AUTO, 0 the game's own, 1-10.
    static final String[] kAiKeys = {"cpu_ai_aggression", "cpu_ai_moves", "cpu_ai_finishers", "cpu_ai_pins",
        "cpu_ai_kickouts", "cpu_ai_weapons", "cpu_ai_ringout", "cpu_ai_reads"};
    static final int[] kAiPresets = {-1, 10, 0};  // (AUTO, SMART AI, ORIGINAL)

    int aiPreset() {
        for (int p = 0; p < kAiPresets.length; p++) {
            boolean all = true;
            for (String key : kAiKeys) all &= settings_.getInt(key, -1) == kAiPresets[p];
            if (all) return p;
        }
        return kAiPresets.length;  // (CUSTOM)
    }

    void setAiPreset(int index) {
        if (index >= kAiPresets.length) return;
        for (String key : kAiKeys) settings_.setInt(key, kAiPresets[index]);
    }

    // The game's OPTIONS -> CPU tab.
    void cpuCard(LinearLayout c) {
        LinearLayout cpu = card(c, "CPU");
        pick(cpu, "Preset", "Auto: as the match's difficulty. Legend+: every row below at its hardest",
            new String[] {"Auto", "Legend+", "Custom"}, this::cpuPreset, this::setCpuPreset);
        String[] chance = new String[22], chance_values = new String[22];
        chance[0] = "Auto";
        chance_values[0] = "-1";
        for (int i = 0; i <= 20; i++) {
            chance[i + 1] = (i * 10) + "%";
            chance_values[i + 1] = Integer.toString(i * 10);
        }
        choice(cpu, "CPU reversal chance", "How often the CPU reverses your moves (Auto: Easy 30%, Normal 55%, Hard "
            + "80%, Legend 100%)", "cpu_reversal_chance", chance, chance_values, false, "-1");
        String[] rates = new String[12], rate_values = new String[12];
        rates[0] = "Auto";
        rate_values[0] = "-1";
        for (int i = 0; i <= 10; i++) {
            rates[i + 1] = Integer.toString(i);
            rate_values[i + 1] = Integer.toString(i);
        }
        choice(cpu, "CPU reversal rates", "The game's A.I. reversal balancing sliders, all kinds at once (Auto: its own)",
            "cpu_reversal_rates", rates, rate_values, false, "-1");
        String[] levels = {"Auto", "Easy", "Normal", "Hard", "Legend"};
        String[] level_values = {"-1", "0", "1", "2", "3"};
        choice(cpu, "Damage", "Damage as on this difficulty", "cpu_damage_level", levels, level_values, false, "-1");
        choice(cpu, "Reversal window", "How long a reversal press counts, as on this difficulty", "cpu_pin_level", levels,
            level_values, false, "-1");
        choice(cpu, "Momentum", "Momentum and stamina rates as on this difficulty", "cpu_momentum_level", levels,
            level_values, false, "-1");
        // (src/infinite_finishers.cpp: the game's OPTIONS -> CPU -> INFINITE FINISHERS - offline matches only)
        toggle(cpu, "Infinite finishers", "A finisher doesn't use the momentum meter up: with it full, keep doing "
            + "finishers (offline matches)", "infinite_finishers", false);
        // (src/match_types.cpp: title_belt_weapon)
        toggle(cpu, "Title belt at ringside", "Title matches: a title belt lies by the ringside bell - a weapon to "
            + "pick up (offline matches)", "title_belt_weapon", true);
        // (src/cpu_smart.cpp: PIN BAR BY DAMAGE, then the SMART AI rows - the same keys and values as the game's page)
        String[] bar = new String[11], bar_values = new String[11];
        bar[0] = "Off";
        bar_values[0] = "0";
        String[] ai = new String[12], ai_values = new String[12];
        ai[0] = "Auto";
        ai_values[0] = "-1";
        ai[1] = "Off";
        ai_values[1] = "0";
        for (int i = 1; i <= 10; i++) {
            bar[i] = Integer.toString(i);
            bar_values[i] = Integer.toString(i);
            ai[i + 1] = Integer.toString(i);
            ai_values[i + 1] = Integer.toString(i);
        }
        choice(cpu, "Pin bar by damage", "Your kick-out zone gets narrower the more damage you have taken (Off: the "
            + "game's own zone)", "cpu_pin_bar", bar, bar_values, false, "0");
        // (the game's AI PRESET: AUTO every row -1, SMART AI every row 10, ORIGINAL every row 0 - cpu_smart.h)
        pick(cpu, "AI preset", "Sets the AI rows below in one go. Auto: by difficulty. Smart AI: all at 10. "
            + "Original: the game's own AI", new String[] {"Auto", "Smart AI", "Original", "Custom"}, this::aiPreset,
            this::setAiPreset);
        String[][] rows = {
            {"AI: aggression", "The CPU attacks when it can instead of waiting, and taunts less", "cpu_ai_aggression"},
            {"AI: move variety", "The CPU mixes its attacks: strong grapples, combos, corner and running moves",
                "cpu_ai_moves"},
            {"AI: finishers", "The CPU builds momentum faster and sets up its signature and finisher on every "
                + "difficulty", "cpu_ai_finishers"},
            {"AI: pins", "The CPU goes for the pin when you are hurt", "cpu_ai_pins"},
            {"AI: kick-outs", "The CPU kicks out of your pins more often while it is not badly hurt", "cpu_ai_kickouts"},
            {"AI: weapons", "The CPU fetches weapons, ladders and tables more often", "cpu_ai_weapons"},
            {"AI: follows you out", "When you are outside the ring the CPU comes after you", "cpu_ai_ringout"},
            {"AI: reads your moves", "A kind of attack you keep repeating gets reversed more", "cpu_ai_reads"}};
        for (String[] r : rows)
            choice(cpu, r[0], r[1] + " (Auto: by difficulty; Off: the game's own)", r[2], ai, ai_values, false, "-1");
    }

    // A choice's value now: the render resolution with the scene height the in-game 900P / 1080P set ("2:1080").
    String current(String key, String fallback) {
        String v = settings_.getString(key, fallback);
        if (!key.equals("native_max_scale")) return v;
        int h = settings_.getInt("native_scene_height", 0);
        if (h > 0) return v + ":" + h;
        // (below 720p, as the game's GRAPHICS page reads it: the nearer of 360P / 480P)
        double res = renderScale();
        if (res > 0.0 && res < 0.99) return res < 0.58 ? "1@0.5" : "1@0.6667";
        return v;
    }

    double renderScale() {
        try {
            return Double.parseDouble(settings_.getString("native_render_scale", "1.0"));
        } catch (NumberFormatException e) {
            return 1.0;
        }
    }

    // A slow phone's first start (report 207688, Adreno 610 / 4 GB: "the GPU stopped answering" at 720p until the
    // player got in and chose 360P): the scene at 360p, once, when no resolution was ever chosen - the launcher's
    // and the game's choices raise it. Mali phones have their own mode (Drivers.setMali).
    void lowStartResolution() {
        android.content.SharedPreferences prefs = getPreferences(MODE_PRIVATE);
        if (prefs.getBoolean("low_start_res_checked", false)) return;
        String gpu = GpuInfo.renderer(this);
        if (gpu.isEmpty()) return;  // (not known yet: asked again)
        prefs.edit().putBoolean("low_start_res_checked", true).apply();
        if (settings_.get("native_render_scale") != null || settings_.get("native_max_scale") != null
            || GpuInfo.isMali(gpu)) return;
        android.app.ActivityManager.MemoryInfo mem = new android.app.ActivityManager.MemoryInfo();
        ((android.app.ActivityManager) getSystemService(ACTIVITY_SERVICE)).getMemoryInfo(mem);
        if (!slowPhone(GpuInfo.adrenoModel(gpu), mem.totalMem)) return;
        settings_.setInt("native_max_scale", 1);
        settings_.setInt("native_scene_height", 0);
        settings_.setDouble("native_render_scale", 0.5);
        settings_.save();
        refresh();
    }

    // Adreno 5xx and 610-619 (Snapdragon 4xx / 6xx / 7xx of the 720G's class and below), or 4 GB of memory or less
    // (sold as 4 GB: 3.6-3.8 GB told).
    static boolean slowPhone(int adreno, long totalMem) {
        return (adreno >= 500 && adreno < 620) || totalMem < 4400L * 1024 * 1024;
    }

    View settingsPage() {
        LinearLayout c = column();
        LinearLayout display = card(c, "Display");
        toggle(display, "Touch controls", "The on-screen controller (EDIT in game rearranges it)", "touch_controls", true);
        // (the performance overlay, fps_overlay.h: perf_overlay wins over the older show_fps)
        choice(display, "Performance", "FPS: the frame rate. Full: also the game's video memory",
               "perf_overlay", new String[] {"Off", "FPS", "Full"}, new String[] {"0", "1", "2"}, false, "1");
        choice(display, "Performance corner", "Where the performance numbers sit", "perf_overlay_corner",
               new String[] {"Top left", "Top right", "Bottom left", "Bottom right"}, new String[] {"0", "1", "2", "3"}, false, "0");
        toggle(display, "VSync", "No tearing; waits for the screen's refresh", "vsync", true);
        // (GameActivity.createSDLSurface: android_surface_lines - Mali mode picks 720p unless the player chose)
        choice(display, "Screen resolution", "Full: the screen's own. 720p / 540p: the phone stretches a smaller "
            + "picture - much less work for a slow phone's graphics chip, a little softer. From the next start",
               "android_surface_lines", new String[] {"Full", "720p", "540p"}, new String[] {"0", "720", "540"}, false, "0");
        // (frame_rate.cpp: 30 = two world updates a frame, full speed; Mali mode picks 30 unless the player chose)
        // (Galaxy A51, 30 Dec 2026: 60 held 57-59 for a first match, about 45 from the second on - heat; 30 held 30)
        choice(display, "Frame rate", "60: smooth when the phone keeps up. On slow phones (Mali) 60 runs well at "
            + "first; when the phone gets hot, it can drop to about 45. 30 stays steady",
               "frame_rate", new String[] {"60", "30"}, new String[] {"60", "30"}, false, "60");
        // (frame_rate.cpp: full_speed - the game's DISPLAY -> FULL SPEED; 30 needs it on)
        toggle(display, "Full speed", "The game keeps its normal speed when the frame rate drops (and at 30). Off: "
            + "it slows down, as the Xbox 360", "full_speed", true);
        // (fps_overlay.cpp: show_ping; port_map.cpp: p2p_port_mapping - the game's DISPLAY rows)
        toggle(display, "Online ping", "Online: the round trip to the other players, top right", "show_ping", true);
        toggle(display, "Router port (UPnP)", "Online: asks the router to open the game's port. At the next start",
            "p2p_port_mapping", true);
        // (replays.cpp: replays)
        toggle(display, "Replays", "Instant replays after finishers and at the end of a match", "replays", true);
        // (no Renderer choice: the game draws only natively; an old "off" becomes "main")
        if ("off".equals(settings_.getString("native_renderer", "main"))) {
            settings_.setString("native_renderer", "main");
            settings_.save();
        }
        choice(display, "Language", "The game's text (the commentary stays English); at the next start",
            "user_language", new String[] {"English", "Français", "Deutsch", "Español", "Italiano"},
            new String[] {"1", "4", "3", "5", "6"}, false, "1");

        // (src/pad_types.cpp: player 1's rumble on the device's own motor when the controller has none -
        // handhelds' built-in pads; a Bluetooth pad without rumble too)
        LinearLayout controls = card(c, "Controls");
        // (the game's OPTIONS -> CONTROLS -> VIBRATION: off, nothing rumbles - the device fallback below neither)
        toggle(controls, "Controller vibration", "Rumble in matches; off: no controller or device vibrates",
            "vibration", true);
        toggle(controls,"Vibrate the device when the controller can't",
            "Built-in controllers of handhelds (AYN, Retroid ...) and pads without rumble: the device vibrates instead",
            "device_vibration", true);

        LinearLayout quality = card(c, "Quality");
        // (the game's ADV. GRAPHICS -> PRESET, the phones' two)
        pick(quality, "Preset", "Sets the rows below in one go. Mali: the fastest. Snapdragon: 720p, everyone in "
            + "the seats, shadows", new String[] {"Custom", "Mali", "Snapdragon"}, this::graphicsPreset,
            this::setGraphicsPreset);
        // (above 720p: supersampling - rendered bigger, scaled down to the screen; "2:1080" is 2x with the in-game
        // 1080P's native_scene_height)
        choice(quality, "Render resolution", "The most the game renders at; lower is faster. Higher: sharper, warmer phone",
            "native_max_scale",
            new String[] {"Auto", "360p", "480p", "720p (Xbox 360)", "1080p (1.5x)", "1440p (2x)", "2160p (3x)"},
            new String[] {"4", "1@0.5", "1@0.6667", "1", "2:1080", "2", "3"}, false, "4");
        // (the game's GRAPHICS -> ANTI-ALIASING: supersampling, that many times the screen a side)
        pick(quality, "Anti-aliasing", "Smoother edges; each step is slower and warmer",
            new String[] {"Off", "2x", "3x", "4x"}, () -> aaLevel() - 1, i -> setAa(i + 1));
        // (the game's GRAPHICS -> UPSCALING: AMD FSR 1 - the scene rendered smaller than the screen, scaled up
        // edge-adaptively and sharpened, in place of the render resolution)
        // (short labels: the row's text kept only a narrow column beside "FSR 1 Ultra quality (77%)" - Fold, 23 Nov)
        pick(quality, "Upscaling (FSR 1)", "Renders below the screen's resolution and sharpens - faster. Takes the "
            + "place of the render resolution. Ultra quality 77% of the screen ... Performance 50%",
            new String[] {"Off", "Ultra quality", "Quality", "Balanced", "Performance"}, this::upscaleLevel,
            this::setUpscale);
        choice(quality, "Textures", "Lower: big textures at half / a quarter size - less memory, faster loading",
            "native_texture_quality", new String[] {"High", "Medium", "Low"},
            new String[] {"high", "medium", "low"}, true, "high");
        // (the game's ADV. GRAPHICS -> CROWD DENSITY: arena_crowd - auto: off in Mali mode, else everyone; read at the start)
        choice(quality, "Crowd", "The people in the seats. Fewer: faster on slow phones (Quarter, Low). At the next start",
            "arena_crowd", new String[] {"Automatic", "High (everyone)", "Medium (about half)", "Quarter (about a quarter)",
            "Low (empty seats)"}, new String[] {"auto", "on", "medium", "quarter", "off"}, true, "auto");
        // (the game's ADV. GRAPHICS -> SHADOW QUALITY: native_shadows, native_shadow_size)
        pick(quality, "Shadow quality", "The real-time shadows. Lower: blurrier and cheaper. Off: none, fewer draws",
            new String[] {"Off", "Low", "Medium", "High"}, this::shadowLevel, this::setShadows);
        // (the game's ADV. GRAPHICS -> EFFECT DETAIL)
        toggle(quality, "Effect detail: high", "Shadows, reflections and glow at the render resolution (off: the "
            + "console's, faster)", "native_scale_effects", false);
        // (the game's GRAPHICS -> ARENA BRIGHTNESS: arena_brightness, 50-200 %)
        String[] light = new String[16], light_values = new String[16];
        for (int i = 0; i < 16; i++) {
            light_values[i] = Integer.toString(50 + 10 * i);
            light[i] = light_values[i] + "%";
        }
        choice(quality, "Arena light", "The arenas' lights in matches (100%: the game's own)", "arena_brightness",
            light, light_values, false, "100");
        // (native/textures.cpp: native_mat_fix - the game's GRAPHICS -> RING MAT, SMOOTH / ORIGINAL)
        toggle(quality, "Ring mat: smooth", "Off: the original mat texture", "native_mat_fix", true);
        // (post_effects.cpp - the game's ADV. GRAPHICS rows)
        toggle(quality, "Depth of field", "Far shots blur what is out of focus", "depth_of_field", true);
        toggle(quality, "Motion blur", "Radial blur and after-image trails", "motion_blur", true);
        toggle(quality, "Soft filter", "The Xbox 360's soft picture", "soft_filter", false);
        // (native/textures.cpp EvictUnused: a match's textures let go when it is unloaded, not a minute later)
        toggle(quality, "Immediate memory cleanup", "A match's textures leave memory as soon as it ends (off: after "
            + "a minute unused). For phones with 4 GB or less", "native_cleanup_at_match_end", false);
        toggle(quality, "Entrances at 60 fps", "Off: 30 fps as on the Xbox 360 (half the work)", "unlock_30fps", true);
        toggle(quality, "Wide screens", "Matches fill the screen's width (menus stay 16:9)", "native_widescreen", true);
        toggle(quality, "Prepare graphics", "Builds the graphics ahead in the menus: no stutter in matches",
            "native_prepare_pipelines", true);
        // (the game's ADV. GRAPHICS -> LIGHT BEAMS: native_light_beams - about a quarter of a match's draws)
        toggle(quality, "Light beams", "The arena's spotlight beams, flares and camera flashes. Off: faster on slow "
            + "phones, the arena looks flatter", "native_light_beams", true);

        texturePacks(c);

        LinearLayout audio = card(c, "Audio");
        toggle(audio, "Mute", null, "audio_mute", false);

        // (src/dlc.cpp: off takes the Fan Axxess unlock keys out of the installed DLC catalogs)
        LinearLayout game = card(c, "Game");
        toggle(game, "Everything unlocked from the start", "Off: unlock as you play; DLC stays. At the next start",
            "unlock_everything", true);
        // (src/fast_start.cpp: START pressed for the player through the logos / the practice ring)
        toggle(game, "Skip the intro movies", "Straight to the Start Screen at launch", "skip_intros", false);
        toggle(game, "Skip the practice ring", "Straight to the main menu after the Start Screen", "skip_training",
            false);
        // (src/fast_loads.cpp: the Start Screen's loading screens at four updates a frame)
        toggle(game, "Faster loading screens", "Their animations play faster", "fast_loads", false);
        // (src/backstage_normal.cpp)
        toggle(game, "Backstage: normal moves and pins", "Backstage matches: superstars use their own move-sets, and a "
            + "pin wins, not a K.O. (offline, not in story matches)", "backstage_normal", false);
        // (free_cam.cpp: match_camera - the game's DISPLAY -> MATCH CAMERA; BACK + R3 cycles it in a match)
        choice(game, "Match camera", "Ring matches, offline (online matches: Normal)", "match_camera",
            new String[] {"Normal", "Far", "Close", "High", "Low", "Ramp"},
            new String[] {"0", "1", "2", "3", "4", "5"}, false, "0");
        // (caw_limits.cpp: caw_no_limits - the game's DISPLAY -> CAW LIMITS, OFF / STOCK)
        toggle(game, "No Create A Superstar limits", "No points budget, stack any parts (they may clip). Off: the "
            + "game's stock limits", "caw_no_limits", true);
        // (src/superstar_mods.cpp: per_mod_saves - the save is backed up first when it's turned on)
        Switch per_mod = toggle(game, "Experimental: mod saves in their own files",
            "Each superstar mod's save data in Saves/.mods - an uninstalled mod leaves the save clean. At the next "
            + "start. Always on while more superstar mods at once is on",
            "per_mod_saves", false);
        // (src/big_roster.cpp: big_roster - each time it's switched on, the warning first)
        String big_roster_warning = "Experimental - still being worked on. More mod superstars is not finished. "
            + "Turning it on may corrupt your save or even damage your game install. Back up your Saves folder "
            + "first. This also turns on per-mod save files. Turn it on anyway?";
        toggle(game, "\uD83E\uDDEA Experimental: more superstar mods at once", big_roster_warning, "big_roster",
            false, big_roster_warning, () -> {
                settings_.setBool("per_mod_saves", true);
                refresh();
            });
        // (per-mod saves: on and locked while big_roster is on - its indices from 242 up are in no table SaveData.dat
        // holds)
        refreshers_.add(() -> {
            boolean big = settings_.getBool("big_roster", false);
            per_mod.setEnabled(!big);
            if (big) per_mod.setChecked(true);
        });

        cpuCard(c);
        // (src/extra_universe.cpp: extra_universe - off: the stock Universe; the week plan page is WeekPage, the PC
        // launcher's Settings -> Universe -> Edit week)
        LinearLayout universe = card(c, "Universe");
        toggle(universe, "Extra Universe Mode", "Custom shows and your own weekly schedule in WWE Universe. Edit "
            + "week: which show plays on each day. Off: the stock Universe", "extra_universe", false);
        Button week = button("Edit week", kRed);
        week.setMinHeight(dp(44));
        week.setPadding(dp(16), 0, dp(16), 0);
        week.setOnClickListener(v -> new WeekPage(this).open(settings_.getBool("extra_universe", false)));
        row(universe, "Week plan", "Which show plays on each day (Saves/.universe/extra_plan.txt)", week);
        // (the controller's buttons and the VS screen style are set in the game: OPTIONS -> CONTROLS / GRAPHICS)

        drivers_ = new Drivers(this, settings_);
        drivers_.build(c);

        Button defaults = button("Restore defaults", kCard);
        defaults.setOnClickListener(v -> {
            settings_.setBool("touch_controls", true);
            settings_.setBool("show_fps", true);
            settings_.setInt("perf_overlay", 1);
            settings_.setInt("perf_overlay_corner", 0);
            settings_.setBool("vsync", true);
            settings_.setString("native_renderer", "main");
            settings_.setInt("user_language", 1);
            settings_.setInt("native_max_scale", 4);
            settings_.setInt("native_scene_height", 0);
            settings_.setDouble("native_render_scale", 1.0);  // (360p / 480p - a preset's - stayed after the defaults)
            settings_.setInt("frame_rate", 60);
            settings_.setInt("android_surface_lines", 0);
            setAa(2);
            setUpscale(0);
            setShadows(3);
            settings_.setInt("arena_brightness", 100);
            settings_.setBool("native_mat_fix", true);
            settings_.setBool("depth_of_field", true);
            settings_.setBool("motion_blur", true);
            settings_.setBool("soft_filter", false);
            settings_.setBool("full_speed", true);
            settings_.setBool("show_ping", true);
            settings_.setBool("p2p_port_mapping", true);
            settings_.setBool("replays", true);
            settings_.setInt("match_camera", 0);
            settings_.setBool("caw_no_limits", true);
            settings_.setBool("title_belt_weapon", true);
            settings_.setBool("backstage_normal", false);
            setCpuPreset(0);
            setAiPreset(0);
            settings_.setInt("cpu_pin_bar", 0);
            settings_.setBool("native_scale_effects", false);
            settings_.setBool("unlock_30fps", true);
            settings_.setBool("native_widescreen", true);
            settings_.setBool("native_prepare_pipelines", true);
            settings_.setBool("native_light_beams", true);
            settings_.setBool("native_dump_textures", false);
            settings_.setBool("audio_mute", false);
            settings_.setBool("vibration", true);
            settings_.setBool("device_vibration", true);
            settings_.setBool("unlock_everything", true);
            settings_.setBool("skip_intros", false);
            settings_.setBool("skip_training", false);
            settings_.setBool("fast_loads", false);
            settings_.setBool("infinite_finishers", false);
            settings_.setBool("per_mod_saves", false);
            settings_.setBool("big_roster", false);
            settings_.setBool("extra_universe", false);  // (as the PC launcher's defaults; the week plan file stays)
            settings_.setString("native_texture_quality", "high");
            settings_.setString("arena_crowd", "auto");
            saved("Defaults");
            refresh();
        });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(18);
        c.addView(defaults, lp);
        return c;
    }

    // ── Online ───────────────────────────────────────────────────────────

    View onlinePage() { return new OnlinePage(this).build(); }

    // (for the pages in their own classes)
    GameSettings settings() { return settings_; }

    boolean loading() { return loading_; }

    void onRefresh(Refresh r) { refreshers_.add(r); }

    EditText field(String hint, int max, int type) {
        EditText e = new EditText(this);
        e.setHint(hint);
        e.setHintTextColor(kDim);
        e.setTextColor(kText);
        e.setSingleLine(true);
        e.setInputType(type);
        e.setFilters(new InputFilter[] {new InputFilter.LengthFilter(max)});
        e.setMinWidth(dp(150));
        e.setGravity(Gravity.END);
        return e;
    }

    void textSetting(EditText e, String key, String label, String fallback) {
        refreshers_.add(() -> e.setText(settings_.getString(key, fallback)));
        e.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int b, int c) {}
            @Override public void onTextChanged(CharSequence s, int a, int b, int c) {}
            @Override
            public void afterTextChanged(Editable s) {
                if (loading_) return;
                settings_.setString(key, s.toString().trim());
                saved(label);
            }
        });
    }
}
