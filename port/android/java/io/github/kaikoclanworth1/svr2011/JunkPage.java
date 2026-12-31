// Remove junk files (the Play tab's Storage card): what JunkFiles finds, in groups with sizes and ticks, cleaned after one
// question. A phone has no Recycle Bin, so the question says before that the files are deleted for good.
// (docs/JUNK_FILES.md; the PC launcher's launcher/junk_tab.c)
package io.github.kaikoclanworth1.svr2011;

import android.app.AlertDialog;
import android.content.pm.PackageInfo;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.IOException;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

final class JunkPage {
    private JunkPage() {}

    static JunkFiles.Hooks hooks(LauncherActivity a) {
        return new JunkFiles.Hooks() {
            public String version() { return a.versionName(); }
            public long versionCode() {
                try {
                    return a.getPackageManager().getPackageInfo(a.getPackageName(), 0).getLongVersionCode();
                } catch (Exception e) {
                    return -1;
                }
            }
            public long apkVersionCode(File apk) {
                PackageInfo p = a.getPackageManager().getPackageArchiveInfo(apk.getAbsolutePath(), 0);
                return p != null && a.getPackageName().equals(p.packageName) ? p.getLongVersionCode() : -1;
            }
            public boolean updateBusy() { return a.updating(); }
            public boolean hasAsset(String path) {
                try (java.io.InputStream in = a.getAssets().open(path)) {
                    return true;
                } catch (IOException e) {
                    return false;
                }
            }
            public String shaderStamp() { return Shaders.stamp(a); }
            public boolean backstageModsOn() { return BackstageSwitch.ON; }
            public boolean backstagePlays(File dir) { return ModsPage.backstagePlays(dir); }
            public boolean backstageNewer(File dir) { return ModsPage.backstageNewer(dir); }
            // Every report counts as open: the phone keeps no answer of the server (My reports asks each time).
            public List<Long> openReports() {
                List<Long> out = new ArrayList<>();
                SimpleDateFormat f = new SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.US);
                for (Receipts.Item it : Receipts.load(InstallActivity.gameFolder())) {
                    try {
                        out.add(f.parse(it.date).getTime() + 59000);
                    } catch (Exception e) {
                        return null;   // (when it went isn't known: all logs stay)
                    }
                }
                return out;
            }
        };
    }

    // Why it can't look now, or null (docs 1: what an install has half done looks like junk).
    static String notNow(LauncherActivity a) {
        if (!InstallActivity.installed()) return "There is no game installed yet.";
        if (GameActivity.running) return "Close the game first.";
        if (a.jobs() > 0 || BundledMods.busy() || a.updating())
            return "Something is under way (a download, an install or an update): try again when it has finished.";
        return null;
    }

    static void show(LauncherActivity a) {
        String why = notNow(a);
        if (why != null) {
            a.status(why);
            return;
        }
        a.status("Looking for junk files…");
        final JunkFiles.List_[] list = new JunkFiles.List_[1];
        final String[] err = new String[1];
        final File game = InstallActivity.gameFolder(), cache = a.getCacheDir();
        final JunkFiles.Hooks h = hooks(a);
        a.background(() -> {
            try {
                list[0] = JunkFiles.scan(game, cache, h, System.currentTimeMillis());
            } catch (IOException e) {
                err[0] = e.getMessage();
            }
        }, () -> {
            if (err[0] != null) {
                a.status(err[0]);
                return;
            }
            a.status("");
            page(a, list[0], game, cache, h);
        });
    }

    private static void page(LauncherActivity a, JunkFiles.List_ l, File game, File cache, JunkFiles.Hooks h) {
        LinearLayout v = new LinearLayout(a);
        v.setOrientation(LinearLayout.VERTICAL);
        v.setPadding(a.dp(20), a.dp(8), a.dp(20), a.dp(4));
        TextView total = a.text("", 14, LauncherActivity.kText);
        if (l.items.isEmpty()) total.setText("Nothing to clean: no junk files found.");
        v.addView(total);
        final Runnable sum = () -> {
            long size = 0;
            int n = 0;
            for (JunkFiles.Item it : l.items) if (it.ticked) { n++; size += it.size; }
            if (!l.items.isEmpty()) total.setText("Ticked: " + n + (n == 1 ? " thing, " : " things, ") + JunkFiles.human(size) + ".");
        };
        int group = -1;
        for (JunkFiles.Item it : l.items) {
            if (it.group != group) {
                group = it.group;
                TextView g = a.text(JunkFiles.kGroupNames[group] + (group < JunkFiles.TICKED_GROUPS ? "" : " (not ticked: look first)"),
                    13, LauncherActivity.kDim);
                g.setPadding(0, a.dp(14), 0, a.dp(2));
                v.addView(g);
            }
            CheckBox c = new CheckBox(a);
            c.setText(it.name + " - " + JunkFiles.human(it.size) + "\n" + it.why);
            c.setTextColor(LauncherActivity.kText);
            c.setChecked(it.ticked);
            c.setOnCheckedChangeListener((b, on) -> { it.ticked = on; sum.run(); });
            v.addView(c);
        }
        if (l.leftAlone > 0) {
            TextView left = a.text(l.leftAlone + (l.leftAlone == 1 ? " folder was" : " folders were") + " left alone: it holds files "
                + "no rule knows, or a link (the first: " + l.leftFirst + " - " + l.leftWhy + "). The Mods page can still remove a mod.",
                12, LauncherActivity.kDim);
            left.setPadding(0, a.dp(12), 0, 0);
            v.addView(left);
        }
        TextView never = a.text("Never touched: saves, Created Superstars, Paint Tool pictures, your own music and movies, "
            + "screenshots, match recordings, settings and GPU drivers.", 12, LauncherActivity.kDim);
        never.setPadding(0, a.dp(12), 0, 0);
        v.addView(never);
        sum.run();
        ScrollView scroll = new ScrollView(a);
        scroll.addView(v);
        AlertDialog.Builder b = new AlertDialog.Builder(a, AlertDialog.THEME_DEVICE_DEFAULT_DARK)
            .setTitle("Remove junk files")
            .setView(scroll)
            .setNegativeButton(l.items.isEmpty() ? "Close" : "Cancel", null);
        if (!l.items.isEmpty()) b.setPositiveButton("Clean…", (d, w) -> ask(a, l, game, cache, h));
        b.show();
    }

    // The one question. Cancel stays the safe answer; it says before that nothing can be brought back.
    private static void ask(LauncherActivity a, JunkFiles.List_ l, File game, File cache, JunkFiles.Hooks h) {
        long size = 0;
        int n = 0;
        for (JunkFiles.Item it : l.items) if (it.ticked) { n++; size += it.size; }
        if (n == 0) {
            a.status("Nothing was ticked.");
            return;
        }
        String msg = "DELETED FOR GOOD: a phone has no Recycle Bin, so these " + n + (n == 1 ? " thing" : " things") + " ("
            + JunkFiles.human(size) + ") can't be brought back.\n\nDelete them?";
        new AlertDialog.Builder(a, AlertDialog.THEME_DEVICE_DEFAULT_DARK)
            .setTitle("Remove junk files")
            .setMessage(msg)
            .setPositiveButton("Delete for good", (d, w) -> clean(a, l, game, cache, h))
            .setNegativeButton("Cancel", null)
            .show();
    }

    private static void clean(LauncherActivity a, JunkFiles.List_ l, File game, File cache, JunkFiles.Hooks h) {
        String why = notNow(a);
        if (why != null) {
            a.status(why + " Nothing was deleted.");
            return;
        }
        a.status("Cleaning…");
        final JunkFiles.Result[] r = new JunkFiles.Result[1];
        final String[] err = new String[1];
        a.background(() -> {
            try {
                r[0] = JunkFiles.clean(game, cache, h, l, System.currentTimeMillis(), ModsPage::freeSuperstarSlot,
                    line -> JunkFiles.logLine(game, line));
            } catch (IOException e) {
                err[0] = e.getMessage();
            }
        }, () -> {
            if (err[0] != null) {
                a.status("Not cleaned: " + err[0]);
                return;
            }
            String s = "Deleted " + r[0].gone + (r[0].gone == 1 ? " thing" : " things") + " (" + JunkFiles.human(r[0].size) + ").";
            if (r[0].stayed > 0) s += " " + r[0].stayed + " stayed (the first: " + r[0].firstStayed + " - " + r[0].firstWhy + ").";
            if (r[0].stars > 0) s += " A superstar mod went: Saves -> Clean save of unused mods takes its data out of the save.";
            a.status(s);
        });
    }
}
