// WWE SmackDown vs. Raw 2011 - "Report a problem" on the phone (as the PC
// launcher's, launcher/report.c): the zip ReportSend sends (made in the app's
// cache, gone once sent - reports are sent, not saved) with the newest game logs, crash reports and svr2011.toml (the account's token and
// password removed), plus report.txt (app version, phone, Android version),
// saves_check.txt (the Created Superstar saves' checksums, not the saves),
// dlc_check.txt (the installed DLC packages' names and files), game_files_differ.txt (the game files that
// differ from the disc - the game writes it) and
// mods_text.txt (the superstar mods' text files) - port/docs/PROBLEM_REPORTS.md.

package io.github.kaikoclanworth1.svr2011;

import android.os.Build;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

final class ProblemReport {
    static final class Result {
        File zip;
        int logs, crashes;
    }

    // Makes the zip in `dir`, the player's description (ReportForm) at the top of
    // report.txt and (withSave: the form's "Include my main save" tick) the main
    // save as save/ (addMainSave); throws if it can't be written.
    static Result make(File dir, File gameFolder, String appVersion, String description, boolean withSave)
            throws IOException {
        String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date());
        dir.mkdirs();
        Result r = new Result();
        r.zip = new File(dir, "SvR2011-report-" + stamp + ".zip");
        try (ZipOutputStream zip = new ZipOutputStream(new FileOutputStream(r.zip))) {
            String info = "SvR 2011 port problem report (Android)\n"
                + "app version: " + appVersion + "\n"
                + "phone: " + Build.MANUFACTURER + " " + Build.MODEL + " (" + Build.DEVICE + ")\n"
                + "Android: " + Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT + ")\n"
                + "chip: " + (Build.VERSION.SDK_INT >= 31 ? Build.SOC_MANUFACTURER + " " + Build.SOC_MODEL : "?") + "\n"
                + "GPU: " + (GpuInfo.known().isEmpty() ? "?" : GpuInfo.known()) + "\n"
                + "made: " + stamp + "\n"
                + lastExits()
                + "contents: the newest game logs (logs/), crash reports (crashes/) and svr2011.toml "
                + "(account token and password removed), dlc_check.txt (the installed DLC packages' names and files), "
                + "input_devices.txt (the controllers and keyboards the phone sees, by name and kind), "
                + "install_log.txt (the end of Mods/.install.log: what mod installs changed or could not do), "
                + "game_files_differ.txt (the game's own files that differ from the disc, by size and CRC)"
                + (withSave ? ", the main save (save/: SaveData.dat - "
                + "no Created Superstars or Paint Tool)" : "") + "; IP addresses blanked (x.x.x.x)\n";
            // (the player's words first: what a reader looks for)
            if (description != null && !description.isEmpty()) info = description + "\n" + info;
            put(zip, "report.txt", info.getBytes(StandardCharsets.UTF_8));
            r.logs = addLogs(zip, new File(gameFolder, "logs"), 16 << 20);
            addNewest(zip, new File(gameFolder, "logs"), "matchbox_", ".txt", 3, "logs/", 1 << 20);  // (the last matches' black boxes)
            r.crashes = addNewest(zip, new File(gameFolder, "UserData/crashes"), "crash_", ".txt", 3, "crashes/", 1 << 20);
            File toml = new File(gameFolder, "svr2011.toml");
            if (toml.isFile()) {
                StringBuilder out = new StringBuilder();
                for (String line : new String(read(toml, 1 << 20), StandardCharsets.UTF_8).split("\n", -1)) {
                    String t = line.trim();
                    if (t.startsWith("online_token")) out.append("online_token = \"(removed)\"\n");
                    else if (t.startsWith("online_password")) out.append("online_password = \"(removed)\"\n");
                    else out.append(line).append('\n');
                }
                put(zip, "svr2011.toml", out.toString().getBytes(StandardCharsets.UTF_8));
            }
            addSavesCheck(zip, gameFolder);
            addDlcCheck(zip, gameFolder);   // (the installed DLC: report 16947c)
            addInstallLog(zip, gameFolder);  // (the mods' install record: report a20de4)
            // (the game's file check, written at each start - online_files.cpp: which game files differ from the disc,
            // by size and CRC; report c7695c had "13 differ" and no names)
            File differ = new File(gameFolder, "UserData/game_files_differ.txt");
            if (differ.isFile()) put(zip, "game_files_differ.txt", read(differ, 1 << 20));
            addModsText(zip, gameFolder);
            try {
                put(zip, "input_devices.txt", inputDevices().getBytes(StandardCharsets.UTF_8));  // (report 344f7f)
            } catch (RuntimeException listFailed) {
                put(zip, "input_devices.txt", ("not listed: " + listFailed).getBytes(StandardCharsets.UTF_8));
            }
            if (withSave) addMainSave(zip, gameFolder);
        }
        return r;
    }

    // The app's context (LauncherActivity / GameActivity onCreate): lastExits reads the system's record with it.
    static volatile android.content.Context ctx;

    // How the app's last runs ended, as Android recorded them (API 30+): a low-memory kill, a crash, the player
    // closing it, an ANR - the game's own log just stops in all of these (2.1.9 reports b7f723 and ff18a1). One
    // line each, newest first: "last exit: <time> <reason> (status, description), memory <pss> / <rss> MB".
    static String lastExits() {
        android.content.Context c = ctx;
        if (c == null || Build.VERSION.SDK_INT < 30) return "";
        StringBuilder out = new StringBuilder();
        try {
            android.app.ActivityManager am = c.getSystemService(android.app.ActivityManager.class);
            SimpleDateFormat when = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US);
            for (android.app.ApplicationExitInfo e : am.getHistoricalProcessExitReasons(null, 0, 3)) {
                String desc = e.getDescription() == null ? "" : e.getDescription().replace('\n', ' ').trim();
                if (desc.length() > 160) desc = desc.substring(0, 160);
                out.append("last exit: ").append(when.format(new Date(e.getTimestamp()))).append(' ')
                    .append(exitReason(e.getReason())).append(" (status ").append(e.getStatus())
                    .append(desc.isEmpty() ? "" : ", " + desc).append("), memory ")
                    .append(e.getPss() / 1024).append(" / ").append(e.getRss() / 1024).append(" MB\n");
            }
        } catch (Throwable t) {
            out.append("last exit: (not read: ").append(t.getClass().getSimpleName()).append(")\n");
        }
        return out.toString();
    }

    // (ApplicationExitInfo.REASON_*)
    static String exitReason(int r) {
        switch (r) {
            case 1: return "exit-self";
            case 2: return "signaled";
            case 3: return "low-memory";
            case 4: return "crash (Java)";
            case 5: return "crash (native)";
            case 6: return "ANR (not responding)";
            case 7: return "initialization-failure";
            case 8: return "permission-change";
            case 9: return "excessive-resource-use";
            case 10: return "user-requested";
            case 11: return "user-stopped";
            case 12: return "dependency-died";
            case 13: return "other";
            case 14: return "freezer";
            case 15: return "package-state-change";
            case 16: return "package-updated";
            default: return "unknown (" + r + ")";
        }
    }

    // The player's main save, as the PC launcher's (launcher/report.c main_save): save/SaveData.dat (story, Universe
    // and Road to WrestleMania progress, options), save/.info/SaveData.dat.header (the name the game finds it by)
    // and save/.universe/* (the mods' Universe data) - not the Created Superstars (*.cas), Paint Tool, logos,
    // highlight reels, replays, the online cache or backups. tools/report_save.py puts it in a test user data.
    // Returns its bytes (zip null: only counts them - the form's tick text).
    static long addMainSave(ZipOutputStream zip, File gameFolder) throws IOException {
        File dir = savesDir(gameFolder);
        long total = 0;
        String[] names = {"SaveData.dat", ".info/SaveData.dat.header"};
        for (String n : names) {
            File f = new File(dir, n);
            if (!f.isFile()) continue;
            total += f.length();
            if (zip != null) put(zip, "save/" + n, read(f, 32 << 20));
        }
        File[] uni = new File(dir, ".universe").listFiles();
        if (uni != null)
            for (File f : uni) {
                if (!f.isFile()) continue;
                total += f.length();
                if (zip != null) put(zip, "save/.universe/" + f.getName(), read(f, 8 << 20));
            }
        return total;
    }

    // The saves folder: svr2011.toml's saves_folder (relative to the game folder), else <game>/Saves.
    static File savesDir(File gameFolder) {
        File toml = new File(gameFolder, "svr2011.toml");
        if (toml.isFile()) {
            try {
                for (String line : new String(read(toml, 1 << 20), StandardCharsets.UTF_8).split("\n")) {
                    String t = line.trim();
                    int q = t.indexOf('"'), e = t.lastIndexOf('"');
                    if (t.startsWith("saves_folder") && q >= 0 && e > q + 1) {
                        File f = new File(t.substring(q + 1, e));
                        return f.isAbsolute() ? f : new File(gameFolder, f.getPath());
                    }
                }
            } catch (IOException ignored) {
            }
        }
        return new File(gameFolder, "Saves");
    }

    static long be32(byte[] d, int at) {
        return ((d[at] & 0xFFL) << 24) | ((d[at + 1] & 0xFFL) << 16) | ((d[at + 2] & 0xFFL) << 8) | (d[at + 3] & 0xFFL);
    }

    // saves_check.txt: each Created Superstar save's size, slot, attires with a picture, and whether its three
    // checksums agree with each other and with SaveData.dat's record for its slot (as launcher/report.c).
    static void addSavesCheck(ZipOutputStream zip, File gameFolder) throws IOException {
        final int cas = 1347532, slotAt = 746340, slotSize = 149528, pic = 131072, rec = 0x1483C4;
        File dir = savesDir(gameFolder);
        StringBuilder t = new StringBuilder("Created Superstar saves in " + dir + "\n");
        File sdFile = new File(dir, "SaveData.dat");
        byte[] sd = sdFile.isFile() ? read(sdFile, 8 << 20) : null;
        if (sd != null && sd.length > 0x812DC) {
            long sum = 0;
            for (int i = 0x1C; i < 0x812DC; i++) sum += sd[i] & 0xFF;
            t.append("SaveData.dat: ").append(sd.length).append(" bytes, its checksum ")
                .append((sum & 0xFFFFFFFFL) == be32(sd, 0x18) ? "OK" : "DOESN'T MATCH").append('\n');
        } else {
            t.append("SaveData.dat: ").append(sd == null ? "none" : "too small").append('\n');
        }
        File[] files = dir.listFiles((d, n) -> n.endsWith("CreateSuperStar.cas"));
        if (files == null || files.length == 0) {
            t.append("(none)\n");
        } else {
            Arrays.sort(files);
            for (File f : files) {
                byte[] d = f.length() == cas ? read(f, cas) : null;
                if (d == null || d.length != cas) {
                    t.append(f.getName()).append(": ").append(f.length()).append(" bytes - NOT ").append(cas)
                        .append(", the game can't load it\n");
                    continue;
                }
                int slot = ((d[rec + 0x20] & 0xFF) << 8) | (d[rec + 0x21] & 0xFF);
                StringBuilder pics = new StringBuilder();
                for (int a = 0; a < 4; a++) {
                    boolean any = false;
                    for (int i = 0; i < pic && !any; i += 97) any = d[slotAt + a * slotSize + i] != 0;
                    if (any) pics.append(pics.length() > 0 ? "+" : "").append(a + 1);
                }
                long s1 = be32(d, 12), s2 = be32(d, 0x148FC8), s3 = be32(d, 0x148DBC), sv = 0;
                int r = 0x13FB8 + slot * 0x6BC + 0x65C;
                boolean inSd = sd != null && slot < 50 && r + 4 <= sd.length;
                if (inSd) sv = be32(sd, r);
                boolean agree = s1 == s2 && s1 == s3 && (!inSd || sv == s1);
                t.append(String.format(Locale.US,
                    "%s: slot %d, attires with a picture %s, checksums %08X %08X %08X, SaveData.dat %s%08X - %s\n",
                    f.getName(), slot, pics.length() > 0 ? pics : "none", s1, s2, s3, inSd ? "" : "(none) ", sv,
                    agree ? "agree" : "DON'T AGREE (the game will call it damaged)"));
            }
        }
        put(zip, "saves_check.txt", t.toString().getBytes(StandardCharsets.UTF_8));
    }

    // dlc_check.txt (report 16947c), in launcher/report.c's add_dlc_check format (its \r\n lines too) so the
    // dashboard reads both alike: the installed DLC packages - <game>/UserData/0000000000000000/5451085D/00000002/
    // <package> - each one's name (its .header), whether it has a catalog, its pac files and the fingerprint the
    // online compare uses (online_files.cpp DlcSet: FNV-1a of each pac file's lower-case path and size, the
    // pac/string left out; a package without pac files isn't counted online); then <game>/DLC's packages (as given
    // to the app's DLC tab). Names and sizes only - no player files.
    static void addDlcCheck(ZipOutputStream zip, File gameFolder) throws IOException {
        File dir = new File(gameFolder, "UserData/0000000000000000/5451085D/00000002");
        StringBuilder t = new StringBuilder("Installed DLC packages in " + dir + "\r\n");
        File[] pkgs = dir.listFiles(File::isDirectory);
        int packages = 0;
        if (pkgs != null) {
            Arrays.sort(pkgs, (x, y) -> x.getName().compareToIgnoreCase(y.getName()));
            for (File pkg : pkgs) {
                if (packages >= 50) break;
                packages++;
                // (its name: the .header's UTF-16BE at 8)
                StringBuilder title = new StringBuilder();
                File header = new File(dir.getParentFile(), "Headers/00000002/" + pkg.getName() + ".header");
                if (header.isFile()) {
                    byte[] hd = read(header, 64 << 10);
                    for (int i = 8; i + 1 < hd.length && i < 8 + 256 && title.length() < 259; i += 2) {
                        int c = ((hd[i] & 0xFF) << 8) | (hd[i + 1] & 0xFF);
                        if (c == 0) break;
                        title.append(c >= 0x20 && c < 0x7F ? (char) c : c == 0x2013 || c == 0x2014 ? '-' : '?');
                    }
                }
                java.util.List<String> rels = new java.util.ArrayList<>();
                java.util.List<Long> sizes = new java.util.ArrayList<>();
                pacList(new File(pkg, "pac"), "pac", rels, sizes, 256);
                Integer[] order = new Integer[rels.size()];
                for (int i = 0; i < order.length; i++) order[i] = i;
                // (report.c sorts with strcmp: by the UTF-8 bytes)
                Arrays.sort(order, (x, y) -> compareBytes(rels.get(x).getBytes(StandardCharsets.UTF_8),
                    rels.get(y).getBytes(StandardCharsets.UTF_8)));
                long total = 0, hash = 0xCBF29CE484222325L;
                int counted = 0;
                for (Integer i : order) {
                    long size = sizes.get(i);
                    total += size;
                    if (rels.get(i).startsWith("pac/string")) continue;
                    counted++;
                    for (byte b : rels.get(i).getBytes(StandardCharsets.UTF_8)) hash = (hash ^ (b & 0xFF)) * 0x100000001B3L;
                    for (int k = 0; k < 8; k++) hash = (hash ^ ((size >>> (8 * k)) & 0xFF)) * 0x100000001B3L;
                }
                t.append(String.format(Locale.US, "\r\n%s\r\n  name: %s\r\n  catalog: %s\r\n  pac files: %d (%d bytes)\r\n",
                    pkg.getName(), title.length() > 0 ? title : "(no header)",
                    new File(pkg, "info/catalog.dlc").exists() ? "yes" : "no", order.length, total));
                for (int j = 0; j < order.length && j < 40; j++)
                    t.append("    ").append(rels.get(order[j])).append(' ').append(sizes.get(order[j])).append("\r\n");
                if (counted > 0)
                    t.append(String.format(Locale.US, "  fingerprint: %016X%s - counted online\r\n", hash,
                        hash == 0xFD7BF34EAD3CAE51L ? " (Vol02's usual files)"
                        : hash == 0x5BC65024845FD378L ? " (Vol03's usual files)" : " (not the usual files)"));
                else
                    t.append("  no pac files - not counted online (a catalog only, or not fully installed)\r\n");
            }
        }
        if (packages == 0) t.append("(none)\r\n");
        // (the packages given to the app's DLC tab)
        File given = new File(gameFolder, "DLC");
        t.append("\r\n").append(given).append(":\r\n");
        File[] files = given.listFiles();
        int n = 0;
        if (files != null) {
            Arrays.sort(files, (x, y) -> x.getName().compareToIgnoreCase(y.getName()));
            for (File f : files) {
                if (n >= 60) break;
                n++;
                // (as report.c: a folder's name ends in a backslash, its size 0)
                t.append("  ").append(f.getName()).append(f.isDirectory() ? "\\" : "").append(' ')
                    .append(f.isDirectory() ? 0 : f.length()).append("\r\n");
            }
        }
        if (n == 0) t.append("  (none)\r\n");
        put(zip, "dlc_check.txt", t.toString().getBytes(StandardCharsets.UTF_8));
    }

    // Each file under dir as rel/<name>, the names lower-cased (A-Z only, as report.c), up to max files.
    static void pacList(File dir, String rel, java.util.List<String> rels, java.util.List<Long> sizes, int max) {
        File[] list = dir.listFiles();
        if (list == null) return;
        Arrays.sort(list, (x, y) -> x.getName().compareToIgnoreCase(y.getName()));
        for (File f : list) {
            StringBuilder r = new StringBuilder(rel).append('/');
            for (char c : f.getName().toCharArray()) r.append(c >= 'A' && c <= 'Z' ? (char) (c - 'A' + 'a') : c);
            if (f.isDirectory()) pacList(f, r.toString(), rels, sizes, max);
            else if (rels.size() < max) { rels.add(r.toString()); sizes.add(f.length()); }
        }
    }

    static int compareBytes(byte[] x, byte[] y) {
        for (int i = 0; i < x.length && i < y.length; i++)
            if (x[i] != y[i]) return (x[i] & 0xFF) - (y[i] & 0xFF);
        return x.length - y.length;
    }

    // mods_text.txt: each superstar mod's manifest.txt, moves.txt and threads.txt (64 KB each, 512 KB in all).
    static void addModsText(ZipOutputStream zip, File gameFolder) throws IOException {
        File[] mods = new File(gameFolder, "Mods/Superstars").listFiles(f -> f.isDirectory() && !f.getName().startsWith("."));
        if (mods == null || mods.length == 0) return;
        Arrays.sort(mods);
        java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
        for (File m : mods) {
            for (String n : new String[] {"manifest.txt", "moves.txt", "threads.txt"}) {
                File f = new File(m, n);
                if (!f.isFile() || out.size() >= (512 << 10)) continue;
                byte[] b = read(f, 64 << 10);
                out.write(("==== " + m.getName() + "/" + n + " (" + b.length + " bytes)\n").getBytes(StandardCharsets.UTF_8));
                out.write(b);
                out.write('\n');
            }
        }
        if (out.size() > 0) put(zip, "mods_text.txt", out.toByteArray());
    }

    // input_devices.txt (report 344f7f: a controller that worked in the app's menus and not in the game, and no
    // controller in the game's logs): every input device the phone has now - its name, vendor / product ids, the
    // kinds of input it says it gives, its keyboard type, the game-pad buttons it says it has - and whether the
    // game's SDL takes it as a controller (SDLControllerManager.isDeviceSDLJoystick's rule: a joystick class source,
    // or D-pad or gamepad). A pad that only says "keyboard" works in Android's menus (its keys move the focus) but
    // reaches the game as keyboard keys. No serial numbers or descriptors.
    static String inputDevices() {
        StringBuilder t = new StringBuilder("Input devices (as Android lists them now)\n");
        for (int id : android.view.InputDevice.getDeviceIds()) {
            android.view.InputDevice d = android.view.InputDevice.getDevice(id);
            if (d == null) continue;
            int s = d.getSources();
            StringBuilder kinds = new StringBuilder();
            int[] bits = {android.view.InputDevice.SOURCE_KEYBOARD, android.view.InputDevice.SOURCE_DPAD,
                android.view.InputDevice.SOURCE_GAMEPAD, android.view.InputDevice.SOURCE_JOYSTICK,
                android.view.InputDevice.SOURCE_TOUCHSCREEN, android.view.InputDevice.SOURCE_MOUSE,
                android.view.InputDevice.SOURCE_STYLUS, android.view.InputDevice.SOURCE_TOUCHPAD};
            String[] names = {"keyboard", "dpad", "gamepad", "joystick", "touchscreen", "mouse", "stylus", "touchpad"};
            for (int i = 0; i < bits.length; i++)
                if ((s & bits[i]) == bits[i]) kinds.append(kinds.length() > 0 ? ", " : "").append(names[i]);
            boolean sdl = (s & android.view.InputDevice.SOURCE_CLASS_JOYSTICK) != 0
                || (s & android.view.InputDevice.SOURCE_DPAD) == android.view.InputDevice.SOURCE_DPAD
                || (s & android.view.InputDevice.SOURCE_GAMEPAD) == android.view.InputDevice.SOURCE_GAMEPAD;
            int kb = d.getKeyboardType();
            boolean[] has = d.hasKeys(android.view.KeyEvent.KEYCODE_BUTTON_A, android.view.KeyEvent.KEYCODE_BUTTON_B,
                android.view.KeyEvent.KEYCODE_BUTTON_X, android.view.KeyEvent.KEYCODE_BUTTON_Y,
                android.view.KeyEvent.KEYCODE_BUTTON_START, android.view.KeyEvent.KEYCODE_DPAD_UP,
                android.view.KeyEvent.KEYCODE_ENTER);
            t.append(String.format(Locale.ROOT, "%s - vendor 0x%04X product 0x%04X%s%s\n  gives: %s (sources 0x%08X)\n"
                    + "  keyboard type: %s; has A/B/X/Y/Start: %s%s%s%s%s, D-pad up: %s, Enter: %s\n"
                    + "  the game's SDL takes it as a controller: %s\n",
                d.getName(), d.getVendorId(), d.getProductId(), d.isVirtual() ? ", virtual" : "",
                Build.VERSION.SDK_INT >= 29 && d.isExternal() ? ", external" : "", kinds.length() > 0 ? kinds : "-",
                s, kb == android.view.InputDevice.KEYBOARD_TYPE_ALPHABETIC ? "alphabetic"
                    : kb == android.view.InputDevice.KEYBOARD_TYPE_NON_ALPHABETIC ? "non-alphabetic" : "none",
                has[0] ? "A" : "-", has[1] ? "B" : "-", has[2] ? "X" : "-", has[3] ? "Y" : "-", has[4] ? "S" : "-",
                has[5] ? "yes" : "no", has[6] ? "yes" : "no", sdl ? "yes" : "NO"));
        }
        return t.toString();
    }

    // install_log.txt: the last 200 lines of Mods/.install.log (ModsPage.installLog - entrance numbers moved, a
    // folder rename the storage refused and why: report a20de4). It only grows, so only its end (64 KB at most).
    static void addInstallLog(ZipOutputStream zip, File gameFolder) throws IOException {
        File log = new File(gameFolder, "Mods/.install.log");
        if (!log.isFile()) return;
        String[] lines = new String(read(log, 64 << 10), StandardCharsets.UTF_8).split("\n", -1);
        int from = Math.max(0, lines.length - 201);  // (201: the text after the last newline is an empty "line")
        if (log.length() > (64 << 10)) from = Math.max(from, 1);  // (a cut first line left out)
        StringBuilder t = new StringBuilder();
        for (int i = from; i < lines.length; i++) t.append(lines[i]).append(i + 1 < lines.length ? "\n" : "");
        put(zip, "install_log.txt", t.toString().getBytes(StandardCharsets.UTF_8));
    }

    static void put(ZipOutputStream zip, String name, byte[] data) throws IOException {
        zip.putNextEntry(new ZipEntry(name));
        zip.write(data);
        zip.closeEntry();
    }

    // A file's bytes, or its last `max` bytes (the end of a long log: what happened last).
    static byte[] read(File f, int max) throws IOException {
        long length = f.length();
        try (InputStream in = new FileInputStream(f)) {
            if (length > max) {
                long skip = length - max;
                while (skip > 0) skip -= in.skip(skip);
            }
            int n = (int) Math.min(length, max);
            byte[] b = new byte[n];
            int off = 0, k;
            while (off < n && (k = in.read(b, off, n - off)) > 0) off += k;
            return off == n ? b : Arrays.copyOf(b, off);
        }
    }

    static int addNewest(ZipOutputStream zip, File dir, String prefix, String suffix, int want, String folder,
                         int max) throws IOException {
        File[] files = dir.listFiles((d, n) -> n.startsWith(prefix) && n.endsWith(suffix));
        if (files == null) return 0;
        Arrays.sort(files, (a, b) -> Long.compare(b.lastModified(), a.lastModified()));
        int added = 0;
        for (File f : files) {
            if (added >= want) break;
            put(zip, folder + f.getName(), redactIps(read(f, max)));
            added++;
        }
        return added;
    }

    // The game's logs: svr2011_<n>.log, rotated at 5 MB into svr2011_<n>.<k>.log
    // (the higher k, the older; up to 20). A freeze can fill several parts with
    // the same fault line, pushing out what came before it, so the newest
    // game's parts all go in, oldest first, with the repeated fault lines left
    // out after the first ones - its first part (the device, the first faults'
    // host pc) always, then the newest parts back to `budget` bytes - and the
    // two games before it (their last part).
    static final String kFault = "Unhandled guest access violation";
    static final int kFaultsKept = 30;

    static int addLogs(ZipOutputStream zip, File dir, int budget) throws IOException {
        File[] files = dir.listFiles((d, n) -> n.startsWith("svr2011_") && n.endsWith(".log"));
        if (files == null || files.length == 0) return 0;
        java.util.Map<String, java.util.List<File>> games = new java.util.HashMap<>();
        for (File f : files) {
            String n = f.getName();
            String game = n.substring(0, n.indexOf('.'));
            games.computeIfAbsent(game, k -> new java.util.ArrayList<>()).add(f);
        }
        // (games newest first, by their newest file)
        java.util.List<String> order = new java.util.ArrayList<>(games.keySet());
        java.util.Map<String, Long> newest = new java.util.HashMap<>();
        for (String g : order) {
            long t = 0;
            for (File f : games.get(g)) t = Math.max(t, f.lastModified());
            newest.put(g, t);
        }
        order.sort((a, b) -> Long.compare(newest.get(b), newest.get(a)));
        int added = 0;
        java.util.List<File> parts = games.get(order.get(0));
        parts.sort((a, b) -> Integer.compare(part(b), part(a)));  // (oldest first: highest k, the plain .log last)
        // (the fault lines before each part: the game's first ones are kept)
        int[] before = new int[parts.size()];
        for (int i = 1; i < parts.size(); i++) before[i] = before[i - 1] + countFaults(parts.get(i - 1));
        byte[][] kept = new byte[parts.size()][];
        long left = budget;
        // The first part, then the newest ones back, while they fit.
        java.util.List<Integer> pick = new java.util.ArrayList<>();
        pick.add(0);
        for (int i = parts.size() - 1; i > 0; i--) pick.add(i);
        for (int i : pick) {
            if (left <= 0) break;
            byte[] b = condense(read(parts.get(i), 64 << 20), new int[] {before[i]});
            if (b.length > left) b = Arrays.copyOfRange(b, (int) (b.length - left), b.length);
            kept[i] = b;
            left -= b.length;
        }
        for (int i = 0; i < parts.size(); i++) {
            if (kept[i] == null) continue;
            put(zip, "logs/" + parts.get(i).getName(), redactIps(kept[i]));
            added++;
        }
        // The games before (their last part: how they ended).
        for (int g = 1; g < order.size() && g <= 2 && left > 0; g++) {
            File last = null;
            for (File f : games.get(order.get(g))) if (part(f) == 0) last = f;
            if (last == null) continue;
            byte[] b = condense(read(last, (int) Math.min(left, 4 << 20)), new int[1]);
            put(zip, "logs/" + last.getName(), redactIps(b));
            left -= b.length;
            added++;
        }
        return added;
    }

    static int countFaults(File f) throws IOException {
        int n = 0;
        try (java.io.BufferedReader r = new java.io.BufferedReader(
                new java.io.InputStreamReader(new FileInputStream(f), StandardCharsets.ISO_8859_1), 1 << 16)) {
            String line;
            while ((line = r.readLine()) != null) if (line.contains(kFault)) n++;
        }
        return n;
    }

    // svr2011_12.3.log -> 3, svr2011_12.log -> 0.
    static int part(File f) {
        String[] p = f.getName().split("\\.");
        if (p.length < 3) return 0;
        try {
            return Integer.parseInt(p[1]);
        } catch (NumberFormatException e) {
            return 0;
        }
    }

    // The log without the repeated fault lines after the first kFaultsKept
    // (counted over the game's parts in `faults`), saying how many went.
    static byte[] condense(byte[] data, int[] faults) {
        String text = new String(data, StandardCharsets.ISO_8859_1);
        StringBuilder out = new StringBuilder(Math.min(text.length(), 1 << 20));
        int dropped = 0;
        for (String line : text.split("\n", -1)) {
            if (line.contains(kFault) && ++faults[0] > kFaultsKept) {
                dropped++;
                continue;
            }
            if (dropped > 0) {
                out.append("(report: ").append(dropped).append(" more '").append(kFault).append("' lines left out)\n");
                dropped = 0;
            }
            out.append(line).append('\n');
        }
        if (dropped > 0) out.append("(report: ").append(dropped).append(" more '").append(kFault).append("' lines left out)\n");
        return out.toString().getBytes(StandardCharsets.ISO_8859_1);
    }

    private static final java.util.regex.Pattern IPV4 = java.util.regex.Pattern.compile(
        "(?<![\\d.])(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})(?!\\d|\\.\\d)");

    // Every IPv4 address (the P2P lines log the player's public one) becomes
    // x.x.x.x, as the PC launcher's report does. Loopback stays, and so do lines
    // with "ersion" in them (driver / API versions such as 1.3.1.1).
    static byte[] redactIps(byte[] data) {
        String text = new String(data, StandardCharsets.ISO_8859_1);  // (bytes kept as they are)
        StringBuilder out = new StringBuilder(text.length());
        boolean first = true;
        for (String line : text.split("\n", -1)) {
            if (!first) out.append('\n');
            first = false;
            if (line.contains("ersion")) {
                out.append(line);
                continue;
            }
            java.util.regex.Matcher m = IPV4.matcher(line);
            StringBuffer sb = new StringBuffer();
            while (m.find()) {
                boolean ip = true;
                for (int g = 1; g <= 4; g++) ip &= Integer.parseInt(m.group(g)) <= 255;
                m.appendReplacement(sb, ip && !m.group(1).equals("127") ? "x.x.x.x" : m.group());
            }
            m.appendTail(sb);
            out.append(sb);
        }
        return out.toString().getBytes(StandardCharsets.ISO_8859_1);
    }
}
