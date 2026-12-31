// The HCTP backstage as one stage: rooms switched by doors, the door prompt and the fade.
#include "backstage_normal.h"
#include "hctp/arena_gate.h"
#include "hctp/hctp.h"
#include "../weapon_mods.h"
#include "ring_rules.h"
#include "way_grid.h"
#include "../touch_controls.h"

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/ui/imgui_dialog.h>

REX_EXTERN(sub_8218E990);

namespace svr2011::hctp {

// -- The HCTP backstage as one stage ----------------------------------------
//
// A world mod (build_world.py) has every HCTP room in one bg78, all in the
// parking room's place one over the other (the match camera's target stays
// inside the stock backstage), each in its own model ids and gimmick objects.
// Its hctp.txt has a 'room' line per room (number, model ids, object ids, its
// object acts' first key, its floor x0 x1 z0 z1, its HMD 1004 triangles and
// climb-spot records first..last), 'door' lines (HCTP's 50000.txt move points
// 201-210 and where HCTP's gates send them: id, the door it leads to, where it
// is, HCTP's exit act and the way out, where those coming in stand and face)
// and 'spawn' lines (weapons put down on its first visit). Only the current
// room is shown, collides, has its climb spots and runs its props. As in HCTP
// (CGate4 / CMoveStage) a player within 10 of a gate on each axis presses Y
// (the CPU walks into it for half a second): he plays the exit act there, then
// every fighter stands at the other gate's spots, the fight box goes with them
// and the camera cuts.

void RoomBox(uint8_t* base, const Room& r) {
  svr2011::SetFightBox(base, (r.area[0] + r.area[1]) / 2, (r.area[2] + r.area[3]) / 2, (r.area[1] - r.area[0]) / 2,
                       (r.area[3] - r.area[2]) / 2);
}

// A room's collision in or out (all rooms lie one over the other: only the current one's triangles stay;
// the others' are lifted far away, as DropCollision does, and put back as they were).
void RoomCollision(uint8_t* base, Room& r, bool in) {
  const uint32_t stage = Rd32(base + kStage);
  const uint32_t trip = stage ? Rd32(base + stage + 22516 + 4 * kParkingTrip) : 0;
  if (!trip || r.tri_hi < r.tri_lo) return;
  const uint32_t n = Rd32(base + trip + 176), recs = Rd32(base + trip + 180);
  if (!in) r.coll_saved.clear(), g_coll_trip = trip;
  size_t k = 0;
  for (int t = r.tri_lo; t <= r.tri_hi && uint32_t(t) < n; ++t) {
    const uint32_t rec = Rd32(base + recs + 4 * uint32_t(t));
    if (!rec) continue;
    if (!in) {
      const auto lifted = g_lifted.find(rec);
      if (lifted != g_lifted.end() && RdF(base + rec + 12) >= 1.0e6f) r.coll_saved.push_back(lifted->second);  // (as it was before)
      else r.coll_saved.push_back({RdF(base + rec + 12), RdF(base + rec + 28)});
      WrF(base + rec + 12, 1.0e6f);
      WrF(base + rec + 28, 1.0e6f);
    } else if (k < r.coll_saved.size()) {
      WrF(base + rec + 12, r.coll_saved[k].first);
      WrF(base + rec + 28, r.coll_saved[k].second);
      ++k;
    }
  }
}

// A room's climb spots (T21 / T22 records) on or off.
uint32_t FindRecord(PPCContext& ctx, uint8_t* base, uint32_t mgr, int rec);  // (objects.cpp)
void RoomSpots(PPCContext& ctx, uint8_t* base, const Room& r, bool on) {
  const uint32_t mgr = Rd32(base + kGimmickMgr);
  if (!mgr) return;
  const auto saved = ctx;
  for (int rec = r.spot_lo; rec <= r.spot_hi; ++rec) {
    if (const uint32_t e = FindRecord(ctx, base, mgr, rec)) {
      ctx.r3.u64 = e, ctx.r4.u64 = on ? 1 : 0, ctx.r5.u64 = on ? 1 : 0;
      sub_824B8FE0(ctx, base);
    }
  }
  ctx = saved;
}

// The weapons lying in a room (the match's weapon objects, 72 at 0x82DE0220, position +288..+296 as a wrestler's). HCTP
// deletes every weapon at a door and builds the next room new (CMoveStage, re_doors.md 1.2). 2011 never empties a slot of
// that table, not even a broken weapon's, so one left behind goes far below the floor and is kept there (KeepParked); a
// whole one of the right model is laid out again on a later visit, else one is made. What a man holds goes with him (the
// user's wish, not HCTP's).
constexpr uint32_t kWeaponObjects = 0x82DE0220;
constexpr float kParkDrop = 5000.0f;

void PlaceObject(uint8_t* base, uint32_t o, float x, float y, float z) {
  WrF(base + o + 288, x), WrF(base + o + 292, y), WrF(base + o + 296, z);
  const uint32_t body = Rd32(base + o + 304);
  if (body >= 0x40000000u && body < 0xA0000000u) WrF(base + body, x), WrF(base + body + 4, y), WrF(base + body + 8, z);
}

// (test aid SVR2011_TEST_HCTP_PICKUP=1, at match frame 300 once: fighter 0 put 1.5 from the nearest weapon lying in
// the room, facing it - the pad's own button then picks it up; note 'pickup test: fighter 0 put by weapon w (object
// o) at (x, z)')
void PickupTest(PPCContext& ctx, uint8_t* base) {
  const uint32_t f0 = Rd32(base + kChars);
  if (!f0) return;
  const float fx = RdF(base + f0 + 288), fz = RdF(base + f0 + 296);
  uint32_t best = 0, best_i = 0;
  float bd = 1e18f;
  for (uint32_t i = 0; i < 72; ++i) {
    const uint32_t w = Rd32(base + kWeaponObjects + 4 * i);
    if (!w || RdF(base + w + 292) > kParkDrop / 2) continue;
    const float dx = RdF(base + w + 288) - fx, dz = RdF(base + w + 296) - fz;
    if (dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = w, best_i = i;
  }
  if (!best) {
    UpdateLogNote("pickup test: no weapon lying in the room");
    return;
  }
  const float wx = RdF(base + best + 288), wz = RdF(base + best + 296);
  float ux = fx - wx, uz = fz - wz;
  const float ul = std::sqrt(ux * ux + uz * uz);
  if (ul > 0.01f) ux /= ul, uz /= ul;
  else ux = 0, uz = 1;
  // (1.5 off, nearly on it: from 4 off no button picked it up - b11; A is the action button that picks up, per the
  // game's controls sheet in touch_controls.cpp)
  const float x = wx + 1.5f * ux, z = wz + 1.5f * uz;
  // (placed as a door's arrival is - placed, stood up, placed, then held until it holds: e13, a held placing alone
  // let him walk back 29 to where he stood)
  ArriveAt(ctx, base, f0, x, RdF(base + f0 + 292), z, YawToward(wx - x, wz - z), "pickup test");
  UpdateLogNote(fmt::format("pickup test: fighter 0 put by weapon {} (object {:08X}) at ({:.1f}, {:.1f}, {:.1f}) - he stands at y {:.1f}",
                            best_i, best, wx, RdF(base + best + 292), wz, RdF(base + f0 + 292)));
}

// A room of another game (SYM): no weapon goes through a gate, not even one in somebody's hands (CMoveStage deletes them all).
void LetGoWeapons(PPCContext& ctx, uint8_t* base) {
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, i), n = f ? Rd32(base + f + 1828) : 72, w = n < 72 ? Rd32(base + kWeaponObjects + 4 * n) : 0;
    if (!w) continue;
    const auto saved = ctx;  // (as act.cpp's EndLongPickUp lets one go)
    ctx.r3.u64 = w;
    sub_821CE318(ctx, base);
    ctx = saved;
    if (Rd32(base + w + 96) == f) Wr32(base + w + 96, 0), Wr32(base + w + 44, 0xFFFFFFFFu);
    Wr32(base + f + 1828, 0xFFFFFFFFu);
    REXLOG_INFO("hctp: weapon {} (model {}) of fighter {} stays behind", n, Rd32(base + w + 80), i);
  }
}

bool HeldWeapon(uint8_t* base, uint32_t slot) {
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = Rd32(base + kChars + 4 * i); f && Rd32(base + f + 1828) == slot) return true;
  const uint32_t w = Rd32(base + kWeaponObjects + 4 * slot);
  return w && Rd32(base + w + 96);
}
int WeaponSlot(uint8_t* base, uint32_t w) {
  for (uint32_t i = 0; i < 72; ++i)
    if (Rd32(base + kWeaponObjects + 4 * i) == w) return int(i);
  return -1;
}

// (the game's own test: whether a man may pick it up [C asm]. A used-up one can't be: it stays in the table all the same, at (0, 0, 0)
// [C log t45_wdoor3, a can])
bool CanBePickedUp(PPCContext& ctx, uint8_t* base, uint32_t w) {
  const auto saved = ctx;
  ctx.r3.u64 = w;
  sub_8218E990(ctx, base);
  const bool yes = ctx.r3.u32 != 0;
  ctx = saved;
  return yes;
}

// (near_door: only what lies within 30 of it)
void ParkWeapons(uint8_t* base, Room& r, const Door* near_door) {
  int gone = 0;
  for (uint32_t i = 0; i < 72; ++i) {
    const uint32_t w = Rd32(base + kWeaponObjects + 4 * i);
    if (!w || HeldWeapon(base, i) || Rd32(base + w + 2596)) continue;  // (+2596: out of use, unseen at 0 0 0 - after a restart, objects.cpp SpareWeapon)
    const float x = RdF(base + w + 288), y = RdF(base + w + 292), z = RdF(base + w + 296);
    if (y > kParkDrop / 2) continue;
    if (!HctpRoomMatch() && !svr2011::BackstageAccessRoomAt(base, x, z)) continue;  // (a ring match: that one lies at the ring)
    // (one left behind in another room that the game has just brought back belongs there, not here too: build 45 noted it twice, the
    // second time at (0, 0, 0), and laid it out there [C log t45_lid45])
    if (std::any_of(g_rooms.begin(), g_rooms.end(), [&](const Room& o) {
          return &o != &r && std::any_of(o.parked.begin(), o.parked.end(), [&](const auto& p) { return p.first == w; });
        })) {
      PlaceObject(base, w, x, y + kParkDrop, z);
      continue;
    }
    if (near_door) {
      const float dx = x - near_door->x, dy = y - near_door->y, dz = z - near_door->z;
      if (dx * dx + dy * dy + dz * dz >= 30.0f * 30.0f) continue;
    }
    if (std::none_of(r.parked.begin(), r.parked.end(), [&](const auto& p) { return p.first == w; })) r.parked.push_back({w, {x, y, z}});
    PlaceObject(base, w, x, y + kParkDrop, z);
    ++gone;
  }
  if (gone) UpdateLogNote(fmt::format("weapons: {} left behind in room {}{}", gone, r.number, near_door ? " (by the door)" : ""));
}

// After a room change the game puts the weapons back where they lay, about 60 updates running [C: SYM's log, 24 Dec; what
// does it isn't known], so they are put away again each time; and one laid out again stays up, should it do the reverse.
std::vector<std::pair<uint32_t, std::array<float, 3>>> g_laid;
int g_laid_left = 0;
void KeepParked(uint8_t* base) {
  static int run = 0;
  int n = 0, up = 0;
  for (Room& r : g_rooms)
    for (size_t k = r.parked.size(); k-- > 0;) {
      const uint32_t w = r.parked[k].first;
      const int slot = WeaponSlot(base, w);
      if (slot < 0 || HeldWeapon(base, uint32_t(slot)) || Rd32(base + w + 2596)) {
        r.parked.erase(r.parked.begin() + std::ptrdiff_t(k));
        continue;
      }
      if (const float y = RdF(base + w + 292); y < kParkDrop / 2)
        PlaceObject(base, w, RdF(base + w + 288), y + kParkDrop, RdF(base + w + 296)), ++n;
    }
  if (g_laid_left > 0) {
    --g_laid_left;
    // (or let down to the ground floor from the walkway it lay on [C log t45_symh_45: -32.5 became -0.2 as the room was left]: 3 off
    // its height while it still lies as made)
    int low = 0;
    for (const auto& [w, at] : g_laid) {
      const int slot = WeaponSlot(base, w);
      if (slot < 0 || HeldWeapon(base, uint32_t(slot))) continue;
      const float y = RdF(base + w + 292);
      const uint32_t act = Rd32(base + w + 212) & 0x7FFF;
      if (y > kParkDrop / 2) PlaceObject(base, w, at[0], at[1], at[2]), ++up;
      else if (act == 15000 && std::fabs(y - at[1]) > 3.0f) PlaceObject(base, w, at[0], at[1], at[2]), ++low;
      if (g_laid_left == 0)
        UpdateLogNote(fmt::format("weapons: laid out again, 90 updates on: weapon {} model {} act {} area {} at ({:.1f} {:.1f} {:.1f}), put at y {:.1f}", slot,
                                  Rd32(base + w + 80), act, Rd32(base + w + 444), RdF(base + w + 288), y, RdF(base + w + 296), at[1]));
    }
    if (up) UpdateLogNote(fmt::format("weapons: {} laid out here were taken below by the game, put back", up));
    if (low) UpdateLogNote(fmt::format("weapons: {} laid out here had left their height, put back", low));
  }
  if (n && !run) UpdateLogNote(fmt::format("weapons: {} left behind came back, put away again", n));
  if (!n && run) UpdateLogNote(fmt::format("weapons: those left behind stay away now, after {} updates", run));
  run = n ? run + 1 : 0;
}

// The room's weapons, each visit: a left-behind one of the same model that is whole (its drawn shape +2584 the first, its
// type +1156 its own +1160 [C: sym-weapons]) and lies as made (act 15000) is laid out again - the untouched one of this
// place first -; else one is made while there is room for it (eight places of each list stay free for what the match
// makes); with no room any whole one will do.
void Visit(PPCContext& ctx, uint8_t* base, Room& r) {
  r.visited = true;
  g_laid.clear(), g_laid_left = 90;
  int again = 0, made = 0, out = 0;
  std::vector<bool> done(r.spawns.size());
  // (another game's: some lie there only with fewer than six men)
  int men = 0;
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = RoomChar(base, i)) men += Rd32(base + f + 304) != 0 && !svr2011::BackstageAccessHolds(base, f);  // (who waits at the ring doesn't count)
  if (men >= 6)
    for (const size_t n : r.spawns_few)
      if (n < done.size()) {
        done[n] = true;
        REXLOG_INFO("hctp: weapon {} left out, {} men", int(r.spawns[n][0]), men);
      }
  std::vector<uint32_t> dead;  // (whole and lying, but the game lets nobody pick it up: not used again)
  const auto lay = [&](size_t n, bool same_place, bool lying) {
    const auto& s = r.spawns[n];
    for (Room& o : g_rooms)
      for (size_t k = 0; k < o.parked.size(); ++k) {
        const auto [w, at] = o.parked[k];
        const bool own = &o == &r && same::hypot(at[0] - s[1], at[2] - s[3]) < 0.5f && std::fabs(at[1] - s[2]) < 3.0f;
        if (WeaponSlot(base, w) < 0 || Rd32(base + w + 2596) || int(Rd32(base + w + 80)) != int(s[0]) || Rd32(base + w + 2584) != 0 ||
            Rd32(base + w + 1156) != Rd32(base + w + 1160) || (lying && (Rd32(base + w + 212) & 0x7FFF) != 15000) || (same_place && !own))
          continue;
        if (lying && !CanBePickedUp(ctx, base, w)) {
          if (std::find(dead.begin(), dead.end(), w) == dead.end()) dead.push_back(w);
          continue;
        }
        const std::array<float, 3> to = own ? at : std::array<float, 3>{s[1], s[2], s[3]};
        PlaceObject(base, w, to[0], to[1], to[2]);
        g_laid.push_back({w, to});
        o.parked.erase(o.parked.begin() + std::ptrdiff_t(k));
        return done[n] = true, void(++again);
      }
  };
  for (size_t n = 0; n < r.spawns.size(); ++n)
    if (!done[n]) lay(n, true, true);
  for (size_t n = 0; n < r.spawns.size(); ++n) {
    if (!done[n]) lay(n, false, true);
    if (done[n]) continue;
    const WeaponUse u = WeaponsInUse(ctx, base);
    if (SpareWeapon(base, int(r.spawns[n][0])) >= 0 || (u.objects <= 56 && u.action < WeaponUse::kAction - 8 && u.collision < WeaponUse::kCollision - 8)) {
      const auto& s = r.spawns[n];
      ++(SpawnWeapon(ctx, base, int(s[0]), s[1], s[2], s[3], s[4]) ? made : out);
      continue;
    }
    lay(n, false, false);
    if (!done[n]) ++out;
  }
  for (const uint32_t w : dead)
    UpdateLogNote(fmt::format("weapons: weapon {} model {} not used again, nobody could pick it up: act {} +476 {:08X} +616 {:08X}", WeaponSlot(base, w),
                              Rd32(base + w + 80), Rd32(base + w + 212), Rd32(base + w + 476), Rd32(base + w + 616)));
  const std::string t = fmt::format("weapons: room {} has its {} ({} laid out again, {} made, {} left out; {})", r.number, r.spawns.size(), again,
                                    made, out, WeaponsInUse(ctx, base).Text());
  REXLOG_INFO("hctp: {}", t);
  UpdateLogNote(t);
}

// (the first room's weapons are the match's own, made with it: where they lie then is what its later visits get)
// (+2596: out of use at 0 0 0, a RESTART's or REMATCH's leftovers of the match before: 13 instead of 4 [C: m40c_rem30])
void FirstRoomWeapons(uint8_t* base, Room& r) {
  r.visited = true;
  if (!r.spawns.empty()) return;
  for (uint32_t i = 0; i < 72; ++i)
    if (const uint32_t w = Rd32(base + kWeaponObjects + 4 * i); w && !HeldWeapon(base, i) && !Rd32(base + w + 2596) && RdF(base + w + 292) < kParkDrop / 2)
      r.spawns.push_back({float(Rd32(base + w + 80)), RdF(base + w + 288), RdF(base + w + 292), RdF(base + w + 296), RdF(base + w + 276)});
  REXLOG_INFO("hctp: room {}: {} weapons lie there at the start", r.number, r.spawns.size());
}

// Where every record's element is before anything moved it (SetUp's first updates: they may not all be there at once).
void NoteRest(PPCContext& ctx, uint8_t* base) {
  if (!World() || g_cur != 0 || g_rest_done) return;
  size_t all = 0, missing = 0;
  for (const Room& r : g_rooms)
    for (const Prop& p : r.props)
      for (int rec : p.recs) {
        ++all;
        if (g_rest.count(rec)) continue;
        if (const uint32_t e = Element(ctx, base, rec))
          g_rest[rec] = {RdF(base + e + 32), RdF(base + e + 36), RdF(base + e + 40), RdF(base + e + 48), RdF(base + e + 52), RdF(base + e + 56)};
        else
          ++missing;
      }
  if (Cur().set_up_frames < 30 || (missing && Cur().last_frame < 600)) return;  // (not built yet: SetUpLate comes again)
  g_rest_done = true;
  REXLOG_INFO("hctp: first places of {} object records noted, of {}", g_rest.size(), all);
}

// A room's records back at their first places: sub_824B9C40, which the game sets an element up with, also shows them and
// starts their rest motion [C asm].
size_t RestRecs(PPCContext& ctx, uint8_t* base, const Room& r) {
  size_t moved = 0;
  for (const Prop& p : r.props)
    for (int rec : p.recs) {
      const auto it = g_rest.find(rec);
      if (it == g_rest.end()) continue;
      const auto& q = it->second;
      MoveRec(ctx, base, rec, q[0], q[1], q[2], q[3], q[4], q[5]), ++moved;
      if (p.see_through) FadeRec(ctx, base, rec, 1.0f);
    }
  return moved;
}

// HCTP builds a room new each time one comes to it (CMoveStage: the old stage deleted, StageSetUp; gmStageMoveRear also puts
// the bike back): nothing broken, moved, opened or running is left. Ours is all in memory, so its objects go back to their
// first places, its collision is whole, and what we keep of it is as loaded - but for the weapons left behind in it.
void FreshRoom(PPCContext& ctx, uint8_t* base, size_t k) {
  if (!g_rooms[k].visited || k >= g_fresh.size()) return;
  RoomCollision(base, g_rooms[k], true);
  for (Prop& p : g_rooms[k].props) RestoreCollision(base, p);
  const size_t moved = RestRecs(ctx, base, g_rooms[k]);
  Room now = g_fresh[k];
  now.parked = std::move(g_rooms[k].parked);
  now.spawns = std::move(g_rooms[k].spawns);  // (the first room's: read at the start)
  now.visited = true, now.loaded = g_rooms[k].loaded;
  g_rooms[k] = std::move(now);
  if (g_rooms[k].number == 32) ForgetBag();
  g_stash[k] = {};  // (later shows, taxis, forklift, helicopter, poles)
  if (const RoomGame* g = g_rooms[k].game; g && g->fresh) g->fresh(ctx, base, int(k));
  REXLOG_INFO("hctp: room {} is new again ({} records put back)", g_rooms[k].number, moved);
  UpdateLogNote(fmt::format("room {} new again: {} records put back", g_rooms[k].number, moved));
}

void PutBackRooms(PPCContext& ctx, uint8_t* base) {
  const uint32_t stage = Rd32(base + kStage);
  const uint32_t trip = stage ? Rd32(base + stage + 22516 + 4 * kParkingTrip) : 0;
  const bool same = trip && trip == g_coll_trip;
  g_coll_trip = 0;
  g_laid.clear(), g_laid_left = 0;
  if (!same) g_rest.clear();
  if (!same || g_rooms.empty()) return;  // (nothing taken out, or a reloaded stage: its triangles are whole)
  // (rooms first: a room taken out after a prop of it was dropped saved the prop's triangles as dropped; the props'
  // own saved ranges then put those right)
  int rooms = 0, props = 0;
  for (Room& r : g_rooms)
    if (!r.coll_saved.empty()) RoomCollision(base, r, true), r.coll_saved.clear(), ++rooms;
  for (Room& r : g_rooms)
    for (Prop& p : r.props)
      if (!p.saved_y.empty()) RestoreCollision(base, p), ++props;
  if (Rd32(base + kGimmickMgr))
    for (const Room& r : g_rooms) RoomSpots(ctx, base, r, true);
  ForgetClock();
  // (a restart is a new start too: what was moved goes back; the other rooms' stay hidden)
  if (Rd32(base + kGimmickMgr))
    for (size_t k = 0; k < g_rooms.size(); ++k) {
      if (!g_rooms[k].visited) continue;
      RestRecs(ctx, base, g_rooms[k]);
      if (k)
        for (const Prop& p : g_rooms[k].props) {
          if (p.kind == "weaponshadow") continue;  // (the same records in every room)
          for (int rec : p.recs) ShowRecRaw(ctx, base, rec, false);
        }
    }
  // (the first room is current again: as SwitchRoom would show it - SetUp hides again what waits hidden)
  if (g_cur != 0 && g_cur < g_rooms.size()) {
    for (const Prop& p : Cur().props)
      for (int rec : p.recs) ShowRecRaw(ctx, base, rec, false);
    for (const Prop& p : g_rooms[0].props)
      for (int rec : p.recs) ShowRecRaw(ctx, base, rec, true);
  }
  REXLOG_INFO("hctp: restart on the same stage - collision put back ({} rooms, {} props), climb spots on, room {} "
              "shown", rooms, props, g_rooms[0].number);
}

// Two log lines as they come into a room of a ring match and as they leave it: the memory free, and how full the stage's heap is (for the
// numbers room by room; the least of the whole trip is backstage_access.cpp's).
static void NoteRoomMemory(const char* when) {
  if (HctpRoomMatch()) return;
  const std::string moment = fmt::format("{} room {}", when, Cur().number);
  REXLOG_INFO("hctp: {} at match frame {}: {} MB of memory free", moment, Cur().last_frame, svr2011::ConsoleMemoryFree());
  svr2011::NoteStageHeap(moment.c_str());
}

void SwitchRoom(PPCContext& ctx, uint8_t* base, size_t k) {
  if (k == g_cur || k >= g_rooms.size()) return;
  const bool door = !g_trip_places;  // (not the way in from the ring: RoomWake)
  if (door) NoteRoomMemory("leaving");
  RoomFxOff(ctx, base);  // (its effects: the new room starts its own)
  RoomCollision(base, Cur(), false);
  RoomSpots(ctx, base, Cur(), false);
  Stash& old = g_stash[g_cur];
  // (the room left: its machines' loops stop - the heli's rotor, the forklift's engine; started again by their room's
  // update when it is back)
  StopSe(g_heli.se), StopSe(g_fork.se);
  g_heli.se = -1, g_fork.se = -1;
  RidesQuiet();
  old.later = std::move(g_later), old.taxis = std::move(g_taxis), old.poles = std::move(g_poles);
  old.heli = g_heli, old.fork = g_fork, old.poles_set = true;
  // (the room left: its records inactive, so none of its keys show its objects again)
  for (const Prop& p : Cur().props)
    for (int rec : p.recs) ShowRecRaw(ctx, base, rec, false);
  g_cur = k;
  FreshRoom(ctx, base, k);
  // (its count of the match goes on from this frame. A room come to stood at 0 or at the frame it was last left: online, where one side waited for the
  // other's buttons right after a door, that same frame counted as one more update there - every hold and wait of the arrival ended an update early on
  // that side and the men parted [a Fold and an A51, SYM's doors 139 and 138, 30 Dec: clock 8725])
  Cur().last_frame = Rd32(base + kMatchFrames);
  Stash& now = g_stash[k];
  g_later = std::move(now.later), g_taxis = std::move(now.taxis), g_heli = now.heli, g_fork = now.fork;
  if (now.poles_set)
    g_poles = std::move(now.poles);
  else
    SetPoles();
  for (const Prop& p : Cur().props)
    for (int rec : p.recs) {
      const auto it = Cur().rec_shown.find(rec);
      ShowRecRaw(ctx, base, rec, it == Cur().rec_shown.end() || it->second);
    }
  RoomCollision(base, Cur(), true);
  RoomSpots(ctx, base, Cur(), true);
  Visit(ctx, base, Cur());
  Cur().set_up_frames = 0;  // (SetUp hides again what waits hidden)
  for (auto& s : g_fs) s = {};
  ClimbAttrs();
  RoomBox(base, Cur());
  if (HctpRoomMatch()) svr2011::WayGridRoom(Cur().number);  // (the computer's way finding: this room's walls)
  REXLOG_INFO("hctp: now in room {} ({} props)", Cur().number, Cur().props.size());
  if (door) NoteRoomMemory("come into");
}

// -- A room in a ring match: awake and asleep (hctp.h) -----------------------------------------------------------------------------------
//
// The men are placed already: nothing here may forget their roots, arrivals or held places. What went by the last visit is forgotten as it
// ends (RoomSleep) and at the load.
void RoomWake(PPCContext& ctx, uint8_t* base, bool first) {
  if (HctpRoomMatch() || !g_ring_stage || !Cur().loaded || g_woken) {
    REXLOG_WARN("hctp: the room isn't woken: {}", HctpRoomMatch() ? "a room's own match" : g_woken ? "it is awake" : "it was not loaded");
    return;
  }
  if (!HctpRoomActive()) REXLOG_ERROR("hctp: the room is woken before the trip is under way: its men and weapons aren't taken for its own");
  g_woken = g_trip_places = true;
  // (first: after a scene in the middle of the match too, so what was left lying stays known; the match anew forgets it in RoomAsleep)
  if (first) StartRoomRand(), ForgetClock();
  if (Cur().visited) ParkWeapons(base, Cur());  // (what was left lying here: laid out again, or away below)
  if (g_cur != 0) {
    SwitchRoom(ctx, base, 0);  // (they left from another room: the way in leads to the first)
  } else {
    // (the same room again is new too, as behind every gate; at the first arrival it is as loaded)
    FreshRoom(ctx, base, 0);
    g_later.clear(), g_taxis.clear(), g_fork = {}, g_heli = {};
    SetPoles();
    for (const Prop& p : Cur().props)
      for (int rec : p.recs) {
        const auto it = Cur().rec_shown.find(rec);
        ShowRecRaw(ctx, base, rec, it == Cur().rec_shown.end() || it->second);
      }
    Visit(ctx, base, Cur());
    for (auto& s : g_fs) s = {};
    ClimbAttrs();
  }
  Cur().set_up_frames = 0, Cur().steps = 0, Cur().last_frame = Rd32(base + kMatchFrames);
  g_box_set = false;  // (its fight box with its first update)
  g_after_end = 0, g_results_come = false;
  g_door_cd = kGateWait, g_came_by = 0;
  REXLOG_INFO("hctp: room {} awake at match frame {} ({} arrival, {} weapons)", Cur().number, Cur().last_frame, first ? "first" : "a later", Cur().spawns.size());
  UpdateLogNote(fmt::format("room {} awake ({} arrival)", Cur().number, first ? "first" : "a later"));
  NoteRoomMemory("come into");
}

void RoomSleep(PPCContext& ctx, uint8_t* base) {
  if (!g_woken) return;
  NoteRoomMemory("leaving");
  if (const RoomGame* g = Cur().game; g && g->sleep) g->sleep(ctx, base);
  // who rides, hangs, climbs or is in another act of the room's: on his feet
  int stood = 0;
  if (const uint32_t f = g_heli.rider; f && Slot(base, f) >= 0) WrF(base + f + 272, 0.0f), WrF(base + f + 280, 0.0f);  // (his turns with the ladder)
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = Rd32(base + kChars + 4 * i); f && (OurAct(base, f) || HasRide(f) || g_heli.rider == f))
      Stand(ctx, base, f, true, "back to the ring"), ++stood;
  StopSe(g_heli.se), StopSe(g_fork.se);
  RidesQuiet();
  for (Prop& p : Cur().props) p.ride.man = p.ride.victim = p.ride.flying = 0;
  g_fork = {}, g_heli = {}, g_later.clear(), g_taxis.clear();
  RoomFxOff(ctx, base), ForgetFx();
  AudioStop("back to the ring");
  LightShowOff(base);
  ArmedWalkSleep(ctx, base);
  DoorSceneSwitched(base);  // (a scene cut short: what they carry is drawn again)
  ForgetDoorScene(), ForgetBehind(), ForgetAreaCam(), ForgetCamera();
  g_going = {}, g_came_by = 0;
  std::fill(std::begin(g_door_hold), std::end(g_door_hold), 0);
  ForgetRideWay();
  // (the bike or the forklift ridden into another room: back in its own room's list, or this room would keep it and that one would have its records twice)
  Forklift none;
  RideWayPack(ctx, base, &none);
  PublishAccessPrompt(-1, "");
  // the men as the room's code knew them, and all it kept of them: the places of the way back are not written yet
  for (Held& h : g_held) h = {};
  for (auto& s : g_fs) s = {};
  ForgetArrival(), g_fade_in = 0;  // (g_fade itself is the trip's)
  ForgetStates(), ForgetActs(), ForgetWallClimbs(), ForgetFalls(), ForgetFollow();
  ForgetPropSounds(), ForgetBag();
  for (const auto& fresh : MatchStarts()) fresh();  // (in a ring match the meter and the damage are the ring's: these are the room's alone)
  ForgetRoots(), NoteRoots(ctx, base);  // (their roots anew, for the placing that follows)
  g_woken = g_trip_places = false;
  REXLOG_INFO("hctp: room {} asleep at match frame {}, {} men stood up", Cur().number, Rd32(base + kMatchFrames), stood);
  UpdateLogNote("room asleep");
}

// The winner's scene begins (victory.cpp), its first update, before the men are moved: 2011 has given them its own acts already, so nobody is stood up
// here. Whom a vehicle or the ladder still holds is let go, loops and a black left half on end. What stands in the room stays where it is.
void RoomSceneBegins(PPCContext& ctx, uint8_t* base) {
  if (const uint32_t f = g_heli.rider; f && Slot(base, f) >= 0) WrF(base + f + 272, 0.0f), WrF(base + f + 280, 0.0f);
  g_heli.rider = 0;
  StopSe(g_heli.se), StopSe(g_fork.se);
  RidesQuiet();
  for (Prop& p : Cur().props) p.ride.man = p.ride.victim = p.ride.flying = 0;
  for (Held& h : g_held) h = {};
  g_fade = 0.0f, g_fade_in = 0;
  ForgetStates(), ForgetActs(), ForgetFalls(), ForgetFollow();
}

void RoomAsleep(uint8_t* base) {
  const uint32_t frame = Rd32(base + kMatchFrames);
  if (frame == Cur().last_frame) return;
  if (frame < Cur().last_frame) {  // (the match anew: other weapons, its clock from 0)
    ForgetClock();
    for (Room& r : g_rooms) r.parked.clear();
  }
  Cur().last_frame = frame;
  KeepParked(base);
}

// -- The arrival: placed, then checked until it holds ------------------------------------------------------
//
// [C b3_door202 / b3_door204, b4_door204]: both landed on their spots, then the next frame the game put +288 back on
// the place where his stand act had started in the room he left (coll 342 before = (256.44, -576.02), the u 340 stand
// place) and the room's collision pushed him from there; each frame after, the game drove +288 from his spot back
// toward it. Build 4's search (every position near his old place, the fighter's and body's words written) did not
// hold him; at the placing only the words one pointer on also held that place to the decimal: f+0x24 -> +0x100 and
// f+0x54 -> +0x50 / +0x90, and from then on they follow +288 [L: which one the game reads; build 4 only logged them].
// [C b6_door204 / 206 / 209: held] the source is his root, CMMD (fighter.cpp PlaceRoot, the re-base hook); the three
// words above are outputs, still logged as 'place words'. ArriveAt (any move between spots: doors, the door test): placed,
// stood up (20500), placed again. ArrivalUpdate, each update after: every arriving wrestler within kArriveNear of
// his spot and in 20500 for kArriveGood updates in a row, across one act change (or kArriveQuiet updates with
// none); one off the spot is placed again, the three words logged; after kArriveMax an error with the numbers, and
// on. The screen stays black and the camera is snapped at the end.
namespace {

constexpr float kArriveNear = 5.0f;  // [G] (coordinator, 17 Dec)
constexpr int kArriveGood = 5, kArriveQuiet = 30, kArriveMax = 60;
// (black for this many updates more once it holds: 2011's loose body is still swinging into the stand - folded, up to 3
// off his place - for 9 to 12 updates after that [C build 26 d26_A u 383 / 1497]. Nobody is held on his spot in them)
constexpr int kArriveSettle = 15;
// (the place words: a pointer in the fighter, then the x, y, z words in what it points at)
struct PlaceWord {
  uint32_t ptr, at;
};
constexpr PlaceWord kPlaceWords[] = {{0x24, 0x100}, {0x54, 0x50}, {0x54, 0x90}};
constexpr size_t kNumPlaceWords = sizeof(kPlaceWords) / sizeof(kPlaceWords[0]);

struct Arrive {
  uint32_t f = 0;
  int slot = -1;
  float x = 0, y = 0, z = 0, yaw = 0;
  uint32_t act = 0;
  int again = 0;
  float off = 0;
  float clock = -1.0f;  // (his motion's, +24, the last update)
};
struct Arriving {
  bool on = false, fade = false, changed = false;
  int u = 0, good = 0;
  std::vector<Arrive> who;
};
Arriving g_arr;

bool InGuest(uint32_t p) { return p >= 0x10000u && p < 0xF0000000u; }

void ArrNote(const std::string& t) {
  REXLOG_INFO("hctp: {}", t);
  UpdateLogNote(t);
}

uint32_t PlaceWordAt(uint8_t* base, uint32_t f, size_t k) {
  const uint32_t p = Rd32(base + f + kPlaceWords[k].ptr);
  return InGuest(p) && p != f ? p + kPlaceWords[k].at : 0;
}

std::string PlaceWordsText(uint8_t* base, uint32_t f) {
  std::string t;
  for (size_t k = 0; k < kNumPlaceWords; ++k)
    if (const uint32_t at = PlaceWordAt(base, f, k))
      t += fmt::format(" f+0x{:X}->+0x{:X}=({:.1f},{:.1f},{:.1f})", kPlaceWords[k].ptr, kPlaceWords[k].at, RdF(base + at),
                       RdF(base + at + 4), RdF(base + at + 8));
  return t.empty() ? " none" : t;
}

void PutAt(PPCContext& ctx, uint8_t* base, const Arrive& a, bool stand, const char* why) {
  PlaceFighterHeld(base, a.f, a.x, a.y, a.z, a.yaw);  // (his model's place too: PlaceFighter)
  if (stand) {
    Stand(ctx, base, a.f, true, why);
    PlaceFighterHeld(base, a.f, a.x, a.y, a.z, a.yaw);
  }
  // (another game's room: his hips up, not at his feet - PlaceBody's rule. Else the 1700 -> 20500 that follows draws feet and
  // hands 9 too high for up to 12 updates: 70 of 71 such changes in HCTP's logs, 3 of 2041 with the body at hip height [C])
  if (Cur().game) {
    constexpr float kHips = 9.2f;  // [C: median of 1700 / 20500 in HCTP's logs]
    PlaceRoot(base, a.f, a.x, a.y - kHips, a.z);
    if (const uint32_t body = Rd32(base + a.f + 304))
      for (const uint32_t at : {0u, 704u, 768u}) WrF(base + body + at + 4, a.y - kHips);
  }
  SnapPose(base, a.f);
}

// Put into another room and not yet posed there: the pose the walk takes over is still the old room's, however late his first walk pose comes. A man who
// isn't drawn isn't updated: aboard SYM's train both stood in 1700 at tick 0 for 420 updates [C m6_trainback u 8070-8490], long after the arrival.
struct NewPlace {
  uint32_t f = 0;
  int walked = 0;
};
NewPlace g_new_place[8];
const AtMatchStart g_fresh_new_place([] { for (NewPlace& n : g_new_place) n = {}; });

}  // namespace

bool PoseFromOldRoom(uint32_t f) {
  return f && std::any_of(std::begin(g_new_place), std::end(g_new_place), [&](const NewPlace& n) { return n.f == f; });
}
void PoseLetGo(uint32_t f) {
  for (NewPlace& n : g_new_place)
    if (n.f == f) n = {};
}
void PoseIsOld(uint8_t* base, uint32_t f) {
  if (const int slot = Slot(base, f); slot >= 0 && slot < 8) g_new_place[slot] = {f};
}
// (each match update: over too once he plays something else here - his bones are this room's then - or has walked for as long as a pose taken
// over lasts, 10 updates, without one. Who isn't updated stays in 1700)
void PoseUpdate(uint8_t* base) {
  for (uint32_t i = 0; i < 8; ++i) {
    NewPlace& n = g_new_place[i];
    if (!n.f) continue;
    if (RoomChar(base, i) != n.f) {
      n = {};
      continue;
    }
    if (hctp::Arriving(n.f)) continue;
    const uint32_t act = Rd32(base + n.f + 212) & 0x7FFF;
    if (BackstageWalk(act) ? ++n.walked > 10 : act != 1700) n = {};
  }
}

void ArriveAt(PPCContext& ctx, uint8_t* base, uint32_t f, float x, float y, float z, float yaw, const char* why) {
  Arrive a;
  a.f = f, a.slot = Slot(base, f), a.x = x, a.y = y, a.z = z, a.yaw = yaw;
  const float ox = RdF(base + f + 288), oy = RdF(base + f + 292), oz = RdF(base + f + 296);
  ArrNote(fmt::format("arrival: fighter {} ({}) to ({:.1f}, {:.1f}, {:.1f}) from ({:.1f}, {:.1f}, {:.1f}) - place words:{}",
                      a.slot, why, x, y, z, ox, oy, oz, PlaceWordsText(base, f)));
  PutAt(ctx, base, a, true, why);
  a.act = Rd32(base + f + 212) & 0x7FFF;
  std::erase_if(g_arr.who, [&](const Arrive& o) { return o.f == f; });
  g_arr.who.push_back(std::move(a));
  g_arr.on = true, g_arr.u = 0, g_arr.good = 0, g_arr.changed = false;
  PoseIsOld(base, f);
}

void ArriveFade(bool black) { g_arr.fade = black; }
bool Arriving(uint32_t f) {
  return g_arr.on && std::any_of(g_arr.who.begin(), g_arr.who.end(), [&](const Arrive& a) { return a.f == f; });
}
// -- The camera's log at a door (test aid, with the per-update log): from the trigger to kCamLogAfter match frames
// after the fade in starts, every kCamLogEvery frames - the built scene view's eye and look direction, its field of
// view (2011's lens over the door shot's zoom) and each fighter's body projected to the
// picture: x, y 0..1 (16:9 [G]; which way x runs is not checked - in/out is), 'in' when inside it and ahead.
namespace {
constexpr int kCamLogAfter = 120, kCamLogEvery = 10;
int g_cam_after = -1;  // (frames of the log left after the fade in; -1: not counting)
uint32_t g_cam_last = 0;
}  // namespace

void CameraLogAfterFade() { g_cam_after = kCamLogAfter; }

void CameraLog(uint8_t* base, uint32_t eye, uint32_t dir, float zoom, bool door) {
  const uint32_t frame = Rd32(base + kMatchFrames);
  if (frame == g_cam_last) return;
  g_cam_last = frame;
  const bool on = DoorSceneActive() || g_going.door || g_arr.on || g_cam_after > 0;
  if (g_cam_after > 0 && !g_arr.on) --g_cam_after;
  if (!on || frame % kCamLogEvery != 0 || !UpdateLogOn()) return;
  const float e[3] = {RdF(base + eye), RdF(base + eye + 4), RdF(base + eye + 8)};
  const float d[3] = {RdF(base + dir), RdF(base + dir + 4), RdF(base + dir + 8)};
  // (where they are in the picture: through the view the game built, 0x82E3CC00 - row vectors, p_view = p_world * V,
  // looking down +z [C free_cam.cpp]; the door shot's zoom is already in its x / y columns. The lens: GameLens. b9: eye / dir projected by hand put
  // both men below the picture while the shots showed them in it - so the view itself)
  constexpr uint32_t kSceneView = 0x82E3CC00;
  constexpr float kAspect = 16.0f / 9.0f;
  const float th = GameLens(base);
  const auto V = [&](int r, int c) { return RdF(base + kSceneView + 16 * uint32_t(r) + 4 * uint32_t(c)); };
  std::string t = fmt::format("camera: eye ({:.1f}, {:.1f}, {:.1f}) dir ({:.2f}, {:.2f}, {:.2f}) zoom {:.2f} lens {:.3f}{}{}", e[0], e[1],
                              e[2], d[0], d[1], d[2], zoom, th, door ? " door shot" : "", g_arr.on ? " arriving" : "");
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Rd32(base + kChars + 4 * uint32_t(i));
    const uint32_t body = f ? Rd32(base + f + 304) : 0;
    if (!body) continue;
    const float p[3] = {RdF(base + body), RdF(base + body + 4), RdF(base + body + 8)};
    float v[3];
    for (int c = 0; c < 3; ++c) v[c] = p[0] * V(0, c) + p[1] * V(1, c) + p[2] * V(2, c) + V(3, c);
    const bool ahead = v[2] > 1e-3f;
    const float sx = ahead ? v[0] / v[2] / (th * kAspect) : 9.0f, sy = ahead ? v[1] / v[2] / th : 9.0f;
    const bool in = ahead && std::fabs(sx) <= 1.0f && std::fabs(sy) <= 1.0f;
    t += fmt::format(" - fighter {} at ({:.2f}, {:.2f}) {}", i, 0.5f + 0.5f * sx, 0.5f + 0.5f * sy, in ? "in" : "out");
  }
  UpdateLogNote(t);
}

// (a room loaded or gone: nor do the pause after a door or the weapons laid out - objects of that match - last into the next)
void ForgetArrival() {
  g_arr = {};
  g_arrive_pause = 0;
  g_laid.clear(), g_laid_left = 0;
}
int ArrivalUpdates() { return g_arr.on ? g_arr.u : -1; }
bool ArrivalSpot(uint32_t f, float* x, float* y, float* z) {
  if (!g_arr.on) return false;
  for (const Arrive& a : g_arr.who)
    if (a.f == f) return *x = a.x, *y = a.y, *z = a.z, true;
  return false;
}
bool ArrivalActive() { return g_arr.on; }

// He is put on his spot out of a hold or a move that began under the black: the other man is let out of it too, on his own spot. Left in his half he never
// came out [C tm22_e2c, back at the ring: a lock-up, 102, begun 15 updates after the placing; the other one still in it 480 updates later].
static void LetOutPair(PPCContext& ctx, uint8_t* base, const Arrive& a) {
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t o = Rd32(base + kChars + 4 * i);
    if (!o || o == a.f || (Rd32(base + a.f + 96) != o && Rd32(base + o + 96) != a.f)) continue;
    const uint32_t act = Rd32(base + o + 212) & 0x7FFF;
    if (Rd32(base + a.f + 96) == o) Wr32(base + a.f + 96, 0);
    if (Rd32(base + o + 96) == a.f) Wr32(base + o + 96, 0);
    const auto his = std::find_if(g_arr.who.begin(), g_arr.who.end(), [&](const Arrive& w) { return w.f == o; });
    if (his != g_arr.who.end()) ++his->again, PutAt(ctx, base, *his, true, "out of the hold with the other one");
    else Stand(ctx, base, o, true, "out of the hold with the other one");
    ArrNote(fmt::format("arrival: fighter {} let out of act {} with fighter {}, now {}", i, act, a.slot, Rd32(base + o + 212) & 0x7FFF));
  }
}

bool ArrivalUpdate(PPCContext& ctx, uint8_t* base) {
  if (!g_arr.on) return false;
  ++g_arr.u;
  if (g_arr.fade) g_fade.store(1.0f);
  bool ok = true;
  for (Arrive& a : g_arr.who) {
    if (a.slot < 0 || Rd32(base + kChars + 4 * uint32_t(a.slot)) != a.f) continue;  // (gone)
    SnapPose(base, a.f);  // (each update until it holds: every act change in them starts a new blend)
    const uint32_t act = Rd32(base + a.f + 212) & 0x7FFF;
    if (act != a.act) g_arr.changed = true, a.act = act;
    const float clock = RdF(base + a.f + 24);
    const bool stands = clock == a.clock;
    a.clock = clock;
    const float px = RdF(base + a.f + 288), pz = RdF(base + a.f + 296);
    a.off = same::hypot(px - a.x, pz - a.z);
    if (a.off > kArriveNear) {
      ArrNote(fmt::format("arrival: fighter {} off his spot by {:.1f} at ({:.1f}, {:.1f}), act {}, update {} - place "
                          "words:{} - placed again",
                          a.slot, a.off, px, pz, act, g_arr.u, PlaceWordsText(base, a.f)));
      ++a.again;
      LetOutPair(ctx, base, a);
      PutAt(ctx, base, a, !BackstageWalk(act) && act != 1700, "placed again at the arrival");
      ok = false;
    } else if (!BackstageWalk(act) && !stands) {  // (his motion's clock stands still: he isn't updated - not drawn -, so his act can't change; on his spot is all there is)
      ok = false;
    }
  }
  g_arr.good = ok ? g_arr.good + 1 : 0;
  const bool held = g_arr.good >= kArriveGood && (g_arr.changed || g_arr.u >= kArriveQuiet);
  if (!held && g_arr.u < kArriveMax) return true;
  std::string t;
  for (const Arrive& a : g_arr.who)
    t += fmt::format(" fighter {}: {:.1f} off ({:.1f}, {:.1f}), act {}, placed again {};", a.slot, a.off,
                     RdF(base + a.f + 288), RdF(base + a.f + 296), Rd32(base + a.f + 212) & 0x7FFF, a.again);
  if (held)
    ArrNote(fmt::format("arrival: held after {} updates ({} on the spot in 20500, act change {}):{}", g_arr.u, g_arr.good,
                     g_arr.changed ? "seen" : "none", t));
  else
  {
    REXLOG_ERROR("hctp: arrival: not held after {} updates - going on:{}", g_arr.u, t);
    UpdateLogNote("arrival: NOT held" + t);
  }
  RestartSymCamera();  // (still under black)
  svr2011::SnapMatchCamera();
  if (g_arr.fade) g_fade.store(1.0f), g_fade_in = kFadeFrames + kArriveSettle;
  g_arr = {};
  CameraLogAfterFade();
  return false;
}

void GoThrough(PPCContext& ctx, uint8_t* base, const Door& d, int who) {
  for (size_t k = 0; k < g_rooms.size(); ++k)
    for (const Door& there : g_rooms[k].doors) {
      if (there.id != d.to) continue;
      const Door t = there;  // (its own copy: SwitchRoom puts a new room there - FreshRoom -, and 'there' is gone)
      if (Cur().game) LetGoWeapons(ctx, base);
      ParkWeapons(base, Cur());
      // (the bike or the forklift he came on goes along, one left behind goes home: rideway.cpp)
      Forklift fork;
      std::vector<Prop> packed = RideWayPack(ctx, base, &fork);
      const bool riding = !packed.empty();
      // (side by side across the way in; the one who went through in front)
      const float fx = FacingX(t.eyaw), fz = FacingZ(t.eyaw);
      int n = 0;
      for (uint32_t i = 0; i < 8; ++i) {
        const uint32_t f = RoomChar(base, i);
        if (!f || !Rd32(base + f + 304)) continue;
        const float side = (n % 2 ? -1.0f : 1.0f) * float((n + 1) / 2) * 14.0f;
        const float back = i == uint32_t(who) ? 0.0f : -12.0f;
        // (a gate: fighter i at HCTP's spot i - CMoveStage's Rear)
        const bool gate = t.spots.size() == 8;
        float x = gate ? t.spots[i][0] : t.ex + side * fz + back * fx;
        float z = gate ? t.spots[i][1] : t.ez - side * fx + back * fz;
        if (riding && i == uint32_t(who)) RideWayPlace(t, &x, &z);
        else if (riding) RideWaySpot(t, int(i), who, &x, &z);
        // (placed, on his feet (20500), placed again - then checked until it holds: ArriveAt / ArrivalUpdate)
        // (HCTP turns slots 0-6 to their targets, set anew in pairs of slots, 0-1, 2-3, 4-5; one without a partner has the
        // next man [C re_play_rules.md 12.3])
        float yaw = t.eyaw;
        if (gate && i < 7 && !(riding && i == uint32_t(who))) {
          uint32_t to = i ^ 1u;
          for (uint32_t m = 1; m < 8 && (to == i || !RoomChar(base, to)); ++m) to = (i + m) % 8;
          if (to != i && RoomChar(base, to)) yaw = YawToward(t.spots[to][0] - x, t.spots[to][1] - z);
        }
        ArriveAt(ctx, base, f, x, t.y, z, yaw, "through a door");
        ++n;
      }
      svr2011::SnapMatchCamera();  // (now, under black, and again once the arrival holds)
      REXLOG_INFO("hctp: door {} (room {}) -> door {} (room {})", d.id, Cur().number, t.id, g_rooms[k].number);
      DoorLeafRest(ctx, base, d);  // (the leaf it opened, back shut while its room is away)
      g_came_by = t.id;
      SwitchRoom(ctx, base, k);
      if (riding) RideWayUnpack(ctx, base, std::move(packed), fork, t);
      DoorLeafRest(ctx, base, t);  // (the new room's - maybe mid-swing from an earlier trip)
      DoorSceneSwitched(base);         // (the shot given back - SnapMatchCamera above - the pads stopped 30 more updates)
      UpdateLogCollAfterDoor();    // (test aid: the log's coll lines show who moves the arrival - r3_door204)
      g_park_off = true;           // (test aid PARK1: its man is let go at the first door)
      g_door_cd = kGateWait;
      g_going = {};
      std::fill(std::begin(g_door_hold), std::end(g_door_hold), 0);
      return;
    }
}

// The door prompt (drawn by DoorPromptOverlay on the UI thread): which player stands at a door and
// where it leads. HCTP's room names.
struct DoorPrompt {
  uint32_t port = 0;
  int to = 0;  // (the door it leads to)
  const char* object = nullptr;  // (or what the button does here: interact.cpp)
  char button = 'A';
};
std::mutex g_prompt_mutex;
DoorPrompt g_prompt;
std::string g_prompt_room;  // (the prompt's text; empty: no prompt)
std::chrono::steady_clock::time_point g_prompt_at;

const char* RoomName(int number) {
  switch (number) {
    case 30: return "BACK ENTRANCE";
    case 31: return "PARKING LOT";
    case 32: return "TRAINING ROOM";
    case 33: return "TIMES SQUARE";
    case 34: return "OUTSIDE THE ARENA";
    case 35: case 36: return "FOUNTAIN SQUARE";
    default: return "THE NEXT ROOM";
  }
}

bool g_access_prompt = false;  // (the prompt of the way backstage or back is up)
void PublishPrompt(const DoorPrompt* p) {
  std::string room;
  if (p)
    for (const Room& r : g_rooms)
      for (const Door& d : r.doors)
        if (d.id == p->to) room = std::string("GO TO ") + (r.name.empty() ? RoomName(r.number) : r.name.c_str());
  if (const int next = p ? AnywhereNextRoom() : 0) room = std::string("GO TO ") + RoomName(next);
  if (p && !p->to) room = "GO TO THE ARENA";  // (arena_gate.cpp)
  if (p && p->object) room = p->object;
  static std::string noted;  // (log only: the game's own pictures are taken before this text is drawn)
  if (room != noted) UpdateLogNote(room.empty() ? "prompt: gone" : fmt::format("prompt: port {}, {}: {}", p->port, p->button, room)), noted = room;
  std::lock_guard<std::mutex> lock(g_prompt_mutex);
  if (p) g_prompt = *p;
  g_prompt_room = room;
  g_prompt_at = std::chrono::steady_clock::now();
}

// (a ring match's way backstage: backstage_access.cpp. port -1: no prompt)
void PublishAccessPrompt(int port, const char* text) {
  const bool show = port >= 0 && port < 4;
  if (!show && !g_access_prompt) return;
  g_access_prompt = show;
  DoorPrompt p;
  p.port = uint32_t(std::max(port, 0)), p.object = text, p.button = 'Y';
  PublishPrompt(show ? &p : nullptr);
}

// The button ('A', 'X' or 'Y') as the player's controller names it (pad_types.h: PlayStation / keyboard players).
std::string ButtonLabel(uint32_t port, char button) {
  switch (svr2011::PlayerPadType(port)) {
    case svr2011::PadType::kPlayStation: return button == 'A' ? "CROSS" : button == 'X' ? "SQUARE" : "TRIANGLE";
    case svr2011::PadType::kKeyboard: {
      std::string k = rex::cvar::Query<std::string>(button == 'A' ? "keybind_a" : button == 'X' ? "keybind_x" : "keybind_y");
      k = k.substr(0, k.find(','));
      std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return char(std::toupper(c)); });
      return k.empty() ? std::string(1, button) : k;
    }
    default: return std::string(1, button);
  }
}

class DoorPromptOverlay final : public rex::ui::ImGuiDialog {
 public:
  explicit DoorPromptOverlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (const float a = std::max(g_fade.load(), g_dim.load()); a > 0.0f && !g_match_paused && svr2011::MatchHudVisible())
      ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, int(a * 255.0f)));
    std::string room;
    uint32_t port = 0;
    char button = 'A';
    {
      std::lock_guard<std::mutex> lock(g_prompt_mutex);
      if (std::chrono::steady_clock::now() - g_prompt_at > std::chrono::milliseconds(300)) return;
      room = g_prompt_room, port = g_prompt.port, button = g_prompt.button;
    }
    if (room.empty() || !svr2011::MatchHudVisible()) return;
    svr2011::DrawHudPanel(io.DisplaySize.x, io.DisplaySize.y, ButtonLabel(port, button), room);
    svr2011::TouchPromptCaption(port, svr2011::TouchButtonOf(button), room);  // (the touch button says it too, not FINISHER)
  }
};

// (log only: what becomes of a room's weapons while it is away. One put down upstairs was gone on the way back [C t44_symh: 4 of 4], and
// SYM's rooms found theirs lying in the next one: something of the game's moves them from where ParkWeapons put them)
void WatchParked(uint8_t* base) {
  struct Watch {
    uint32_t w = 0;
    size_t room = 0;
    std::array<float, 3> home{};
    int away = 0, back = -1;
    bool moved = false;
  };
  static std::vector<Watch> list;
  static const AtMatchStart fresh([] { list.clear(); });
  const auto now = [&](const Watch& k) {
    int slot = -1;
    for (uint32_t i = 0; i < 72 && slot < 0; ++i)
      if (Rd32(base + kWeaponObjects + 4 * i) == k.w) slot = int(i);
    if (slot < 0) return std::string("its slot empty");
    return fmt::format("weapon {} model {} act {} at ({:.1f} {:.1f} {:.1f}), held {}", slot, Rd32(base + k.w + 80), Rd32(base + k.w + 212),
                       RdF(base + k.w + 288), RdF(base + k.w + 292), RdF(base + k.w + 296), Rd32(base + k.w + 96) ? "yes" : "no");
  };
  for (size_t k = 0; k < g_rooms.size(); ++k)
    for (const auto& [w, at] : g_rooms[k].parked)
      if (k != g_cur && std::none_of(list.begin(), list.end(), [&](const Watch& o) { return o.w == w; })) {
        list.push_back({w, k, at});
        UpdateLogNote(fmt::format("parked: room {}, lay at ({:.1f} {:.1f} {:.1f}), now {}", g_rooms[k].number, at[0], at[1], at[2], now(list.back())));
      }
  for (size_t n = 0; n < list.size();) {
    Watch& k = list[n];
    if (k.room >= g_rooms.size()) {
      list.erase(list.begin() + ptrdiff_t(n));
      continue;
    }
    if (k.room != g_cur && k.back < 0) {
      ++k.away;
      bool there = false;
      for (uint32_t i = 0; i < 72 && !there; ++i) there = Rd32(base + kWeaponObjects + 4 * i) == k.w;
      if (!k.moved && (!there || RdF(base + k.w + 292) < kParkDrop / 2)) {
        k.moved = true;
        UpdateLogNote(fmt::format("parked: moved by the game {} updates after the room was left: {}", k.away, now(k)));
      }
    } else if (++k.back == 0 || k.back == 30) {
      UpdateLogNote(fmt::format("parked: room {} back for {} updates, lay at ({:.1f} {:.1f} {:.1f}), now {}", g_rooms[k.room].number, k.back, k.home[0],
                                k.home[1], k.home[2], now(k)));
      if (k.back == 30) {
        list.erase(list.begin() + ptrdiff_t(n));
        continue;
      }
    }
    ++n;
  }
}

// HCTP's match clock stands from the exit act until the new room shows (PlayTimeStop, re_doors.md 1.2). The game's is the match
// frame against its limit (sub_82574210), so the limit moves on instead (the hook below).
static uint32_t g_clock_stood = 0;
void ForgetClock() { g_clock_stood = 0; }
uint32_t ClockStood() { return HctpRoomLoaded() ? g_clock_stood : 0; }  // (at the ring too, once they are back)

// A loose weapon (15160) lands when something is under it or it is below the floor (sub_821D21F0 [C asm]); one let go right beside a
// wall can stand still in the air for good [C pictures tm1_six47b: a can by the cage, its act not logged]. HCTP's always come down: one
// that hasn't moved for half a second is put on the floor under it, off the wall, and lands there by the game's own way. One of the rooms' own
// that stands in the air in any other act, held by nobody and with nothing under it, is let go once more: it falls by 15160 (weaponuse.cpp). Not
// one at rest (15000, 15010): 2011 lets those fall by itself [C tm2_load47, slot 2 from the cage]; nor one landing (15170: it plays about 40
// updates where it lies and ends at rest). SYM's rooms: their own weapons, the same way, but not what their code has put away, 1000 down.
void DropHangingWeapons(PPCContext& ctx, uint8_t* base) {
  constexpr uint32_t kLoose = 15160;
  constexpr int kStill = 30;        // updates
  constexpr float kOff = 6.0f;      // the sphere it is pushed off the walls with
  struct Seen {
    uint32_t w = 0;
    float at[3] = {};
    int still = 0;
  };
  const float away = Cur().game ? 500.0f : kParkDrop / 2;
  static Seen seen[72];
  static const AtMatchStart fresh([] { std::fill(std::begin(seen), std::end(seen), Seen{}); });
  if (Cur().steps <= 0) return;
  for (uint32_t i = 0; i < 72; ++i) {
    Seen& s = seen[i];
    const uint32_t w = Rd32(base + kWeaponObjects + 4 * i);
    const uint32_t act = w ? Rd32(base + w + 212) : 0;
    const bool own = w && svr2011::RoomsOwnWeapon(Rd32(base + w + 80));
    if (own && act == 15305 && !HeldWeapon(base, i)) {
      const auto saved = ctx;  // (2011's fall by its physics, which they don't have: 15160 after all, weaponuse.cpp)
      ctx.r3.u64 = w;
      sub_821CE318(ctx, base);
      ctx = saved;
    }
    const bool loose = w && Rd32(base + w + 212) == kLoose;
    if (w && !HctpRoomMatch() && !svr2011::BackstageAccessRoomAt(base, RdF(base + w + 288), RdF(base + w + 296))) {  // (a ring match: it is at the ring)
      s = {};
      continue;
    }
    if (!w || !(loose ? own || !Cur().game : own && act != 15000 && act != 15010 && act != 15170 && !Rd32(base + w + 96) && !base[w + 457]) ||
        HeldWeapon(base, i) || RdF(base + w + 292) > away) {
      s = {};
      continue;
    }
    const float at[3] = {RdF(base + w + 288), RdF(base + w + 292), RdF(base + w + 296)};
    const bool same = s.w == w && std::fabs(at[0] - s.at[0]) + std::fabs(at[1] - s.at[1]) + std::fabs(at[2] - s.at[2]) < 0.05f;
    const int still = same ? s.still + 1 : 0;
    s = {w, {at[0], at[1], at[2]}, still};
    if (still < kStill) continue;
    s.still = 0;
    if (!loose) {
      const float y = FloorUnder(ctx, base, at[0], at[1], at[2]);
      if (at[1] > -3.0f || (!std::isnan(y) && std::fabs(y - at[1]) < 3.0f)) continue;  // (it is on a floor)
      const auto saved = ctx;
      ctx.r3.u64 = w;
      sub_821CE318(ctx, base);
      ctx = saved;
      static int told = 0;
      if (++told <= 40)
        REXLOG_INFO("hctp: weapon {} (model {}) hung in the air in act {} at ({:.1f} {:.1f} {:.1f}): it falls now, act {}", i, Rd32(base + w + 80), act, at[0], at[1],
                    at[2], Rd32(base + w + 212));
      continue;
    }
    float c[3] = {at[0], at[1], at[2]};
    StageSphere(ctx, base, c, kOff, 8);
    float floor = NAN;
    for (float y = at[1]; y < at[1] + 60.0f && std::isnan(floor); y += 1.0f) floor = FloorUnder(ctx, base, c[0], y, c[2]);
    if (std::isnan(floor)) floor = 0.0f;
    PlaceObject(base, w, c[0], floor, c[2]);
    static int said = 0;
    if (++said > 40) continue;
    const std::string text = fmt::format("weapon {} (model {}) stood still in the air at ({:.1f} {:.1f} {:.1f}), put on the floor at ({:.1f} {:.1f} {:.1f})", i,
                                         Rd32(base + w + 80), at[0], at[1], at[2], c[0], floor, c[2]);
    UpdateLogNote(text);
    REXLOG_INFO("hctp: {}", text);
  }
}

// (in a ring match the gate back to the ring comes first, as HCTP's gates do: its prompt stays up)
static void RoomPrompt(const DoorPrompt* p) {
  if (HctpRoomMatch() || !g_access_prompt) PublishPrompt(p);
}

// A player's object: what he rides, or what lies in his reach. True: there is one, no door for him then. (its press is kept from the game too, so it is asked
// for the other PC's players as well; only this PC's own see the text)
static bool PromptObject(PPCContext& ctx, uint8_t* base, uint32_t f, int i, DoorPrompt& prompt, bool& set) {
  const char* const object = ObjectPrompt(ctx, base, f, i);
  if (!object) return false;
  if (const uint32_t port = Rd32(base + f + 1152); !set && port < 4) {
    set = true, prompt.port = port, prompt.object = object;
    prompt.button = RideLabel(f, i) ? RideButton(f, i) : 'A';
  }
  return true;
}

// (a mod of one room has no doors, but its objects have their prompts)
static void ObjectPrompts(PPCContext& ctx, uint8_t* base) {
  DoorPrompt prompt;
  bool set = false;
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, i);
    if (!f) continue;
    OwnPress(int(i), false);
    if (!DoorPadsStopped() && !ComputerMan(base, f)) PromptObject(ctx, base, f, int(i), prompt, set);
  }
  RoomPrompt(set ? &prompt : nullptr);
}

void UpdateWorld(PPCContext& ctx, uint8_t* base) {
  LooseByStage(ctx, base);
  DropHangingWeapons(ctx, base);
  if (!HctpRoomMatch()) BehindDoors(ctx, base);  // (in a room's own match HctpWorldVisibility does it: its hook is the backstage arena's own task)
  if (!World()) {
    KeepParked(base);  // (a trip's later arrivals put away what the last one left; a match of its own has nothing parked)
    if (g_trip_places && !ArrivalActive()) g_trip_places = false;
    return ObjectPrompts(ctx, base);
  }
  if (DoorPadsStopped() && g_arrive_pause <= 0 && !g_trip_places) g_clock_stood += uint32_t(std::max(0, Cur().steps));
  WatchParked(base);
  KeepParked(base);
  if (g_cur == 0 && !Cur().visited && Cur().set_up_frames >= 30) FirstRoomWeapons(base, Cur());
  if (g_trip_places) {  // (come from the ring: the trip counts the arrival itself; afterwards the doors in here do it as ever)
    if (!ArrivalActive()) g_trip_places = false;
  } else if (ArrivalUpdate(ctx, base)) {  // (black at the arrival until it holds; then the camera snapped, then the fade in)
  } else if (g_fade_in > 0) {
    g_fade.store(std::min(1.0f, float(--g_fade_in) / kFadeFrames));  // (over kFadeFrames: still black)
    if (g_fade_in == 0) g_arrive_pause = kArrivePause;
  } else if (g_arrive_pause > 0) {
    --g_arrive_pause;
  }
  RideWayOn(ctx, base);  // (the arrival holds: back on the bike or the forklift, still under black)
  // (once the stage and the package are there: only the first room's collision and climb spots)
  if (!g_world_set && Rd32(base + kGimmickMgr)) {
    g_world_set = true;
    for (size_t k = 0; k < g_rooms.size(); ++k)
      if (k != g_cur) RoomCollision(base, g_rooms[k], false), RoomSpots(ctx, base, g_rooms[k], false);
    if (HctpRoomMatch()) svr2011::WayGridRoom(Cur().number);  // (its walls were marked with all rooms' in)
  }
  DoorPrompt prompt;
  bool prompt_set = false;
  if (g_door_cd > 0) {
    g_door_cd = std::max(0, g_door_cd - Cur().steps);
    RoomPrompt(nullptr);
    return;
  }
  // (a gate's exit act - the door scene, doorscene.cpp: through at black; the others wait meanwhile where they
  // stood, on their feet - never act 0 - with the pads stopped, as CMoveStage has them)
  // (a plain door: everybody held where he stood, black over kFadeFrames, then through; the arrival brings the picture back)
  if (g_going.door && g_going.plain) {
    for (uint32_t i = 0; i < 8; ++i)
      if (const uint32_t o = RoomChar(base, i)) {
        const auto& w = g_going.wait[i];
        PlaceBody(base, o, w[0], w[1], w[2], w[3]);
      }
    if (++g_going.frames == 1) AudioDoor();
    g_fade.store(std::min(1.0f, float(g_going.frames) / kFadeFrames));
    if (g_going.frames > kFadeFrames) {
      if (AnywhereThrough(base) || ArenaThrough(base, g_going.door->id)) return RoomPrompt(nullptr);  // (black until the next room is loaded: slobber_anywhere.cpp)
      GoThrough(ctx, base, *g_going.door, g_going.who);
      g_going = {};  // (its other side is in no room: he stays here, and the picture comes back)
      if (ArrivalActive()) {
        g_fade.store(1.0f), g_fade_in = 0, ArriveFade(true);
      } else {
        g_fade_in = kFadeFrames, g_door_cd = 90;
      }
    }
    RoomPrompt(nullptr);
    return;
  }
  if (g_going.door) {
    const uint32_t f = Rd32(base + kChars + 4 * uint32_t(g_going.who));
    ++g_going.frames;
    for (uint32_t i = 0; i < 8; ++i)
      if (const uint32_t o = RoomChar(base, i); o && i != uint32_t(g_going.who)) {
        if (!OnFeet(ReadState(base, o).pose) && !AnywhereBeaten(base, o)) Stand(ctx, base, o, false, "waits while someone goes through a door");
        const auto& w = g_going.wait[i];
        PlaceBody(base, o, w[0], w[1], w[2], w[3]);
      }
    // (the exit act's length in updates: its data frames at kTicksPerFrame - HCTP's cap of 200 frames likewise)
    const int n = Ticks(std::min(Frames(g_going.door->act, 60), 200));
    const bool black = DoorSceneUpdate(ctx, base, g_going.frames, n);
    // (through at black - the door line's, else the act's end; a door line with no scene fields also goes when his
    // act was replaced; 10 s at most)
    const bool replaced = f && !g_going.ride && g_going.door->fade_at < 0 && g_going.frames > 2 && Rd32(base + f + 212) != g_going.door->act;
    if (!f || black || replaced || g_going.frames >= 600) {
      // (first on his feet where he is, and through only once his body has come home: the exit act's root carried
      // the body ~33 from +288, and the game's next act change (1700 -> 20500) took that offset as his new place - an
      // update after the switch, off the arrival spot, out of the room [C r3_door204 u 355-356: placed at
      // (204.75,-399.72), then (240.5,-513.0), the old body's z -513.29]. So: stand, let the 1700 -> 20500 go by under
      // black until body x / z = +288 x / z, at most kSettleMax updates)
      constexpr int kSettleMax = 12;
      bool home = !f;
      if (f && g_going.settle == 0) {
        RideWayBlack(ctx, base);
        Stand(ctx, base, f, true, "on his feet under black, before the switch");
        g_going.settle = 1;
      } else if (f) {
        ++g_going.settle;
        const uint32_t body = Rd32(base + f + 304);
        const uint32_t act = Rd32(base + f + 212) & 0x7FFF;
        const float dx = body ? RdF(base + body) - RdF(base + f + 288) : 0.0f;
        const float dz = body ? RdF(base + body + 8) - RdF(base + f + 296) : 0.0f;
        home = (act != 1700 && dx * dx + dz * dz < 0.25f) || g_going.settle >= kSettleMax;
      }
      if (home && (AnywhereThrough(base) || ArenaThrough(base, g_going.door->id))) {  // (a Slobber Knocker's next room is a match of its own: slobber_anywhere.cpp)
        g_fade.store(1.0f);
      } else if (home) {
        const int frames = g_going.frames, settle = g_going.settle;
        const bool was_black = g_fade.load() >= 0.99f;
        GoThrough(ctx, base, *g_going.door, g_going.who);
        if (was_black) {
          g_fade.store(1.0f), g_fade_in = 0, ArriveFade(true);  // (black on at the spot until it holds, then in)
        } else {
          g_fade_in = g_fade.load() > 0.0f ? int(g_fade.load() * kFadeFrames) : 0;
          if (g_fade_in == 0) g_fade.store(0.0f);
        }
        REXLOG_INFO("hctp: through after {} of the act's {} frames ({} settling) - black {:.2f}, back in over {} frames "
                    "after {} black", frames, n, settle, g_fade.load(), was_black ? kFadeFrames : g_fade_in,
                    was_black ? kArriveGood + kArriveSettle : 0);  // (black: at least kArriveGood, until the arrival holds)
      }
    }
    RoomPrompt(nullptr);
    return;
  }
  // (HCTP's exit act at the gate, facing out - the act first, then the place)
  const auto wait_all = [&](uint32_t but) {
    for (uint32_t k = 0; k < 8; ++k)
      if (const uint32_t o = RoomChar(base, k); o && k != but) {
        if (!AnywhereBeaten(base, o)) Stand(ctx, base, o, false, "waits while someone goes through a door");  // (on his feet unless he is)
        g_going.wait[k] = {RdF(base + o + 288), RdF(base + o + 292), RdF(base + o + 296), RdF(base + o + 276)};
      }
  };
  // (on the bike or the forklift: no act, he rolls out through the way - rideway.cpp)
  const auto ride_out = [&](const Door& d, uint32_t f, int i) {
    g_going = {&d, i, 0};
    g_going.ride = true;
    RideWayStart(f);
    DoorSceneStart(ctx, base, d, f);
    wait_all(uint32_t(i));
    REXLOG_INFO("hctp: fighter {} rides out through door {}", i, d.id);
  };
  const auto go = [&](const Door& d, uint32_t f, int i) {
    if (!d.act || !HasKey(ctx, base, d.act, 0, 0)) {
      g_going = {&d, i, 0};
      g_going.plain = true;
      for (uint32_t k = 0; k < 8; ++k)
        if (const uint32_t o = RoomChar(base, k)) {
          if (k != uint32_t(i) && !AnywhereBeaten(base, o)) Stand(ctx, base, o, false, "waits while someone goes through a door");
          g_going.wait[k] = {RdF(base + o + 288), RdF(base + o + 292), RdF(base + o + 296), RdF(base + o + 276)};
        }
      REXLOG_INFO("hctp: fighter {} goes through door {} (plain: no act, black over {} updates)", i, d.id, kFadeFrames);
      return;
    }
    // (held: the door scene ends it - GoThrough stands everyone up; walls let him through the doorway [G: whether
    // the room's collision closes it is not known]; its limit is past the scene's 10 s cap)
    StartAct(ctx, base, f, {.key = d.act, .end = End::Hold, .coll = Cur().game ? Coll::NoStage : Coll::Pass, .limit = 660, .keeps = true}, "the door's exit act");  // (SYM: down a staircase only the picture has)
    // (oyaw is the way out in 2011's facing - the door scene's camera and leaf use it so; the exit act is absolute in
    // the gate's frame)
    PlaceFighterHeld(base, f, d.x, d.y, d.z, PropFrameYaw(d.oyaw));
    g_going = {&d, i, 0};
    DoorSceneStart(ctx, base, d, f);
    wait_all(uint32_t(i));
    REXLOG_INFO("hctp: fighter {} goes through door {} (act {})", i, d.id, d.act);
  };
  // (HCTP asks nothing of the others: a third man goes through while two are in a hold or a cover, and everybody else is stood
  // up - it just ends [C re_doors.md 1.1, 1.2 step 6])
  if (ArenaTestGo(base))  // (test aid)
    for (const Door& d : Cur().doors)
      if (const uint32_t f = Rd32(base + kChars); d.id == kArenaDoor) return go(d, f, 0);
  if (AnywhereTestGo())  // (test aid)
    for (const Door& d : Cur().doors)
      if (const uint32_t f = Rd32(base + kChars); AnywhereGate(d.id)) return go(d, f, 0);
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, i);
    int& hold = g_door_hold[i];
    if (!f) {
      hold = 0;
      continue;
    }
    OwnPress(int(i), false);
    // (on his feet: standing or walking; a runner takes no gate - HCTP WalkFight [C] -, not lying or in a move)
    const bool moving = OnFeet(State(int(i)).pose) && State(int(i)).pose != Pose::Run;
    const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
    const Door* door = nullptr;
    // (a gate: CGate4::Action's 10 on each axis, 16 across here - 2011's walls keep a wrestler further from
    // some of HCTP's gate marks: room 30's roof gate 202 stopped him 12 away, so the gate seemed missing;
    // an older door: 22 around, 4 up or down)
    // (in a ring match only while everybody is in the room and all rooms are there: docs/BACKSTAGE_ACCESS.md, step D)
    for (const Door& d : Cur().doors)
      if (!HctpRoomMatch() && !svr2011::BackstageRoomWays()) break;
      else if (!AnywhereGate(d.id)) continue;  // (a Slobber Knocker: only onward, and only once its four men are beaten)
      else if (!d.to && !ArenaGateOpen(base)) continue;
      else if (Cur().game && d.id == 900) continue;  // (a train goes through it, nobody walks: no prompt, no press - sym/train.cpp)
      else if (d.spots.empty() ? (x - d.x) * (x - d.x) + (z - d.z) * (z - d.z) < 22.0f * 22.0f && std::fabs(y - d.y) <= 4.0f
                          : std::fabs(x - d.x) < 16.0f && std::fabs(y - d.y) < 10.0f && std::fabs(z - d.z) < 16.0f)
        door = &d;
    // a player: A at the door (HCTP's own way; the prompt shows meanwhile); the CPU: walking into it for
    // half a second (its AI walks after its opponent - CPU-vs-CPU and chases keep moving)
    // (never by the port alone: it is local, the other side's player has one of 4 or more, and both games must decide
    // alike - ComputerMan, lying.cpp)
    const uint32_t port = Rd32(base + f + 1152);
    const bool player = !ComputerMan(base, f) && !g_walk_in;
    if (player) {
      hold = 0;
      // (HCTP: the gate first, whatever else is there - within its own 10; in the rest of our 16 an object in reach. The ride
      // he is on before both)
      const char* const ride = RideLabel(f, int(i));
      if (const Door* way = ride && (HctpRoomMatch() || svr2011::BackstageRoomWays()) ? RideWay(base, f) : nullptr) {
        if (!prompt_set && port < 4) prompt_set = true, prompt.port = port, prompt.to = way->to, prompt.object = nullptr, prompt.button = 'Y';
        if (Pressed(base, f) & kButtonY) {
          ride_out(*way, f, int(i));
          break;
        }
        continue;
      }
      const bool at_gate = door && moving && !ride && std::fabs(x - door->x) < 10.0f && std::fabs(z - door->z) < 10.0f;
      if (!at_gate && PromptObject(ctx, base, f, int(i), prompt, prompt_set)) continue;
      if (ride) continue;
      if (!door || !moving) continue;
      if (!prompt_set && port < 4) {  // (only this PC's own players see it)
        prompt_set = true;
        prompt.port = port, prompt.to = door->to;
      }
      OwnPress(int(i), true);  // (no weapon picked up with it)
      if (Pressed(base, f) & kButtonA) {
        go(*door, f, int(i));
        break;
      }
      continue;
    }
    // (the CPU never starts a door: the user, 22 Dec. Everyone goes along when a player does. Left for the test aid
    // 'walkin', where wrestlers go through by walking into it - not while another is in a room act)
    if (!g_walk_in) {
      hold = 0;
      continue;
    }
    bool busy = false;
    for (uint32_t k = 0; k < 8; ++k)
      if (const uint32_t o = RoomChar(base, k); o && k != i && (OurAct(base, o) || RideLabel(o, int(k)))) busy = true;
    // (test aid IDLE1: no door of his own; a CPU on his way to his opponent only passes it by)
    hold = door && moving && !busy && !IdleMan(uint32_t(i)) && !Following(int(i)) ? hold + 1 : 0;
    if (hold >= 30) {
      go(*door, f, int(i));
      break;
    }
  }
  RoomPrompt(prompt_set ? &prompt : nullptr);
}

}  // namespace svr2011::hctp

namespace svr2011 {

void InstallHctpOverlay(rex::ui::ImGuiDrawer* drawer) { new hctp::DoorPromptOverlay(drawer); }

}  // namespace svr2011

namespace svr2011 {
void HctpCameraLog(uint8_t* base, uint32_t eye, uint32_t dir, float zoom, bool door) {
  if (hctp::HctpRoomActive() && hctp::Cur().loaded) hctp::CameraLog(base, eye, dir, zoom, door);
}
}  // namespace svr2011

// A match's time limit in frames (0: none): its three users are the judge and the clock on the screen.
REX_EXTERN(__imp__sub_82574210);
REX_HOOK_RAW(sub_82574210) {
  __imp__sub_82574210(ctx, base);
  if (ctx.r3.u32) {
    const uint32_t limit = ctx.r3.u32 + svr2011::hctp::ClockStood(), gone = svr2011::hctp::ArenaClockGone();  // (used up before the arena)
    ctx.r3.u64 = limit > gone + 60 ? limit - gone : 60;
  }
}
