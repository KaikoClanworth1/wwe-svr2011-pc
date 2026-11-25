"""Reports in English only (the user, 23 Nov 2026): is a player's text English? The one rule for every form that sends
to the reports API - the server (reports.py, server.py: the real gate, old clients too) and, before sending, the
clients: launcher/report_english.h (the launcher, the game, the Mod Maker) and the Android app's ReportEnglish.java,
both WRITTEN FROM THIS FILE:

    py report_english.py --write      (after any change here; test_reports.py checks they match)

The rule refuses a text only when it is clearly in another language, so terse English ("Texture replace option"),
names, game words and numbers pass:
1. Script: more than 30% of its letters from a non-Latin script (Cyrillic, Greek, Arabic, Hebrew, Indic, Thai, CJK,
   kana, Hangul...). Accented Latin letters are Latin.
2. Words: lists of the most common words of the other languages players write in (Spanish, Portuguese, French,
   Italian, German, Indonesian, Tagalog, Hindi in Latin letters), less any word that is also common English. A text is
   refused when one language has at least 2 of its words (1 in a text of 3 words or fewer) and more of them than the
   text has English words. One-letter words count for nothing; known names made of Spanish words (Sin Cara, Del Rio,
   La Parka...) are taken out first.
Measured 23 Nov on 453 reports (817 texts, node + archive): 0 of 444 English reports refused, 8 of 8 Spanish ones.

Every step is spelled out (letter ranges, lower case, words) rather than taken from Unicode tables, so the C and
Java copies give the same answer on the same text.

The suggestion check (the user, 24 Nov 2026) lives here too: a report whose what / before has one of SUGGEST_WORDS
(whole words, any case; a trailing 's dropped) asks SUGGEST_ASK before it is sent - YES moves the text to the
Suggestions form, NO sends it as a report. A question, never a refusal; the server doesn't check it. Measured 24 Nov
on 296 stored reports: it would ask on 6 (3 real suggestions, 1 mixed, 2 bug reports naming a "suggested" fix)."""
import sys

REFUSAL = "Please write your report in English."
REFUSAL_SUGGESTION = "Please write your suggestion in English."


def refusal(kind="report"):
    return REFUSAL_SUGGESTION if kind == "suggestion" else REFUSAL


SUGGEST_ASK = "Is this message a suggestion? If so, would you like to move over to the suggestions tab?"
SUGGEST_WORDS = """suggest|suggests|suggested|suggesting|suggestion|suggestions|idea|ideas|feature request|
feature requests|would be cool if|would be cool to|please add|pls add|plz add|can you add|could you add|
it would be nice""".replace("\n", "").split("|")
SUGGEST_NOT = "no idea|any idea|any ideas".split("|")  # (never a suggestion: "no idea why it crashes")

# Suggestions are not for mod requests (the user, 24 Nov 2026): "extras in the game itself, or for mod MAKERS to suggest
# features they want to be moddable, not for the normal user to ask for a character they want modded in". Every
# Suggestions form shows SUGGEST_ABOUT on top and refuses MOD_REFUSAL when its title / text / before matches one of
# MOD_PATTERNS; the server refuses it too (code "mod_request"). Word patterns: a/b either word, [a/b] optional, <n> 1-3
# words (a name); "mod maker(s)" is one word (never "mod"). Digits are no letters: "2K17" is the word "k". Measured 24 Nov
# read-only: 8 of 157 stored suggestions refused, all real requests (0 false); 0 of 296 reports.
SUGGEST_ABOUT = ("Suggestions are for game features and for things mod makers want to be able to mod. Requests for a "
                 "character, arena or mod to be made are not accepted.")
MOD_REFUSAL = "Suggestions are not for requesting mods or characters. Mod requests are not accepted here."
MOD_PATTERNS = """add <n> as [a/an] [built] [in] [modded/playable/new] character/wrestler/superstar/caw
add <n> to [the/your] roster
add [this/the] <n> from wwe/svr/smackdown/tna/aew/wwf/k
add <n> k port
add [some/new/more] superstars/wrestlers/characters
make [a/the] mod
make [a/an] <n> mod
please/pls/plz make [a/an/the] mod/character/caw/model/superstar/wrestler
can/could you make [a/an/the] mod/character/caw/model/superstar/wrestler
can/could you mod
can/could you mod in
please/pls/plz mod
mod him/her/them/it in
please/pls/plz port [some/the/more] [new] superstars/wrestlers/characters/arenas
can/could you port <n> from
mod/character/superstar/wrestler request
request [a/an] mod/character/superstar/wrestler
mods please/pls/plz
in [the] mod/mods section
all [the/of] <n> port/ports from wwe/svr/k""".split("\n")


EN = """the a an i i'm im i've ive i'd id me my mine we our us you your he his him she her it its they their them is are was
were be been being am do does did done doesn't dont don't didn't didnt isn't isnt wasn't wasnt can't cant cannot can could
would should will won't wont shall may might must have has had having not no yes and or but if then than so because when
while after before during until since of in on at to from into onto for with without about over under again up down out
off this that these those there here what which who whom why how where all any some every each both more most other only
just also very too even still yet already now as by like get gets got getting go goes going went gone come comes came
make makes made making take takes took put keep kept let see saw seen look looks want wants need needs try tried trying
play played playing plays work works worked working start started stops stopped stop happen happens happened happening
think know show shows showed use used using give one two first same new old please thanks thank sorry game games match
matches crash crashes crashed crashing freeze freezes froze frozen screen black loading load loads loaded stuck stays
bug bugs error errors fix fixed issue problem main""".split()

OTHER = {
    "es": """el la los las un una unos unas de del al que y o pero porque cuando como con sin por para en es son está esta
          están estan estaba fue ser era hay muy más mas ya no sí si se me mi mis te tu su sus le les lo nos yo él ella
          ellos esto eso este ese juego juegos jugar jugando partida pelea lucha luchador cerro cerró cierra crashea
          traba trabado congela error errores luego después antes siempre nunca también solo sólo pantalla negra
          cargando carga quiero puedo puede hacer hace hice tengo tiene ataca pega cuerdas entrada aparece aparecen
          editar crear creado movimientos movimiento luchadores personaje personajes menú arreglar arreglen agregar
          agreguen añadir pongan funciona funcionan sale salen queda quedan favor gracias hola""".split(),
    "pt": """o os as um uma uns umas de do da dos das que e ou mas porque quando como com sem por para em no na nos nas
          é são está estava foi ser era tem há muito mais já não sim se me meu minha te você seu sua ele ela eles isso
          isto este esse jogo jogos jogar jogando partida luta lutador fecha fechou trava travou erro tela preta
          carregando quero posso pode fazer depois antes sempre nunca também só aparece""".split(),
    "fr": """le la les un une des de du au aux que qui et ou mais parce quand comme avec sans par pour dans en est sont
          était été être avoir il elle ils elles je tu nous vous on ce cette ces mon ma mes ton ta son sa ses leur pas
          ne plus très déjà aussi jeu jeux jouer partie combat écran noir chargement plante quand puis après avant
          toujours jamais seulement""".split(),
    "it": """il lo la i gli le un uno una di del della dei delle che e o ma perché quando come con senza per in è sono
          era stato essere avere ho ha non sì si mi mio mia ti tuo suo lui lei loro questo quello gioco giochi giocare
          partita lotta schermo nero caricamento blocca dopo prima sempre mai anche solo""".split(),
    "de": """der die das den dem des ein eine einen einem einer und oder aber weil wenn wie mit ohne für in im ist sind
          war waren sein haben habe hat nicht ja ich du er sie es wir ihr mein meine dein diese dies spiel spiele
          spielen kampf bildschirm schwarz lädt stürzt ab hängt nach vor immer nie auch nur noch schon""".split(),
    "id": """yang dan atau tapi karena ketika saat dengan tanpa untuk dari di ke ini itu ada tidak bukan ya saya aku
          kamu dia mereka kami kita nya sudah belum bisa mau tolong mohon tambahkan pertandingan layar hitam macet
          keluar sendiri setelah sebelum selalu juga hanya""".split(),
    "tl": """ang ng mga sa na ay at o pero kasi kapag dahil ako ikaw siya kami tayo sila ito iyan iyon hindi oo po
          naman lang din rin ba nga yung kung para laro naglalaro""".split(),
    "hi": """hai hain ho hota hoti raha rahi rahe nahi nahin kya kyu kyun kaise bhai bhi aur ka ki ke ko mein mera
          meri mujhe tum aap yeh ye woh wo kar karo karna kiya diya jab tab phir sab kuch accha theek bana banao chal
          chalta""".split(),
}

# Names (and game words) made of other languages' words: taken out before the words are counted.
NAMES = """sin cara|rey mysterio|alberto del rio|del rio|la parka|el generico|los guerreros|chavo guerrero|eddie guerrero|
vickie guerrero|hijo del|la resistance|el torito|la luchadora|los matadores|el patron|la familia|dos caras|ultimo dragon|
el santo|mil mascaras|rumble roses|royal rumble|the miz|santino marella|vladimir kozlov|drew mcintyre|el dandy|
los conquistadores|la bestia|el mesias|la sombra|el hijo""".replace("\n", "").split("|")

# Letters: ASCII, the Latin blocks (accented letters), and the other scripts' blocks below. Anything else (digits,
# punctuation, symbols, emoji) is not a letter.
LATIN_RANGES = [(0x41, 0x5A), (0x61, 0x7A), (0xC0, 0xD6), (0xD8, 0xF6), (0xF8, 0x24F), (0x1E00, 0x1EFF)]
OTHER_RANGES = [(0x370, 0x3FF), (0x400, 0x52F), (0x531, 0x58F), (0x5D0, 0x5EA), (0x620, 0x64A), (0x66E, 0x6D3),
                (0x6FA, 0x6FF), (0x710, 0x74F), (0x780, 0x7B1), (0x904, 0x939), (0x958, 0x961), (0x972, 0x97F),
                (0x985, 0xDFF), (0xE01, 0xE30), (0xE40, 0xE46), (0xE81, 0xEDF), (0xF00, 0x109F), (0x10A0, 0x10FF),
                (0x1100, 0x11FF), (0x1200, 0x137F), (0x1780, 0x17B3), (0x3041, 0x3096), (0x30A1, 0x30FA),
                (0x3105, 0x312F), (0x3131, 0x318E), (0x3400, 0x4DBF), (0x4E00, 0x9FFF), (0xAC00, 0xD7A3),
                (0xF900, 0xFAFF), (0xFB50, 0xFDFF), (0xFE70, 0xFEFC)]
APOSTROPHES = (0x2019, 0x2018, 0x60, 0xB4)  # (read as ')
OTHER_SHARE = (3, 10)  # (more than 3/10 of the letters from other scripts: not English)


def _in(cp, ranges):
    for lo, hi in ranges:
        if lo <= cp <= hi:
            return True
    return False


def lower(cp):
    """ASCII, Latin-1 and Latin Extended-A capitals to lower case (the same in every copy)."""
    if 0x41 <= cp <= 0x5A or (0xC0 <= cp <= 0xDE and cp != 0xD7):
        return cp + 0x20
    if 0x100 <= cp <= 0x17F and cp % 2 == 0 and cp not in (0x130, 0x138):
        return cp + 1
    return cp


def _word_sets():
    en = set(EN)
    other = {k: sorted(set(w for w in v if w not in en)) for k, v in OTHER.items()}
    return sorted(en), other


EN_WORDS, OTHER_WORDS = _word_sets()
_EN = set(EN_WORDS)
_OTHER = {k: set(v) for k, v in OTHER_WORDS.items()}
_NAMES = [n.split() for n in NAMES]
_SUGGEST = [p.split() for p in SUGGEST_WORDS]
_SUGGEST_NOT = [p.split() for p in SUGGEST_NOT]


def words(text):
    """-> (latin letters, other-script letters, [lower-case words])"""
    latin = other = 0
    out, cur = [], []
    cps = [ord(c) for c in text or ""]
    for i, cp in enumerate(cps):
        if cp in APOSTROPHES:
            cp = 0x27
        if _in(cp, LATIN_RANGES):
            latin += 1
            cur.append(lower(cp))
        elif _in(cp, OTHER_RANGES):
            other += 1
            cur.append(cp)
        elif cp == 0x27 and cur and i + 1 < len(cps) and (_in(cps[i + 1], LATIN_RANGES) or _in(cps[i + 1], OTHER_RANGES)):
            cur.append(cp)  # (inside a word: don't, rio's)
        else:
            if cur:
                out.append("".join(map(chr, cur)))
                cur = []
    if cur:
        out.append("".join(map(chr, cur)))
    return latin, other, out


def judge(text):
    """-> (English?, details) - details for tests and the measuring."""
    latin, other, ws = words(text)
    if other and other * OTHER_SHARE[1] > (latin + other) * OTHER_SHARE[0]:
        return False, {"script": True, "latin": latin, "other": other}
    ws = [w[:-2] if w.endswith("'s") else w for w in ws]
    kept, i = [], 0
    while i < len(ws):
        for n in _NAMES:
            if ws[i:i + len(n)] == n:
                i += len(n)
                break
        else:
            kept.append(ws[i])
            i += 1
    en = sum(w in _EN for w in kept)
    best, lang = 0, ""
    for k in sorted(_OTHER):
        hits = sum(len(w) > 1 and w in _OTHER[k] for w in kept)
        if hits > best:
            best, lang = hits, k
    need = 1 if len(kept) <= 3 else 2
    return not (best >= need and best > en), {"words": len(kept), "en": en, "other": best, "lang": lang}


def is_english(text):
    return judge(text)[0]


def suggestion_word(text):
    """The first of SUGGEST_WORDS in the text ("" when none): the report forms ask SUGGEST_ASK when there is one."""
    ws = [w[:-2] if w.endswith("'s") else w for w in words(text)[2]]
    i = 0
    while i < len(ws):
        nope = next((n for n in _SUGGEST_NOT if ws[i:i + len(n)] == n), None)
        if nope:
            i += len(nope)
            continue
        for p in _SUGGEST:
            if ws[i:i + len(p)] == p:
                return " ".join(p)
        i += 1
    return ""


def looks_like_suggestion(text):
    return bool(suggestion_word(text))


def _mod_words(text):
    """The words as the mod-request check reads them: a trailing 's dropped, "mod maker(s)" one word "modmaker"."""
    ws = [w[:-2] if w.endswith("'s") else w for w in words(text)[2]]
    out, i = [], 0
    while i < len(ws):
        if ws[i] == "mod" and i + 1 < len(ws) and ws[i + 1] in ("maker", "makers"):
            out.append("modmaker")
            i += 2
        else:
            out.append(ws[i])
            i += 1
    return out


def _mod_at(ws, i, toks):
    """Does the pattern toks (its words: a/b, [a/b], <n>) match the words from i on?"""
    if not toks:
        return True
    t = toks[0]
    if t == "<n>":
        return any(_mod_at(ws, i + g, toks[1:]) for g in (1, 2, 3) if i + g <= len(ws))
    if t.startswith("["):
        return (i < len(ws) and ws[i] in t[1:-1].split("/") and _mod_at(ws, i + 1, toks[1:])) or _mod_at(ws, i, toks[1:])
    return i < len(ws) and ws[i] in t.split("/") and _mod_at(ws, i + 1, toks[1:])


def mod_request(text):
    """The first of MOD_PATTERNS the text matches ("" when none): a Suggestions form refuses MOD_REFUSAL."""
    ws = _mod_words(text)
    for p in MOD_PATTERNS:
        toks = p.split()
        if any(_mod_at(ws, i, toks) for i in range(len(ws))):
            return p
    return ""


def is_mod_request(text):
    return bool(mod_request(text))


# -- the clients' copies ---------------------------------------------------------------------------------------------

def _c_str(s):
    out = []
    for c in s:
        if ord(c) >= 0x7F:
            out.append("".join("\\x%02x" % b for b in c.encode("utf-8")) + '""')  # ("" ends the hex escape)
        elif c in '"\\':
            out.append("\\" + c)
        else:
            out.append(c)
    return '"' + "".join(out) + '"'


def c_header():
    def arr(name, items):
        items = sorted(items, key=lambda w: w.encode("utf-8"))  # (strcmp order: bsearch)
        body, line = [], "   "
        for w in items:
            s = " " + _c_str(w) + ","
            if len(line) + len(s) > 118:
                body.append(line)
                line = "   "
            line += s
        body.append(line)
        return "static const char *const %s[] = {\n%s\n};\n" % (name, "\n".join(body))

    def ranges(name, rs):
        return "static const unsigned %s[][2] = {%s};\n" % (name, ", ".join("{0x%X, 0x%X}" % r for r in rs))

    parts = ["/* WRITTEN BY port/server/report_english.py --write - change that file, not this one.\n"
             "   Reports in English only (23 Nov 2026): report_text_is_english(utf8) is reports.is_english - the same\n"
             "   rule, lists and steps (see report_english.py). The launcher, the game (report_page.cpp) and the Mod\n"
             "   Maker check before sending; the server refuses what still isn't (old clients). */\n",
             "#pragma once\n#include <stdlib.h>\n#include <string.h>\n\n",
             "#define REPORT_NOT_ENGLISH \"%s\"\n#define REPORT_NOT_ENGLISH_SUGGESTION \"%s\"\n"
             "#define REPORT_NOT_ENGLISH_W L\"%s\"\n#define REPORT_NOT_ENGLISH_SUGGESTION_W L\"%s\"\n" % (
                 REFUSAL, REFUSAL_SUGGESTION, REFUSAL, REFUSAL_SUGGESTION),
             "#define REPORT_SUGGEST_ASK \"%s\"\n#define REPORT_SUGGEST_ASK_W L\"%s\"\n" % (SUGGEST_ASK, SUGGEST_ASK),
             "#define REPORT_SUGGEST_ABOUT \"%s\"\n#define REPORT_SUGGEST_ABOUT_W L\"%s\"\n" % (SUGGEST_ABOUT, SUGGEST_ABOUT),
             "#define REPORT_MOD_REFUSAL \"%s\"\n#define REPORT_MOD_REFUSAL_W L\"%s\"\n\n" % (MOD_REFUSAL, MOD_REFUSAL),
             ranges("rep_en_latin", LATIN_RANGES), ranges("rep_en_other", OTHER_RANGES),
             "static const unsigned rep_en_apos[] = {%s};\n\n" % ", ".join("0x%X" % a for a in APOSTROPHES),
             arr("rep_en_words", EN_WORDS)]
    langs = sorted(OTHER_WORDS)
    for k in langs:
        parts.append(arr("rep_en_" + k, OTHER_WORDS[k]))
    parts.append("static const char *const *const rep_en_langs[] = {%s};\n" % ", ".join("rep_en_" + k for k in langs))
    parts.append("static const size_t rep_en_lang_n[] = {%s};\n" % ", ".join(
        "sizeof rep_en_%s / sizeof *rep_en_%s" % (k, k) for k in langs))
    names = []
    for n in _NAMES:
        names.append("{" + ", ".join(_c_str(w) for w in n) + ", 0}")
    parts.append("static const char *const rep_en_names[][4] = {\n    %s\n};\n\n" % ",\n    ".join(names))

    def phrases(name, ps):
        n = max(len(p) for p in ps) + 1
        return "static const char *const %s[][%d] = {\n    %s\n};\n" % (name, n, ",\n    ".join(
            "{" + ", ".join(_c_str(w) for w in p) + ", 0}" for p in ps))
    parts.append(phrases("rep_sg_words", _SUGGEST))
    parts.append(phrases("rep_sg_not", _SUGGEST_NOT))
    parts.append("static const char *const rep_mr_pats[] = {\n    %s\n};\n\n" % ",\n    ".join(_c_str(p) for p in MOD_PATTERNS))
    parts.append(C_CODE % {"num": OTHER_SHARE[0], "den": OTHER_SHARE[1]})
    return "".join(parts).replace("\n", "\r\n")


C_CODE = r"""static int rep_en_in(unsigned cp, const unsigned (*r)[2], size_t n)
{
    size_t i;
    for (i = 0; i < n; i++)
        if (cp >= r[i][0] && cp <= r[i][1]) return 1;
    return 0;
}

static unsigned rep_en_lower(unsigned cp)
{
    if ((cp >= 0x41 && cp <= 0x5A) || (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7)) return cp + 0x20;
    if (cp >= 0x100 && cp <= 0x17F && cp %% 2 == 0 && cp != 0x130 && cp != 0x138) return cp + 1;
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
    if (other && other * %(den)d > (latin + other) * %(num)d) return 0;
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
"""


def java_class():
    def arr(items):
        out, line = [], "           "
        for w in items:
            s = ' "' + "".join(c if 0x20 <= ord(c) < 0x7F and c not in '"\\' else "\\u%04x" % ord(c) for c in w) + '",'
            if len(line) + len(s) > 118:
                out.append(line)
                line = "           "
            line += s
        out.append(line)
        return "\n".join(out)

    langs = sorted(OTHER_WORDS)
    sets = "\n".join("    private static final Set<String> L_%s = set(\n%s);" % (k.upper(), arr(OTHER_WORDS[k]).rstrip(",")) for k in langs)
    return (JAVA % {
        "refusal": REFUSAL, "refusal_s": REFUSAL_SUGGESTION, "en": arr(EN_WORDS).rstrip(","), "sets": sets,
        "langs": ", ".join("L_" + k.upper() for k in langs),
        "latin": ", ".join("{0x%X, 0x%X}" % r for r in LATIN_RANGES),
        "other": ", ".join("{0x%X, 0x%X}" % r for r in OTHER_RANGES),
        "apos": ", ".join("0x%X" % a for a in APOSTROPHES),
        "names": ",\n        ".join("{" + ", ".join('"%s"' % w for w in n) + "}" for n in _NAMES),
        "num": OTHER_SHARE[0], "den": OTHER_SHARE[1], "ask": SUGGEST_ASK, "about": SUGGEST_ABOUT,
        "modref": MOD_REFUSAL, "mr": ",\n        ".join('"%s"' % p for p in MOD_PATTERNS),
        "sg": ",\n        ".join("{" + ", ".join('"%s"' % w for w in p) + "}" for p in _SUGGEST),
        "sgnot": ",\n        ".join("{" + ", ".join('"%s"' % w for w in p) + "}" for p in _SUGGEST_NOT)}).replace("\n", "\r\n")


JAVA = """// WRITTEN BY port/server/report_english.py --write - change that file, not this one.
// Reports in English only (23 Nov 2026): isEnglish(text) is reports.is_english - the same rule, lists and steps.
package io.github.kaikoclanworth1.svr2011;

import java.util.Arrays;
import java.util.HashSet;
import java.util.Set;

final class ReportEnglish {
    static final String REFUSAL = "%(refusal)s";
    static final String REFUSAL_SUGGESTION = "%(refusal_s)s";
    static final String SUGGEST_ASK = "%(ask)s";
    static final String SUGGEST_ABOUT = "%(about)s";
    static final String MOD_REFUSAL = "%(modref)s";

    private ReportEnglish() {}

    private static Set<String> set(String... w) { return new HashSet<>(Arrays.asList(w)); }

    private static final Set<String> EN = set(
%(en)s);
%(sets)s
    @SuppressWarnings("unchecked")
    private static final Set<String>[] LANGS = new Set[] {%(langs)s};
    private static final int[][] LATIN = {%(latin)s};
    private static final int[][] OTHER = {%(other)s};
    private static final int[] APOS = {%(apos)s};
    private static final String[][] NAMES = {
        %(names)s};
    private static final String[][] SUGGEST = {
        %(sg)s};
    private static final String[][] SUGGEST_NOT = {
        %(sgnot)s};
    private static final String[] MOD_PATTERNS = {
        %(mr)s};

    private static boolean in(int cp, int[][] r) {
        for (int[] x : r) if (cp >= x[0] && cp <= x[1]) return true;
        return false;
    }

    private static int lower(int cp) {
        if ((cp >= 0x41 && cp <= 0x5A) || (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7)) return cp + 0x20;
        if (cp >= 0x100 && cp <= 0x17F && cp %% 2 == 0 && cp != 0x130 && cp != 0x138) return cp + 1;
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
                cur.append('\\'');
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
        if (other > 0 && other * %(den)d > (latin + other) * %(num)d) return false;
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
"""

C_PATH = "../launcher/report_english.h"
JAVA_PATH = "../android/java/io/github/kaikoclanworth1/svr2011/ReportEnglish.java"


def _here(rel):
    import os
    return os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), rel))


if __name__ == "__main__":
    if "--write" in sys.argv:
        for rel, text in ((C_PATH, c_header()), (JAVA_PATH, java_class())):
            with open(_here(rel), "w", encoding="utf-8", newline="") as f:
                f.write(text)
            print("wrote", _here(rel))
    else:
        for t in sys.argv[1:]:
            print(judge(t))
