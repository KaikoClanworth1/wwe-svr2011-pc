// WWE SmackDown vs. Raw 2011 - Extra Universe Mode's week plan (the data behind WeekPage): the PC launcher's
// launcher/week_tab.c in Java, line for line where it reads and writes, so a plan saved on a phone is the file the
// PC launcher writes for the same choices (PC JVM tests compare the two). No Android classes here.
//
// The plan file is the game's (src/extra_universe.h, src/extra_universe.cpp ReadPlan): Saves/.universe/extra_plan.txt,
// "#" lines and lines without "=" skipped; the day is the key's first three letters; a value is raw / smackdown /
// superstars / none, a show mod (its folder or name: "tue=nxt"), or a show typed by hand "<name>,<base>[,<arena>]".
// A day left out keeps its stock show. The game refuses the whole plan (the stock week, a log line) when a stock show
// is on two days - counting the days left on their stock show - so save() refuses it here first, with the reason.
//
// Show mods: Mods/Shows/<folder>/manifest.txt (type=show; name=, base=raw|smackdown|superstars, arena=<number>,
// day=<weekday> - a suggestion used when there is no plan yet); a "disabled" file in the folder turns it off.
//
// Arena: -1 the base show's (no number written), 0-18 by name; 19-29 read from a plan stay ("Arena <n>": the game
// takes 0-29); a number above 29 shows as not used and is saved without it.
//
// One difference from week_tab.c: a UTF-8 mark at the file's start is skipped (the game skips it; the PC launcher
// read that first line as one it doesn't understand).

package io.github.kaikoclanworth1.svr2011;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

final class WeekPlan {
    static final String[] kDays = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
    static final String[] kKeys = {"mon", "tue", "wed", "thu", "fri", "sat", "sun"};
    // The stock week (extra_universe.cpp StockType): 1 RAW, 2 SmackDown, 4 Superstars; Sunday's pay-per-view is the
    // month's last Sunday only, outside the plan.
    static final int[] kStock = {1, 0, 0, 4, 2, 0, 0};
    static final String[] kBaseKeys = {"raw", "smackdown", "superstars"};
    static final String[] kBaseNames = {"RAW", "SmackDown", "Superstars"};
    // The stock arenas by number (bgNN.pac; names as the Mod Maker's g_arenas) - 0-18, the ones known by name.
    static final String[] kArenas = {"SmackDown", "RAW", "ECW", "Tribute to the Troops", "SummerSlam",
        "Breaking Point", "Hell in a Cell", "Survivor Series", "TLC", "Royal Rumble", "Elimination Chamber",
        "WrestleMania XXVI", "Backlash", "Judgment Day", "Night of Champions", "The Bash", "Extreme Rules",
        "Superstars", "Bragging Rights"};
    static final int kPassed = 30;   // (the numbers the game passes on for a show: 0-29)
    static final int kNameMax = 47;  // (the game keeps 47 bytes of a name)
    static final int kModsMax = 64;
    // A day's Show choice (the list's order): mods from MODS on.
    static final int STOCK = 0, NONE = 1, RAW = 2, SMACKDOWN = 3, SUPERSTARS = 4, CUSTOM = 5, MODS = 6;
    static final String kHeader = "# Extra Universe Mode - the week plan (the launcher's Settings -> Universe -> Edit "
        + "week).\n# A day left out keeps its stock show.\n";

    static final class ShowMod {
        String folder, name;
        int base, arena = -1, day = -1;  // (base 0-2; arena / day: -1 when the manifest has none)
    }

    // A day: its Show choice; Name / Based on (0-2) / Arena as on the PC page's row (a show mod's own, shown greyed).
    static final class Day {
        int sel = STOCK, base = 0, arena = -1;
        String name = "";
    }

    final File file, showsDir;  // (file null: no game folder)
    final boolean modeOn;
    final List<ShowMod> mods = new ArrayList<>();
    final Day[] days = new Day[7];
    boolean dirty, odd, suggested;

    WeekPlan(File planFile, File shows, boolean on) {
        file = planFile;
        showsDir = shows;
        modeOn = on;
        for (int d = 0; d < 7; d++) days[d] = new Day();
        scanMods();
        load();
    }

    static int typeOfSel(int sel) { return sel == RAW ? 1 : sel == SMACKDOWN ? 2 : sel == SUPERSTARS ? 4 : 0; }
    static String typeName(int t) { return t == 1 ? "RAW" : t == 2 ? "SmackDown" : "Superstars"; }
    ShowMod modOfSel(int sel) { return sel >= MODS && sel < MODS + mods.size() ? mods.get(sel - MODS) : null; }

    // week_tab.c's trim8: spaces, tabs, CR and LF off the end; spaces and tabs off the start.
    static String trim8(String s) {
        int n = s.length(), a = 0;
        while (n > 0 && " \t\r\n".indexOf(s.charAt(n - 1)) >= 0) n--;
        while (a < n && (s.charAt(a) == ' ' || s.charAt(a) == '\t')) a++;
        return s.substring(a, n);
    }

    static int baseOf(String s) {
        for (int k = 0; k < 3; k++) if (s.equalsIgnoreCase(kBaseKeys[k])) return k;
        return -1;
    }

    // atoi of a value that starts with a digit (week_tab.c reads a number only then).
    static int number(String v) {
        long n = 0;
        for (int i = 0; i < v.length() && Character.isDigit(v.charAt(i)) && v.charAt(i) < 128; i++)
            n = Math.min(Integer.MAX_VALUE, n * 10 + (v.charAt(i) - '0'));
        return (int) n;
    }

    static boolean digitFirst(String v) { return !v.isEmpty() && v.charAt(0) >= '0' && v.charAt(0) <= '9'; }

    static String cut(String s) { return s.length() > kNameMax ? s.substring(0, kNameMax) : s; }

    // A text file's lines (UTF-8; a UTF-8 mark at the start skipped).
    static List<String> lines(File f) throws IOException {
        List<String> out = new ArrayList<>();
        try (BufferedReader r = new BufferedReader(new InputStreamReader(new FileInputStream(f), StandardCharsets.UTF_8))) {
            String line;
            while ((line = r.readLine()) != null) {
                if (out.isEmpty() && line.startsWith("﻿")) line = line.substring(1);
                out.add(line);
            }
        }
        return out;
    }

    // The installed, switched-on show mods (Mods/Shows/<folder>/manifest.txt, type=show, a base) in the folder's
    // order (Windows lists a folder by name, letter case aside).
    void scanMods() {
        mods.clear();
        File[] list = showsDir == null ? null : showsDir.listFiles();
        if (list == null) return;
        Arrays.sort(list, (a, b) -> a.getName().compareToIgnoreCase(b.getName()));
        for (File f : list) {
            String folder = f.getName();
            if (!f.isDirectory() || folder.startsWith(".") || mods.size() >= kModsMax || folder.length() >= 64) continue;
            if (new File(f, "disabled").exists()) continue;  // (switched off)
            File manifest = new File(f, "manifest.txt");
            if (!manifest.isFile()) continue;
            ShowMod m = new ShowMod();
            m.folder = folder;
            m.name = "";
            m.base = -1;
            boolean isShow = false;
            try {
                for (String line : lines(manifest)) {
                    int eq = line.indexOf('=');
                    if (eq < 0 || line.startsWith("#")) continue;
                    String key = trim8(line.substring(0, eq)), v = trim8(line.substring(eq + 1));
                    if (key.equalsIgnoreCase("type")) isShow = v.equalsIgnoreCase("show");
                    else if (key.equalsIgnoreCase("name")) m.name = cut(v);
                    else if (key.equalsIgnoreCase("base")) m.base = baseOf(v);
                    else if (key.equalsIgnoreCase("arena") && digitFirst(v)) m.arena = number(v);
                    else if (key.equalsIgnoreCase("day"))
                        for (int d = 0; d < 7; d++) if (v.regionMatches(true, 0, kKeys[d], 0, 3)) m.day = d;
                }
            } catch (IOException e) {
                continue;
            }
            if (!isShow || m.base < 0) continue;
            if (m.name.isEmpty()) m.name = folder;
            mods.add(m);
        }
    }

    // A plan value that names a show mod (its folder or its name), or -1.
    int modNamed(String v) {
        for (int i = 0; i < mods.size(); i++)
            if (v.equalsIgnoreCase(mods.get(i).folder) || v.equalsIgnoreCase(mods.get(i).name)) return i;
        return -1;
    }

    // week_tab.c's row_enable: a show mod's row shows the mod's name, base and arena.
    void fill(int d) {
        ShowMod m = modOfSel(days[d].sel);
        if (m == null) return;
        days[d].name = m.name;
        days[d].base = m.base;
        days[d].arena = m.arena;
    }

    void rowSet(int d, int sel, String name, int base, int arena) {
        Day r = days[d];
        r.sel = sel;
        r.name = name == null ? "" : name;
        r.base = base >= 0 && base < 3 ? base : 0;
        r.arena = arena;
        fill(d);
    }

    void load() {
        for (int d = 0; d < 7; d++) rowSet(d, STOCK, null, 0, -1);
        odd = false;
        boolean havePlan = false;
        List<String> text = null;
        if (file != null && file.isFile()) {
            try {
                text = lines(file);
            } catch (IOException e) {
                text = null;
            }
        }
        if (text != null) {
            havePlan = true;
            for (String line : text) {
                int eq = line.indexOf('=');
                String s = line;
                int a = 0;
                while (a < s.length() && (s.charAt(a) == ' ' || s.charAt(a) == '\t')) a++;
                s = s.substring(a);
                if (s.isEmpty() || s.charAt(0) == '#' || eq < 0) continue;
                String key = s.substring(0, s.indexOf('='));
                int d = 0;
                while (d < 7 && !(key.length() >= 3 && key.regionMatches(true, 0, kKeys[d], 0, 3))) d++;
                if (d == 7) {
                    odd = true;
                    continue;
                }
                // (up to 4 parts: the 4th keeps the rest - more than 3 is not a plan line)
                String[] parts = s.substring(s.indexOf('=') + 1).split(",", 4);
                for (int k = 0; k < parts.length; k++) parts[k] = trim8(parts[k]);
                int n = parts.length, sel = -1, base = -1, arena = -1;
                String name = "";
                if (n == 1) {
                    String v = parts[0];
                    sel = v.equalsIgnoreCase("none") ? NONE : v.equalsIgnoreCase("raw") ? RAW
                        : v.equalsIgnoreCase("smackdown") ? SMACKDOWN : v.equalsIgnoreCase("superstars") ? SUPERSTARS : -1;
                    if (sel < 0 && !v.isEmpty()) {  // (a show mod, by folder or name)
                        name = cut(v);
                        int k = modNamed(name);
                        sel = k >= 0 ? MODS + k : -1;
                    }
                } else if (n <= 3) {
                    base = baseOf(parts[1]);
                    if (base >= 0 && !parts[0].isEmpty()) {
                        sel = CUSTOM;
                        name = cut(parts[0]);
                        if (n == 3 && digitFirst(parts[2])) arena = number(parts[2]);
                    }
                }
                if (sel < 0) {
                    odd = true;
                    continue;
                }
                rowSet(d, sel, name, base, arena);
            }
        }
        suggested = false;
        if (!havePlan)  // (no plan yet: the show mods on the days their makers suggest)
            for (int i = 0; i < mods.size(); i++) {
                ShowMod m = mods.get(i);
                if (m.day >= 0 && days[m.day].sel == STOCK) {
                    rowSet(m.day, MODS + i, null, 0, -1);
                    suggested = true;
                }
            }
        dirty = suggested;
    }

    // ── changes (the page's controls) ────────────────────────────────────

    // A day's Show list changed: from a show mod to a new custom show, a fresh name (week_tab.c's R_SHOW change).
    void setShow(int d, int sel) {
        if (sel < STOCK || sel >= MODS + mods.size()) return;
        Day r = days[d];
        r.sel = sel;
        if (sel == CUSTOM && modNamed(r.name) >= 0) {
            r.name = "";
            r.arena = -1;
        }
        fill(d);
        dirty = true;
    }

    void setName(int d, String name) {
        days[d].name = cut(name);
        dirty = true;
    }

    void setBase(int d, int base) {
        days[d].base = base >= 0 && base < 3 ? base : 0;
        dirty = true;
    }

    // -1 the base show's arena, 0-18 by name, else a number read from the plan.
    void setArena(int d, int arena) {
        days[d].arena = arena;
        dirty = true;
    }

    void stockWeek() {
        for (int d = 0; d < 7; d++) rowSet(d, STOCK, null, 0, -1);
        dirty = true;
    }

    // The arena number saved for a custom day: -1 none (the base show's, or above 29).
    static int arenaSaved(int arena) { return arena >= 0 && arena < kPassed ? arena : -1; }

    static String trimName(String s) {
        int n = s.length(), a = 0;
        while (n > 0 && " \t\r\n".indexOf(s.charAt(n - 1)) >= 0) n--;
        while (a < n && (s.charAt(a) == ' ' || s.charAt(a) == '\t')) a++;
        return s.substring(a, n);
    }

    // The rules (the game's, and each show once a week - its cards are kept per name): null, or why not.
    String check() {
        int[] count = new int[5], first = {-1, -1, -1, -1, -1};
        String[] names = new String[7];
        for (int d = 0; d < 7; d++) {
            Day r = days[d];
            int t = r.sel == STOCK ? kStock[d] : typeOfSel(r.sel);
            ShowMod m = modOfSel(r.sel);
            names[d] = "";
            if (t != 0) {
                if (count[t]++ > 0 && first[t] >= 0)
                    return typeName(t) + " is on " + kDays[first[t]] + " and " + kDays[d] + ": a stock show at most once "
                        + "a week (a day left on its stock show counts). Make one of them a custom show based on "
                        + typeName(t) + ".";
                first[t] = d;
            }
            if (m != null) names[d] = m.name;
            if (r.sel == CUSTOM) {
                names[d] = trimName(r.name);
                if (names[d].isEmpty()) return kDays[d] + ": the new custom show needs a name.";
                for (int i = 0; i < names[d].length(); i++) {
                    char c = names[d].charAt(i);
                    if (c < 32 || c > 126 || c == ',' || c == '=')
                        return kDays[d] + ": a show's name is letters, numbers, spaces and simple marks (no commas, no = "
                            + "and no accents - the game's menus show plain letters).";
                }
                if (names[d].charAt(0) == '#') return kDays[d] + ": a show's name can't start with #.";
                if (modNamed(names[d]) >= 0)
                    return kDays[d] + ": a show mod is called " + names[d] + " - pick it in the Show list, or give this "
                        + "show another name.";
            }
            if (!names[d].isEmpty())
                for (int e = 0; e < d; e++)
                    if (!names[e].isEmpty() && names[e].equalsIgnoreCase(names[d]))
                        return names[d] + " is on " + kDays[e] + " and " + kDays[d] + ": each show once a week (its "
                            + "cards are kept by its name).";
        }
        return null;
    }

    // The status line now (week_tab.c's show_state).
    String state() {
        if (file == null) return "The game isn't installed yet (Install tab).";
        String why = check();
        if (why != null) return why;
        for (int d = 0; d < 7; d++)
            if (days[d].sel == CUSTOM && days[d].arena >= kPassed)
                return kDays[d] + ": arena " + days[d].arena + " is outside 0-29 - the game uses the base show's arena "
                    + "there, and Save week writes the day without it.";
        return modeOn ? (dirty ? "Not saved yet." : "")
            : "Extra Universe Mode is off (above): the game keeps the stock week until it is switched on.";
    }

    // The status line just after the plan was read.
    String opened() {
        if (odd) return "The plan file had lines the launcher doesn't understand (or a show mod that is not installed "
            + "or is switched off) - those days show their stock show. Save week writes the plan as shown.";
        if (suggested && file != null && modeOn)
            return "No plan yet: the show mods are on the days they suggest. Save week to keep it.";
        return state();
    }

    // The file's text for the days as they are (no lines: the stock week, no file).
    String text() {
        StringBuilder s = new StringBuilder(kHeader);
        for (int d = 0; d < 7; d++) {
            Day r = days[d];
            ShowMod m = modOfSel(r.sel);
            if (r.sel == STOCK) continue;
            if (m != null) {  // (a show mod: by its folder)
                s.append(kKeys[d]).append('=').append(m.folder).append('\n');
            } else if (r.sel == CUSTOM) {
                s.append(kKeys[d]).append('=').append(trimName(r.name)).append(',').append(kBaseKeys[r.base]);
                int arena = arenaSaved(r.arena);
                if (arena >= 0) s.append(',').append(arena);
                s.append('\n');
            } else {
                s.append(kKeys[d]).append('=').append(r.sel == NONE ? "none" : kBaseKeys[r.sel - RAW]).append('\n');
            }
        }
        return s.toString();
    }

    boolean saved;  // (the last save() wrote it)

    // Save week: the status line's text; saved says whether it was written.
    String save() {
        saved = false;
        if (file == null) return state();
        String why = check();
        if (why != null) return why;
        String text = text();
        boolean lines = !text.equals(kHeader);
        file.getAbsoluteFile().getParentFile().mkdirs();  // (Saves/.universe; Saves is there once the game ran)
        File tmp = new File(file.getPath() + ".tmp");
        if (!lines) {  // (the stock week: no plan)
            tmp.delete();
            if (file.exists() && !file.delete()) return "The week plan could not be saved.";
        } else {
            try (OutputStream out = new FileOutputStream(tmp)) {
                out.write(text.getBytes(StandardCharsets.UTF_8));
            } catch (IOException e) {
                tmp.delete();
                return "The week plan could not be saved (is the game folder read-only?).";
            }
            try {
                java.nio.file.Files.move(tmp.toPath(), file.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
            } catch (Exception e) {
                tmp.delete();
                return "The week plan could not be saved.";
            }
        }
        dirty = false;
        saved = true;
        return !modeOn ? "Saved. Extra Universe Mode is off (above): switch it on for the game to use it."
            : lines ? "Saved. The game uses it the next time it starts." : "Saved: the stock week (no plan file).";
    }
}
