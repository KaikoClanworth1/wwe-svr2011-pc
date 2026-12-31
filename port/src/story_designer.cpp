// WWE SmackDown vs. Raw 2011 - Story Designer rules the port lifts.
//
// Divas and male superstars together (mixed_gender_matches, roster.cpp - the
// same setting as for matches). Story Designer has three checks of its own,
// all on the record's gender (+208):
// - a scene's cast (sub_82650418(editor), from sub_826517F0, which shows the
//   message): 1 "Cross-gender attacks cannot be set", 2 "A male Superstar
//   has been set in a casting slot for Divas", 3 "A Diva has been set in a
//   casting slot for male Superstars" (0 OK, 4 an unknown attack type);
// - a story match's people (sub_8266AE90(editor), from sub_8266E588): 1
//   "This match type does not permit male Superstars and Divas to face off"
//   (2 Mixed Tag's team balance and 3 no rule are kept);
// - the superstar list for a slot (sub_82675B30(editor)): with a man in the
//   match it leaves the Divas out, with a Diva the men. It asks each person
//   already in the match for a gender through sub_828B6950(id) /
//   sub_828B69B0(record); answering "none" (2) there while it gathers them
//   leaves nobody out. Its select screen (sub_82452428) and the rule check
//   it calls (sub_826356B0) get the real genders.
// (Diva-only / male-only match types and titles keep their rules.)
//
// Ctrl+C / Ctrl+V on its lists (the PC keyboard; keyboard_typing.cpp passes
// the keys on while no on-screen keyboard is open): the game's own copy and
// paste, without its menus, from each list screen's frame (its vtable+64),
// on the game thread:
// - moments (sub_82664C30, state +688: 0 browsing, 1 copy mode): copy =
//   SetState(screen, 1) (sub_82662EB8: the moment under the cursor to +696,
//   its clipboard icon, as MOMENT MANAGEMENT -> COPY/PASTE); paste = what the
//   confirm's YES does (sub_826609A8 checks the place; the ADD row inserts a
//   moment, sub_8263C768; sub_8263CA90 copies; SetState(screen, 0) rebuilds
//   the rows);
// - shows (calendar, sub_826682A8, state +700): copy = sub_82667330(screen,
//   1, 8) (the cursor's show to +688/692/696); paste = sub_8263E210 (the
//   show's content onto the cursor's show), checked by sub_82665910;
// - moment groups (sub_8265DB68, state +704 / +708): copy = the group under
//   the cursor; paste = sub_8263D188 onto the cursor's group (a new one on an
//   empty place, sub_8263AE30, removed again if the paste is refused),
//   checked by sub_82636740.
// The clipboard lasts until the game is closed (moments: while the copied one
// still exists).

#include "story_designer.h"

#include "arena_mods.h"
#include "big_roster.h"
#include "superstar_mods.h"

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <string>
#include <vector>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/ui/imgui_dialog.h>

#include "generated/default/svr2011_init.h"
#include "../modmaker/svrfmt/bytes.h"

REX_EXTERN(__imp__sub_828B6950);

namespace {

bool Mixed() { return rex::cvar::Query<bool>("mixed_gender_matches"); }

thread_local bool g_gathering = false;  // (sub_82675B30 collecting the match's people)

// ---- Big roster's mods (ids from 322) in Story Designer and CREATE AN ENTRANCE (reports 4f9017, 8d4a89)
// Four builders fill a list for the superstar select screen by walking ids up to 321, so a mod on 323-511 was only
// in the screen's own MODS sort category (sort_filters.cpp), never in the view it opens with:
// - sub_826509C8: a scene's cast place;
// - sub_8266CD60: a match's person;
// - sub_82675B30: a match's two further people (+368, +380 of the match);
// - sub_8287A160: CREATE AN ENTRANCE (kind +32: 1 created, 2 downloaded superstars - every mod -, else stock).
// Each makes the screen's set-up on its stack - +8 count, +12 322 ids, +1300 322 flags, +2592 the one picked now (512:
// none) - and hands it to sub_82452428, which copies it: the mods are added there, by the builder's own rules. The
// screen's lists are 322 long too and one place is kept for the "nobody" row it can add: with more mods than places
// the newest (highest) ids go in, and the MODS category has them all.
// The checks around them that stop at 321 as well:
// - sub_828B7E70 (usable) in the match rules' check sub_826356B0: no, so a mod never fitted a match;
// - a person's gender, sub_8264FE90 / sub_82669F70: 2, none;
// - the cast's check sub_82650418 counts a 2 as a Diva: a man on a high id beside another man was "cross-gender";
// - sub_826289B0 (does this person make the story "downloadable content"): no, where every other mod is a yes;
// - sub_82878D90 (is there any downloaded superstar for CREATE AN ENTRANCE).
// A story keeps a person as a u16, so the ids fit; story_mods.cpp follows them.
bool HighMod(uint32_t id) {
  return id >= 322 && id < svr2011::kMaxIds && svr2011::BigRosterOn() && svr2011::IsSuperstarMod(id);
}

thread_local bool g_rule_check = false;  // (sub_826356B0 running)

uint32_t CallId(const PPCContext& ctx, uint8_t* base, PPCFunc* fn, uint32_t id) {
  PPCContext c = ctx;
  c.r1.u64 = ctx.r1.u32 - 0x400;
  c.r3.u64 = id;
  fn(c, base);
  return c.r3.u32;
}

constexpr uint32_t kSetupCount = 8, kSetupIds = 12, kSetupFlags = 1300, kSetupPicked = 2592, kSetupMax = 321;

enum { kNone, kScene, kMatch, kFurther, kEntrance };
// The builder running and its object (its saved registers aren't in ctx on every build: caller_nv.h).
thread_local int g_builder = kNone;
thread_local uint32_t g_builder_object = 0;

struct Building {
  Building(int which, uint32_t object) { g_builder = which, g_builder_object = object; }
  ~Building() { g_builder = kNone; }
};

void AddHighMods(const PPCContext& ctx, uint8_t* base) {
  using svrfmt::Rd32, svrfmt::Wr32;
  const int who = g_builder;
  if (who == kNone || !svr2011::BigRosterOn()) return;
  const uint32_t setup = ctx.r4.u32, o = g_builder_object;
  auto u16 = [&](uint32_t a) { return uint32_t(base[a]) << 8 | base[a + 1]; };
  auto call = [&](PPCFunc* fn, uint32_t r3, uint32_t r4 = 0, uint32_t r5 = 0, uint32_t r6 = 0, uint32_t r7 = 0) {
    PPCContext c = ctx;
    c.r1.u64 = ctx.r1.u32 - 0x400;
    c.r3.u64 = r3, c.r4.u64 = r4, c.r5.u64 = r5, c.r6.u64 = r6, c.r7.u64 = r7;
    fn(c, base);
    return c.r3.u32;
  };
  const uint32_t count = std::min(Rd32(base, setup + kSetupCount), kSetupMax);
  uint32_t picked = 512;
  uint32_t rule = 0, people = 0, side = 0, kind = 255;  // (sub_826356B0's, as the builder gives them)
  bool men = true, divas = true;
  if (who == kScene) {
    picked = u16(o + (Rd32(base, o + 56) + 87) * 8);
  } else if (who == kMatch) {
    const int32_t row = int32_t(Rd32(base, o + 1136)), col = int32_t(Rd32(base, o + 1132));
    const int32_t at = row >= 0 && col >= 0 && col < 8 ? row * 6 + col : -1;
    if (at >= 0) picked = u16(o + (at + 58) * 12);
    rule = Rd32(base, o + 692);
    people = call(sub_82649E88, 0) + 408;
    side = call(sub_8266AD30, o, uint32_t(at));
    if (call(sub_82668CA0, o, rule) == 38) kind = base[o + 1084];
  } else if (who == kFurther) {
    const uint32_t place = Rd32(base, o + 56);
    if (place != 4 && place != 6) return;  // (5: the match's own people)
    const uint32_t match = call(sub_82649E88, 0);
    picked = u16(match + (place == 4 ? 368 : 380));
    rule = u16(match);
    people = match + 408;
    // It leaves out the Divas with a man in the match and the men with a Diva: whoever it left in shows which.
    men = divas = false;
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t id = Rd32(base, setup + kSetupIds + i * 4);
      if (id < 50 || id >= 322) continue;
      (call(sub_828B6950, id) == 1 ? divas : men) = true;
    }
  } else if (Rd32(base, o + 32) != 2) {
    return;  // (not the downloaded superstars)
  }
  std::vector<uint32_t> add;
  for (uint32_t id : svr2011::SuperstarModIds(false)) {
    if (!HighMod(id)) continue;
    if ((who == kMatch || who == kFurther) && !call(sub_826356B0, rule, people, id, side, kind)) continue;
    if (who == kFurther && !(call(sub_828B6950, id) == 1 ? divas : men)) continue;
    add.push_back(id);
  }
  if (add.empty()) return;
  std::sort(add.begin(), add.end());
  const size_t all = add.size();
  uint32_t n = count;
  if (all > kSetupMax - n) add.erase(add.begin(), add.end() - (kSetupMax - n));
  for (uint32_t id : add) {
    Wr32(base, setup + kSetupIds + n * 4, id);
    Wr32(base, setup + kSetupFlags + n * 4, 1);
    if (id == picked) Wr32(base, setup + kSetupPicked, id);  // (the builder looked for it before it was there)
    ++n;
  }
  if (!add.empty()) Wr32(base, setup + kSetupCount, n);
  static std::atomic<int> told{0};
  if (told.fetch_add(1) < 12) {
    static const char* const kNames[] = {"", "a scene's cast", "a match's person", "a match's further person",
                                         "CREATE AN ENTRANCE"};
    REXLOG_INFO("[svr2011] big roster: {} - {} of {} mod(s) from id 322 added, {} in the list", kNames[who], add.size(),
                all, n);
  }
}

}  // namespace

REX_EXTERN(__imp__sub_826509C8);
REX_HOOK_RAW(sub_826509C8) {
  const Building building(kScene, ctx.r3.u32);
  __imp__sub_826509C8(ctx, base);
}

REX_EXTERN(__imp__sub_8266CD60);
REX_HOOK_RAW(sub_8266CD60) {
  const Building building(kMatch, ctx.r3.u32);
  __imp__sub_8266CD60(ctx, base);
}

REX_EXTERN(__imp__sub_8287A160);
REX_HOOK_RAW(sub_8287A160) {
  const Building building(kEntrance, ctx.r3.u32);
  __imp__sub_8287A160(ctx, base);
}

REX_EXTERN(__imp__sub_828B7E70);
REX_HOOK_RAW(sub_828B7E70) {
  if (g_rule_check && HighMod(ctx.r3.u32)) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_828B7E70(ctx, base);
}

REX_EXTERN(__imp__sub_8264FE90);
REX_HOOK_RAW(sub_8264FE90) {  // (editor, id)
  if (HighMod(ctx.r4.u32)) {
    ctx.r3.u64 = CallId(ctx, base, __imp__sub_828B6950, ctx.r4.u32);
    return;
  }
  __imp__sub_8264FE90(ctx, base);
}

REX_EXTERN(__imp__sub_82669F70);
REX_HOOK_RAW(sub_82669F70) {  // (editor, id)
  if (HighMod(ctx.r4.u32)) {
    ctx.r3.u64 = CallId(ctx, base, __imp__sub_828B6950, ctx.r4.u32);
    return;
  }
  __imp__sub_82669F70(ctx, base);
}

REX_EXTERN(__imp__sub_826289B0);
REX_HOOK_RAW(sub_826289B0) {  // (story, id, ?, what: 4 and 6 ask for a downloaded superstar)
  if ((ctx.r6.u32 == 4 || ctx.r6.u32 == 6) && HighMod(ctx.r4.u32)) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_826289B0(ctx, base);
}

REX_EXTERN(__imp__sub_82878D90);
REX_HOOK_RAW(sub_82878D90) {
  __imp__sub_82878D90(ctx, base);
  if (ctx.r3.u32) return;
  for (uint32_t id : svr2011::SuperstarModIds(false))
    if (HighMod(id)) {
      ctx.r3.u64 = 1;
      return;
    }
}

REX_EXTERN(__imp__sub_82650418);
REX_HOOK_RAW(sub_82650418) {
  // A mod on a high id stands as a stock superstar of its gender while the cast is checked (only genders are read).
  constexpr uint32_t kCast = 696, kMan = 139 /* John Cena */;
  const uint32_t cast = ctx.r3.u32 + kCast;
  static uint32_t diva = 0;
  uint16_t was[6] = {};
  for (uint32_t k = 0; k < 6; ++k) {
    const uint32_t at = cast + k * 8, id = uint32_t(base[at]) << 8 | base[at + 1];
    if (!HighMod(id)) continue;
    uint32_t as = kMan;
    if (CallId(ctx, base, __imp__sub_828B6950, id) == 1) {
      for (uint32_t i = 100; !diva && i < 322; ++i)
        if (CallId(ctx, base, sub_828B7078, i) && CallId(ctx, base, __imp__sub_828B6950, i) == 1) diva = i;
      if (diva) as = diva;
    }
    was[k] = uint16_t(id);
    base[at] = uint8_t(as >> 8), base[at + 1] = uint8_t(as);
  }
  __imp__sub_82650418(ctx, base);
  for (uint32_t k = 0; k < 6; ++k)
    if (was[k]) base[cast + k * 8] = uint8_t(was[k] >> 8), base[cast + k * 8 + 1] = uint8_t(was[k]);
  if (Mixed() && ctx.r3.u32 >= 1 && ctx.r3.u32 <= 3) ctx.r3.u64 = 0;
}

REX_EXTERN(__imp__sub_8266AE90);
REX_HOOK_RAW(sub_8266AE90) {
  __imp__sub_8266AE90(ctx, base);
  if (Mixed() && ctx.r3.u32 == 1) ctx.r3.u64 = 0;
}

REX_EXTERN(__imp__sub_82675B30);
REX_HOOK_RAW(sub_82675B30) {
  g_gathering = Mixed();
  const Building building(kFurther, ctx.r3.u32);
  __imp__sub_82675B30(ctx, base);
  g_gathering = false;
}

REX_HOOK_RAW(sub_828B6950) {
  if (g_gathering) {
    ctx.r3.u64 = 2;
    return;
  }
  __imp__sub_828B6950(ctx, base);
}

// Road to WrestleMania's Created Superstar story (VS. UNDERTAKER): its list
// of Created Superstars (sub_8246ADA0: each used slot that is male and not
// sub_828B6D40(id), "downloaded from Community Creations") leaves the
// downloaded ones out, and with none left says "A Created Superstar is needed
// to play this story" (string 0xC79E) - a player whose only one was
// downloaded can't play it. While that list is built none counts as
// downloaded.
static thread_local bool g_rtwm_list = false;
namespace svr2011 {
void RtwmSelectA(uint8_t* base, uint32_t screen);
void RtwmSelectADone(uint8_t* base, uint32_t screen);
}

REX_EXTERN(__imp__sub_8246ADA0);
REX_HOOK_RAW(sub_8246ADA0) {
  g_rtwm_list = true;
  const uint32_t select_screen = ctx.r3.u32;
  svr2011::RtwmSelectA(base, select_screen);
  __imp__sub_8246ADA0(ctx, base);
  svr2011::RtwmSelectADone(base, select_screen);
  g_rtwm_list = false;
}

REX_EXTERN(__imp__sub_828B6D40);
REX_HOOK_RAW(sub_828B6D40) {
  const uint32_t id = ctx.r3.u32;
  __imp__sub_828B6D40(ctx, base);
  if (g_rtwm_list && ctx.r3.u32) {
    static uint64_t logged = 0;
    if (id < 64 && !(logged >> id & 1)) {
      logged |= 1ull << id;
      REXLOG_INFO("[svr2011] Road to WrestleMania: downloaded Created Superstar {} is in the story's list", id);
    }
    ctx.r3.u64 = 0;
  }
}

REX_EXTERN(__imp__sub_828B69B0);
REX_HOOK_RAW(sub_828B69B0) {
  if (g_gathering) {
    ctx.r3.u64 = 2;
    return;
  }
  __imp__sub_828B69B0(ctx, base);
}

REX_EXTERN(__imp__sub_826356B0);
REX_HOOK_RAW(sub_826356B0) {
  const bool was = g_gathering;
  const bool in = g_rule_check;
  g_gathering = false, g_rule_check = true;
  __imp__sub_826356B0(ctx, base);
  g_gathering = was, g_rule_check = in;
}

REX_EXTERN(__imp__sub_82452428);
REX_HOOK_RAW(sub_82452428) {
  g_gathering = false;  // (the select screen: from here on, the real genders)
  AddHighMods(ctx, base);
  __imp__sub_82452428(ctx, base);
}


// ---- Ctrl+C / Ctrl+V on the lists

namespace {

using Clock = std::chrono::steady_clock;
int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

std::atomic<int> g_key{0};             // 1 copy, 2 paste: waiting for a list's frame
std::atomic<int64_t> g_key_at{0};
std::atomic<int64_t> g_list_seen{0};   // a list's last frame
std::mutex g_notice_mutex;
std::string g_notice;
int64_t g_notice_until = 0;

uint32_t g_clip_moment = 0xFFFF;       // a moment slot
uint32_t g_clip_show[3] = {};          // a show (its location words)
bool g_have_show = false;
uint32_t g_clip_group = 0xFFFF;

void ListSeen() {
  const int64_t now = NowMs(), before = g_list_seen.exchange(now);
  if (now - before > 250) svr2011::SetStoryArena("", -1);  // (opened: an arena mod picked for another match isn't a scene's)
}

void Notice(const char* text) {
  std::lock_guard lock(g_notice_mutex);
  g_notice = text;
  g_notice_until = NowMs() + 1800;
  REXLOG_INFO("[svr2011] story designer: {}", text);
}

// A key pressed in the last half second (else it went nowhere).
int TakeKey() {
  const int k = g_key.exchange(0);
  return k && NowMs() - g_key_at.load() < 500 ? k : 0;
}

using svrfmt::Rd32, svrfmt::Wr32;
void Wr16(uint8_t* base, uint32_t a, uint32_t v) { base[a] = uint8_t(v >> 8), base[a + 1] = uint8_t(v); }

// A game function with these arguments (r3...), on a stack frame below the
// caller's; the caller's registers back afterwards. -> r3
template <class F>
uint32_t Call(PPCContext& ctx, uint8_t* base, F fn, std::initializer_list<uint32_t> args) {
  const PPCContext saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 0x400;
  uint64_t* regs[] = {&ctx.r3.u64, &ctx.r4.u64, &ctx.r5.u64, &ctx.r6.u64, &ctx.r7.u64};
  size_t i = 0;
  for (uint32_t a : args) *regs[i++] = a;
  fn(ctx, base);
  const uint32_t r = ctx.r3.u32;
  ctx = saved;
  return r;
}

uint32_t Story(PPCContext& ctx, uint8_t* base) { return Call(ctx, base, sub_82634138, {}); }

// A moment slot that still holds a moment (S+1220: 8 bytes each, type +2: 2
// scene, 3 match).
bool MomentExists(const uint8_t* base, uint32_t S, uint32_t slot) {
  if (slot >= 500) return false;
  const uint8_t type = base[S + 1220 + slot * 8 + 2];
  return type == 2 || type == 3;
}

}  // namespace

REX_EXTERN(__imp__sub_82664C30);
REX_HOOK_RAW(sub_82664C30) {  // the moment list's frame
  const uint32_t screen = ctx.r3.u32;
  __imp__sub_82664C30(ctx, base);
  if (!screen || Rd32(base, screen + 672) != 1) return;
  ListSeen();
  const int key = TakeKey();
  if (!key) return;
  const uint32_t state = Rd32(base, screen + 688);
  const uint32_t S = Story(ctx, base);
  if (!S || state > 1) return;
  const uint32_t cursor = Call(ctx, base, sub_826608D0, {screen}) & 0xFFFF;
  if (key == 1) {
    if (cursor == 0xFFFF) return Notice("SELECT A MOMENT TO COPY");
    Call(ctx, base, sub_82662EB8, {screen, 1});  // (copy mode: +696 = the cursor's moment)
    g_clip_moment = cursor;
    return Notice("MOMENT COPIED - CTRL+V PASTES");
  }
  if (!MomentExists(base, S, g_clip_moment)) return Notice("NO MOMENT COPIED");
  Wr16(base, screen + 696, g_clip_moment);
  if (Call(ctx, base, sub_826609A8, {screen}) != 0) return Notice("THE MOMENT CAN'T BE PASTED HERE");
  Call(ctx, base, sub_826650E0, {screen});
  uint32_t dst = cursor;
  if (dst == 0xFFFF) {  // the ADD row: a new moment at the end
    const uint32_t last = Call(ctx, base, sub_8265E4F0, {screen});
    dst = Call(ctx, base, sub_8263C768, {S, 1, last, 0, 0}) & 0xFFFF;
    if (dst == 0xFFFF) return Notice("THE MOMENT CAN'T BE PASTED HERE");
  }
  Call(ctx, base, sub_8263CA90, {S, dst, g_clip_moment});
  Wr32(base, S + 16, 1);
  Call(ctx, base, sub_82662EB8, {screen, 0});  // (rows rebuilt)
  Notice("MOMENT PASTED");
}

REX_EXTERN(__imp__sub_826682A8);
REX_HOOK_RAW(sub_826682A8) {  // the calendar's frame
  const uint32_t screen = ctx.r3.u32;
  __imp__sub_826682A8(ctx, base);
  if (!screen) return;
  ListSeen();
  const int key = TakeKey();
  if (!key) return;
  const uint32_t state = Rd32(base, screen + 700);
  const uint32_t S = Story(ctx, base);
  if (!S || state > 1) return;
  if (key == 1) {
    Call(ctx, base, sub_82667330, {screen, 1, 8});
    for (int k = 0; k < 3; ++k) g_clip_show[k] = Rd32(base, screen + 688 + 4 * k);
    g_have_show = true;
    return Notice("SHOW COPIED - CTRL+V PASTES ITS CONTENT ONTO ANOTHER SHOW");
  }
  if (!g_have_show) return Notice("NO SHOW COPIED");
  for (int k = 0; k < 3; ++k) Wr32(base, screen + 688 + 4 * k, g_clip_show[k]);
  const uint32_t ok = Call(ctx, base, sub_82665910, {screen});
  if (ok != 0 && ok != 1 && ok != 6) return Notice("THE SHOW CAN'T BE PASTED HERE");
  const uint32_t loc = ctx.r1.u32 - 0x200;  // (4 words above the calls' frames, which start at r1 - 0x400)
  Call(ctx, base, sub_826341B8, {loc, g_clip_show[0], g_clip_show[1], g_clip_show[2], 0});
  Call(ctx, base, sub_8263E210, {S, S + 24, loc});
  Wr32(base, S + 16, 1);
  Call(ctx, base, sub_82667330, {screen, 0, 8});
  Notice("SHOW PASTED");
}

REX_EXTERN(__imp__sub_8265DB68);
REX_HOOK_RAW(sub_8265DB68) {  // the moment group list's frame
  const uint32_t screen = ctx.r3.u32;
  __imp__sub_8265DB68(ctx, base);
  if (!screen) return;
  ListSeen();
  const int key = TakeKey();
  if (!key) return;
  const uint32_t state = Rd32(base, screen + 704), sub = Rd32(base, screen + 708);
  const uint32_t S = Story(ctx, base);
  if (!S || !(state == 0 || state == 6) || sub != 1) return;
  const uint32_t cursor = Call(ctx, base, sub_82634278, {S, S + 24, S + 40}) & 0xFFFF;
  if (key == 1) {
    if (cursor == 0xFFFF) return Notice("SELECT A MOMENT GROUP TO COPY");
    g_clip_group = cursor;
    return Notice("MOMENT GROUP COPIED - CTRL+V PASTES");
  }
  if (g_clip_group >= 500) return Notice("NO MOMENT GROUP COPIED");
  uint32_t dst = cursor;
  bool created = false;
  if (dst == 0xFFFF) {
    if (Call(ctx, base, sub_826345A8, {S}) >= 500 || Call(ctx, base, sub_82634530, {S, S + 24}) >= 30)
      return Notice("NO ROOM FOR ANOTHER MOMENT GROUP");
    dst = Call(ctx, base, sub_8263AE30, {S, S + 24, S + 40, 1}) & 0xFFFF;
    created = true;
  }
  const uint32_t ok = Call(ctx, base, sub_82636740, {S, dst, g_clip_group});
  if (ok != 0 && ok != 6) {
    if (created) Call(ctx, base, sub_8263C190, {S, dst, 0});
    return Notice("THE MOMENT GROUP CAN'T BE PASTED HERE");
  }
  Call(ctx, base, sub_8263D188, {S, dst, g_clip_group});
  Wr32(base, S + 16, 1);
  Call(ctx, base, sub_82658D50, {screen});
  Wr32(base, screen + 704, 0);
  Wr32(base, screen + 708, 0);  // (its entry runs again: the list redrawn)
  Notice("MOMENT GROUP PASTED");
}

namespace {

class StoryNotice final : public rex::ui::ImGuiDialog {
 public:
  explicit StoryNotice(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    std::string text;
    {
      std::lock_guard lock(g_notice_mutex);
      if (NowMs() > g_notice_until) return;
      text = g_notice;
    }
    const float w = io.DisplaySize.x, h = io.DisplaySize.y;
    const float gh = std::min(h, w * 9.0f / 16.0f), scale = gh / 720.0f;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    const float size = 24.0f * scale;
    const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
    const ImVec2 c(w * 0.5f, (h + gh) * 0.5f - gh * 0.16f);
    const ImVec2 pad(16.0f * scale, 8.0f * scale);
    const ImVec2 a(c.x - ts.x * 0.5f - pad.x, c.y - ts.y * 0.5f - pad.y);
    const ImVec2 b(c.x + ts.x * 0.5f + pad.x, c.y + ts.y * 0.5f + pad.y);
    dl->AddRectFilled(a, b, IM_COL32(10, 12, 18, 220), 6.0f * scale);
    dl->AddRect(a, b, IM_COL32(220, 220, 225, 255), 6.0f * scale, 0, 2.0f * scale);
    dl->AddText(font, size, ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), IM_COL32(255, 255, 255, 255), text.c_str());
  }
};

}  // namespace

namespace svr2011 {

bool StoryListActive() { return NowMs() - g_list_seen.load() < 250; }

void StoryListKey(bool paste) {
  g_key_at = NowMs();
  g_key = paste ? 2 : 1;
}

void StoryNoticeText(const std::string& text) {
  Notice(text.c_str());
  std::lock_guard lock(g_notice_mutex);
  g_notice_until = NowMs() + 4500;  // (longer than the keys' own)
}

void InstallStoryDesignerOverlay(rex::ui::ImGuiDrawer* drawer) { new StoryNotice(drawer); }

}  // namespace svr2011
