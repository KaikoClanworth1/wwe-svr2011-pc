package io.github.kaikoclanworth1.svr2011;

// WWE SmackDown vs. Raw 2011 - a report the phone's Mod Maker hands to the game (Main, 30 Dec): the Mod Maker can't
// send one itself (the sign-in token stays with the game), so it writes report.json, report.zip and up to five
// pictures into <game>/Reports/modmaker/ and starts InstallActivity with kAction (no extras: nothing from the intent
// is used - the folder is the game's own path). The launcher shows what is there (the Mod Maker's answers, the zip's
// name and size, the pictures), asks for the Discord name as Report a problem does, and sends it on the player's
// Send, app "modmaker" (the Mod Maker's list on the server). After a good send those files are deleted; nothing else
// in that folder is touched. A report that isn't there or isn't whole says so and sends nothing.
import android.app.AlertDialog;
import android.text.InputType;
import android.view.View;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONObject;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

final class ModMakerReport {
    static final String kAction = "io.github.kaikoclanworth1.svr2011.action.REPORT_FROM_MODMAKER";
    static final long kMaxZip = 25L << 20;   // (the server's own limit, reports.py MAX_ZIP; the Mod Maker's zip: logs, its project state, the mods' manifests)
    static final String[] kImages = {"image0", "image1", "image2", "image3", "image4"};
    static final String[] kImageEnds = {".png", ".jpg", ".jpeg", ".webp"};

    static File folder() { return new File(new File(InstallActivity.gameFolder(), "Reports"), "modmaker"); }

    // What the folder holds, read and checked: null in why when it can be sent.
    static final class Ready {
        ReportSend.Answers ans = new ReportSend.Answers();
        File zip;
        List<File> pics = new ArrayList<>();
        String why;
    }

    // A file of the folder by its exact name: a plain file inside the folder itself (no link out of it).
    static File own(File dir, String name) {
        File f = new File(dir, name);
        try {
            if (!f.isFile()) return null;
            if (!f.getCanonicalFile().getParentFile().equals(dir.getCanonicalFile())) return null;
        } catch (Exception e) {
            return null;
        }
        return f;
    }

    static byte[] first(File f, int n) throws java.io.IOException {
        try (java.io.InputStream in = new java.io.FileInputStream(f)) {
            byte[] b = new byte[n];
            int off = 0, k;
            while (off < n && (k = in.read(b, off, n - off)) > 0) off += k;
            return off == n ? b : java.util.Arrays.copyOf(b, off);
        }
    }

    static String field(JSONObject j, String key) {
        String s = j.optString(key, "");
        return s.length() > 8000 ? s.substring(0, 8000) : s;
    }

    static Ready read() {
        Ready r = new Ready();
        File dir = folder();
        File json = own(dir, "report.json");
        if (json == null) {
            r.why = "There's no Mod Maker report waiting (" + dir + "/report.json is missing).";
            return r;
        }
        try {
            if (json.length() > (1 << 20)) throw new Exception("report.json is over 1 MB");
            JSONObject j = new JSONObject(new String(ProblemReport.read(json, 1 << 20), StandardCharsets.UTF_8));
            if (!"modmaker".equals(j.optString("app"))) throw new Exception("report.json isn't the Mod Maker's");
            r.ans.app = "modmaker";
            r.ans.version = field(j, "version");
            r.ans.os = field(j, "os");
            r.ans.problem = field(j, "problem");
            r.ans.happens = field(j, "happens");
            r.ans.what = field(j, "what");
            r.ans.before = field(j, "before");
            // (contact, the sign-in and the signature are the game's own: never taken from the file)
        } catch (Exception e) {
            r.why = "The Mod Maker's report can't be read: " + e.getMessage() + ".";
            return r;
        }
        if (r.ans.what.trim().isEmpty()) {
            r.why = "The Mod Maker's report says nothing about what happened.";
            return r;
        }
        File zip = own(dir, "report.zip");
        if (zip != null) {
            byte[] head;
            try {
                head = first(zip, 4);   // (its first bytes: ProblemReport.read gives a file's LAST bytes)
            } catch (Exception e) {
                head = new byte[0];
            }
            if (zip.length() > kMaxZip) {
                r.why = String.format(Locale.US, "The Mod Maker's report.zip is %.1f MB - more than %d MB can't be sent.",
                    zip.length() / 1048576.0, kMaxZip >> 20);
                return r;
            }
            if (head.length < 4 || head[0] != 'P' || head[1] != 'K') {
                r.why = "The Mod Maker's report.zip isn't a zip.";
                return r;
            }
            r.zip = zip;
        }
        for (String base : kImages)
            for (String end : kImageEnds) {
                File f = own(dir, base + end);
                if (f == null) continue;
                String bad = ReportSend.imageRefused(f);
                if (bad != null) {
                    r.why = bad;
                    return r;
                }
                r.pics.add(f);
                break;
            }
        return r;
    }

    // After a good send: the files it was made of, by their names only.
    static void remove() {
        File dir = folder();
        File f = own(dir, "report.json");
        if (f != null) f.delete();
        f = own(dir, "report.zip");
        if (f != null) f.delete();
        for (String base : kImages)
            for (String end : kImageEnds) {
                f = own(dir, base + end);
                if (f != null) f.delete();
            }
    }

    static void show(LauncherActivity a) {
        Ready rd = read();
        File game = InstallActivity.gameFolder();
        LinearLayout v = new LinearLayout(a);
        v.setOrientation(LinearLayout.VERTICAL);
        v.setPadding(a.dp(20), a.dp(8), a.dp(20), a.dp(4));
        if (rd.why != null) {
            new AlertDialog.Builder(a, AlertDialog.THEME_DEVICE_DEFAULT_DARK)
                .setTitle("Mod Maker report")
                .setMessage(rd.why)
                .setPositiveButton("Close", null)
                .show();
            return;
        }
        v.addView(a.text("The Mod Maker made this report. The game sends it from your online account, as its own "
            + "reports.", 14, LauncherActivity.kDim));
        StringBuilder t = new StringBuilder();
        t.append("Problem: ").append(rd.ans.problem).append('\n');
        t.append("Happens: ").append(rd.ans.happens).append('\n');
        t.append("What happened: ").append(rd.ans.what).append('\n');
        if (!rd.ans.before.isEmpty()) t.append("Just before: ").append(rd.ans.before).append('\n');
        t.append(rd.zip != null ? String.format(Locale.US, "Attached: report.zip, %.1f MB\n", rd.zip.length() / 1048576.0)
            : "Attached: no zip\n");
        t.append(rd.pics.isEmpty() ? "Pictures: none" : "Pictures: " + rd.pics.size());
        v.addView(a.text(t.toString(), 14, LauncherActivity.kText));
        ReportForm.label(a, v, "Your Discord name (needed - we answer there; only we see it)");
        EditText contact = ReportForm.box(a, 1);
        contact.setInputType(InputType.TYPE_CLASS_TEXT);
        contact.setText(ReportSend.discordLoad(game));
        v.addView(contact);
        boolean signedIn = !a.settings().getString("online_token", "").isEmpty();
        TextView status = a.text(signedIn ? "" : "Not signed in: sign in on the Online page first - your Mod Maker "
            + "report stays ready.", 14, LauncherActivity.kRed);
        status.setVisibility(signedIn ? View.GONE : View.VISIBLE);
        v.addView(status);
        ScrollView sv = new ScrollView(a);
        sv.addView(v);
        AlertDialog d = new AlertDialog.Builder(a, AlertDialog.THEME_DEVICE_DEFAULT_DARK)
            .setTitle("Mod Maker report")
            .setView(sv)
            .setPositiveButton("Send", null)
            .setNegativeButton("Close", null)
            .create();
        final boolean[] sending = {false};
        d.setOnShowListener(x -> d.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(b -> {
            if (sending[0]) return;
            status.setTextColor(LauncherActivity.kRed);
            if (ReportSend.hasUrl(rd.ans.what) || ReportSend.hasUrl(rd.ans.before)) {
                status.setText(ReportSend.kNoUrls);
                status.setVisibility(View.VISIBLE);
                return;
            }
            String[] name = new String[1];
            String bad = ReportSend.discordWhy(contact.getText().toString(), name);
            if (bad != null) {
                status.setText(bad);
                status.setVisibility(View.VISIBLE);
                contact.requestFocus();
                return;
            }
            rd.ans.contact = name[0];
            ReportSend.authToken = a.settings().getString("online_token", "");
            if (ReportSend.authToken.isEmpty()) {
                status.setText("Sign in on the Online page first - your Mod Maker report stays ready.");
                status.setVisibility(View.VISIBLE);
                d.dismiss();
                a.goOnline();
                a.status("Sign in (or create an account), then open the Mod Maker report again.");
                return;
            }
            if (rd.ans.version.isEmpty()) rd.ans.version = a.versionName();
            if (rd.ans.os.isEmpty())
                rd.ans.os = android.os.Build.VERSION.RELEASE + " (API " + android.os.Build.VERSION.SDK_INT + "), "
                    + android.os.Build.MANUFACTURER + " " + android.os.Build.MODEL;
            sending[0] = true;
            d.getButton(AlertDialog.BUTTON_POSITIVE).setEnabled(false);
            status.setTextColor(LauncherActivity.kDim);
            status.setText("Sending…");
            status.setVisibility(View.VISIBLE);
            String srv = ReportForm.server(a);
            final ReportSend.Result[] got = new ReportSend.Result[1];
            a.background(() -> got[0] = send(srv, game, rd, (done, total) -> a.runOnUiThread(() -> {
                if (sending[0]) status.setText(String.format(Locale.US, "Sending… %d%% of %.1f MB",
                    total > 0 ? (int) (done * 100 / total) : 0, total / 1048576.0));
            })), () -> {
                sending[0] = false;
                ReportSend.Result r = got[0];
                if (r.ok) {
                    remove();
                    if (d.isShowing()) d.dismiss();
                    ReportForm.sent(a, r);
                    return;
                }
                if (!d.isShowing()) {
                    a.status("The Mod Maker report was not sent: " + r.why);
                    return;
                }
                d.getButton(AlertDialog.BUTTON_POSITIVE).setEnabled(true);
                d.getButton(AlertDialog.BUTTON_POSITIVE).setText("Try again");
                status.setTextColor(LauncherActivity.kRed);
                status.setText("Not sent: " + r.why + (r.code.isEmpty() ? " Check you're online, then try again." : ""));
                if (ReportSend.needsSignIn(r)) a.status("Sign in again on the Online page, then try again.");
            });
        }));
        d.show();
        if (!signedIn) d.getButton(AlertDialog.BUTTON_POSITIVE).setText("Sign in first");
    }

    // The send (a worker): the Mod Maker's own zip as the report's zip, the game's signature, its pictures.
    static ReportSend.Result send(String server, File game, Ready rd, ReportSend.Progress progress) {
        ReportSend.Result r = new ReportSend.Result();
        String refused = ReportSend.refuses(server);
        if (refused != null) {
            r.why = refused;
            return r;
        }
        rd.ans.signature = ReportSend.signature(game);
        ReportSend.Upload u = new ReportSend.Upload();
        u.answers = rd.ans;
        u.zip = rd.zip;
        u.images = rd.pics;
        u.progress = progress;
        ReportSend.Result got = ReportSend.send(server, u);
        if (got.ok && !got.secret.isEmpty())
            Receipts.add(game, rd.ans.app, got.id, got.secret, rd.ans.problem, rd.ans.what, false);
        if (got.ok) ReportSend.discordSave(game, rd.ans.contact);
        return got;
    }
}
