// The winner's scene after a backstage match (audit row ALL-50). HCTP plays one, 2011 goes straight to its menus. As it is made
// [C asm]: when the match is decided sub_82333A00 asks sub_823323D8 to pick the scene. That fills the entry at
// *(0x82E3DDFC) + 5872 + 408 (+0 the winner, +8 the scene's number, +12 how many men) and answers 1; the answer is kept in the
// match's +283. In an arena without a ring (sub_821871B0: ours is 78) it picks none. The end task then asks sub_82322C00: with +283
// or +10314 0, no highlights and no scene. No stage is loaded in between: a scene plays in the stage that is there.
// So after a match in an HCTP room the picker is told of an arena with a ring, and 2011's own scene for the winner plays in the room [seen on m34:
// room 30, scene 7014; HCTP plays one of its own 39 scenes, in the match's arena: not here]. The scene's motions (acts 25000 on) carry the men to
// places in an arena, their own places stay at 0, 0. So the men and the camera are moved together by one way, found at the scene's first update: the
// winner's feet to the middle between the two starts of the room, or where he won if that is another room. The room's own rules (walls, falls,
// doors, acts) leave them alone meanwhile. For a winner on a vehicle always the simple form. No scene after a draw, in SLOBBER KNOCKER: ANYWHERE (it has its own pages).
// Which is played (Main, 29 Dec): the SIMPLE FORM always, the winner alone in one shot; neither is HCTP's, whose wrestlers have a scene each, in an
// arena. OURS, its camera after the first shot of HCTP's scene 6858 (the one for a man without his own). The full scene stays for the test aid.
#include "hctp/hctp.h"
#include "hctp/slobber_anywhere.h"

#include "sym/sym.h"

namespace {
constexpr uint32_t kMatch = 0x82E3DE00, kArena = kMatch + 64, kQueue = 0x82E3DDFC, kSceneNumber = 5872 + 416;
constexpr float kAnkle = 1.2f;  // (a standing man's lower foot over the floor [L m34_vic30])
// THE SWITCH: the winner's picture (the simple form, always) after a match in HCTP's rooms, and in SYM's. (Main, 29 Dec: no full scene; its code stays, for
// the test aid only.) SVR2011_TEST_HCTP_VICTORY: 0 none, 1 the scene where it fits in HCTP's rooms, 2 in SYM's too, 3 the simple form in both.
constexpr bool kWinnerHctp = true;  // (the user: yes, 30 Dec)
constexpr bool kWinnerSym = true;
// Never online (Main, 30 Dec): 2011 plays no winner's scene there, at the ring either [L about 24 logs, Online]. Only the test value brings it.
const int g_test = [] {
  const char* v = std::getenv("SVR2011_TEST_HCTP_VICTORY");
  return v && *v >= '0' && *v <= '3' ? *v - '0' : -1;
}();
const int g_scenes = g_test < 0 ? 3 : g_test;
bool IsSymRoom() {
  const auto* g = svr2011::hctp::Cur().game;
  return g && std::strcmp(g->name, "sym") == 0;
}
bool HasScenes() {
  const auto& cur = svr2011::hctp::Cur();
  if (!g_scenes || !cur.loaded || svr2011::hctp::AnywhereMatch()) return false;
  if (g_test < 0) return (cur.game ? kWinnerSym : kWinnerHctp) && !svr2011::hctp::RoomMatchOnline();
  return g_scenes >= 2 || !cur.game;
}

struct Scene {
  bool on = false, found = false;       // it plays; the way is known
  int updates = 0;
  float way[3] = {};                    // what the men and the camera are moved by
  uint32_t man[8] = {};
  float from[8][3] = {};                // each man's place as the scene has it
  float eye[3] = {}, dir[3] = {};       // the camera's place and way as last written here
  bool eye_set = false;
  float raw[3] = {}, raw_dir[3] = {};   // as the scene has them
  float hips[3] = {}, checked[3] = {};  // the winner's; the scene's place `pull` was found for
  float pull = 1.0f;                    // how much of the way from him to the camera is free (1: all of it)
  bool known = false;                   // (one was found)
};
Scene g_scene;
bool g_wipe_idle = false, g_object_seen = false, g_sound_ended = false;  // (since the scene began: the wipe at rest, the scene's object; its sound's end has come)
int g_task_done = -1;  // (updates since the end task was through; -1: it is not, or the scene has come)
bool g_theme = false;  // (AudioWinner has been called at this end: a second call would stop the theme for good)
struct Start {
  bool there = false;
  int room = 0;
  float x = 0, y = 0, z = 0;
} g_start_mid;  // the middle between the first two men at the bell

// What comes after this match, found while the end's wait goes on (OURS): one spot an update - the middle between the starts, then 16 round it -, until one has
// kSceneFree on every side: level floor and nothing in the way (on m34 the winner and the beaten man of scene 7014 were 29 apart). Then 2011's scene comes there.
// If none has, the simple form: the winner alone where he stands, one shot (WinnerShot, doorscene.cpp), and the fade.
enum class Form { kNone, kScene, kSimple };
constexpr float kSceneFree = 30.0f;
constexpr uint32_t kShotLen = 226, kShotIn = 10, kShotOut = 30;  // (113 frames of HCTP's 6858, twice; the black goes, comes)
struct End {
  Form form = Form::kNone;
  int tried = 0;
  float at[3] = {};       // the spot (form kScene)
  uint32_t from = 0;      // the simple form's black begins at this g_after_end (0: not yet)
  uint32_t len = 0;       // the simple form's updates, a button's end counted in (0: kShotLen)
  uint32_t weapon = 0;    // SYM's rooms: what he held, let go of in the black and not drawn
  uint32_t asked = 0;     // the first g_after_end at which 2011 asked for him (its own words on the screen last until 390 after a knock-out)
  bool shot = false;      // its picture is up
  int ways = -1, spot = 0;  // (for the log: the best spot's free ways of 12, and what ended the first one that wasn't)
  float stop = 0.0f;
  const char* why = "";
  uint32_t man[8] = {}, show[8] = {};  // whom it doesn't show, and his word for it (+476)
};
End g_end;

bool SceneAct(const uint8_t* base, uint32_t f) {
  const uint32_t act = svr2011::hctp::Rd32(base + f + 212) & 0x7FFF;
  return act >= 25000 && act < 25100;
}
uint32_t Winner(const uint8_t* base) {
  const uint8_t slot = base[kMatch + 9968];
  return slot < 8 ? svr2011::hctp::Rd32(base + svr2011::hctp::kChars + 4 * slot) : 0;
}
// His theme and the cheer end with the scene: from when the logo wipe closes over it (its end, sub_8276EE28, starts that wipe and clears the stage once
// the picture is covered [C asm]), or once the scene's object (0x82EDE664) is gone. The replays before it have a wipe of their own maybe, still opening
// at the scene's first picture: so the wipe must have been at rest since, and the object there.
void SceneSoundEnd(const uint8_t* base) {
  if (!g_theme || g_sound_ended || !g_scene.found) return;
  const int wipe = svr2011::hctp::WipeState(base);
  const bool object = svr2011::hctp::Rd32(base + 0x82EDE664) != 0;
  if (!wipe) g_wipe_idle = true;
  if (object) g_object_seen = true;
  const bool gone = g_object_seen && !object;
  if (!gone && !(wipe && g_wipe_idle)) return;
  REXLOG_INFO("hctp: the winner's scene ends after {} updates: {}", g_scene.updates, gone ? "its object is gone" : "the wipe comes");
  g_sound_ended = true;
  svr2011::hctp::AudioWinnerOver();
}
}  // namespace

// HCTP's end [C re_audio.md 13]: 240 updates after the decision, the last 30 of them going to black; then its scene. The black stays until 2011's end task
// takes over (its replays, then the scene), 90 updates at most (OURS), and goes in 10.
constexpr uint32_t kEndWait = 240, kEndFade = 30;
static int g_end_black = 0;  // (updates it may still last; 0: none)
static bool g_end_dark = false;  // (g_fade is this end's: a RESTART in the middle of it takes it off, WinnerSceneBell)
static void EndBlack() {
  if (g_end_black <= 0) return;
  if (g_theme && g_end.form == Form::kScene && g_end_black > 10) g_end_black = 10;
  --g_end_black;
  svr2011::hctp::g_fade.store(std::min(1.0f, float(g_end_black) / 10.0f));
  if (!g_end_black) g_end_dark = false;
}
namespace svr2011::hctp {
namespace {
// Where the scene's spots are looked for: the middle between the starts, or, in another room than the match began in, where he stands.
void SceneBase(uint8_t* base, uint32_t man, float to[3]) {
  if (g_start_mid.there && g_start_mid.room == Cur().number) {
    to[0] = g_start_mid.x, to[1] = g_start_mid.y, to[2] = g_start_mid.z;
    return;
  }
  for (uint32_t k = 0; k < 3; ++k) to[k] = RdF(base + man + 288 + 4 * k);
  // (where cars drive, never where he won: beside the road [sym-code, from the lanes])
  if (const int n = Cur().number; IsSymRoom()) {
    if (n == 122 || n == 134) to[0] = 155.0f, to[2] = -327.0f;
    if (n == 124 || n == 136) to[0] = 165.0f, to[2] = -476.8f;
  }
}
float g_way_stop = 0.0f;  // (where the last way that wasn't free ended, and at what: the log's)
const char* g_way_why = "";
// Level floor and nothing in the way, from (x, z) `far` on that way. floor: in and out, the one he goes on.
bool FreeWay(PPCContext& ctx, uint8_t* base, float x, float z, float dx, float dz, float far_off, float& floor) {
  for (float d = 5.0f; d <= far_off; d += 5.0f) {
    const float px = x + dx * d, pz = z + dz * d, f = FloorUnder(ctx, base, px, floor - 6.0f, pz);
    if (!std::isfinite(f) || std::fabs(f - floor) > 1.5f) return g_way_stop = d, g_way_why = std::isfinite(f) ? "a step" : "no floor", false;
    floor = f;
    for (const float up : {6.0f, 14.0f}) {
      float c[3] = {px, floor - up, pz};
      if (StageSphere(ctx, base, c, 3.0f, 1) > 0) return g_way_stop = d, g_way_why = up < 10.0f ? "something low" : "a wall", false;
    }
  }
  return true;
}
constexpr int kSpots = 17;
bool SpotFree(PPCContext& ctx, uint8_t* base, uint32_t man, int k, float to[3]) {
  SceneBase(base, man, to);
  const float floor0 = FloorUnder(ctx, base, to[0], to[1] - 6.0f, to[2]);
  if (!std::isfinite(floor0) || std::fabs(floor0 - to[1]) > 30.0f) return false;
  float floor = floor0;
  if (k) {
    const float a = float((k - 1) % 8) * kPi / 4.0f, off = k <= 8 ? 20.0f : 40.0f, dx = FacingX(a), dz = FacingZ(a);
    if (!FreeWay(ctx, base, to[0], to[2], dx, dz, off, floor)) return false;
    to[0] += dx * off, to[2] += dz * off;
  }
  to[1] = floor;
  for (int n = 0; n < 12; ++n) {
    float f = floor;
    const float a = float(n) * kPi / 6.0f;
    if (FreeWay(ctx, base, to[0], to[2], FacingX(a), FacingZ(a), kSceneFree, f)) continue;
    if (n > g_end.ways) g_end.ways = n, g_end.spot = k, g_end.stop = g_way_stop, g_end.why = g_way_why;
    return false;
  }
  return true;
}
// One spot more; true once it is decided.
bool FormFound(PPCContext& ctx, uint8_t* base, uint32_t man) {
  if (g_end.form != Form::kNone) return true;
  // (a rider, or the one behind the cart: 2011's scene has no vehicle, so the simple form, on it)
  const bool rides = HasRide(man);
  float to[3];
  if (g_scenes != 3 && !rides && SpotFree(ctx, base, man, g_end.tried, to)) g_end.form = Form::kScene, std::copy(to, to + 3, g_end.at);
  else if (++g_end.tried >= kSpots || g_scenes == 3 || rides) g_end.form = Form::kSimple;
  if (g_end.form == Form::kScene)
    REXLOG_INFO("hctp: the winner's scene fits in room {} at {:.1f} {:.1f} {:.1f} (spot {})", Cur().number, to[0], to[1], to[2], g_end.tried);
  else if (g_end.form == Form::kSimple) REXLOG_INFO("hctp: the winner's scene has no free spot in room {}{}: the simple form", Cur().number, rides ? " (he rides)" : g_scenes == 3 ? " (not looked for)" : "");
  if (g_end.form == Form::kSimple && g_end.tried >= kSpots)
    REXLOG_INFO("hctp: the best spot was {} with {} ways free before {} {:.0f} off, looked for {:.0f}", g_end.spot, g_end.ways, g_end.why, g_end.stop, kSceneFree);
  return g_end.form != Form::kNone;
}
// The others back in the picture.
void ShowAll(uint8_t* base) {
  for (uint32_t i = 0; i < 8; ++i) {
    if (!g_end.man[i]) continue;
    if (g_end.man[i] == Rd32(base + kChars + 4 * i) && g_end.show[i]) Wr32(base + g_end.man[i] + 476, g_end.show[i]);
    HeldUnseen(base, int(i), false);
    g_end.man[i] = g_end.show[i] = 0;
  }
}
// SYM's scene after a match has no weapon in it (DispWinPose deletes them all in the black before it) [C asm 0x13b680]: so in its rooms he lets go of his
// as the picture begins, and it isn't drawn while that lasts. The next start of the match places the room's weapons anew.
void WinnerUnarmed(PPCContext& ctx, uint8_t* base, uint32_t man, bool first) {
  if (first) {
    const uint32_t held = Rd32(base + man + 1828);
    const int who = Slot(base, man);
    g_end.weapon = held < 72 ? Rd32(base + 0x82DE0220 + 4 * held) : 0;
    if (!g_end.weapon || who < 0) return void(g_end.weapon = 0);
    HeldUnseen(base, who, true), g_end.man[who] = man;  // (ShowAll draws it again)
    LetGoOfWeapon(ctx, base, man);
    REXLOG_INFO("hctp: the winner's picture: weapon {} is out of his hands", held);
  }
  if (!g_end.weapon) return;
  for (uint32_t i = 0; i < 72; ++i)
    if (Rd32(base + 0x82DE0220 + 4 * i) == g_end.weapon)
      if (const uint32_t model = Rd32(base + g_end.weapon + 84)) return WrF(base + model + 224, 0.0f), Wr32(base + g_end.weapon + 1248, 0);
  g_end.weapon = 0;  // (gone)
}
// A button of any player ends SYM's scene [C asm 0x3512e0]. (From the match's own pads, which online both games share.)
bool PlayerPress(uint8_t* base) {
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = RoomChar(base, i); f && !ComputerMan(base, f) && Pressed(base, f) & (kButtonA | kButtonB | kButtonX | kButtonY)) return true;
  return false;
}
// The simple form, from the update the wait is over on; dark: the screen is black already. True while it goes on.
bool SimpleForm(PPCContext& ctx, uint8_t* base, uint32_t man, uint32_t after, bool dark) {
  if (!g_end.from) g_end.from = dark ? after - std::min(after - 1, kShotOut) : after;
  const uint32_t t = after - g_end.from;
  g_end_dark = true, g_end_black = 0;  // (the black is ours now)
  if (t < kShotOut) return g_fade.store(float(t) / float(kShotOut)), true;
  const uint32_t u = t - kShotOut;
  if (!g_end.len) g_end.len = kShotLen;
  if (Cur().game && g_end.shot && u + kShotOut < g_end.len && PlayerPress(base)) {
    g_end.len = u + kShotOut;
    REXLOG_INFO("hctp: a button ends the winner's picture at update {}", u);
  }
  if (u >= g_end.len) {
    g_fade.store(1.0f);
    WinnerShotOver(), ShowAll(base);
    g_end.shot = false;
    return false;
  }
  if (!g_end.shot) {
    g_end.shot = true;
    REXLOG_INFO("hctp: the winner's simple picture in room {}, he is in act {}", Cur().number, Rd32(base + man + 212) & 0x7FFF);
    if (!g_theme) g_theme = true, AudioWinner(base, man);  // (no end task plays it here)
    if (Cur().game) WinnerUnarmed(ctx, base, man, true);
  }
  WinnerUnarmed(ctx, base, man, false);
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, i);
    if (!f || f == man) continue;
    g_end.man[i] = f;
    if (const uint32_t show = Rd32(base + f + 476)) g_end.show[i] = show, Wr32(base + f + 476, 0);
    HeldUnseen(base, int(i), true);
  }
  WinnerShot(ctx, base, man, int(u), int(kShotLen));
  // (the sound's fade takes 90 updates; in SYM's rooms the cheer keeps its level until it is over: so there it ends with the picture's black. After a button it
  // begins at once and runs past the black. It goes by the first call: the later ones do nothing)
  if (u + (Cur().game ? 90 : kShotOut) >= g_end.len) AudioWinnerOver();
  const float in = 1.0f - float(u) / float(kShotIn), out = float(int(u) - int(g_end.len - kShotOut)) / float(kShotOut);
  g_fade.store(std::clamp(std::max(in, out), 0.0f, 1.0f));
  return true;
}
// How much of the way from him to the camera is free. A cut to somewhere else is shown an update later, once it is known (WinnerView).
void SceneCameraFree(PPCContext& ctx, uint8_t* base, Scene& s) {
  const uint32_t w = Winner(base), body = w ? Rd32(base + w + 304) : 0;
  if (!s.eye_set || !body) return;
  float to[3], d[3];
  for (uint32_t k = 0; k < 3; ++k) s.hips[k] = RdF(base + body + 4 * k), to[k] = s.raw[k] + s.way[k], d[k] = to[k] - s.hips[k];
  const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
  float open = 0.0f;
  for (float at = 4.0f; at < len + 2.0f; at += 2.0f) {
    const float t = std::min(at, len) / std::max(len, 0.01f);
    float c[3] = {s.hips[0] + d[0] * t, s.hips[1] + d[1] * t, s.hips[2] + d[2] * t};
    if (StageSphere(ctx, base, c, 1.5f, 1) > 0) break;
    open = t;
  }
  const float was = s.known ? s.pull : 1.0f;
  s.pull = len < 4.0f ? 1.0f : open, s.known = true;
  std::copy(std::begin(s.raw), std::end(s.raw), s.checked);
  if ((was < 1.0f) != (s.pull < 1.0f))
    REXLOG_INFO("hctp: the winner's scene, update {}: its camera, {:.0f} from him, {}", s.updates, len, s.pull < 1.0f ? fmt::format("has a wall before it, stands {:.0f} off", len * s.pull) : "is free again");
}
}  // namespace

void WinnerSceneBell(uint8_t* base) {
  if (g_end.shot) WinnerShotOver();
  ShowAll(base);
  if (std::exchange(g_end_dark, false)) {
    g_fade.store(0.0f);
    REXLOG_INFO("hctp: the match again out of the last one's end: its black is off");
  }
  g_end_black = 0;
  WinnerSceneForget();
  const uint32_t a = Rd32(base + kChars), b = Rd32(base + kChars + 4);
  if (!a || !b) return;
  g_start_mid = {true, Cur().number, (RdF(base + a + 288) + RdF(base + b + 288)) / 2, RdF(base + a + 292), (RdF(base + a + 296) + RdF(base + b + 296)) / 2};
}

// Once an update, before the room's rules: true while the scene plays. It is no film with an end: it plays behind the results menu until something is
// chosen there, online too, as at the ring. The end task (sub_82322DA0) plays the replays (the manager at 0x82E3D8E4, its +10368 set as they end), then is
// through (sub_823374D8), and the scene begins 2 updates later [C asm, m34_vic30]. His theme goes on through all that and fades as the wipe
// closes over the scene (SceneSoundEnd), at the latest as it is left [hctp-audio] - or 2 s after the end task if no scene has come. (Not counted while
// the scene's object at 0x82EDE664 is there: it may still load its models)
bool WinnerScene(PPCContext& ctx, uint8_t* base) {
  if (!HasScenes()) return false;
  Scene& s = g_scene;
  bool plays = false;
  EndBlack();
  SceneSoundEnd(base);
  const bool may = HctpRoomMatch() && g_after_end > 0;
  for (uint32_t i = 0; i < 8 && may; ++i)
    if (const uint32_t f = RoomChar(base, i)) plays |= SceneAct(base, f);
  if (plays) g_task_done = -1;
  else if (g_task_done >= 0 && !Rd32(base + 0x82EDE664) && ++g_task_done > 120) g_task_done = -1, AudioWinnerOver();
  if (!plays) {
    if (!s.on) return false;
    // (the highlights are watched, or the match is left. The way stays: the scene comes again behind the menu after the highlights)
    REXLOG_INFO("hctp: the winner's scene is left after {} updates", s.updates);
    ForgetStates(), ForgetFalls();
    if (g_theme) AudioWinnerOver();
    s.on = s.eye_set = s.known = false;
    return false;
  }
  if (!s.on && s.found) s.on = true;
  if (!s.on) {
    uint32_t w = Winner(base);
    if (!w || !SceneAct(base, w))
      for (uint32_t i = 8; i-- > 0;)
        if (const uint32_t f = RoomChar(base, i); f && SceneAct(base, f)) w = f;
    const uint32_t body = Rd32(base + w + 304);
    if (!body) return true;
    s.on = s.found = true;
    if (IsSymRoom()) sym::SceneBegins(ctx, base);  // (first of all: nobody held or unseen, the train away)
    RoomSceneBegins(ctx, base);
    float low = -1.0e9f;  // (the lower foot, y goes down)
    for (uint32_t part : {15u, 19u})  // (the feet's bones: fighter.cpp LimbLogFields)
      if (const uint32_t m = Rd32(base + w + 112 + 4 * part); m >= 0x10000u && m < 0xF0000000u) low = std::max(low, RdF(base + m + 52));
    if (low < -1.0e8f) low = RdF(base + body + 4) + 8.5f;
    const float* const to = g_end.at;  // (FormFound's; no scene is picked without one)
    s.way[0] = to[0] - RdF(base + body), s.way[1] = to[1] - (low + kAnkle), s.way[2] = to[2] - RdF(base + body + 8);
    REXLOG_INFO("hctp: the winner's scene plays in room {}: moved by {:.1f} {:.1f} {:.1f}, he starts at {:.1f} {:.1f} {:.1f}", Cur().number, s.way[0], s.way[1],
                s.way[2], to[0], to[1], to[2]);
  }
  if (IsSymRoom()) sym::SceneRuns(ctx, base);  // (the cars drive on)
  SceneCameraFree(ctx, base, s);
  ++s.updates;
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, i);
    if (!f || !SceneAct(base, f)) continue;
    float now[3];
    for (uint32_t k = 0; k < 3; ++k) now[k] = RdF(base + f + 288 + 4 * k);
    if (s.man[i] != f) s.man[i] = f, std::copy(now, now + 3, s.from[i]);
    const auto off = [&](const float* w) { return std::fabs(now[0] - s.from[i][0] - w[0]) + std::fabs(now[1] - s.from[i][1] - w[1]) + std::fabs(now[2] - s.from[i][2] - w[2]); };
    constexpr float none[3] = {};
    if (off(s.way) < 1.0f) continue;        // (there already)
    if (off(none) < 1.0f) ShiftMan(base, f, s.way[0], s.way[1], s.way[2]);
    else if (s.updates % 60 == 1) UpdateLogNote(fmt::format("winner's scene: fighter {} stands at {:.1f} {:.1f} {:.1f}, neither the scene's place nor ours", i, now[0], now[1], now[2]));
  }
  if (UpdateLogOn() && s.updates % 30 == 1) {
    const uint32_t w = Winner(base), body = w ? Rd32(base + w + 304) : 0;
    if (body) UpdateLogNote(fmt::format("winner's scene {}: winner {:.1f} {:.1f} {:.1f}, camera {:.1f} {:.1f} {:.1f}", s.updates, RdF(base + body), RdF(base + body + 4),
                                        RdF(base + body + 8), s.eye[0], s.eye[1], s.eye[2]));
  }
  return true;
}

void WinnerSceneForget() { g_scene = {}, g_end = {}, g_start_mid = {}, g_theme = g_wipe_idle = g_object_seen = g_sound_ended = false, g_task_done = -1; }

bool WinnerSceneSeen() { return g_scene.found; }

// The scene's camera, at each building of its view: moved by the same way. (Where nobody wrote a new place since, it is ours already.)
// dir: the way it looks. In front of a wall it stands nearer to him, on its own line; a place not looked at yet waits for the next update, as it was.
bool WinnerView(uint8_t* base, uint32_t eye, uint32_t dir) {
  Scene& s = g_scene;
  if (!s.on || !eye) return false;
  const auto fresh = [&](uint32_t at, const float* ours, float* raw) {
    float v[3];
    for (uint32_t k = 0; k < 3; ++k) v[k] = RdF(base + at + 4 * k);
    if (!s.eye_set || v[0] != ours[0] || v[1] != ours[1] || v[2] != ours[2]) std::copy(v, v + 3, raw);
  };
  fresh(eye, s.eye, s.raw), fresh(dir, s.dir, s.raw_dir);
  const float moved = std::fabs(s.raw[0] - s.checked[0]) + std::fabs(s.raw[1] - s.checked[1]) + std::fabs(s.raw[2] - s.checked[2]);
  if (!s.known || moved < 6.0f)
    for (uint32_t k = 0; k < 3; ++k) {
      const float at = s.raw[k] + s.way[k];
      s.eye[k] = s.known && s.pull < 1.0f ? s.hips[k] + (at - s.hips[k]) * s.pull : at;
      s.dir[k] = s.raw_dir[k];
    }
  for (uint32_t k = 0; k < 3; ++k) WrF(base + eye + 4 * k, s.eye[k]), WrF(base + dir + 4 * k, s.dir[k]);
  s.eye_set = true;
  return true;
}
}  // namespace svr2011::hctp

REX_EXTERN(__imp__sub_823323D8);
REX_HOOK_RAW(sub_823323D8) {
  using namespace svr2011::hctp;
  if (!HctpRoomMatch()) return __imp__sub_823323D8(ctx, base);
  const uint32_t arena = Rd32(base + kArena), from = uint32_t(ctx.lr);
  const uint32_t man = Winner(base);
  const bool plays = HasScenes() && man && !HasRide(man) && g_end.form == Form::kScene;
  if (plays) Wr32(base + kArena, 0);
  __imp__sub_823323D8(ctx, base);
  Wr32(base + kArena, arena);
  const uint32_t queue = Rd32(base + kQueue);
  REXLOG_INFO("hctp: the winner's scene is picked (from {:08X}, arena {}{}): {}, scene {}", from, arena, plays ? ", told of one with a ring" : "",
              ctx.r3.u32 ? "yes" : "none", queue ? Rd32(base + queue + kSceneNumber) : 0);
}

REX_EXTERN(__imp__sub_823374D8);  // (the end task's last call)
REX_HOOK_RAW(sub_823374D8) {
  __imp__sub_823374D8(ctx, base);
  if (g_theme && g_end.form == Form::kScene && svr2011::hctp::HctpRoomMatch()) g_task_done = 0;
}

REX_EXTERN(__imp__sub_82322C00);
REX_HOOK_RAW(sub_82322C00) {
  using namespace svr2011::hctp;
  __imp__sub_82322C00(ctx, base);
  if (!HctpRoomMatch()) return;
  // (the end task starts his theme in the next update, before the replays, and it plays on through them into the scene: heard from its beginning,
  // as at the ring and as in HCTP right after the match's last picture [hctp-audio])
  if (ctx.r3.u32 && HasScenes() && g_after_end > 0 && !g_theme) g_theme = true, AudioWinner(base, 0);
  // (yes only with: mode not 7, 16 or 18; camera mode not 6; +283 and +10314 not 0; the replay recorder there)
  REXLOG_INFO("hctp: winner's scene after the match? {}: mode {}, camera mode {}, +283 {}, +10314 {}, rule {:02X}", ctx.r3.u32 ? "yes" : "no",
              Rd32(base + kMatch + 10416), Rd32(base + 0x82E3CCF8), base[kMatch + 283], base[kMatch + 10314], base[kMatch]);
}

// The match is decided, and 2011 waits for its winner before it goes on to the results (sub_82333E10, its last questions): his cheer 10005 must be
// over, then he must be in a stance, or free (sub_821B7608: +692 1, or 15020 / 15021) [C asm]. Riding is neither and has no end of its own, so with the
// winner on a vehicle (or behind the cart) the results never came [C tm12_veh12br: 140 s]. HCTP waits 240 updates, the same for everybody, and asks for
// nobody's act; a rider stays on [C re_play_rules.md 15.10]: so for him it is that. SYM's wait goes by how he won: 245 for a
// knock-out or a disqualification, longer for a pin or a hold, which nobody wins from a vehicle [C re_sym_vs_hctp.md]. (On foot 2011's cheer stays where
// there is no winner's scene; in HCTP's rooms with it: 240 on foot too, the last 30 to black.) Whatever else holds a winner in these rooms, not longer than 30 s: OURS.
// Counted in the match's own steps (g_after_end), which online both games share.
// Before it 2011 asks two things more: is he in his cheer 10005 (then it waits), and does he walk (1700..1859, or his +544 is set): then the results come
// at once and the question here is never put [C asm sub_82333E10, 821B5B28, 821B6AD0]. For a winner with nothing in his hands that is the usual end, standing
// too (rooms 30, 33 and SYM 123, 29 Dec: 4 of 6 ends without a black or a picture of him; the 2 with one had a weapon). Where his
// picture is still to come neither goes past it: such a man counts as free (g_end_walks), HCTP's own wait is the same whatever he does.
static bool g_end_walks = false;
static bool WinnerBegun() { return g_end.from != 0; }
static bool WinnerToCome() { return svr2011::hctp::HctpRoomMatch() && HasScenes() && !svr2011::hctp::DoorSceneActive() && !svr2011::hctp::g_results_come; }
REX_EXTERN(__imp__sub_821B5B28);
REX_HOOK_RAW(sub_821B5B28) {
  const uint32_t from = uint32_t(ctx.lr);
  __imp__sub_821B5B28(ctx, base);
  // (in SYM's rooms the cheer is waited for as at the ring - but not once the picture's black has begun: he was free for an update, cheered then, and the picture's
  // time ran out unseen meanwhile [exe_m38f, SYM 123, 23:41:53 to 23:42:02: results without a picture])
  if (from == 0x823347CC && ctx.r3.u32 && WinnerToCome() && (!svr2011::hctp::Cur().game || WinnerBegun())) ctx.r3.u64 = 0;
}
REX_EXTERN(__imp__sub_821B6AD0);
REX_HOOK_RAW(sub_821B6AD0) {
  const uint32_t from = uint32_t(ctx.lr);
  __imp__sub_821B6AD0(ctx, base);
  if (from != 0x823347DC) return;
  g_end_walks = ctx.r3.u32 && WinnerToCome();
  if (g_end_walks) ctx.r3.u64 = 0;
}

// The momentum bar at a wrestler's feet (+172 the man, +16 the bar, whose +100 is how much of it shows). It is drawn in one of two ways: only placed
// (sub_8240D250), or eased in and drawn at once (sub_8240C518, sub_8240D518) [C asm]. Neither in the winner's picture: with the first alone left out it
// lay at his feet in a match of four [exe_m38h, 30 Dec]. It eases in again afterwards.
REX_EXTERN(__imp__sub_8240E0D8);
REX_HOOK_RAW(sub_8240E0D8) {
  if (svr2011::hctp::WinnerShotMan()) return svr2011::hctp::WrF(base + ctx.r3.u32 + 16 + 100, 0.0f);
  __imp__sub_8240E0D8(ctx, base);
}

REX_EXTERN(__imp__sub_821B7608);
REX_HOOK_RAW(sub_821B7608) {
  using namespace svr2011::hctp;
  const uint32_t man = ctx.r3.u32, from = uint32_t(ctx.lr);
  __imp__sub_821B7608(ctx, base);
  if (from != 0x823347EC || !man || !HctpRoomMatch()) return;
  if (std::exchange(g_end_walks, false)) ctx.r3.u64 = 1;
  const uint32_t after = g_after_end;
  // (HCTP's room with its scene to come: its own wait and its black, on foot as on a vehicle, whatever he does)
  const bool hctp_end = !Cur().game && HasScenes() && !DoorSceneActive();
  if (hctp_end && !g_results_come && !g_end.from) {
    // (asked later than HCTP's 240: the same 30 to black from then on, no cut)
    if (!g_end.asked) g_end.asked = after;
    const uint32_t end = std::max(kEndWait, g_end.asked + kEndFade);
    if (after > end - kEndFade) g_end_dark = true, g_fade.store(std::min(1.0f, float(after - (end - kEndFade)) / float(kEndFade)));
    if (after <= end) {
      FormFound(ctx, base, man);
      return void(ctx.r3.u64 = 0);
    }
    g_end_black = 90;
  }
  // (which form, one spot an update)
  const bool form = HasScenes() && !DoorSceneActive() && !g_results_come;
  if (form && !FormFound(ctx, base, man)) return void(ctx.r3.u64 = 0);
  // (the simple form comes between the wait and the results)
  const auto simple = [&] { return form && g_end.form == Form::kSimple && SimpleForm(ctx, base, man, after, hctp_end); };
  if (g_end.from || ctx.r3.u32) {
    if (simple()) return void(ctx.r3.u64 = 0);
    if (g_end.from && !g_results_come) g_end_black = 300;  // (nothing more to see until the results)
    g_results_come = true;
    ctx.r3.u64 = 1;
    return;
  }
  const bool rides = HasRide(man) || RiderReach(base, man, RdF(base + man + 288), RdF(base + man + 296)) > 0.0f;
  if (after <= (hctp_end ? kEndWait : !rides ? 1800u : Cur().game ? 245u : 240u)) return;
  if (simple()) return void(ctx.r3.u64 = 0);
  UpdateLogNote(fmt::format("match end: the winner is in act {} ({}), {} updates after the end: the results come without his stance", Rd32(base + man + 212),
                            rides ? "he rides" : "not free", after));
  g_results_come = true;
  ctx.r3.u64 = 1;
}
