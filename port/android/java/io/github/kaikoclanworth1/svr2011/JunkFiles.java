// Remove junk files, the rules (docs/JUNK_FILES.md, the PC launcher's launcher/junk_files.c) in Java, no Android classes:
// tested on the PC's JVM against made-up folders. JunkPage is the page. Only what a rule names is listed; what no rule
// names is never listed, counted or touched; nothing goes that wasn't listed. A phone has no Recycle Bin: what goes is
// deleted for good, and the page's question says so before.
package io.github.kaikoclanworth1.svr2011;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Date;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

final class JunkFiles {
    private JunkFiles() {}

    // The groups, in the page's order. The first five are ticked from the start.
    static final int OLDER_MODS = 0, LEFTOVERS = 1, SHIPPED = 2, UPDATES = 3, LOGS = 4, OFF_MODS = 5, UNUSABLE = 6, BACKUPS = 7,
        GROUPS = 8, TICKED_GROUPS = 5, LOG_DAYS = 28;
    static final String[] kGroupNames = {
        "Older copies of a mod", "Leftovers of installs and updates", "Files older versions of the app left",
        "Old updates and packages", "Old crash reports and logs", "Mods that are switched off", "Mods this version can't use",
        "Kept copies of mods you changed",
    };

    // A mod's kinds and the file each can't do without (null: none). MatchTypes is not here on purpose: the game has a
    // match type on unless its folder says "disabled", so taking a switched-off one away would switch it on.
    static final String[][] kKinds = {
        {"Arenas", "arena", "arena.pac"}, {"Superstars", "superstar", "ch.pac"}, {"Signs", "signs", null},
        {"Media", "media", null}, {"Backstage", "backstage", null}, {"Moves", "moves", "pack.txt"},
        {"Backgrounds", "background", null}, {"Attires", "attire", "attire.pac"}, {"Titles", "title", null},
        {"CawParts", "CAW part", null}, {"Staff", "staff", null}, {"Shows", "show", null},
        {"Cutscenes", "cutscene", "scenes.txt"}, {"Weapons", "weapon", "weapon.pac"},
    };

    // What only the app knows (LauncherActivity / Shaders / ModsPage on a phone; a test's own answers on the PC).
    interface Hooks {
        String version();                    // this version ("2.3.0")
        long versionCode();                  // the installed app's version code
        long apkVersionCode(File apk);       // a package file's version code, -1 when it can't be read
        boolean updateBusy();                // an app update is downloading or waits to be installed
        boolean hasAsset(String path);       // the APK has assets/<path>
        String shaderStamp();                // native_shaders/.apk as this APK writes it (Shaders.stamp)
        boolean backstageModsOn();           // BackstageSwitch.ON
        boolean backstagePlays(File dir);    // ModsPage.backstagePlays
        boolean backstageNewer(File dir);    // ModsPage.backstageNewer
        List<Long> openReports();            // when each report still open went (ms); null: not known (all logs stay)
    }

    static final class Item {
        int group;
        boolean ticked, dir, star;
        File path;
        String name = "", why = "";
        long size;

        @Override public String toString() {
            return group + (ticked ? " ticked " : " - ") + size + " " + path + " (" + why + ")";
        }
    }

    static final class List_ {
        final List<Item> items = new ArrayList<>();
        int leftAlone;
        String leftFirst = "", leftWhy = "";
    }

    static final class Result {
        int gone, stayed, stars;
        long size;
        String firstStayed = "", firstWhy = "";
    }

    // ---- paths

    // No link on the way from root to f (f itself too).
    static boolean noLink(File root, File f) {
        String r = root.getAbsolutePath(), p = f.getAbsolutePath();
        if (!p.startsWith(r) || (p.length() > r.length() && p.charAt(r.length()) != File.separatorChar)) return false;
        if (!Files.exists(f.toPath(), LinkOption.NOFOLLOW_LINKS)) return false;
        for (File at = f; at != null && at.getAbsolutePath().length() > r.length(); at = at.getParentFile())
            if (Files.isSymbolicLink(at.toPath())) return false;
        return true;
    }

    private static boolean ends(String s, String e) { return s.toLowerCase(Locale.ROOT).endsWith(e.toLowerCase(Locale.ROOT)); }

    private static File[] list(File d) {
        File[] f = d.listFiles();
        if (f == null) return new File[0];
        java.util.Arrays.sort(f, (x, y) -> x.getName().compareTo(y.getName()));
        return f;
    }

    // ---- the scan

    private static final class Scan {
        File game, cache;
        Hooks h;
        List_ out;
        String bundled = "";   // Mods/.bundled_state
    }

    private static Item add(Scan s, int group, File root, File path, long size, boolean dir, String name, String why) {
        if (!noLink(root, path)) return null;
        String p = path.getAbsolutePath();
        for (Item i : s.out.items) {   // (listed already, or in a folder that is)
            String q = i.path.getAbsolutePath();
            if (p.equals(q) || (i.dir && p.startsWith(q + File.separator))) return null;
        }
        Item it = new Item();
        it.group = group;
        it.ticked = group < TICKED_GROUPS;
        it.dir = dir;
        it.size = size;
        it.path = path;
        it.name = name;
        it.why = why;
        s.out.items.add(it);
        return it;
    }

    private static void leave(Scan s, File path, String why) {
        if (s.out.leftAlone++ > 0) return;
        s.out.leftFirst = path.getAbsolutePath();
        s.out.leftWhy = why;
    }

    private static void addFile(Scan s, int group, File root, File f, String name, String why) {
        if (f.isFile()) add(s, group, root, f, f.length(), false, name, why);
    }

    // ---- manifests

    static Map<String, String> manifest(File folder) {
        Map<String, String> m = new HashMap<>();
        File f = new File(folder, "manifest.txt");
        if (!f.isFile()) return m;
        try (BufferedReader r = new BufferedReader(new InputStreamReader(new FileInputStream(f), StandardCharsets.UTF_8))) {
            for (String l; (l = r.readLine()) != null;) {   // (the last line of a key counts)
                l = l.replace("\uFEFF", "").trim();
                int eq = l.indexOf('=');
                if (eq > 0) m.put(l.substring(0, eq), l.substring(eq + 1));
            }
        } catch (IOException ignored) {
        }
        return m;
    }

    static boolean ok(Map<String, String> m) {
        return !m.getOrDefault("type", "").isEmpty() && !m.getOrDefault("id", "").isEmpty();
    }

    // The same mod (mods_tab.c same_mod, and the same id=).
    static boolean sameMod(Map<String, String> a, Map<String, String> b) {
        if (!ok(a) || !ok(b) || !a.get("id").equalsIgnoreCase(b.get("id"))) return false;
        String x = a.getOrDefault("author", ""), y = b.getOrDefault("author", "");
        if (!x.isEmpty() && !y.isEmpty()) return x.equalsIgnoreCase(y);
        String n = a.getOrDefault("name", "");
        return !n.isEmpty() && n.equalsIgnoreCase(b.getOrDefault("name", ""));
    }

    // a above b ("1.10" is above "1.9"; mods_tab.c version_newer).
    static boolean newer(String a, String b) {
        int i = 0, k = 0;
        while (i < a.length() || k < b.length()) {
            long x = 0, y = 0;
            int i0 = i, k0 = k;
            while (i < a.length() && Character.isDigit(a.charAt(i))) x = Math.min(x * 10 + (a.charAt(i++) - '0'), 1L << 40);
            while (k < b.length() && Character.isDigit(b.charAt(k))) y = Math.min(y * 10 + (b.charAt(k++) - '0'), 1L << 40);
            if (x != y) return x > y;
            if (i == i0 && k == k0 && (i < a.length() || k < b.length())) break;
            if (i < a.length() && a.charAt(i) == '.') i++;
            if (k < b.length() && b.charAt(k) == '.') k++;
            if ((i < a.length() && !Character.isDigit(a.charAt(i))) || (k < b.length() && !Character.isDigit(b.charAt(k)))) break;
        }
        return false;
    }

    // A manifest in `folder` names this file as a value, or in a list of them.
    private static boolean manNames(File folder, String rel) {
        String want = rel.replace('\\', '/');
        for (String v : manifest(folder).values())
            for (String part : v.split(","))
                if (!part.trim().isEmpty() && part.trim().replace('\\', '/').equalsIgnoreCase(want)) return true;
        return false;
    }

    // The bundled mods' record names the bundle in this folder ("B\t<file>\t<version>\t<Kind\id>\t..."): its file, or null.
    private static String bundledFolder(Scan s, String kind, String id) {
        String want = kind + "\\" + id;
        for (String l : s.bundled.split("\n")) {
            String[] t = l.split("\t", -1);
            if (t.length >= 5 && t[0].equals("B") && t[3].equalsIgnoreCase(want)) return t[1];
        }
        return null;
    }

    private static boolean bundledFile(Scan s, String file, String rel) {
        String want = "F\t" + file + "\t" + rel.replace('/', '\\') + "\t";
        for (String l : s.bundled.split("\n")) if (l.regionMatches(true, 0, want, 0, want.length())) return true;
        return false;
    }

    // ---- whole folders (docs/JUNK_FILES.md 5)

    private static final String[] kExt = {".pac", ".dds", ".bin", ".ymb", ".ymk", ".mp3", ".mp4", ".bik", ".wma", ".m4a", ".aac",
        ".wav", ".flac", ".off"};
    private static final String[] kNames = {"disabled", "manifest.txt", "manifest.new", "info.txt", "pack.txt", "moves.txt",
        "threads.txt", "hctp.txt", "scenes.txt", "readme.txt", "read me.txt", "credits.txt", "license.txt", "licence.txt",
        ".applied", ".mm_project.txt"};

    private static boolean modFile(Scan s, File top, File here, String rel, String bundle) {
        String n = new File(rel).getName();
        for (String e : kExt) if (ends(n, e)) return true;
        for (String e : kNames) if (n.equalsIgnoreCase(e)) return true;
        return manNames(top, rel) || (!n.equals(rel) && manNames(here, n)) || (bundle != null && bundledFile(s, bundle, rel));
    }

    private static final class Tree {
        long size;
        int files;
        File bad;
        String why;
        boolean maker;
    }

    // A folder's size; false (t.bad, t.why) when it holds a link or - mod: - a file no mod has.
    private static boolean tree(Scan s, File top, String rel, boolean mod, String bundle, Tree t) {
        File dir = rel.isEmpty() ? top : new File(top, rel);
        File[] all = dir.listFiles();
        if (all == null) { t.why = "it can't be read"; t.bad = dir; return false; }
        for (File f : all) {
            String sub = rel.isEmpty() ? f.getName() : rel + "/" + f.getName();
            if (Files.isSymbolicLink(f.toPath())) { t.why = "there is a link in it"; t.bad = f; return false; }
            if (f.isDirectory()) {
                if (!tree(s, top, sub, mod, bundle, t)) return false;
            } else if (mod && !modFile(s, top, dir, sub, bundle)) {
                t.why = "it holds a file that isn't a mod's"; t.bad = f; return false;
            } else {
                t.size += f.length();
                t.files++;
                if (f.getName().equalsIgnoreCase(".mm_project.txt")) t.maker = true;
            }
        }
        return true;
    }

    private static Item addTree(Scan s, int group, File path, boolean mod, String bundle, String name, String why) {
        if (!path.isDirectory()) return null;
        if (!noLink(s.game, path)) { leave(s, path, "it is a link, or lies in one"); return null; }
        Tree t = new Tree();
        if (!tree(s, path, "", mod, bundle, t)) { leave(s, t.bad != null ? t.bad : path, t.why); return null; }
        Item it = add(s, group, s.game, path, t.size, true, name, why);
        if (it != null && t.maker) {   // (made or opened in the Mod Maker: maybe the player's own work, never ticked by itself)
            it.why = it.why.isEmpty() ? "made or opened in the Mod Maker" : it.why + "; made or opened in the Mod Maker";
            it.ticked = false;
            if (group == OLDER_MODS) it.group = OFF_MODS;
        }
        return it;
    }

    // Every *.tmp / *.part under a folder the game makes (docs 2: UserData/cache and the mods' overlays).
    private static void halves(Scan s, File dir, boolean deep) {
        if (!noLink(s.game, dir)) return;
        for (File f : list(dir)) {
            if (Files.isSymbolicLink(f.toPath())) continue;
            if (f.isDirectory()) { if (deep) halves(s, f, true); }
            else if (ends(f.getName(), ".tmp") || ends(f.getName(), ".part")) add(s, LEFTOVERS, s.game, f, f.length(), false, f.getName(), "half-written");
        }
    }

    // ---- groups 1, 2 (the folders of mods), 6, 7

    private static final class ModDir {
        File folder;
        Map<String, String> m;
        boolean off;
        String cant;
    }

    private static String cantUse(Scan s, int kind, ModDir d) {
        boolean stage = kKinds[kind][0].equals("Backstage");
        String needs = d.m.getOrDefault("needs", "").trim();
        if (!needs.isEmpty() && newer(needs, s.h.version())) {
            if (stage && !s.h.backstageModsOn()) return null;
            return "needs version " + needs;
        }
        if (stage) {
            if (!s.h.backstageModsOn()) return null;   // (off for everybody: they wait for the switch)
            if (s.h.backstageNewer(d.folder)) return "made for a newer version";
            return s.h.backstagePlays(d.folder) ? null : "its areas don't play in this version";
        }
        String main = kKinds[kind][2];
        if (main != null && !new File(d.folder, main).exists()) return "its " + main + " is missing";
        return null;
    }

    private static boolean onlyMarker(File dir) {
        File[] f = dir.listFiles();
        if (f == null) return false;
        for (File x : f) if (x.isDirectory() || (!x.getName().equalsIgnoreCase("disabled") && !x.getName().equalsIgnoreCase(".applied"))) return false;
        return true;
    }

    private static String title(ModDir d) {
        String v = d.m.getOrDefault("version", ""), n = d.m.getOrDefault("name", ""), f = d.folder.getName();
        v = v.isEmpty() ? "" : " " + v;
        return !n.isEmpty() && !n.equalsIgnoreCase(f) ? n + v + " (" + f + ")" : f + v;
    }

    private static void scanKind(Scan s, File mods, int kind) {
        File dir = new File(mods, kKinds[kind][0]);
        if (!dir.isDirectory()) return;
        if (!noLink(s.game, dir)) { leave(s, dir, "it is a link, or lies in one"); return; }
        List<ModDir> v = new ArrayList<>();
        for (File p : list(dir)) {
            if (!p.isDirectory()) continue;
            String f = p.getName();
            if (f.startsWith(".")) {   // (the Mod Maker's .<id>.new / .<id>.old)
                if (f.length() < 6 || (!ends(f, ".new") && !ends(f, ".old"))) continue;
                String id = f.substring(1, f.length() - 4);
                if (ends(f, ".old") && !ok(manifest(new File(dir, id)))) continue;   // (the only copy)
                addTree(s, LEFTOVERS, p, true, null, kKinds[kind][1] + ": " + id,
                    ends(f, ".new") ? "half of a save in the Mod Maker" : "the copy before a save in the Mod Maker");
                continue;
            }
            if (Files.isSymbolicLink(p.toPath())) { leave(s, p, "it is a link, or lies in one"); continue; }
            if (onlyMarker(p)) {
                addTree(s, LEFTOVERS, p, true, null, kKinds[kind][1] + ": " + f, "an empty folder, the mod is gone");
                continue;
            }
            ModDir m = new ModDir();
            m.folder = p;
            m.m = manifest(p);
            addFile(s, LEFTOVERS, s.game, new File(p, "manifest.new"), "manifest.new", "half of a rename");
            if (!ok(m.m)) continue;   // (no manifest that can be read: never compared, never listed)
            m.off = new File(p, "disabled").exists();
            v.add(m);
        }
        for (ModDir m : v) m.cant = cantUse(s, kind, m);
        for (ModDir m : v) {
            ModDir better = null;
            String ver = m.m.getOrDefault("version", "");
            if (m.off && !ver.isEmpty())
                for (ModDir k : v) {
                    String kv = k.m.getOrDefault("version", "");
                    if (k != m && !kv.isEmpty() && k.cant == null && sameMod(m.m, k.m) && newer(kv, ver)
                        && (better == null || newer(kv, better.m.get("version")))) better = k;
                }
            int group;
            String why;
            if (better != null) {
                group = OLDER_MODS;
                why = "switched off; version " + better.m.get("version") + " is there (" + better.folder.getName() + ")";
            } else if (m.cant != null) {
                group = UNUSABLE;
                why = m.cant + (m.off ? "; switched off" : "");
            } else if (m.off) {
                group = OFF_MODS;
                why = kKinds[kind][1];
            } else {
                continue;
            }
            String bundle = bundledFolder(s, kKinds[kind][0], m.folder.getName());
            if (bundle != null) why += "; comes with the port";
            Item it = addTree(s, group, m.folder, true, bundle, title(m), why);
            if (it != null) it.star = kind == 1;
        }
    }

    private static int kindOf(String name) {
        for (int i = 0; i < kKinds.length; i++) if (kKinds[i][0].equalsIgnoreCase(name)) return i;
        return -1;
    }

    private static void scanMods(Scan s) {
        File mods = new File(s.game, "Mods");
        if (!mods.isDirectory()) return;
        if (!noLink(s.game, mods)) { leave(s, mods, "it is a link, or lies in one"); return; }
        for (int i = 0; i < kKinds.length; i++) scanKind(s, mods, i);
        addTree(s, LEFTOVERS, new File(mods, ".incoming"), false, null, "Mods/.incoming", "half of an install");
        addTree(s, LEFTOVERS, new File(mods, ".compare"), false, null, "Mods/.compare", "half of an install");
        addFile(s, LEFTOVERS, s.game, new File(mods, ".bundled_state.part"), ".bundled_state.part", "half-written");
        for (File p : list(mods)) {
            String f = p.getName();
            if (!p.isDirectory()) continue;
            boolean isNew = f.startsWith(".new-"), isOld = f.startsWith(".old-");
            if (isNew || isOld) {   // Android: .new-<Kind>-<id>, .old-<Kind>-<id> (ModsPage.install)
                String rest = f.substring(5);
                int dash = rest.indexOf('-');
                int k = dash > 0 ? kindOf(rest.substring(0, dash)) : -1;
                String id = dash > 0 ? rest.substring(dash + 1) : "";
                if (k < 0 || id.isEmpty()) continue;
                if (isOld && !ok(manifest(new File(new File(mods, kKinds[k][0]), id)))) continue;   // (the only copy: put back at the next start)
                addTree(s, LEFTOVERS, p, true, null, kKinds[k][1] + ": " + id,
                    isNew ? "half of an install" : "the copy an update replaced");
            }
        }
        File olds = new File(mods, ".old");   // (the PC launcher's <Kind>-<id>-<n>)
        if (olds.isDirectory() && noLink(s.game, olds))
            for (File q : list(olds)) {
                String f = q.getName();
                int dash = f.indexOf('-'), last = f.lastIndexOf('-');
                if (!q.isDirectory() || dash <= 0 || last <= dash + 1 || last == f.length() - 1 || !f.substring(last + 1).matches("[0-9]+")) continue;
                int k = kindOf(f.substring(0, dash));
                String id = f.substring(dash + 1, last);
                if (k < 0 || !ok(manifest(new File(new File(mods, kKinds[k][0]), id)))) continue;   // (the only copy)
                addTree(s, LEFTOVERS, q, true, null, kKinds[k][1] + ": " + id, "the copy an update replaced");
            }
        File backups = new File(mods, ".backup");   // <Kind>-<id>-<yyyymmdd>-<hhmmss>
        if (backups.isDirectory() && noLink(s.game, backups))
            for (File q : list(backups)) {
                String f = q.getName();
                int dash = f.indexOf('-');
                int k = dash > 0 ? kindOf(f.substring(0, dash)) : -1;
                String rest = dash > 0 ? f.substring(dash + 1) : "";
                int n = rest.length();
                if (!q.isDirectory() || k < 0 || n < 17 || rest.charAt(n - 7) != '-' || rest.charAt(n - 16) != '-') continue;
                String id = rest.substring(0, n - 16), d = rest.substring(n - 15);
                addTree(s, BACKUPS, q, true, bundledFolder(s, kKinds[k][0], id), kKinds[k][1] + ": " + id,
                    "kept on " + d.substring(0, 4) + "-" + d.substring(4, 6) + "-" + d.substring(6, 8) + "; may hold your own changes");
            }
        for (String made : new String[] {"ArenaOverlay", "ArenaCrowdless", "ArenaAccess", "PacOverlay", "SuperstarOverlay"}) {
            File p = new File(mods, made);
            if (p.isDirectory()) halves(s, p, true);
        }
    }

    // ---- the other leftovers

    // Shaders.kFiles (the same names: Shaders itself is an Android class)
    static final String[] kShaderFiles = {"shaders.spv.pak", "shaders.spvc.pak", "pipelines.list"};

    private static boolean numbered(String f, String prefix, String suffix) {
        return f.length() > prefix.length() + suffix.length() && f.regionMatches(true, 0, prefix, 0, prefix.length()) && ends(f, suffix)
            && f.substring(prefix.length(), f.length() - suffix.length()).matches("[0-9]+");
    }

    private static boolean hex(String s) { return !s.isEmpty() && s.matches("[0-9a-fA-F]+"); }

    private static void scanLeftovers(Scan s) {
        File up = new File(s.game, "Reports/.upload");
        if (up.isDirectory() && noLink(s.game, up))
            for (File f : list(up)) {
                String n = f.getName();
                if (f.isFile() && (n.equalsIgnoreCase("match.zip") || (n.length() == 68 && ends(n, ".zip") && hex(n.substring(0, 64)))))
                    add(s, LEFTOVERS, s.game, f, f.length(), false, n, "a report's part, packed for sending");
            }
        for (String[] k : kKinds) {
            File p = new File(s.game, "UserData/OnlineMods/" + k[0]);
            if (!p.isDirectory() || !noLink(s.game, p)) continue;
            for (File q : list(p)) {
                String n = q.getName();
                int at = n.lastIndexOf('@');
                if (at <= 0 || !hex(n.substring(at + 1))) continue;
                addTree(s, LEFTOVERS, q, true, null, k[1] + ": " + n, "sent by another player for one online match");
            }
        }
        File cache = new File(s.game, "UserData/cache");
        if (cache.isDirectory()) halves(s, cache, false);
        // Android: the unpacks of this APK's assets stopped half-way (Shaders.install writes <name>.part, then renames)
        for (String n : kShaderFiles) addFile(s, LEFTOVERS, s.game, new File(s.game, "native_shaders/" + n + ".part"), "native_shaders/" + n + ".part", "half-written");
        File icons = new File(s.game, "pad_icons");
        if (icons.isDirectory() && noLink(s.game, icons))
            for (File f : list(icons)) {
                String n = f.getName();
                if (f.isFile() && ends(n, ".part") && s.h.hasAsset("pad_icons/" + n.substring(0, n.length() - 5)))
                    addFile(s, LEFTOVERS, s.game, f, "pad_icons/" + n, "half-written");
            }
    }

    // Android: the app's cache (getCacheDir). What our own downloads and installs keep there.
    private static void scanCache(Scan s) {
        File c = s.cache;
        if (c == null || !c.isDirectory()) return;
        Scan t = new Scan();   // (the same list, its own root)
        t.game = c;
        t.cache = c;
        t.h = s.h;
        t.out = s.out;
        t.bundled = s.bundled;
        File disc = new File(c, "discovery");   // DiscoverPage: discovery_<n>.part, its .part.tag, discovery.svrmod
        if (disc.isDirectory() && noLink(c, disc))
            for (File f : list(disc)) {
                String n = f.getName();
                if (!f.isFile()) continue;
                if (numbered(n, "discovery_", ".part")) add(t, LEFTOVERS, c, f, f.length(), false, n, "half a download from Discovery");
                else if (numbered(n, "discovery_", ".part.tag")) add(t, LEFTOVERS, c, f, f.length(), false, n, "belongs to half a download");
                else if (n.equalsIgnoreCase("discovery.svrmod")) add(t, LEFTOVERS, c, f, f.length(), false, n, "a download that is installed");
            }
        File rep = new File(c, "report");   // ReportForm: the report's zip, its match and mod zips (cleared once sent)
        if (rep.isDirectory() && noLink(c, rep))
            for (File f : list(rep)) {
                String n = f.getName();
                if (f.isFile() && (n.equalsIgnoreCase("report-match.zip") || (n.length() == 68 && ends(n, ".zip") && hex(n.substring(0, 64)))
                    || (n.length() == 34 && n.startsWith("SvR2011-report-") && ends(n, ".zip"))))
                    add(t, LEFTOVERS, c, f, f.length(), false, n, "a report's part, packed for sending");
            }
        File stage = new File(c, "mod_stage");   // ModsPage.install unpacks there first
        if (stage.isDirectory()) addTreeAt(t, stage, "mod_stage", "half of an install");
        addFile(t, LEFTOVERS, c, new File(c, "bundled_mods.zip"), "bundled_mods.zip", "the bundled mods' download");
        addFile(t, LEFTOVERS, c, new File(c, "bundle.svrmod"), "bundle.svrmod", "a bundled mod's copy for its install");
        addFile(t, LEFTOVERS, c, new File(c, "driver.zip"), "driver.zip", "a GPU driver's download");
        addFile(t, UPDATES, c, new File(c, "package.zip"), "package.zip", "a game package's copy, made for an install");
        File apk = new File(c, "update/SvR2011.apk");   // Updater.download
        if (apk.isFile() && !s.h.updateBusy()) {
            long code = s.h.apkVersionCode(apk);
            if (code >= 0 && code <= s.h.versionCode())
                add(t, UPDATES, c, apk, apk.length(), false, "update/SvR2011.apk", code == s.h.versionCode() ? "the update that is installed" : "an older version's app");
        }
    }

    private static void addTreeAt(Scan t, File dir, String name, String why) {
        if (!noLink(t.game, dir)) { leave(t, dir, "it is a link, or lies in one"); return; }
        Tree tr = new Tree();
        if (!tree(t, dir, "", false, null, tr)) { leave(t, tr.bad != null ? tr.bad : dir, tr.why); return; }
        add(t, LEFTOVERS, t.game, dir, tr.size, true, name, why);
    }

    // ---- group 3 on a phone: what older APKs unpacked and this one doesn't

    // native_shaders/<name> of Shaders.kFiles that this APK has no asset for: Shaders.install skips a missing asset and
    // leaves the old file. Only once this APK's unpack has run (its stamp in .apk), so the rest is current.
    private static void scanUnpacked(Scan s) {
        File mark = new File(s.game, "native_shaders/.apk");
        String stamp = "";
        try {
            if (mark.isFile()) stamp = new String(Files.readAllBytes(mark.toPath()), StandardCharsets.UTF_8);
        } catch (IOException ignored) {
        }
        if (!stamp.equals(s.h.shaderStamp())) return;   // (not unpacked for this APK yet: its next start does)
        for (String n : kShaderFiles) {
            File f = new File(s.game, "native_shaders/" + n);
            if (f.isFile() && !s.h.hasAsset("native_shaders/" + n))
                add(s, SHIPPED, s.game, f, f.length(), false, "native_shaders/" + n, "unpacked by an older version of the app, no longer used");
        }
    }

    // ---- group 5: logs and crash reports

    private static final String[] kLogDirs = {"logs", "logs", "UserData/crashes", "Reports"};
    private static final String[] kLogWhy = {"a game's log", "a match's record of events", "a crash report", "a report's zip"};

    // What a file belongs to (its game's / crash's name), or null.
    private static String logKey(int kind, String f) {
        int dot = f.lastIndexOf('.');
        if (dot < 0 || f.length() >= 64) return null;
        String ext = f.substring(dot).toLowerCase(Locale.ROOT);
        if (kind == 0) {   // svr2011_<n>.log, svr2011_<n>.<k>.log
            if (!f.regionMatches(true, 0, "svr2011_", 0, 8) || !ext.equals(".log")) return null;
            int e = 8;
            while (e < f.length() && Character.isDigit(f.charAt(e))) e++;
            if (e == 8 || (e != dot && (f.charAt(e) != '.' || !f.substring(e + 1, dot).matches("[0-9]+")))) return null;
            return f.substring(0, e);
        }
        if (kind == 1) return f.regionMatches(true, 0, "matchbox_", 0, 9) && ext.equals(".txt") ? f.substring(0, dot) : null;
        if (kind == 2) return f.regionMatches(true, 0, "crash_", 0, 6) && (ext.equals(".dmp") || ext.equals(".txt")) ? f.substring(0, dot) : null;
        return f.length() == 34 && f.startsWith("SvR2011-report-") && f.substring(15, 23).matches("[0-9]+") && f.charAt(23) == '-'
            && f.substring(24, 30).matches("[0-9]+") && ext.equals(".zip") ? f.substring(0, dot) : null;
    }

    private static final class Run {
        long time;
        boolean keep;
    }

    // What was newest when a report went (three before it, one after) stays.
    private static void keepFor(Map<String, Run> r, long t) {
        long under = t;
        for (int k = 0; k < 3; k++) {
            Run best = null;
            for (Run x : r.values()) if ((k > 0 ? x.time < under : x.time <= under) && (best == null || x.time > best.time)) best = x;
            if (best == null) break;
            for (Run x : r.values()) if (x.time == best.time) x.keep = true;
            under = best.time;
        }
        Run after = null;
        for (Run x : r.values()) if (x.time > t && (after == null || x.time < after.time)) after = x;
        if (after != null) after.keep = true;
    }

    private static void scanLogs(Scan s, long now) {
        List<Long> open = s.h.openReports();
        for (int k = 0; k < kLogDirs.length; k++) {
            File dir = new File(s.game, kLogDirs[k]);
            if (!dir.isDirectory() || !noLink(s.game, dir)) continue;
            Map<String, Run> r = new HashMap<>();
            File[] files = list(dir);
            for (File f : files) {
                String key = f.isFile() ? logKey(k, f.getName()) : null;
                if (key == null) continue;
                Run g = r.computeIfAbsent(key.toLowerCase(Locale.ROOT), x -> new Run());
                g.time = Math.max(g.time, f.lastModified());
            }
            long newest = 0;
            for (Run g : r.values()) newest = Math.max(newest, g.time);
            for (Run g : r.values()) g.keep = g.time == newest || g.time + LOG_DAYS * 86400000L > now;
            if (open == null) for (Run g : r.values()) g.keep = true;
            else for (long t : open) keepFor(r, t);
            for (File f : files) {
                String key = f.isFile() ? logKey(k, f.getName()) : null;
                Run g = key != null ? r.get(key.toLowerCase(Locale.ROOT)) : null;
                if (g == null || g.keep || g.time == 0) continue;
                add(s, LOGS, s.game, f, f.length(), false, f.getName(),
                    kLogWhy[k] + " from " + new SimpleDateFormat("yyyy-MM-dd", Locale.US).format(new Date(f.lastModified())));
            }
        }
    }

    // ---- the list

    private static String text(File f) {
        try {
            String t = new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
            return t.startsWith("\uFEFF") ? t.substring(1) : t;
        } catch (IOException e) {
            return "";
        }
    }

    // Looks through the game folder and the app's cache (null: none). Changes nothing.
    static List_ scan(File game, File cache, Hooks h, long now) throws IOException {
        if (game == null || !game.isDirectory()) throw new IOException("There is no game folder yet.");
        Scan s = new Scan();
        s.game = game.getAbsoluteFile();
        s.cache = cache != null ? cache.getAbsoluteFile() : null;
        s.h = h;
        s.out = new List_();
        s.bundled = text(new File(s.game, "Mods/.bundled_state")).replace("\r", "");
        scanMods(s);
        scanLeftovers(s);
        scanUnpacked(s);
        scanCache(s);
        scanLogs(s, now);
        Collections.sort(s.out.items, (x, y) -> x.group != y.group ? x.group - y.group
            : !x.name.equalsIgnoreCase(y.name) ? x.name.compareToIgnoreCase(y.name) : x.path.compareTo(y.path));
        return s.out;
    }

    // ---- cleaning (always for good: a phone has no Recycle Bin)

    static boolean deleteTree(File f) {
        if (Files.isSymbolicLink(f.toPath())) return f.delete();   // (the link, never what it points at)
        File[] all = f.isDirectory() ? f.listFiles() : null;
        if (all != null) for (File x : all) deleteTree(x);
        return f.delete() || !f.exists();
    }

    interface Log { void line(String s); }

    // Cleans what is ticked in `l`: looked at again first, only what the rules still name, the same size. `freeSlot`:
    // a removed superstar mod's number back (ModsPage.freeSuperstarSlot).
    static Result clean(File game, File cache, Hooks h, List_ l, long now, java.util.function.Consumer<File> freeSlot, Log log) throws IOException {
        Result r = new Result();
        List_ fresh = scan(game, cache, h, now);
        for (Item it : l.items) {
            if (!it.ticked) continue;
            Item same = null;
            for (Item n : fresh.items) if (n.group == it.group && n.size == it.size && n.path.equals(it.path)) same = n;
            if (same == null) { stayed(r, it, "it changed since the list was made", log); continue; }
            if (!deleteTree(it.path) || it.path.exists()) { stayed(r, it, "it is in use, or Android didn't let it go", log); continue; }
            r.gone++;
            r.size += it.size;
            if (it.star) {
                r.stars++;
                if (freeSlot != null) freeSlot.accept(it.path);
            }
            log.line("junk files: deleted for good: " + it.path + " (" + it.why + ")");
        }
        return r;
    }

    private static void stayed(Result r, Item it, String why, Log log) {
        if (r.stayed++ == 0) { r.firstStayed = it.path.getAbsolutePath(); r.firstWhy = why; }
        log.line("junk files: stayed (" + why + "): " + it.path);
    }

    // A line in logs/updater.log (as the PC launcher's update_log), so a report shows what was cleaned.
    static void logLine(File game, String text) {
        File d = new File(game, "logs");
        d.mkdirs();
        try (OutputStream o = new FileOutputStream(new File(d, "updater.log"), true)) {
            o.write(("[" + new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(new Date()) + "] launcher: " + text + "\n")
                .getBytes(StandardCharsets.UTF_8));
        } catch (IOException ignored) {
        }
    }

    // ---- Mods/.old-<Kind>-<id> whose mod isn't there: the player's only copy, put back (the PC launcher's olds_clear).
    // At the launcher's start and before an install of the same id. -> how many went back.
    static int oldsBack(File mods, Log log) {
        int n = 0;
        File[] all = mods.listFiles();
        if (all == null) return 0;
        for (File p : all) {
            String f = p.getName();
            if (!p.isDirectory() || !f.startsWith(".old-") || Files.isSymbolicLink(p.toPath())) continue;
            String rest = f.substring(5);
            int dash = rest.indexOf('-');
            String kind = dash > 0 ? rest.substring(0, dash) : "";
            if (kind.equals("MatchTypes")) kind = "MatchTypes";   // (put back too: only the list leaves match types out)
            else kind = kindOf(kind) >= 0 ? kKinds[kindOf(kind)][0] : "";
            String id = dash > 0 ? rest.substring(dash + 1) : "";
            if (kind.isEmpty() || id.isEmpty() || id.startsWith(".") || id.contains("/") || id.contains("\\")) continue;
            File dest = new File(new File(mods, kind), id);
            if (dest.exists() || !ok(manifest(p))) continue;   // (the mod is there: the install's own job; no manifest: no mod)
            dest.getParentFile().mkdirs();
            if (p.renameTo(dest)) {
                n++;
                log.line("mods: " + f + " put back as " + kind + "/" + id + " (its install stopped half-way)");
            } else {
                log.line("mods: " + f + " couldn't be put back as " + kind + "/" + id + ": left where it is");
            }
        }
        return n;
    }

    static String human(long n) {
        if (n < 1024) return n + " bytes";
        if (n < 1024 * 1024) return String.format(Locale.US, "%.0f KB", n / 1024.0);
        if (n < 1024L * 1024 * 1024) return String.format(Locale.US, "%.1f MB", n / 1048576.0);
        return String.format(Locale.US, "%.2f GB", n / 1073741824.0);
    }

}
