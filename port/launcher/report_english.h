/* WRITTEN BY port/server/report_english.py --write - change that file, not this one.
   Reports in English only (23 Nov 2026): report_text_is_english(utf8) is reports.is_english - the same
   rule, lists and steps (see report_english.py). The launcher, the game (report_page.cpp) and the Mod
   Maker check before sending; the server refuses what still isn't (old clients). */
#pragma once
#include <stdlib.h>
#include <string.h>

#define REPORT_NOT_ENGLISH "Please write your report in English."
#define REPORT_NOT_ENGLISH_SUGGESTION "Please write your suggestion in English."
#define REPORT_NOT_ENGLISH_W L"Please write your report in English."
#define REPORT_NOT_ENGLISH_SUGGESTION_W L"Please write your suggestion in English."
#define REPORT_SUGGEST_ASK "Is this message a suggestion? If so, would you like to move over to the suggestions tab?"
#define REPORT_SUGGEST_ASK_W L"Is this message a suggestion? If so, would you like to move over to the suggestions tab?"
#define REPORT_SUGGEST_ABOUT "Suggestions are for game features and for things mod makers want to be able to mod. Requests for a character, arena or mod to be made are not accepted."
#define REPORT_SUGGEST_ABOUT_W L"Suggestions are for game features and for things mod makers want to be able to mod. Requests for a character, arena or mod to be made are not accepted."
#define REPORT_MOD_REFUSAL "Suggestions are not for requesting mods or characters. Mod requests are not accepted here."
#define REPORT_MOD_REFUSAL_W L"Suggestions are not for requesting mods or characters. Mod requests are not accepted here."

static const unsigned rep_en_latin[][2] = {{0x41, 0x5A}, {0x61, 0x7A}, {0xC0, 0xD6}, {0xD8, 0xF6}, {0xF8, 0x24F}, {0x1E00, 0x1EFF}};
static const unsigned rep_en_other[][2] = {{0x370, 0x3FF}, {0x400, 0x52F}, {0x531, 0x58F}, {0x5D0, 0x5EA}, {0x620, 0x64A}, {0x66E, 0x6D3}, {0x6FA, 0x6FF}, {0x710, 0x74F}, {0x780, 0x7B1}, {0x904, 0x939}, {0x958, 0x961}, {0x972, 0x97F}, {0x985, 0xDFF}, {0xE01, 0xE30}, {0xE40, 0xE46}, {0xE81, 0xEDF}, {0xF00, 0x109F}, {0x10A0, 0x10FF}, {0x1100, 0x11FF}, {0x1200, 0x137F}, {0x1780, 0x17B3}, {0x3041, 0x3096}, {0x30A1, 0x30FA}, {0x3105, 0x312F}, {0x3131, 0x318E}, {0x3400, 0x4DBF}, {0x4E00, 0x9FFF}, {0xAC00, 0xD7A3}, {0xF900, 0xFAFF}, {0xFB50, 0xFDFF}, {0xFE70, 0xFEFC}};
static const unsigned rep_en_apos[] = {0x2019, 0x2018, 0x60, 0xB4};

static const char *const rep_en_words[] = {
    "a", "about", "after", "again", "all", "already", "also", "am", "an", "and", "any", "are", "as", "at", "be",
    "because", "been", "before", "being", "black", "both", "bug", "bugs", "but", "by", "came", "can", "can't",
    "cannot", "cant", "come", "comes", "could", "crash", "crashed", "crashes", "crashing", "did", "didn't", "didnt",
    "do", "does", "doesn't", "don't", "done", "dont", "down", "during", "each", "error", "errors", "even", "every",
    "first", "fix", "fixed", "for", "freeze", "freezes", "from", "froze", "frozen", "game", "games", "get", "gets",
    "getting", "give", "go", "goes", "going", "gone", "got", "had", "happen", "happened", "happening", "happens",
    "has", "have", "having", "he", "her", "here", "him", "his", "how", "i", "i'd", "i'm", "i've", "id", "if", "im",
    "in", "into", "is", "isn't", "isnt", "issue", "it", "its", "ive", "just", "keep", "kept", "know", "let", "like",
    "load", "loaded", "loading", "loads", "look", "looks", "made", "main", "make", "makes", "making", "match",
    "matches", "may", "me", "might", "mine", "more", "most", "must", "my", "need", "needs", "new", "no", "not", "now",
    "of", "off", "old", "on", "one", "only", "onto", "or", "other", "our", "out", "over", "play", "played", "playing",
    "plays", "please", "problem", "put", "same", "saw", "screen", "see", "seen", "shall", "she", "should", "show",
    "showed", "shows", "since", "so", "some", "sorry", "start", "started", "stays", "still", "stop", "stopped",
    "stops", "stuck", "take", "takes", "than", "thank", "thanks", "that", "the", "their", "them", "then", "there",
    "these", "they", "think", "this", "those", "to", "too", "took", "tried", "try", "trying", "two", "under", "until",
    "up", "us", "use", "used", "using", "very", "want", "wants", "was", "wasn't", "wasnt", "we", "went", "were",
    "what", "when", "where", "which", "while", "who", "whom", "why", "will", "with", "without", "won't", "wont",
    "work", "worked", "working", "works", "would", "yes", "yet", "you", "your",
};
static const char *const rep_en_de[] = {
    "ab", "aber", "auch", "bildschirm", "das", "dein", "dem", "den", "der", "des", "die", "dies", "diese", "du",
    "ein", "eine", "einem", "einen", "einer", "er", "es", "f\xc3\xbc""r", "habe", "haben", "hat", "h\xc3\xa4""ngt",
    "ich", "ihr", "immer", "ist", "ja", "kampf", "l\xc3\xa4""dt", "mein", "meine", "mit", "nach", "nicht", "nie",
    "noch", "nur", "oder", "ohne", "schon", "schwarz", "sein", "sie", "sind", "spiel", "spiele", "spielen",
    "st\xc3\xbc""rzt", "und", "vor", "war", "waren", "weil", "wenn", "wie", "wir",
};
static const char *const rep_en_es[] = {
    "agregar", "agreguen", "al", "antes", "aparece", "aparecen", "arreglar", "arreglen", "ataca", "a\xc3\xb1""adir",
    "carga", "cargando", "cerro", "cerr\xc3\xb3""", "cierra", "como", "con", "congela", "crashea", "creado", "crear",
    "cuando", "cuerdas", "de", "del", "despu\xc3\xa9""s", "editar", "el", "ella", "ellos", "en", "entrada", "era",
    "errores", "es", "ese", "eso", "esta", "estaba", "estan", "este", "esto", "est\xc3\xa1""", "est\xc3\xa1""n",
    "favor", "fue", "funciona", "funcionan", "gracias", "hace", "hacer", "hay", "hice", "hola", "juego", "juegos",
    "jugando", "jugar", "la", "las", "le", "les", "lo", "los", "lucha", "luchador", "luchadores", "luego", "mas",
    "men\xc3\xba""", "mi", "mis", "movimiento", "movimientos", "muy", "m\xc3\xa1""s", "negra", "nos", "nunca", "o",
    "pantalla", "para", "partida", "pega", "pelea", "pero", "personaje", "personajes", "pongan", "por", "porque",
    "puede", "puedo", "que", "queda", "quedan", "quiero", "sale", "salen", "se", "ser", "si", "siempre", "sin",
    "solo", "son", "su", "sus", "s\xc3\xad""", "s\xc3\xb3""lo", "tambi\xc3\xa9""n", "te", "tengo", "tiene", "traba",
    "trabado", "tu", "un", "una", "unas", "unos", "y", "ya", "yo", "\xc3\xa9""l",
};
static const char *const rep_en_fr[] = {
    "apr\xc3\xa8""s", "au", "aussi", "aux", "avant", "avec", "avoir", "ce", "ces", "cette", "chargement", "combat",
    "comme", "dans", "de", "des", "du", "d\xc3\xa9""j\xc3\xa0""", "elle", "elles", "en", "est", "et", "il", "ils",
    "jamais", "je", "jeu", "jeux", "jouer", "la", "le", "les", "leur", "ma", "mais", "mes", "mon", "ne", "noir",
    "nous", "ou", "par", "parce", "partie", "pas", "plante", "plus", "pour", "puis", "quand", "que", "qui", "sa",
    "sans", "ses", "seulement", "son", "sont", "ta", "ton", "toujours", "tr\xc3\xa8""s", "tu", "un", "une", "vous",
    "\xc3\xa9""cran", "\xc3\xa9""tait", "\xc3\xa9""t\xc3\xa9""", "\xc3\xaa""tre",
};
static const char *const rep_en_hi[] = {
    "aap", "accha", "aur", "bana", "banao", "bhai", "bhi", "chal", "chalta", "diya", "hai", "hain", "ho", "hota",
    "hoti", "jab", "ka", "kaise", "kar", "karna", "karo", "ke", "ki", "kiya", "ko", "kuch", "kya", "kyu", "kyun",
    "mein", "mera", "meri", "mujhe", "nahi", "nahin", "phir", "raha", "rahe", "rahi", "sab", "tab", "theek", "tum",
    "wo", "woh", "ye", "yeh",
};
static const char *const rep_en_id[] = {
    "ada", "aku", "atau", "belum", "bisa", "bukan", "dan", "dari", "dengan", "di", "dia", "hanya", "hitam", "ini",
    "itu", "juga", "kami", "kamu", "karena", "ke", "keluar", "ketika", "kita", "layar", "macet", "mau", "mereka",
    "mohon", "nya", "pertandingan", "saat", "saya", "sebelum", "selalu", "sendiri", "setelah", "sudah", "tambahkan",
    "tanpa", "tapi", "tidak", "tolong", "untuk", "ya", "yang",
};
static const char *const rep_en_it[] = {
    "anche", "avere", "blocca", "caricamento", "che", "con", "dei", "del", "della", "delle", "di", "dopo", "e", "era",
    "essere", "giocare", "giochi", "gioco", "gli", "ha", "ho", "il", "la", "le", "lei", "lo", "loro", "lotta", "lui",
    "ma", "mai", "mi", "mia", "mio", "nero", "non", "o", "partita", "per", "perch\xc3\xa9""", "prima", "quando",
    "quello", "questo", "schermo", "sempre", "senza", "si", "solo", "sono", "stato", "suo", "s\xc3\xac""", "ti",
    "tuo", "un", "una", "uno", "\xc3\xa8""",
};
static const char *const rep_en_pt[] = {
    "antes", "aparece", "carregando", "com", "como", "da", "das", "de", "depois", "dos", "e", "ela", "ele", "eles",
    "em", "era", "erro", "esse", "estava", "este", "est\xc3\xa1""", "fazer", "fecha", "fechou", "foi", "h\xc3\xa1""",
    "isso", "isto", "jogando", "jogar", "jogo", "jogos", "j\xc3\xa1""", "luta", "lutador", "mais", "mas", "meu",
    "minha", "muito", "na", "nas", "nos", "nunca", "n\xc3\xa3""o", "o", "os", "ou", "para", "partida", "pode", "por",
    "porque", "posso", "preta", "quando", "que", "quero", "se", "sem", "sempre", "ser", "seu", "sim", "sua",
    "s\xc3\xa3""o", "s\xc3\xb3""", "tamb\xc3\xa9""m", "te", "tela", "tem", "trava", "travou", "um", "uma", "umas",
    "uns", "voc\xc3\xaa""", "\xc3\xa9""",
};
static const char *const rep_en_tl[] = {
    "ako", "ang", "ay", "ba", "dahil", "din", "hindi", "ikaw", "ito", "iyan", "iyon", "kami", "kapag", "kasi", "kung",
    "lang", "laro", "mga", "na", "naglalaro", "naman", "ng", "nga", "o", "oo", "para", "pero", "po", "rin", "sa",
    "sila", "siya", "tayo", "yung",
};
static const char *const *const rep_en_langs[] = {rep_en_de, rep_en_es, rep_en_fr, rep_en_hi, rep_en_id, rep_en_it, rep_en_pt, rep_en_tl};
static const size_t rep_en_lang_n[] = {sizeof rep_en_de / sizeof *rep_en_de, sizeof rep_en_es / sizeof *rep_en_es, sizeof rep_en_fr / sizeof *rep_en_fr, sizeof rep_en_hi / sizeof *rep_en_hi, sizeof rep_en_id / sizeof *rep_en_id, sizeof rep_en_it / sizeof *rep_en_it, sizeof rep_en_pt / sizeof *rep_en_pt, sizeof rep_en_tl / sizeof *rep_en_tl};
static const char *const rep_en_names[][4] = {
    {"sin", "cara", 0},
    {"rey", "mysterio", 0},
    {"alberto", "del", "rio", 0},
    {"del", "rio", 0},
    {"la", "parka", 0},
    {"el", "generico", 0},
    {"los", "guerreros", 0},
    {"chavo", "guerrero", 0},
    {"eddie", "guerrero", 0},
    {"vickie", "guerrero", 0},
    {"hijo", "del", 0},
    {"la", "resistance", 0},
    {"el", "torito", 0},
    {"la", "luchadora", 0},
    {"los", "matadores", 0},
    {"el", "patron", 0},
    {"la", "familia", 0},
    {"dos", "caras", 0},
    {"ultimo", "dragon", 0},
    {"el", "santo", 0},
    {"mil", "mascaras", 0},
    {"rumble", "roses", 0},
    {"royal", "rumble", 0},
    {"the", "miz", 0},
    {"santino", "marella", 0},
    {"vladimir", "kozlov", 0},
    {"drew", "mcintyre", 0},
    {"el", "dandy", 0},
    {"los", "conquistadores", 0},
    {"la", "bestia", 0},
    {"el", "mesias", 0},
    {"la", "sombra", 0},
    {"el", "hijo", 0}
};

static const char *const rep_sg_words[][5] = {
    {"suggest", 0},
    {"suggests", 0},
    {"suggested", 0},
    {"suggesting", 0},
    {"suggestion", 0},
    {"suggestions", 0},
    {"idea", 0},
    {"ideas", 0},
    {"feature", "request", 0},
    {"feature", "requests", 0},
    {"would", "be", "cool", "if", 0},
    {"would", "be", "cool", "to", 0},
    {"please", "add", 0},
    {"pls", "add", 0},
    {"plz", "add", 0},
    {"can", "you", "add", 0},
    {"could", "you", "add", 0},
    {"it", "would", "be", "nice", 0}
};
static const char *const rep_sg_not[][3] = {
    {"no", "idea", 0},
    {"any", "idea", 0},
    {"any", "ideas", 0}
};
static const char *const rep_mr_pats[] = {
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
    "all [the/of] <n> port/ports from wwe/svr/k"
};

static int rep_en_in(unsigned cp, const unsigned (*r)[2], size_t n)
{
    size_t i;
    for (i = 0; i < n; i++)
        if (cp >= r[i][0] && cp <= r[i][1]) return 1;
    return 0;
}

static unsigned rep_en_lower(unsigned cp)
{
    if ((cp >= 0x41 && cp <= 0x5A) || (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7)) return cp + 0x20;
    if (cp >= 0x100 && cp <= 0x17F && cp % 2 == 0 && cp != 0x130 && cp != 0x138) return cp + 1;
    return cp;
}

/* One UTF-8 code point at *p (a bad byte: itself), *p moved past it. */
static unsigned rep_en_next(const unsigned char **p)
{
    const unsigned char *s = *p;
    unsigned cp = s[0];
    int n = cp >= 0xF0 ? 3 : cp >= 0xE0 ? 2 : cp >= 0xC0 ? 1 : 0, i;
    if (n) {
        cp &= 0x3F >> n;
        for (i = 1; i <= n; i++) {
            if ((s[i] & 0xC0) != 0x80) { *p = s + 1; return s[0]; }
            cp = (cp << 6) | (s[i] & 0x3F);
        }
    }
    *p = s + n + 1;
    return cp;
}

static int rep_en_put(char *out, int len, unsigned cp)
{
    if (cp < 0x80) { out[len] = (char)cp; return len + 1; }
    if (cp < 0x800) { out[len] = (char)(0xC0 | cp >> 6); out[len + 1] = (char)(0x80 | (cp & 0x3F)); return len + 2; }
    if (cp < 0x10000) {
        out[len] = (char)(0xE0 | cp >> 12); out[len + 1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[len + 2] = (char)(0x80 | (cp & 0x3F)); return len + 3;
    }
    out[len] = (char)(0xF0 | cp >> 18); out[len + 1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[len + 2] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[len + 3] = (char)(0x80 | (cp & 0x3F)); return len + 4;
}

static int rep_en_cmp(const void *a, const void *b) { return strcmp((const char *)a, *(const char *const *)b); }

static int rep_en_has(const char *const *list, size_t n, const char *w)
{
    return bsearch(w, list, n, sizeof *list, rep_en_cmp) != NULL;
}

#define REP_EN_LATIN(cp) rep_en_in(cp, rep_en_latin, sizeof rep_en_latin / sizeof *rep_en_latin)
#define REP_EN_OTHER(cp) rep_en_in(cp, rep_en_other, sizeof rep_en_other / sizeof *rep_en_other)

#define REP_EN_MAXW 2100
#define REP_EN_WLEN 64
static char rep_en_w[REP_EN_MAXW][REP_EN_WLEN];  /* (the words of the text checked last: one check at a time) */
static int rep_en_wcp[REP_EN_MAXW];

/* The text's words (lower case, into rep_en_w / rep_en_wcp: their letters) and its letter counts. -> the words. */
static int rep_en_split(const char *text, int *latin_out, int *other_out)
{
    char (*words)[REP_EN_WLEN] = rep_en_w;
    int *wcp = rep_en_wcp, MAXW = REP_EN_MAXW, WLEN = REP_EN_WLEN;
    int nw = 0, len = 0, cps = 0, latin = 0, other = 0;
    const unsigned char *p = (const unsigned char *)(text ? text : "");
    while (*p || len) {
        unsigned cp = *p ? rep_en_next(&p) : 0;
        size_t a;
        for (a = 0; a < sizeof rep_en_apos / sizeof *rep_en_apos; a++)
            if (cp == rep_en_apos[a]) cp = 0x27;
        if (cp && (REP_EN_LATIN(cp) || REP_EN_OTHER(cp))) {
            if (REP_EN_LATIN(cp)) { latin++; cp = rep_en_lower(cp); } else other++;
            if (nw < MAXW && len < WLEN - 5) { len = rep_en_put(words[nw], len, cp); cps++; }
            continue;
        }
        if (cp == 0x27 && len) {  /* (inside a word only: a letter must follow) */
            const unsigned char *q = p;
            unsigned nx = *q ? rep_en_next(&q) : 0;
            if (nx && (REP_EN_LATIN(nx) || REP_EN_OTHER(nx))) {
                if (nw < MAXW && len < WLEN - 5) { len = rep_en_put(words[nw], len, cp); cps++; }
                continue;
            }
        }
        if (len) {
            if (nw < MAXW) { words[nw][len] = 0; wcp[nw] = cps; nw++; }
            len = 0; cps = 0;
        }
        if (!cp) break;
    }
    *latin_out = latin;
    *other_out = other;
    return nw;
}

/* (a trailing 's goes: rio's, it's) */
static void rep_en_strip_s(int nw)
{
    int i;
    for (i = 0; i < nw; i++) {
        size_t l = strlen(rep_en_w[i]);
        if (l > 2 && rep_en_w[i][l - 2] == '\'' && rep_en_w[i][l - 1] == 's') { rep_en_w[i][l - 2] = 0; rep_en_wcp[i] -= 2; }
    }
}

/* Is a player's text (UTF-8) English? 1 = yes (or empty), 0 = not. */
static int report_text_is_english(const char *text)
{
    char (*words)[REP_EN_WLEN] = rep_en_w;
    int *wcp = rep_en_wcp;
    int latin = 0, other = 0, en = 0, best = 0, kept = 0, i, k;
    int nw = rep_en_split(text, &latin, &other);
    if (other && other * 10 > (latin + other) * 3) return 0;
    rep_en_strip_s(nw);
    {
        static int drop[REP_EN_MAXW];
        size_t m;
        memset(drop, 0, sizeof drop);
        for (i = 0; i < nw; i++) {
            if (drop[i]) continue;
            for (m = 0; m < sizeof rep_en_names / sizeof *rep_en_names; m++) {
                int j = 0;
                while (rep_en_names[m][j] && i + j < nw && !strcmp(words[i + j], rep_en_names[m][j])) j++;
                if (!rep_en_names[m][j]) { for (k = 0; k < j; k++) drop[i + k] = 1; break; }
            }
        }
        for (i = 0; i < nw; i++) {
            if (drop[i]) continue;
            kept++;
            if (rep_en_has(rep_en_words, sizeof rep_en_words / sizeof *rep_en_words, words[i])) en++;
        }
        for (m = 0; m < sizeof rep_en_langs / sizeof *rep_en_langs; m++) {
            int hits = 0;
            for (i = 0; i < nw; i++)
                if (!drop[i] && wcp[i] > 1 && rep_en_has(rep_en_langs[m], rep_en_lang_n[m], words[i])) hits++;
            if (hits > best) best = hits;
        }
    }
    return !(best >= (kept <= 3 ? 1 : 2) && best > en);
}

/* Does a report's text (UTF-8) read like a suggestion (one of rep_sg_words, whole words)? 1 = ask
   REPORT_SUGGEST_ASK before sending, 0 = no. */
static int report_text_suggestion(const char *text)
{
    int latin, other, nw = rep_en_split(text, &latin, &other), i = 0;
    size_t m;
    rep_en_strip_s(nw);
    while (i < nw) {
        int skip = 0;
        for (m = 0; m < sizeof rep_sg_not / sizeof *rep_sg_not && !skip; m++) {
            int j = 0;
            while (rep_sg_not[m][j] && i + j < nw && !strcmp(rep_en_w[i + j], rep_sg_not[m][j])) j++;
            if (!rep_sg_not[m][j]) skip = j;
        }
        if (skip) { i += skip; continue; }
        for (m = 0; m < sizeof rep_sg_words / sizeof *rep_sg_words; m++) {
            int j = 0;
            while (rep_sg_words[m][j] && i + j < nw && !strcmp(rep_en_w[i + j], rep_sg_words[m][j])) j++;
            if (!rep_sg_words[m][j]) return 1;
        }
        i++;
    }
    return 0;
}

/* (a word w one of "a/b/c" - the n characters at s) */
static int rep_mr_alt(const char *s, size_t n, const char *w)
{
    const size_t wl = strlen(w);
    for (;;) {
        const char *bar = (const char *)memchr(s, '/', n);
        const size_t k = bar ? (size_t)(bar - s) : n;
        if (k == wl && !memcmp(s, w, k)) return 1;
        if (!bar) return 0;
        n -= k + 1;
        s = bar + 1;
    }
}

/* Does the pattern's words tok[0..nt) (a/b, [a/b], <n>: 1-3 words) match the words from i on? */
static int rep_mr_at(const char *const *w, int nw, char *const *tok, int nt, int i)
{
    const char *t;
    size_t l;
    int g;
    if (!nt) return 1;
    t = tok[0];
    l = strlen(t);
    if (!strcmp(t, "<n>")) {
        for (g = 1; g <= 3 && i + g <= nw; g++)
            if (rep_mr_at(w, nw, tok + 1, nt - 1, i + g)) return 1;
        return 0;
    }
    if (t[0] == '[')
        return (i < nw && rep_mr_alt(t + 1, l - 2, w[i]) && rep_mr_at(w, nw, tok + 1, nt - 1, i + 1)) ||
               rep_mr_at(w, nw, tok + 1, nt - 1, i);
    return i < nw && rep_mr_alt(t, l, w[i]) && rep_mr_at(w, nw, tok + 1, nt - 1, i + 1);
}

/* Is a suggestion's text (UTF-8) a request for a mod or a character (one of rep_mr_pats)? 1 = refuse it with
   REPORT_MOD_REFUSAL. ("mod maker(s)" reads as one word: never "mod".) */
static int report_text_mod_request(const char *text)
{
    static const char *mw[REP_EN_MAXW];
    int latin, other, nw = rep_en_split(text, &latin, &other), n = 0, i;
    size_t m;
    rep_en_strip_s(nw);
    for (i = 0; i < nw; i++) {
        if (!strcmp(rep_en_w[i], "mod") && i + 1 < nw &&
            (!strcmp(rep_en_w[i + 1], "maker") || !strcmp(rep_en_w[i + 1], "makers"))) {
            mw[n++] = "modmaker";
            i++;
        } else {
            mw[n++] = rep_en_w[i];
        }
    }
    for (m = 0; m < sizeof rep_mr_pats / sizeof *rep_mr_pats; m++) {
        char buf[200], *tok[24], *p;
        int nt = 0;
        size_t k = 0;
        while (rep_mr_pats[m][k] && k + 1 < sizeof buf) { buf[k] = rep_mr_pats[m][k]; k++; }
        buf[k] = 0;
        for (p = buf; *p && nt < 24;) {
            tok[nt++] = p;
            while (*p && *p != ' ') p++;
            if (*p) *p++ = 0;
        }
        for (i = 0; i < n; i++)
            if (rep_mr_at(mw, n, tok, nt, i)) return 1;
    }
    return 0;
}
