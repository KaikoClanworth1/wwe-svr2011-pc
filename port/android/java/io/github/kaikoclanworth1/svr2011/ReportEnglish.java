// WRITTEN BY port/server/report_english.py --write - change that file, not this one.
// Reports in English only (23 Nov 2026): isEnglish(text) is reports.is_english - the same rule, lists and steps.
package io.github.kaikoclanworth1.svr2011;

import java.util.Arrays;
import java.util.HashSet;
import java.util.Set;

final class ReportEnglish {
    static final String REFUSAL = "Please write your report in English.";
    static final String REFUSAL_SUGGESTION = "Please write your suggestion in English.";
    static final String SUGGEST_ASK = "Is this message a suggestion? If so, would you like to move over to the suggestions tab?";
    static final String SUGGEST_ABOUT = "Suggestions are for game features and for things mod makers want to be able to mod. Requests for a character, arena or mod to be made are not accepted.";
    static final String MOD_REFUSAL = "Suggestions are not for requesting mods or characters. Mod requests are not accepted here.";

    private ReportEnglish() {}

    private static Set<String> set(String... w) { return new HashSet<>(Arrays.asList(w)); }

    private static final Set<String> EN = set(
            "a", "about", "after", "again", "all", "already", "also", "am", "an", "and", "any", "are", "as", "at",
            "be", "because", "been", "before", "being", "black", "both", "bug", "bugs", "but", "by", "came", "can",
            "can't", "cannot", "cant", "come", "comes", "could", "crash", "crashed", "crashes", "crashing", "did",
            "didn't", "didnt", "do", "does", "doesn't", "don't", "done", "dont", "down", "during", "each", "error",
            "errors", "even", "every", "first", "fix", "fixed", "for", "freeze", "freezes", "from", "froze", "frozen",
            "game", "games", "get", "gets", "getting", "give", "go", "goes", "going", "gone", "got", "had", "happen",
            "happened", "happening", "happens", "has", "have", "having", "he", "her", "here", "him", "his", "how",
            "i", "i'd", "i'm", "i've", "id", "if", "im", "in", "into", "is", "isn't", "isnt", "issue", "it", "its",
            "ive", "just", "keep", "kept", "know", "let", "like", "load", "loaded", "loading", "loads", "look",
            "looks", "made", "main", "make", "makes", "making", "match", "matches", "may", "me", "might", "mine",
            "more", "most", "must", "my", "need", "needs", "new", "no", "not", "now", "of", "off", "old", "on", "one",
            "only", "onto", "or", "other", "our", "out", "over", "play", "played", "playing", "plays", "please",
            "problem", "put", "same", "saw", "screen", "see", "seen", "shall", "she", "should", "show", "showed",
            "shows", "since", "so", "some", "sorry", "start", "started", "stays", "still", "stop", "stopped", "stops",
            "stuck", "take", "takes", "than", "thank", "thanks", "that", "the", "their", "them", "then", "there",
            "these", "they", "think", "this", "those", "to", "too", "took", "tried", "try", "trying", "two", "under",
            "until", "up", "us", "use", "used", "using", "very", "want", "wants", "was", "wasn't", "wasnt", "we",
            "went", "were", "what", "when", "where", "which", "while", "who", "whom", "why", "will", "with",
            "without", "won't", "wont", "work", "worked", "working", "works", "would", "yes", "yet", "you", "your");
    private static final Set<String> L_DE = set(
            "ab", "aber", "auch", "bildschirm", "das", "dein", "dem", "den", "der", "des", "die", "dies", "diese",
            "du", "ein", "eine", "einem", "einen", "einer", "er", "es", "f\u00fcr", "habe", "haben", "hat",
            "h\u00e4ngt", "ich", "ihr", "immer", "ist", "ja", "kampf", "l\u00e4dt", "mein", "meine", "mit", "nach",
            "nicht", "nie", "noch", "nur", "oder", "ohne", "schon", "schwarz", "sein", "sie", "sind", "spiel",
            "spiele", "spielen", "st\u00fcrzt", "und", "vor", "war", "waren", "weil", "wenn", "wie", "wir");
    private static final Set<String> L_ES = set(
            "agregar", "agreguen", "al", "antes", "aparece", "aparecen", "arreglar", "arreglen", "ataca",
            "a\u00f1adir", "carga", "cargando", "cerro", "cerr\u00f3", "cierra", "como", "con", "congela", "crashea",
            "creado", "crear", "cuando", "cuerdas", "de", "del", "despu\u00e9s", "editar", "el", "ella", "ellos",
            "en", "entrada", "era", "errores", "es", "ese", "eso", "esta", "estaba", "estan", "este", "esto",
            "est\u00e1", "est\u00e1n", "favor", "fue", "funciona", "funcionan", "gracias", "hace", "hacer", "hay",
            "hice", "hola", "juego", "juegos", "jugando", "jugar", "la", "las", "le", "les", "lo", "los", "lucha",
            "luchador", "luchadores", "luego", "mas", "men\u00fa", "mi", "mis", "movimiento", "movimientos", "muy",
            "m\u00e1s", "negra", "nos", "nunca", "o", "pantalla", "para", "partida", "pega", "pelea", "pero",
            "personaje", "personajes", "pongan", "por", "porque", "puede", "puedo", "que", "queda", "quedan",
            "quiero", "sale", "salen", "se", "ser", "si", "siempre", "sin", "solo", "son", "su", "sus", "s\u00ed",
            "s\u00f3lo", "tambi\u00e9n", "te", "tengo", "tiene", "traba", "trabado", "tu", "un", "una", "unas",
            "unos", "y", "ya", "yo", "\u00e9l");
    private static final Set<String> L_FR = set(
            "apr\u00e8s", "au", "aussi", "aux", "avant", "avec", "avoir", "ce", "ces", "cette", "chargement",
            "combat", "comme", "dans", "de", "des", "du", "d\u00e9j\u00e0", "elle", "elles", "en", "est", "et", "il",
            "ils", "jamais", "je", "jeu", "jeux", "jouer", "la", "le", "les", "leur", "ma", "mais", "mes", "mon",
            "ne", "noir", "nous", "ou", "par", "parce", "partie", "pas", "plante", "plus", "pour", "puis", "quand",
            "que", "qui", "sa", "sans", "ses", "seulement", "son", "sont", "ta", "ton", "toujours", "tr\u00e8s", "tu",
            "un", "une", "vous", "\u00e9cran", "\u00e9tait", "\u00e9t\u00e9", "\u00eatre");
    private static final Set<String> L_HI = set(
            "aap", "accha", "aur", "bana", "banao", "bhai", "bhi", "chal", "chalta", "diya", "hai", "hain", "ho",
            "hota", "hoti", "jab", "ka", "kaise", "kar", "karna", "karo", "ke", "ki", "kiya", "ko", "kuch", "kya",
            "kyu", "kyun", "mein", "mera", "meri", "mujhe", "nahi", "nahin", "phir", "raha", "rahe", "rahi", "sab",
            "tab", "theek", "tum", "wo", "woh", "ye", "yeh");
    private static final Set<String> L_ID = set(
            "ada", "aku", "atau", "belum", "bisa", "bukan", "dan", "dari", "dengan", "di", "dia", "hanya", "hitam",
            "ini", "itu", "juga", "kami", "kamu", "karena", "ke", "keluar", "ketika", "kita", "layar", "macet", "mau",
            "mereka", "mohon", "nya", "pertandingan", "saat", "saya", "sebelum", "selalu", "sendiri", "setelah",
            "sudah", "tambahkan", "tanpa", "tapi", "tidak", "tolong", "untuk", "ya", "yang");
    private static final Set<String> L_IT = set(
            "anche", "avere", "blocca", "caricamento", "che", "con", "dei", "del", "della", "delle", "di", "dopo",
            "e", "era", "essere", "giocare", "giochi", "gioco", "gli", "ha", "ho", "il", "la", "le", "lei", "lo",
            "loro", "lotta", "lui", "ma", "mai", "mi", "mia", "mio", "nero", "non", "o", "partita", "per",
            "perch\u00e9", "prima", "quando", "quello", "questo", "schermo", "sempre", "senza", "si", "solo", "sono",
            "stato", "suo", "s\u00ec", "ti", "tuo", "un", "una", "uno", "\u00e8");
    private static final Set<String> L_PT = set(
            "antes", "aparece", "carregando", "com", "como", "da", "das", "de", "depois", "dos", "e", "ela", "ele",
            "eles", "em", "era", "erro", "esse", "estava", "este", "est\u00e1", "fazer", "fecha", "fechou", "foi",
            "h\u00e1", "isso", "isto", "jogando", "jogar", "jogo", "jogos", "j\u00e1", "luta", "lutador", "mais",
            "mas", "meu", "minha", "muito", "na", "nas", "nos", "nunca", "n\u00e3o", "o", "os", "ou", "para",
            "partida", "pode", "por", "porque", "posso", "preta", "quando", "que", "quero", "se", "sem", "sempre",
            "ser", "seu", "sim", "sua", "s\u00e3o", "s\u00f3", "tamb\u00e9m", "te", "tela", "tem", "trava", "travou",
            "um", "uma", "umas", "uns", "voc\u00ea", "\u00e9");
    private static final Set<String> L_TL = set(
            "ako", "ang", "ay", "ba", "dahil", "din", "hindi", "ikaw", "ito", "iyan", "iyon", "kami", "kapag", "kasi",
            "kung", "lang", "laro", "mga", "na", "naglalaro", "naman", "ng", "nga", "o", "oo", "para", "pero", "po",
            "rin", "sa", "sila", "siya", "tayo", "yung");
    @SuppressWarnings("unchecked")
    private static final Set<String>[] LANGS = new Set[] {L_DE, L_ES, L_FR, L_HI, L_ID, L_IT, L_PT, L_TL};
    private static final int[][] LATIN = {{0x41, 0x5A}, {0x61, 0x7A}, {0xC0, 0xD6}, {0xD8, 0xF6}, {0xF8, 0x24F}, {0x1E00, 0x1EFF}};
    private static final int[][] OTHER = {{0x370, 0x3FF}, {0x400, 0x52F}, {0x531, 0x58F}, {0x5D0, 0x5EA}, {0x620, 0x64A}, {0x66E, 0x6D3}, {0x6FA, 0x6FF}, {0x710, 0x74F}, {0x780, 0x7B1}, {0x904, 0x939}, {0x958, 0x961}, {0x972, 0x97F}, {0x985, 0xDFF}, {0xE01, 0xE30}, {0xE40, 0xE46}, {0xE81, 0xEDF}, {0xF00, 0x109F}, {0x10A0, 0x10FF}, {0x1100, 0x11FF}, {0x1200, 0x137F}, {0x1780, 0x17B3}, {0x3041, 0x3096}, {0x30A1, 0x30FA}, {0x3105, 0x312F}, {0x3131, 0x318E}, {0x3400, 0x4DBF}, {0x4E00, 0x9FFF}, {0xAC00, 0xD7A3}, {0xF900, 0xFAFF}, {0xFB50, 0xFDFF}, {0xFE70, 0xFEFC}};
    private static final int[] APOS = {0x2019, 0x2018, 0x60, 0xB4};
    private static final String[][] NAMES = {
        {"sin", "cara"},
        {"rey", "mysterio"},
        {"alberto", "del", "rio"},
        {"del", "rio"},
        {"la", "parka"},
        {"el", "generico"},
        {"los", "guerreros"},
        {"chavo", "guerrero"},
        {"eddie", "guerrero"},
        {"vickie", "guerrero"},
        {"hijo", "del"},
        {"la", "resistance"},
        {"el", "torito"},
        {"la", "luchadora"},
        {"los", "matadores"},
        {"el", "patron"},
        {"la", "familia"},
        {"dos", "caras"},
        {"ultimo", "dragon"},
        {"el", "santo"},
        {"mil", "mascaras"},
        {"rumble", "roses"},
        {"royal", "rumble"},
        {"the", "miz"},
        {"santino", "marella"},
        {"vladimir", "kozlov"},
        {"drew", "mcintyre"},
        {"el", "dandy"},
        {"los", "conquistadores"},
        {"la", "bestia"},
        {"el", "mesias"},
        {"la", "sombra"},
        {"el", "hijo"}};
    private static final String[][] SUGGEST = {
        {"suggest"},
        {"suggests"},
        {"suggested"},
        {"suggesting"},
        {"suggestion"},
        {"suggestions"},
        {"idea"},
        {"ideas"},
        {"feature", "request"},
        {"feature", "requests"},
        {"would", "be", "cool", "if"},
        {"would", "be", "cool", "to"},
        {"please", "add"},
        {"pls", "add"},
        {"plz", "add"},
        {"can", "you", "add"},
        {"could", "you", "add"},
        {"it", "would", "be", "nice"}};
    private static final String[][] SUGGEST_NOT = {
        {"no", "idea"},
        {"any", "idea"},
        {"any", "ideas"}};
    private static final String[] MOD_PATTERNS = {
        "add <n> as [a/an] [built] [in] [modded/playable/new] character/wrestler/superstar/caw",
        "add <n> to [the/your] roster",
        "add [this/the] <n> from wwe/svr/smackdown/tna/aew/wwf/k",
        "add <n> k port",
        "add [some/new/more] superstars/wrestlers/characters",
        "make [a/the] mod",
        "make [a/an] <n> mod",
        "please/pls/plz make [a/an/the] mod/character/caw/model/superstar/wrestler",
        "can/could you make [a/an/the] mod/character/caw/model/superstar/wrestler",
        "can/could you mod",
        "can/could you mod in",
        "please/pls/plz mod",
        "mod him/her/them/it in",
        "please/pls/plz port [some/the/more] [new] superstars/wrestlers/characters/arenas",
        "can/could you port <n> from",
        "mod/character/superstar/wrestler request",
        "request [a/an] mod/character/superstar/wrestler",
        "mods please/pls/plz",
        "in [the] mod/mods section",
        "all [the/of] <n> port/ports from wwe/svr/k"};

    private static boolean in(int cp, int[][] r) {
        for (int[] x : r) if (cp >= x[0] && cp <= x[1]) return true;
        return false;
    }

    private static int lower(int cp) {
        if ((cp >= 0x41 && cp <= 0x5A) || (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7)) return cp + 0x20;
        if (cp >= 0x100 && cp <= 0x17F && cp % 2 == 0 && cp != 0x130 && cp != 0x138) return cp + 1;
        return cp;
    }

    static String refusal(String kind) { return "suggestion".equals(kind) ? REFUSAL_SUGGESTION : REFUSAL; }

    /** The text's words (lower case) and their letter counts; counts[0] latin letters, counts[1] other-script. */
    private static void split(String text, java.util.List<String> words, java.util.List<Integer> lens, int[] counts) {
        int[] cps = text.codePoints().toArray();
        StringBuilder cur = new StringBuilder();
        int curLen = 0, latin = 0, other = 0;
        for (int i = 0; i < cps.length; i++) {
            int cp = cps[i];
            for (int a : APOS) if (cp == a) cp = 0x27;
            if (in(cp, LATIN)) {
                latin++;
                cur.appendCodePoint(lower(cp));
                curLen++;
            } else if (in(cp, OTHER)) {
                other++;
                cur.appendCodePoint(cp);
                curLen++;
            } else if (cp == 0x27 && curLen > 0 && i + 1 < cps.length && (in(cps[i + 1], LATIN) || in(cps[i + 1], OTHER))) {
                cur.append('\'');
                curLen++;
            } else if (curLen > 0) {
                words.add(cur.toString());
                lens.add(curLen);
                cur.setLength(0);
                curLen = 0;
            }
        }
        if (curLen > 0) {
            words.add(cur.toString());
            lens.add(curLen);
        }
        counts[0] = latin;
        counts[1] = other;
    }

    /** (a trailing 's goes: rio's, it's) */
    private static void stripS(java.util.List<String> words, java.util.List<Integer> lens) {
        for (int i = 0; i < words.size(); i++) {
            String w = words.get(i);
            if (w.endsWith("'s")) {
                words.set(i, w.substring(0, w.length() - 2));
                lens.set(i, lens.get(i) - 2);
            }
        }
    }

    private static int match(java.util.List<String> words, int i, String[] p) {
        int j = 0;
        while (j < p.length && i + j < words.size() && words.get(i + j).equals(p[j])) j++;
        return j == p.length ? j : 0;
    }

    /** Does a report's text read like a suggestion (one of SUGGEST, whole words)? -> ask SUGGEST_ASK first. */
    static boolean looksLikeSuggestion(String text) {
        if (text == null) return false;
        java.util.List<String> words = new java.util.ArrayList<>();
        java.util.List<Integer> lens = new java.util.ArrayList<>();
        split(text, words, lens, new int[2]);
        stripS(words, lens);
        int i = 0;
        outer:
        while (i < words.size()) {
            for (String[] n : SUGGEST_NOT) {
                int j = match(words, i, n);
                if (j > 0) {
                    i += j;
                    continue outer;
                }
            }
            for (String[] p : SUGGEST) if (match(words, i, p) > 0) return true;
            i++;
        }
        return false;
    }

    private static boolean alt(String t, String w) {
        for (String a : t.split("/")) if (a.equals(w)) return true;
        return false;
    }

    /** Does the pattern's words tok[t..] (a/b, [a/b], &lt;n&gt;: 1-3 words) match the words from i on? */
    private static boolean modAt(java.util.List<String> w, int i, String[] tok, int t) {
        if (t == tok.length) return true;
        String k = tok[t];
        if (k.equals("<n>")) {
            for (int g = 1; g <= 3 && i + g <= w.size(); g++) if (modAt(w, i + g, tok, t + 1)) return true;
            return false;
        }
        if (k.startsWith("["))
            return (i < w.size() && alt(k.substring(1, k.length() - 1), w.get(i)) && modAt(w, i + 1, tok, t + 1))
                || modAt(w, i, tok, t + 1);
        return i < w.size() && alt(k, w.get(i)) && modAt(w, i + 1, tok, t + 1);
    }

    /** Is a suggestion's text a request for a mod or a character (one of MOD_PATTERNS)? -> refuse MOD_REFUSAL. */
    static boolean isModRequest(String text) {
        if (text == null) return false;
        java.util.List<String> words = new java.util.ArrayList<>();
        java.util.List<Integer> lens = new java.util.ArrayList<>();
        split(text, words, lens, new int[2]);
        stripS(words, lens);
        java.util.List<String> w = new java.util.ArrayList<>();
        for (int i = 0; i < words.size(); i++) {
            String s = words.get(i);
            if (s.equals("mod") && i + 1 < words.size()
                && (words.get(i + 1).equals("maker") || words.get(i + 1).equals("makers"))) {
                w.add("modmaker");
                i++;
            } else {
                w.add(s);
            }
        }
        for (String p : MOD_PATTERNS) {
            String[] tok = p.split(" ");
            for (int i = 0; i < w.size(); i++) if (modAt(w, i, tok, 0)) return true;
        }
        return false;
    }

    /** Is a player's text English? (empty: yes) */
    static boolean isEnglish(String text) {
        if (text == null) return true;
        java.util.List<String> words = new java.util.ArrayList<>();
        java.util.List<Integer> lens = new java.util.ArrayList<>();
        int[] counts = new int[2];
        split(text, words, lens, counts);
        int latin = counts[0], other = counts[1];
        if (other > 0 && other * 10 > (latin + other) * 3) return false;
        stripS(words, lens);
        boolean[] drop = new boolean[words.size()];
        for (int i = 0; i < words.size(); i++) {
            if (drop[i]) continue;
            for (String[] n : NAMES) {
                int j = 0;
                while (j < n.length && i + j < words.size() && words.get(i + j).equals(n[j])) j++;
                if (j == n.length) {
                    for (int k = 0; k < j; k++) drop[i + k] = true;
                    break;
                }
            }
        }
        int kept = 0, en = 0, best = 0;
        for (int i = 0; i < words.size(); i++) {
            if (drop[i]) continue;
            kept++;
            if (EN.contains(words.get(i))) en++;
        }
        for (Set<String> l : LANGS) {
            int hits = 0;
            for (int i = 0; i < words.size(); i++)
                if (!drop[i] && lens.get(i) > 1 && l.contains(words.get(i))) hits++;
            if (hits > best) best = hits;
        }
        return !(best >= (kept <= 3 ? 1 : 2) && best > en);
    }
}
