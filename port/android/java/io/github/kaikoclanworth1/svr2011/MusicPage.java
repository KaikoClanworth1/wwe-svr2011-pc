// WWE SmackDown vs. Raw 2011 - the player's own entrance music on the phone (suggestion 637eaf), on the Movies &
// music tab under the movies.
//
// The game already plays songs from the game folder's Music folder on Android (music.cpp: the phone's decoders,
// AMediaExtractor + AMediaCodec): CREATE AN ENTRANCE -> FINALIZE -> MUSIC -> USER PLAYLIST lists each loose song by
// its name (a sub-folder is one playlist), and the jukebox's MY MUSIC plays them in the menus. Until now the only way
// in was a file manager. Here the system file picker chooses songs (several at once) and they are copied in on a
// background thread, with names the game shows well: accents folded (MoviesPage.fold), only plain characters kept,
// 39 at most (the game's own name length) - a taken name gets " (2)". Types the game can't play are refused. The
// list has Play (a short preview) and Delete. The Music folder gets a .nomedia: the songs stay out of the phone's
// music app; the game and the jukebox open them by path.
//
// The same card a second time (sounds) fills the Sounds folder beside it: sound effects for a Story Designer scene
// (src/story_music.cpp, SOUND -> MY SOUNDS).
//
// Test aid (launch extra svr2011_test_music_import=<path>[|<path>...]): those files are copied in as a pick would.

package io.github.kaikoclanworth1.svr2011;

import android.content.ClipData;
import android.content.Intent;
import android.media.MediaPlayer;
import android.net.Uri;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

final class MusicPage {
    // What the game plays on Android (music.cpp kExtensions).
    static final String[] kTypes = {".mp3", ".m4a", ".aac", ".wav", ".flac", ".ogg"};
    static final int kNameChars = 39;  // (the game's playlist names: music.cpp kGameNameChars)

    private final LauncherActivity a_;
    private final boolean sounds_;  // (the Sounds folder, else Music)
    private LinearLayout list_;
    private MediaPlayer player_;
    private File playing_;  // (the song the preview plays)
    private boolean busy_;

    MusicPage(LauncherActivity a, boolean sounds) {
        a_ = a;
        sounds_ = sounds;
    }

    private File folder() { return new File(InstallActivity.gameFolder(), sounds_ ? "Sounds" : "Music"); }
    private String one() { return sounds_ ? "sound" : "song"; }
    private String where() {
        return sounds_ ? "STORY DESIGNER → a scene's SOUND → MY SOUNDS" : "CREATE AN ENTRANCE → FINALIZE → MUSIC → CUSTOM MUSIC";
    }

    // ---- names (plain Java: the PC JVM tests these) ----

    // The type of a song by its file name, else by its MIME type; null when the game can't play it.
    static String typeOf(String fileName, String mime) {
        String n = fileName == null ? "" : fileName.toLowerCase();
        for (String t : kTypes)
            if (n.endsWith(t)) return t;
        if (mime == null) return null;
        switch (mime.toLowerCase()) {
            case "audio/mpeg": case "audio/mp3": case "audio/mpeg3": return ".mp3";
            case "audio/mp4": case "audio/x-m4a": case "audio/m4a": return ".m4a";
            case "audio/aac": case "audio/x-aac": case "audio/aacp": return ".aac";
            case "audio/wav": case "audio/x-wav": case "audio/wave": return ".wav";
            case "audio/flac": case "audio/x-flac": return ".flac";
            case "audio/ogg": case "application/ogg": case "audio/vorbis": return ".ogg";
            default: return null;
        }
    }

    // A song's name as the game will list it: accents folded, letters, digits, space and - _ ' ( ) & . kept,
    // 39 characters at most; "Song" when nothing is left.
    static String cleanName(String s) {
        StringBuilder b = new StringBuilder();
        for (char c : s.toCharArray()) {
            char ch = MoviesPage.fold(c);
            if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == ' '
                    || ch == '-' || ch == '_' || ch == '\'' || ch == '(' || ch == ')' || ch == '&' || ch == '.')
                b.append(ch);
            if (b.length() == kNameChars) break;
        }
        String out = b.toString().trim().replaceAll(" +", " ");
        while (out.endsWith(".")) out = out.substring(0, out.length() - 1).trim();
        return out.isEmpty() ? "Song" : out;
    }

    // The file a song is copied to: <name><type> in `dir`, " (2)", " (3)"... when taken (any type counts: the game
    // lists a song by its name alone).
    static File target(File dir, String name, String type) {
        String stem = name;
        for (int n = 2; ; n++) {
            boolean taken = false;
            for (String t : kTypes)
                if (new File(dir, stem + t).exists()) taken = true;
            if (!taken) return new File(dir, stem + type);
            String suffix = " (" + n + ")";
            stem = (name.length() + suffix.length() > kNameChars ? name.substring(0, kNameChars - suffix.length()).trim()
                                                                 : name) + suffix;
        }
    }

    static String stemOf(String fileName) {
        int dot = fileName.lastIndexOf('.');
        return dot > 0 ? fileName.substring(0, dot) : fileName;
    }

    // Copies one song in: -> the new file, or throws with the player's message.
    static File copyIn(InputStream in, String fileName, String mime, File dir) throws IOException {
        String type = typeOf(fileName, mime);
        if (type == null)
            throw new IOException("\"" + fileName + "\" isn't a sound file the game can play (mp3, m4a, aac, wav, flac, ogg)");
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("can't make the " + dir.getName() + " folder");
        File out = target(dir, cleanName(stemOf(fileName)), type);
        File part = new File(dir, "." + out.getName() + ".part");
        try (InputStream src = in; OutputStream dst = new FileOutputStream(part)) {
            byte[] buf = new byte[1 << 16];
            long total = 0;
            for (int n; (n = src.read(buf)) > 0; ) {
                dst.write(buf, 0, n);
                total += n;
            }
            if (total == 0) throw new IOException("\"" + fileName + "\" is empty");
        } catch (IOException e) {
            part.delete();
            throw e;
        }
        if (!part.renameTo(out)) {
            part.delete();
            throw new IOException("can't save " + out.getName());
        }
        return out;
    }

    // ---- the card ----

    void build(LinearLayout c) {
        LinearLayout card = a_.card(c, sounds_ ? "Story Designer sounds" : "Entrance music");
        TextView about = a_.text(sounds_
            ? "Your own sound effects for Story Designer scenes. In the game: " + where()
                + ". They play once, over the page's music. mp3, m4a, aac, wav, flac or ogg."
            : "Your own songs for entrances. In the game: CREATE AN ENTRANCE → FINALIZE → MUSIC → "
            + "CUSTOM MUSIC. They play in the menus' jukebox too (MY MUSIC). mp3, m4a, aac, wav, flac or ogg.",
            14, LauncherActivity.kDim);
        card.addView(about);
        Button add = a_.button("Add " + one() + "s…", LauncherActivity.kRed);
        add.setOnClickListener(v -> pick());
        card.addView(add, a_.fullWidth(8));
        list_ = new LinearLayout(a_);
        list_.setOrientation(LinearLayout.VERTICAL);
        card.addView(list_);
        refresh();
    }

    void pick() {
        if (busy_) return;
        Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        pick.addCategory(Intent.CATEGORY_OPENABLE);
        pick.setType("*/*");
        pick.putExtra(Intent.EXTRA_MIME_TYPES, new String[] {"audio/*", "application/ogg", "application/octet-stream"});
        pick.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        a_.startForResult(pick, (code, data) -> {
            if (code != android.app.Activity.RESULT_OK || data == null) return;
            List<String> picked = new ArrayList<>();
            ClipData clip = data.getClipData();
            if (clip != null)
                for (int i = 0; i < clip.getItemCount(); i++) picked.add(clip.getItemAt(i).getUri().toString());
            else if (data.getData() != null)
                picked.add(data.getData().toString());
            importAll(picked);
        });
    }

    // Copies the songs in, one after the other, on a background thread (content: URIs or file paths).
    void importAll(List<String> sources) {
        if (sources.isEmpty() || busy_) return;
        busy_ = true;
        final List<String> done = new ArrayList<>(), failed = new ArrayList<>();
        a_.status("Adding " + sources.size() + " " + one() + (sources.size() == 1 ? "" : "s") + "…");
        a_.background(() -> {
            File dir = folder();
            for (String s : sources) {
                boolean content = s.startsWith("content:");
                String name = content ? FileOps.displayName(a_.getContentResolver(), Uri.parse(s)) : new File(s).getName();
                String mime = content ? a_.getContentResolver().getType(Uri.parse(s)) : null;
                try {
                    InputStream in = content ? a_.getContentResolver().openInputStream(Uri.parse(s)) : new FileInputStream(s);
                    if (in == null) throw new IOException("can't open \"" + name + "\"");
                    done.add(copyIn(in, name, mime, dir).getName());
                } catch (IOException | SecurityException e) {
                    failed.add(e.getMessage() != null ? e.getMessage() : name);
                }
            }
            NoMedia.ensure(InstallActivity.gameFolder());  // (a first song makes Music: out of the phone's music app)
        }, () -> {
            busy_ = false;
            StringBuilder m = new StringBuilder();
            if (!done.isEmpty())
                m.append("Added ").append(done.size() == 1 ? done.get(0) : done.size() + " " + one() + "s")
                 .append(". In the game: ").append(where()).append('.');
            for (String f : failed) m.append(m.length() > 0 ? " " : "").append("Not added: ").append(f).append('.');
            a_.status(m.toString());
            android.util.Log.i("SvR2011", one() + "s: added " + done + ", not added " + failed);
            refresh();
        });
    }

    void play(File f) {
        stop(null);
        try {
            player_ = new MediaPlayer();
            playing_ = f;
            player_.setDataSource(f.getPath());
            player_.setOnCompletionListener(mp -> stop("Played " + f.getName() + "."));
            player_.prepare();
            player_.start();
            a_.status("Playing " + f.getName() + " (20 s at most) - tap Stop to end it.");
            final MediaPlayer mine = player_;
            new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(() -> {
                if (player_ == mine) stop("Played 20 s of " + f.getName() + ".");  // (this preview only, not a later one)
            }, 20000);
        } catch (IOException | RuntimeException e) {
            stop(null);
            a_.status("Can't play " + f.getName() + " here (" + e.getClass().getSimpleName() + ").");
        }
        refresh();
    }

    // Ends the preview, if one plays; `said` goes to the status line then (null: the status stays).
    void stop(String said) {
        if (player_ == null) return;
        try {
            player_.stop();
        } catch (IllegalStateException ignored) {
        }
        player_.release();
        player_ = null;
        playing_ = null;
        if (said != null) a_.status(said);
        refresh();
    }

    void refresh() {
        if (list_ == null) return;
        list_.removeAllViews();
        File[] songs = folder().listFiles((d, n) -> !n.startsWith(".") && typeOf(n, null) != null);
        if (songs == null || songs.length == 0) {
            TextView none = a_.text("No " + one() + "s yet.", 15, LauncherActivity.kDim);
            none.setPadding(0, a_.dp(10), 0, a_.dp(10));
            list_.addView(none);
            return;
        }
        Arrays.sort(songs, (x, y) -> x.getName().compareToIgnoreCase(y.getName()));
        for (File s : songs) {
            final boolean mine = s.equals(playing_);  // (Stop on the song that plays; Play on the others switches)
            Button play = a_.button(mine ? "Stop" : "Play", LauncherActivity.kLine);
            play.setTextSize(13);
            play.setMinHeight(a_.dp(40));
            play.setOnClickListener(v -> {
                if (mine) stop("Stopped.");
                else play(s);
            });
            Button del = a_.button("Delete", LauncherActivity.kBackground);
            del.setTextSize(13);
            del.setMinHeight(a_.dp(40));
            del.setOnClickListener(v -> a_.confirm("Delete " + s.getName() + "?", "Delete", () -> {
                stop(null);
                a_.status(s.delete() ? "Deleted " + s.getName() + "." : "Could not delete " + s.getName() + ".");
                refresh();
            }));
            a_.row(list_, stemOf(s.getName()), FileOps.human(s.length()), a_.pair(play, del));
        }
    }
}
