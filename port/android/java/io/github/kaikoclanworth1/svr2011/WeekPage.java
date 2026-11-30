// WWE SmackDown vs. Raw 2011 - Extra Universe Mode's week plan page (Settings -> Universe -> Edit week), the PC
// launcher's launcher/week_tab.c on a phone: seven days, Monday to Sunday - the stock show, no show, RAW, SmackDown,
// Superstars, an installed show mod (Mods/Shows) or a new custom show (its name, the show it is based on, an
// optional arena). The file it reads and writes is WeekPlan's (Saves/.universe/extra_plan.txt).

package io.github.kaikoclanworth1.svr2011;

import android.app.AlertDialog;
import android.graphics.Typeface;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.View;
import android.view.ViewGroup;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.TextView;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

final class WeekPage {
    private final LauncherActivity a_;
    private WeekPlan plan_;
    private TextView status_;
    private boolean filling_;
    private final Spinner[] show_ = new Spinner[7], base_ = new Spinner[7], arena_ = new Spinner[7];
    private final EditText[] name_ = new EditText[7];
    private final LinearLayout[] details_ = new LinearLayout[7];
    private final List<List<Integer>> arenaValues_ = new ArrayList<>();  // (each day's Arena list: the numbers)

    WeekPage(LauncherActivity a) { a_ = a; }

    static File planFile() { return new File(FileOps.saves(), ".universe/extra_plan.txt"); }

    static File showsDir() { return new File(InstallActivity.gameFolder(), "Mods/Shows"); }

    void open(boolean modeOn) {
        plan_ = new WeekPlan(InstallActivity.installed() ? planFile() : null, showsDir(), modeOn);
        LinearLayout box = new LinearLayout(a_);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(a_.dp(16), a_.dp(8), a_.dp(16), a_.dp(8));
        box.addView(a_.text("One show a day. RAW, SmackDown and Superstars at most once a week each - a day left on "
            + "its stock show counts. Each custom show once a week. The pay-per-view keeps the last Sunday of the "
            + "month: the plan's Sunday runs on the other Sundays. A custom show plays like the show it is based on "
            + "(match style and roster). The game reads the plan when it starts.", 13, LauncherActivity.kDim));
        filling_ = true;
        for (int d = 0; d < 7; d++) box.addView(day(d));
        filling_ = false;
        status_ = a_.text(plan_.opened(), 14, LauncherActivity.kText);
        status_.setPadding(0, a_.dp(12), 0, a_.dp(4));
        box.addView(status_);
        ScrollView scroll = new ScrollView(a_);
        scroll.addView(box);
        AlertDialog dialog = new AlertDialog.Builder(a_, AlertDialog.THEME_DEVICE_DEFAULT_DARK)
            .setTitle("Week plan")
            .setView(scroll)
            .setPositiveButton("Save week", null)
            .setNeutralButton("Stock week", null)
            .setNegativeButton("Back", null)
            .setCancelable(false)
            .create();
        dialog.setOnShowListener(x -> {
            // (the buttons set here: a refused save or Stock week keeps the page open)
            dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> save());
            dialog.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener(v -> {
                plan_.stockWeek();
                reload();
            });
            dialog.getButton(AlertDialog.BUTTON_NEGATIVE).setOnClickListener(v -> leave(dialog));
        });
        dialog.show();
    }

    private boolean save() {
        String text = plan_.save();
        status_.setText(text);
        if (plan_.saved) a_.status(text);
        return plan_.saved;
    }

    // Back with unsaved changes: Save / Don't save / Cancel (as the PC page).
    private void leave(AlertDialog dialog) {
        if (!plan_.dirty) {
            dialog.dismiss();
            return;
        }
        new AlertDialog.Builder(a_, AlertDialog.THEME_DEVICE_DEFAULT_DARK)
            .setMessage("Save the week plan?")
            .setPositiveButton("Save", (d, w) -> {
                if (save()) dialog.dismiss();  // (a rule broken: stay, the status line says which)
            })
            .setNeutralButton("Don't save", (d, w) -> dialog.dismiss())
            .setNegativeButton("Cancel", null)
            .show();
    }

    private Spinner spinner(List<String> labels) {
        Spinner sp = new Spinner(a_, Spinner.MODE_DROPDOWN);
        ArrayAdapter<String> ad = new ArrayAdapter<String>(a_, android.R.layout.simple_spinner_item, labels) {
            @Override
            public View getView(int position, View convertView, ViewGroup parent) {
                TextView t = (TextView) super.getView(position, convertView, parent);
                t.setTextColor(LauncherActivity.kText);
                t.setTextSize(15);
                return t;
            }
        };
        ad.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        sp.setAdapter(ad);
        return sp;
    }

    private interface Chosen { void at(int position); }

    private static void onChoose(Spinner sp, Chosen c) {
        sp.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int position, long id) { c.at(position); }

            @Override
            public void onNothingSelected(AdapterView<?> parent) {}
        });
    }

    private LinearLayout labelled(String label, View control) {
        LinearLayout r = new LinearLayout(a_);
        r.setGravity(android.view.Gravity.CENTER_VERTICAL);
        TextView t = a_.text(label, 14, LauncherActivity.kDim);
        r.addView(t, new LinearLayout.LayoutParams(a_.dp(90), ViewGroup.LayoutParams.WRAP_CONTENT));
        r.addView(control, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        return r;
    }

    // A day: its Show list, and for a custom show (or a show mod, greyed: the mod's own) Name / Based on / Arena.
    private View day(int d) {
        LinearLayout c = new LinearLayout(a_);
        c.setOrientation(LinearLayout.VERTICAL);
        c.setBackground(a_.rounded(LauncherActivity.kCard, 12));
        c.setPadding(a_.dp(12), a_.dp(8), a_.dp(12), a_.dp(8));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = a_.dp(10);
        c.setLayoutParams(lp);
        TextView title = a_.text(WeekPlan.kDays[d], 16, LauncherActivity.kText);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        c.addView(title);

        List<String> shows = new ArrayList<>();
        shows.add("Stock: " + (WeekPlan.kStock[d] != 0 ? WeekPlan.typeName(WeekPlan.kStock[d]) : "no show"));
        shows.add("No show");
        shows.add("RAW");
        shows.add("SmackDown");
        shows.add("Superstars");
        shows.add("New custom show…");
        for (WeekPlan.ShowMod m : plan_.mods) shows.add("Show: " + m.name);
        show_[d] = spinner(shows);
        c.addView(show_[d]);

        details_[d] = new LinearLayout(a_);
        details_[d].setOrientation(LinearLayout.VERTICAL);
        EditText name = new EditText(a_);
        name.setSingleLine(true);
        name.setTextColor(LauncherActivity.kText);
        name.setHintTextColor(LauncherActivity.kDim);
        name.setHint("The show's name");
        name.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_WORDS
            | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        name.setFilters(new InputFilter[] {new InputFilter.LengthFilter(WeekPlan.kNameMax)});
        name_[d] = name;
        details_[d].addView(labelled("Name", name));
        List<String> bases = new ArrayList<>();
        for (String b : WeekPlan.kBaseNames) bases.add(b);
        base_[d] = spinner(bases);
        details_[d].addView(labelled("Based on", base_[d]));
        arenaValues_.add(new ArrayList<>());
        arena_[d] = spinner(new ArrayList<>());
        details_[d].addView(labelled("Arena", arena_[d]));
        c.addView(details_[d]);

        show(d);
        onChoose(show_[d], p -> {
            if (filling_ || p == plan_.days[d].sel) return;
            plan_.setShow(d, p);
            filling_ = true;
            show(d);
            filling_ = false;
            changed();
        });
        name.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int x, int y, int z) {}
            @Override public void onTextChanged(CharSequence s, int x, int y, int z) {}
            @Override
            public void afterTextChanged(Editable s) {
                if (filling_ || s.toString().equals(plan_.days[d].name)) return;
                plan_.setName(d, s.toString());
                changed();
            }
        });
        onChoose(base_[d], p -> {
            if (filling_ || p == plan_.days[d].base) return;
            plan_.setBase(d, p);
            changed();
        });
        onChoose(arena_[d], p -> {
            int v = arenaValues_.get(d).get(p);
            if (filling_ || v == plan_.days[d].arena) return;
            plan_.setArena(d, v);
            changed();
        });
        return c;
    }

    // A day's controls from the plan (week_tab.c's row_set / row_enable / arena_set).
    @SuppressWarnings("unchecked")
    private void show(int d) {
        WeekPlan.Day r = plan_.days[d];
        show_[d].setSelection(r.sel, false);
        if (!name_[d].getText().toString().equals(r.name)) name_[d].setText(r.name);
        base_[d].setSelection(r.base, false);
        // the Arena list: the base show's, 0-18 by name, and the plan's "Arena <n>" when it is above 18
        List<Integer> values = arenaValues_.get(d);
        ArrayAdapter<String> ad = (ArrayAdapter<String>) arena_[d].getAdapter();
        values.clear();
        ad.clear();
        values.add(-1);
        ad.add("Base show's arena");
        for (int k = 0; k < WeekPlan.kArenas.length; k++) {
            values.add(k);
            ad.add(WeekPlan.kArenas[k]);
        }
        if (r.arena >= WeekPlan.kArenas.length) {
            values.add(r.arena);
            ad.add("Arena " + r.arena + (r.arena < WeekPlan.kPassed ? "" : " (not used - base show's arena)"));
        }
        ad.notifyDataSetChanged();
        arena_[d].setSelection(Math.max(0, values.indexOf(r.arena)), false);
        boolean custom = r.sel == WeekPlan.CUSTOM, mod = plan_.modOfSel(r.sel) != null;
        details_[d].setVisibility(custom || mod ? View.VISIBLE : View.GONE);
        name_[d].setEnabled(custom);
        base_[d].setEnabled(custom);
        arena_[d].setEnabled(custom);
    }

    private void reload() {
        filling_ = true;
        for (int d = 0; d < 7; d++) show(d);
        filling_ = false;
        changed();
    }

    private void changed() { status_.setText(plan_.state()); }
}
