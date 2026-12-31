// HCTP backstage rooms (branch hctp-backstage): SmackDown! Here Comes the
// Pain's backstage areas played as backstage mods with their own row (see
// docs/BACKSTAGE_MODS.md). The room, its props, its climb spots (T21/T22 on
// 0xDF walls) and its converted HCTP motions are data (the mod's arena.pac
// and gimmick.pac); what 2011 has no data for is done here.
//
// Test aid (SVR2011_TEST_HCTP_LOG=1): the wall-attribute switch
// (sub_82306B10, fighter's touched attribute at +455), the walk-into-wall
// gimmick search (sub_824B6A70, T22) and the motion-key lookups it makes
// (sub_82394520(bank, key, x, y)) are logged.
//
// The parts are in src/hctp/ (hctp.h: what they share): room_data, objects, fighter, climb, room30, room31,
// room32, room33, room35, room_svr (the first SvR's rooms) and world (doors). This file: the per-frame update and the
// per-wrestler checks.
#include <set>

#include "hctp/hctp.h"
#include "sym/sym.h"
#include "net_stats.h"
#include "practice_access.h"

namespace svr2011::hctp {

// Y next to a standing cage panel, the stick toward it (interact.cpp): he grabs it.
// (his turn there: his act's root lies at local +z, on (sin yaw, cos yaw))
static void PlaceAtWall(uint8_t* base, uint32_t f, const Prop& w, const FighterState& s) {
  float yaw = FighterYaw(w.ry);
  if ((s.from[0] - w.x) * same::sin(yaw) + (s.from[2] - w.z) * same::cos(yaw) < 0.0f) yaw += kPi;
  PlaceFighter(base, f, w.x, s.from[1], w.z, std::remainder(yaw, 2 * kPi));
}

bool GrabWall(PPCContext& ctx, uint8_t* base, uint32_t f, int i, Prop& w) {
  // (HCTP puts him at the wall with its yaw and puts him back where he was when he lets go. His side of it: the act
  // is authored for a man at local +z of its middle, so from the other side he is turned half round)
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296), yaw = RdF(base + f + 276);
  if (!StartAct(ctx, base, f, {.key = kWallGrab, .end = End::Hold, .coll = Coll::Pass, .limit = 181 + 120}, "grabs a cage wall")) return false;
  FighterState& s = g_fs[i];
  s.wall = int(&w - Cur().props.data());
  s.presses = 0, s.idle = 0, s.away = 0;
  s.from[0] = x, s.from[1] = y, s.from[2] = z, s.from[3] = yaw;
  PlaceAtWall(base, f, w, s);
  PlayProp(ctx, base, w, kWallGrab, 0, 1);
  REXLOG_INFO("hctp: fighter {} grabs {}", i, w.name);
  return true;
}

// Each Irish whip in the log: where it began and ended, what stopped it and the nearest object - so a whip that set
// nothing off says why.
void NoteWhips(uint8_t* base, uint32_t f, int i, const FState& st, float x, float y, float z) {
  struct Whip {
    uint32_t f = 0;
    float x = 0, z = 0;
    std::set<const Prop*> met;
    bool fall = false;
  };
  static Whip whips[8];
  static const AtMatchStart fresh([] { Fresh(whips); });
  Whip& w = whips[i];
  // (falling counts too: HCTP's mask 4 is both)
  if (st.pose == Pose::WhipRun || st.pose == Pose::Fall) {
    if (w.f != f) w = {f, x, z, {}, st.pose == Pose::Fall};
    // (each object he comes within 8 of, once: its state - 0 at rest, else set off already - and his height against it)
    for (const Prop& p : Cur().props)
      if (p.has_box && InBox(p, x, z, 8.0f) && w.met.insert(&p).second)
        UpdateLogNote(fmt::format("{}: fighter {} meets {} ({}) at ({:.1f} {:.1f} {:.1f}): object state {}, his mask {}, touching {:02X} "
                                  "(its {:02X}), {}",
                                  w.fall ? "fall" : "whip", i, p.name, p.kind, x, y, z, p.state, HitMask(st), base[f + 455], p.attr,
                                  y < p.box[2] + 2.0f || y - kBodyHeight > p.box[3] ? "above or below it" : "beside it"));
    return;
  }
  if (w.f == f) {
    const Prop* closest = nullptr;
    float best = 1e9f;
    for (const Prop& p : Cur().props) {
      if (!p.has_box) continue;
      const float dx = std::max({p.box[0] - x, 0.0f, x - p.box[1]}), dz = std::max({p.box[4] - z, 0.0f, z - p.box[5]});
      if (const float d = same::hypot(dx, dz); d < best) best = d, closest = &p;
    }
    UpdateLogNote(fmt::format("{}: fighter {} ends at ({:.1f} {:.1f} {:.1f}) in act {} ({}): {}, {} objects met", w.fall ? "fall" : "whip", i, x, y, z, st.act,
                              PoseName(st.pose), OurAct(base, f) ? "a room act took him" : "no object took him", w.met.size()));
    if (!w.fall)
      REXLOG_INFO("hctp: whip: fighter {} from ({:.1f} {:.1f}) to ({:.1f} {:.1f} {:.1f}), now act {} ({}), touching {:02X} - nearest {} {:.1f} away",
                i, w.x, w.z, x, y, z, st.act, PoseName(st.pose), base[f + 455], closest ? closest->name : "nothing", closest ? best : 0.0f);
  }
  w = {};
}

void Fighters(PPCContext& ctx, uint8_t* base) {
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    if (!f) continue;
    FighterState& s = g_fs[i];
    if (s.fighter != f) s = {f, -1, 0, 0};
    const FState& st = State(i);  // (his state at this update's start; prev_*: after the last update)
    const uint32_t m = st.act;
    const bool thrown = ThrownOffBike(f);  // (his state has his body's place then)
    const float x = thrown ? st.px : RdF(base + f + 288), y = RdF(base + f + 292), z = thrown ? st.pz : RdF(base + f + 296);
    const uint8_t touched = base[f + 455];
    NoteWhips(base, f, i, st, x, y, z);
    NoteLunge(i, st);
    WhipStick(base, f, i, st);
    WhipClock(base, f, i, st), StopAtWall(base, f, st);
    if (const RoomGame* g = Cur().game; g && g->fighter && g->fighter(ctx, base, f, i, st)) continue;
    if (WhipInto(ctx, base, f, st)) continue;
    if (OffTrailer(ctx, base, f, st)) continue;
    // a strike / running strike / whip (HCTP mask 13; the cardboard stack 202: 12) into a stack, railing, the
    // lead pipes or the drums - standing, walking or lying beside one never knocks it over
    // (the railing 206 also when he is inside its box: a diving strike off the walkway passes its triangles without
    // touching them - run 3 r3_room30_206_railing_strike, 3505 from inside the box, att never the railing's)
    if (const int mask = HitMask(st))
      for (Prop& p : Cur().props)
        if ((p.kind == "stack" || p.kind == "throw" || p.kind == "drums") && p.state == 0 &&
            (HitsProp(base, st, p, touched) ||
             (p.kind == "throw" && InBox(p, x, z, 1.0f) && y > p.box[2] - 2.0f && y < p.box[3] + 2.0f)) &&
            (mask & (p.hid == 202 ? 12 : 13)))
          KnockOver(ctx, base, p, f);
    // a knock-down on the roof (HCTP CGmComeOffObject: down or falling on it)
    if (KnockedDown(st))
      for (Prop& r : Cur().props)
        if (r.kind == "roof" && r.state == 0 && OnRoofHalf(r, x, y, z)) {
          if (++r.count >= (g_roof_once ? 1 : 2))
            BreakRoof(ctx, base);
          else
            REXLOG_INFO("hctp: the cage roof shakes (fighter {} down at {:.0f} {:.0f} {:.0f})", i, x, y, z);
          break;
        }
    // the cage walls: A next to a wall grabs it (interact.cpp), mashing it tears it down
    // (the input object's +52 holds the buttons down - X is 0x80 - and stays set while one is held; st.pressed is
    // only the ones that went down this update: one press, however long it's held)
    const uint32_t input = svr2011::FighterInput(f);
    // (mashing at the cage wall he holds: the button that grabbed it)
    const bool mash = (st.pressed & kButtonA) != 0;
    if (HctpRoom() == 26 || HctpRoom() == 25)
      Room26Fighter(ctx, base, f, i, st, touched, x, y, z, (st.pressed & kButtonA) != 0);
    if (HctpRoom() != 30) {
      Room31Fighter(ctx, base, f, i, st, touched, x, y, z);
      Room35Fighter(ctx, base, f, i, st, x, y, z);
      Room33Fighter(ctx, base, f, i, st, touched, x, y, z);
      if (Room32Fighter(ctx, base, f, i, st, touched, x, y, z)) continue;
    }
    if (g_log && i == 0 && input) {
      static std::string last;
      std::string hex;
      for (uint32_t at = 48; at < 112; ++at) hex += fmt::format("{}{:02X}", at % 4 ? "" : " ", base[input + at]);
      if (hex != last && (Rd32(base + input + 52) & 0xFFFF)) REXLOG_INFO("hctp: fighter 0 input +48:{} motion {}", hex, m);
      last = hex;
    }
    if (s.wall < 0) {
      if (Interact(ctx, base, f, i, st)) continue;  // (a switch, valve, cage wall, ride, pole, edge: interact.cpp)
    } else if (s.wall >= 0) {
      if (g_log && s.idle % 60 == 0)
        REXLOG_INFO("hctp: fighter {} holds {}: motion {} presses {} idle {}", i, Cur().props[size_t(s.wall)].name, m,
                    s.presses, s.idle);
      // holding the wall (HCTP: shaking it while the button is mashed; he
      // lets go 180 frames after the last press; twelve presses tear it down [C])
      ++s.idle;
      // (the stick away from the wall - 8 ways, 4 up the screen = -z, 6 right = -x - or B lets go: a
      // player can always walk off; before, only 180 frames without a press did)
      const Prop& held = Cur().props[size_t(s.wall)];
      const int stick = WorldStick(base, f);
      bool off = (st.pressed & kButtonB) != 0;
      if (stick >= 0 && stick < 8 && held.has_box) {
        const float a = float(stick) * 0.785398f;
        const float wx = s.from[0] - (held.box[0] + held.box[1]) * 0.5f, wz = s.from[2] - (held.box[4] + held.box[5]) * 0.5f;
        s.away = -same::sin(a) * wx - same::cos(a) * wz > 0.0f ? s.away + 1 : 0;
      } else
        s.away = 0;
      off = off || s.away >= 8;
      if (mash) {
        ++s.presses;
        s.idle = 0;
      }
      // (his grab act still running - held on its last pose - or just ended by its own jump back to his feet:
      // he keeps hold; anything else knocked him off, and his new act is left alone)
      const bool holding = Playing(base, f, kWallGrab);
      const bool own_end = !holding && OnFeet(st.pose) && LastRelease(base, f, kWallGrab, 8) == Release::OwnEnd;
      if (!holding && !own_end) {
        s.wall = -1;  // knocked off
      } else if (s.presses >= 12) {
        StartAct(ctx, base, f, {.key = kWallBreak, .coll = Coll::Pass}, "tears a cage wall down");
        PlaceAtWall(base, f, Cur().props[size_t(s.wall)], s);
        BreakWall(ctx, base, s.wall);
        REXLOG_INFO("hctp: fighter {} tears {} down", i, Cur().props[size_t(s.wall)].name);
        s.wall = -1;
      } else if (s.idle > 180 || off) {
        Stand(ctx, base, f, true, "lets go of a cage wall");  // (HCTP 12060: one frame, then his stance)
        PlaceFighter(base, f, s.from[0], s.from[1], s.from[2], s.from[3]);
        REXLOG_INFO("hctp: fighter {} lets go of {}", i, Cur().props[size_t(s.wall)].name);
        s.wall = -1;
      } else if (!holding) {
        StartAct(ctx, base, f, {.key = kWallGrab, .end = End::Hold, .coll = Coll::Pass, .limit = 181 + 120}, "holds a cage wall");  // (the shake again)
        PlaceAtWall(base, f, Cur().props[size_t(s.wall)], s);
        PlayProp(ctx, base, Cur().props[size_t(s.wall)], kWallGrab, 0, 1);
      }
    }
    // whipped or running into the equipment crate's front: he goes into it alone, HCTP's 12032 for a man nobody holds any
    // more (re_play_rules.md 10.6; the user: thrown into the chest he must play the game's own act, not 2011's lean).
    // (the pair act, 12034: only by the thrower with his back to it - whip.cpp's WhipInto)
    // (touching it head-on right after a run reads as the run - state.cpp's ran_into: b3 u 131)
    if ((Whipped(st.pose) || st.pose == Pose::Run) && Cur().crate == 0)
      // (HCTP: his root within 5 of the zone in front of the crate; or touching it - run 3 stopped him 4.2 off its box, att A8)
      if (Prop* cr = FindKind("crate"); cr && (AtCrateFront(*cr, x, z) || touched == cr->attr) && std::fabs(y) < 5.0f)
      {
        // (HCTP CheckHammer: only running into its front, within 30 degrees - sm29d: one running past its side was taken)
        const float yaw = RdF(base + f + 276), front = FighterYaw(cr->ry);
        if (FacingX(yaw) * same::sin(front) + FacingZ(yaw) * same::cos(front) > 0.866f) RunIn(ctx, base, *cr, f, i, Whipped(st.pose));
      }
    // (whipped at it any other way: HCTP's climb face round the crate, 664 with its damage - re_play_rules.md 10.6. The
    // crate's triangles carry its own attribute here, so by its box: the side he is outside of, faced within 45 degrees)
    if (Whipped(st.pose) && Cur().crate != 1 && !OurAct(base, f) && std::fabs(y) < 2.9f)
      if (Prop* cr = FindKind("crate"); cr && cr->has_box) {
        const float dx = x < cr->box[0] ? x - cr->box[0] : x > cr->box[1] ? x - cr->box[1] : 0.0f;
        const float dz = z < cr->box[4] ? z - cr->box[4] : z > cr->box[5] ? z - cr->box[5] : 0.0f;
        const bool on_x = std::fabs(dx) >= std::fabs(dz);
        const float nx = on_x ? (dx < 0 ? -1.0f : 1.0f) : 0.0f, nz = on_x ? 0.0f : (dz < 0 ? -1.0f : 1.0f);
        const float yaw = RdF(base + f + 276);
        if ((dx != 0.0f || dz != 0.0f) && same::hypot(dx, dz) < 5.5f && -(FacingX(yaw) * nx + FacingZ(yaw) * nz) > 0.69f) {
          WrF(base + f + 276, YawToward(-nx, -nz));
          if (StartAct(ctx, base, f, {.key = 12504}, "whipped into the crate's side"))
            PlaceFighter(base, f, x, y, z, YawToward(-nx, -nz));
        }
      }
  }
}

}  // namespace svr2011::hctp

namespace svr2011 {

using namespace hctp;

// (the whip test aid's drive: -1 not yet, 0.. driving, 1000 done - IDLE1's hold leaves him to it)
static int g_whip_t = -1;
static bool g_bell = false;  // (the match has gone on since the room was loaded)

// Test aid SVR2011_TEST_HCTP_LOG_PLAIN=1 (with SVR2011_TEST_HCTP_LOG): the per-update log in a match with no HCTP room,
// for control runs - the same lines, read only, room=<whatever HctpRoom() says>. The act player's fields are left out.
static void PlainLog(uint8_t* base) {
  static uint32_t last = 0;
  const uint32_t frame = Rd32(base + kMatchFrames);
  if (!Rd32(base + kStage) || !Rd32(base + kChars) || frame == last) return;
  if (frame < last || !UpdateLogOn()) UpdateLogClose(), UpdateLogOpen(), ForgetStates();
  last = frame;
  UpdateLogFighters(base, frame, [base](int i, uint32_t f) { return StateLogFields(base, i, f); });
  NoteStates(base);
}

// The room mod read and everything at its start: a room's own match at its first update or a restart, a ring match at its load (RoomLoad).
static int g_start = 0;  // (rows of one world differ by it)
static bool StartRooms(PPCContext& ctx, uint8_t* base, const BackstageRow& row, bool keep_log) {
  // (a restart with the stage kept: what the last match took out of it goes back first - PutBackRooms checks the
  // stage is the same one; after an unload or a new stage there is nothing to put back)
  if (Cur().loaded) PutBackRooms(ctx, base);
  else g_rest.clear();  // (a new stage: its objects' places are read again)
  g_coll_trip = 0;
  g_start = HctpRoomMatch() ? row.hctp : BackstageRoomFirst();  // (a trip from the ring: the room its way leads to)
  ArmedWalkForget();
  if (!LoadRoom(row.dir, g_start)) return false;
  ArmedWalkLoad(base, row.dir);
  StartRoomRand();
  g_bell = false;
  g_stick_way = kPi;
  g_after_end = 0, g_results_come = false;
  WinnerSceneForget();
  for (const auto& fresh : MatchStarts()) fresh();
  for (auto& s : g_fs) s = {};
  ForgetStates();
  ForgetRoots();
  g_park_off = false;
  ForgetActs();
  ForgetWallClimbs();
  ForgetFalls();
  ForgetFollow();
  ForgetDoorScene();
  ForgetFx();
  ForgetCamera();
  ForgetMatchCameraSnap();  // (the last match's, still counting)
  ForgetAreaCam();
  ForgetPropSounds();
  g_later.clear();
  g_taxis.clear();
  g_fork = {};
  g_heli = {};
  SetPoles();
  g_stash.assign(g_rooms.size(), Stash{});
  g_fresh = g_rooms, g_rest_done = false;
  RoomGamesFresh(ctx, base);
  ForgetBag();
  ForgetClock();
  g_door_cd = kGateWait, g_came_by = 0;
  g_going = {};  // (its door was in the rooms just replaced)
  ForgetRideWay();
  g_fade.store(0.0f), g_fade_in = 0, ForgetArrival();
  g_box_set = false;
  g_world_set = false;
  for (Held& h : g_held) h = {};
  std::fill(std::begin(g_door_hold), std::end(g_door_hold), 0);
  REXLOG_INFO("hctp: room loaded ({} rooms) - reset: wrestler states, later shows, taxis, forklift, heli, poles, "
              "room stashes, held placements, door hold / cooldown, fight box, rng", g_rooms.size());
  if (!keep_log) {  // (the test reload keeps the log going: its note and what follows stay in one file)
    UpdateLogClose();  // (a new match: the per-update log starts again)
    UpdateLogOpen();
  }
  return true;
}

void HctpRoomUpdate(PPCContext& ctx, uint8_t* base) {
  PracticeAccessUpdate(base);  // (practice_access.h: the practice ring's own BACKSTAGE ACCESS)
  if (!HctpRoomActive() || !HctpArenaLive(base)) {  // (another arena loaded: the match is over - as unloaded)
    // (a ring match whose men are at the ring: the room sleeps, until its stage goes)
    const bool asleep = Cur().loaded && g_ring_stage && !HctpRoomMatch() && HctpRoomLoaded() && Rd32(base + kStage) == g_ring_stage;
    if (asleep) RoomAsleep(base);
    if (Cur().loaded && !asleep) {
      for (Held& h : g_held) h = {};
      ForgetRoots();  // (the next match's wrestlers are other objects)
      REXLOG_INFO("hctp: room unloaded (held placements, door hold cleared)");
      g_going = {};
      g_fade.store(0.0f), g_fade_in = 0, ForgetArrival();
      std::fill(std::begin(g_door_hold), std::end(g_door_hold), 0);
      ForgetDoorScene();
      ForgetAreaCam();
      ForgetBehind();
      ForgetRoomGames();
      ForgetFollow();
      ForgetFx();  // (the lights-out overlay too: it would darken the next match, HCTP or not)
      AudioStop("end");  // (music and ambience: audio.cpp)
      g_coll_trip = 0;  // (the stage goes with the match: nothing of it to put back)
      UpdateLogClose();
      ArmedWalkForget();
    }
    if (!asleep) Cur().loaded = false, g_ring_stage = 0, g_woken = g_trip_places = false;
    static const bool plain_log = g_log && std::getenv("SVR2011_TEST_HCTP_LOG_PLAIN") != nullptr;
    if (plain_log) PlainLog(base);
    return;
  }
  const uint32_t frame = Rd32(base + kMatchFrames);
  const auto& row = BackstageRows()[size_t(RoomRow())];
  // (test aid SVR2011_TEST_HCTP_RELOAD=<s>: once, <s> seconds into play, the room is reloaded the way a restart
  // reloads it - PutBackRooms, LoadRoom (AudioLoad stops what plays), the room's first frames again: the pause menu's
  // RESTART MATCH can't be scripted (the port's 8-row menu, au_hctp30_restart))
  static const float reload_s = [] { const char* v = std::getenv("SVR2011_TEST_HCTP_RELOAD"); return v ? float(std::atof(v)) : -1.0f; }();
  static bool reloaded = false;
  if (frame < 60) reloaded = false;
  const bool test_reload = reload_s > 0 && !reloaded && Cur().loaded && frame >= uint32_t(reload_s * 60.0f);
  if (test_reload) {
    reloaded = true;
    REXLOG_INFO("hctp: test reload");
    UpdateLogNote("test reload");
  }
  if (!HctpRoomMatch()) {  // (a ring match: read at its load, RoomLoad; started anew while they are here, the trip ends itself)
    if (!g_woken || !Cur().loaded || frame < Cur().last_frame) return;
  } else if (!Cur().loaded || g_ring_stage || Cur().dir != row.dir || g_start != row.hctp || frame < Cur().last_frame || test_reload) {
    g_ring_stage = 0, g_woken = g_trip_places = false;
    if (!StartRooms(ctx, base, row, test_reload)) return;
  }
  // (2011's own word for a match that is over [C code, re_audio.md 13])
  static uint32_t over = 0;
  if (const uint32_t now_over = Rd32(base + 0x82E3DF20); now_over != over) {
    over = now_over;
    REXLOG_INFO("hctp: match over word now {:08X} (match frame {})", over, frame);
    UpdateLogNote(fmt::format("match over word now {:08X}", over));
  }
  // (decided, the match frame stands, the men move on: so do our acts, rides and taxis, as in HCTP. In the pause menu the
  // word is 0 and they stand)
  // (online the decided match goes on in the steps both sides share, not in this PC's frames: an update that waited for the other side's
  // buttons stands here too - as that update itself found it (net_stats.cpp). Without a net match, or if the steps should end with the match,
  // as offline)
  const bool net_waits = OnlineWorldWaited();
  const bool goes_on = over && frame == Cur().last_frame && !net_waits;
  if (!over) g_after_end = 0, g_results_come = false;
  else if (goes_on) ++g_after_end;
  Cur().steps = goes_on ? 1 : std::clamp(int(frame - Cur().last_frame), 0, 2);
  Cur().last_frame = frame;
  if (MatchPaused(base)) {  // (doorscene.cpp: only the sound's own pause and the men's light)
    UpdateAudio(base);
    LightMen(base);
    return;
  }
  if (!Rd32(base + kGimmickMgr) || !Rd32(base + kStage)) return;
  if (WinnerScene(ctx, base)) {  // (victory.cpp: 2011's scene has the men, the room's rules wait)
    UpdateFx(ctx, base);
    UpdateAudio(base);
    LightMen(base);
    return;
  }
  // Once an update of the match, never once a frame drawn: while it stands still - the pause menu, a frame online that waits for the
  // other side's buttons - so do the room's acts, doors, rides and timers; only what is just seen or heard goes on. Before the bell the
  // match frame stands at 0 for as long as this PC takes to load the men (110 to 164 updates [C the logs of build 45]): the room is set
  // up in its first 30, then it waits, and at the bell the men, the doors' wait and the random row start afresh. So two PCs count alike.
  const bool standing = Cur().steps == 0;
  AnywhereHide(base);  // (slobber_anywhere.cpp: who waits for his turn isn't in the room)
  SetUpLate(ctx, base);
  if (standing && !(frame == 0 && Cur().set_up_frames < 30)) {
    HoldButtons(base);
    UpdateFx(ctx, base);
    UpdateAudio(base);
    LightMen(base);
    if (frame == 0)
      UpdateLogFighters(base, frame, [base](int i, uint32_t f) { return StateLogFields(base, i, f) + ActLogFields(i) + LimbLogFields(base, f) + " fade=0.00"; });
    return;
  }
  if (!standing) {
    for (Held& h : g_held)
      if (h.put && (h.put = false, --h.frames <= 0)) h = {};
    if (!g_bell && frame <= 2) {
      StartRoomRand(), g_door_cd = kGateWait;
      ForgetStates(), ForgetActs(), ForgetWallClimbs(), ForgetFalls(), ForgetFollow();
      for (const auto& fresh : MatchStarts()) fresh();
      REXLOG_INFO("hctp: the match goes on from frame {} - the men, the doors' wait and the random row start afresh", frame);
    }
    else if (!g_bell) REXLOG_WARN("hctp: the match's first update here is frame {} - nothing started afresh at the bell", frame);
    g_bell = true;
    if (!standing && frame <= 2) WinnerSceneBell(base);
    WeaponsLetGo(base);
  }
  // (test aid SVR2011_TEST_HCTP_ROOFDOWN=1, room 30: fighter 1 knocked down (act 441, face up) lying on roof half
  // 212's centre at frames 300 and 900 - stood up at 880 so the second is a new knock-down; the roof's own rule decides
  // (shake, then break). Scripted strikes and two CPUs never put one there in 4 builds. Here, before this update's
  // state read: started after it (e13), the next update's 'last pose' was already the lying one - no knock-down seen)
  static const bool roofdown = std::getenv("SVR2011_TEST_HCTP_ROOFDOWN") != nullptr;
  if (roofdown && HctpRoom() == 30 && !DoorSceneActive() && !ArrivalActive())
    if (const uint32_t f1 = Rd32(base + kChars + 4))
      for (Prop& r : Cur().props) {
        if (r.kind != "roof" || r.hid != 212 || !r.has_box) continue;
        const float rx = (r.box[0] + r.box[1]) / 2, rz = (r.box[4] + r.box[5]) / 2, ry = r.box[2];
        static int roof_step = 0;  // (frames can skip: each step once, on reaching it)
        if (frame < 300) roof_step = 0;
        if (roof_step == 1 && frame >= 880)
          roof_step = 2, Stand(ctx, base, f1, true, "roof test: up before the second knock-down"),
          UpdateLogNote("roof test: fighter 1 stood up for the second knock-down");
        if ((roof_step == 0 && frame >= 300) || (roof_step == 2 && frame >= 900)) {
          ++roof_step;
          // (held, with the body's copies: a plain placing left him lying 23 off, at his old place's x - f14)
          PlaceFighterHeld(base, f1, rx, ry, rz, RdF(base + f1 + 276));
          TestJumpAct(ctx, base, f1, 441);
          PlaceFighterHeld(base, f1, rx, ry, rz, RdF(base + f1 + 276));
          UpdateLogNote(fmt::format("roof test: fighter 1 knocked down on {} at ({:.1f}, {:.1f}, {:.1f}), act {}", r.name, rx, ry, rz,
                                    Rd32(base + f1 + 212) & 0x7FFF));
        }
        break;
      }
  NoteRoots(ctx, base);  // (each wrestler's root, for PlaceFighter: fighter.cpp)
  ReadStates(base);  // (each wrestler's state for this update: state.cpp)
  UpdateActs(ctx, base);  // (the room acts under way: ended, timed out or let go - act.cpp)
  // (during a door scene nobody climbs, falls or sets off a room object: the leaver is in his act, the others are
  // held where they stood)
  const bool scene = DoorSceneActive();
  if (!scene) WallClimbs(ctx, base);  // (climbattr rooms: climbs from the touched wall - wallclimb.cpp)
  if (!scene) Sweeps(ctx, base);      // (a strike's root motion carried him through a wall: back in front - sweep.cpp)
  if (!scene) Falls(ctx, base);       // (nothing under him up high: he falls to the floor below - fall.cpp)
  UpdateAreaCam(ctx, base);           // (a move begun in an area with a fixed camera - areacam.cpp)
  AnywhereUpdate(ctx, base);          // (who comes next, and his camera - slobber_anywhere.cpp)
  Follow(ctx, base);                  // (the CPU's way to its opponent - follow.cpp)
  WaterEffects(ctx, base);  // (room 36: rings and spray about a man in the water - room35.cpp)
  UpdateFx(ctx, base);    // (effects: always-on rows, timed stops, the lights-out - fx.cpp)
  UpdateAudio(base);      // (music and room ambience - audio.cpp)
  PropSounds(ctx, base);  // (the room's objects' act sounds - objects.cpp)
  if (World() && !g_box_set) g_box_set = true, RoomBox(base, Cur());
  static uint32_t tour_step = 0;
  if (g_tour_now && World() && frame >= 360 && frame / 360 != tour_step && !Cur().doors.empty()) {
    tour_step = frame / 360;
    static std::map<int, size_t> next;
    size_t& n = next[Cur().number];
    GoThrough(ctx, base, Cur().doors[n++ % Cur().doors.size()], 0);
  }
  if (g_door_now && World() && !Cur().doors.empty()) {
    static bool done[2] = {};
    for (uint32_t i = 0; i < 2; ++i)
      if (!done[i] && frame >= (i ? 900u : 300u) && Rd32(base + kChars + 4 * i)) {
        done[i] = true;
        const Door& d = Cur().doors[0];
        ArriveAt(ctx, base, Rd32(base + kChars + 4 * i), d.x, d.y, d.z, d.eyaw + 3.14159265f, "door test");
        REXLOG_INFO("hctp: fighter {} put at door {} (test)", i, d.id);
      }
  }
  UpdateWorld(ctx, base);
  ArmedWalkSounds(ctx, base);
  HandWays(ctx, base);
  ArmedWalkHands(ctx, base);
  StancesUpdate(ctx, base);
  if (!DoorSceneActive()) HurtParts(ctx, base);
  WeaponThrows(ctx, base);
  BigDownMotion(ctx, base);
  BendUpdate(base);
  SetUp(ctx, base);
  if (const RoomGame* g = Cur().game; g && g->update && !WinnerSceneSeen()) g->update(ctx, base);  // (another game's room: hctp.h RoomGame)
  if (!DoorSceneActive()) Fighters(ctx, base);  // (a scene that started this update counts too)
  UpdateCycle(ctx, base);
  UpdateSteam(ctx, base);
  if (g_crate_now && frame >= 300 && frame < 400 && Cur().crate == 0)
    if (Prop* cr = FindKind("crate"); cr && Rd32(base + kChars + 4)) ShutIn(ctx, base, *cr, Rd32(base + kChars), Rd32(base + kChars + 4));
  UpdateCrate(ctx, base);
  if (g_cart_now && frame >= 300 && Cur().cycle == 0 && Cur().cycle_t == 0)
    if (Prop* sw = FindKind("switch")) PressSwitch(ctx, base, Rd32(base + kChars + 4), 1, *sw);
  if (g_puff_now && frame >= 300)
    if (Prop* p = FindKind("puff"); p && Rd32(base + kChars)) {
      const uint32_t f0 = Rd32(base + kChars);
      for (int rec : p->recs)
        MoveRec(ctx, base, rec, RdF(base + f0 + 288), RdF(base + f0 + 292) - 24.0f, RdF(base + f0 + 296), 0,
                float(frame) * 0.03f, 0);
    }
  HoldTest(ctx, base);  // (test aid SVR2011_TEST_HCTP_HOLD: hold.cpp)
  // (test aid SVR2011_TEST_HCTP_PICKUP=1: world.cpp's PickupTest at 300, once)
  static const bool pickup = std::getenv("SVR2011_TEST_HCTP_PICKUP") != nullptr;
  static bool picked_once = false;
  if (frame < 300) picked_once = false;
  // (not in a door scene or an arrival, and with fighter 0 on his feet: b12_doorsA, it pulled him out of door 202's
  // exit act at 300, 75 off mid-act)
  if (pickup && !picked_once && frame >= 300 && !DoorSceneActive() && !ArrivalActive() && OnFeet(State(0).pose))
    picked_once = true, PickupTest(ctx, base);
  // (test aid SVR2011_TEST_HCTP_WHIP=<prop name>: at 300 fighter 1 is sent into that prop as an Irish whip sends
  // him - put 25 in front of it (past every room trigger's reach, b8: a locker's 16 fired at once from 15) facing its
  // centre, in the whip run (act 59, +1287 set), then driven toward it at a whip run's pace each update (act 59
  // alone didn't carry him - b8_room32_*_whip) until a trigger takes him (an act other than the run / walk / stance) or 150 updates; the
  // prop's own trigger decides. Fighter 0 plays no whip of his own [G: act 800's pairing not used])
  static const char* whip = std::getenv("SVR2011_TEST_HCTP_WHIP");
  int& whip_t = g_whip_t;  // (-1 not yet, 0.. driving, 1000 done)
  static float whip_to[2], whip_yaw;
  if (frame < 300) whip_t = -1;
  if (whip && whip_t < 0 && frame >= 300 && Rd32(base + kChars + 4) && !DoorSceneActive() && !ArrivalActive())
    for (Prop& p : Cur().props) {
      if (p.name != whip) continue;
      whip_t = 0;
      const uint32_t f1 = Rd32(base + kChars + 4);
      const float cx = p.has_box ? (p.box[0] + p.box[1]) / 2 : p.x, cz = p.has_box ? (p.box[4] + p.box[5]) / 2 : p.z;
      const float hx = p.has_box ? (p.box[1] - p.box[0]) / 2 : 0.0f, hz = p.has_box ? (p.box[5] - p.box[4]) / 2 : 0.0f;
      float ux = RdF(base + f1 + 288) - cx, uz = RdF(base + f1 + 296) - cz;
      const float ul = std::sqrt(ux * ux + uz * uz);
      if (ul > 0.01f) ux /= ul, uz /= ul;
      else ux = 0, uz = 1;
      // (a side whose start is clear of the room's other props by 12 and inside its floor: the side he is on first,
      // then turned 45 degrees at a time - b11: the locker's start was against wall 430 and the whip broke it;
      // rack 440_12's was by a shower, 12686)
      const auto start = [&](float a, float* ox, float* oz) {
        const float vx = ux * same::cos(a) - uz * same::sin(a), vz = ux * same::sin(a) + uz * same::cos(a);
        const float r = 25.0f + std::fabs(vx) * hx + std::fabs(vz) * hz;
        *ox = cx + vx * r, *oz = cz + vz * r;
        const Room& rm = Cur();
        if (*ox < rm.area[0] + 5.0f || *ox > rm.area[1] - 5.0f || *oz < rm.area[2] + 5.0f || *oz > rm.area[3] - 5.0f) return false;
        for (const Prop& q : rm.props) {
          if (&q == &p || q.state != 0) continue;
          if (q.has_box && InBox(q, *ox, *oz, 12.0f)) return false;
          for (const auto& [id, b] : q.shapes)  // (its trigger shapes too: a rack or a shower has no box)
            if (*ox > b[0] - 12.0f && *ox < b[1] + 12.0f && *oz > b[4] - 12.0f && *oz < b[5] + 12.0f) return false;
        }
        return true;
      };
      float sx = 0, sz = 0;
      bool clear = false;
      for (int k = 0; k < 8 && !clear; ++k) clear = start(float((k + 1) / 2) * (k % 2 ? 0.785398f : -0.785398f), &sx, &sz);
      if (!clear) start(0.0f, &sx, &sz);
      const float sy = p.has_box ? p.box[3] : p.y;
      whip_to[0] = cx, whip_to[1] = cz, whip_yaw = YawToward(cx - sx, cz - sz);
      PlaceFighter(base, f1, sx, sy, sz, whip_yaw);
      if (TestJumpAct(ctx, base, f1, 59)) base[f1 + 1287] = 1;
      PlaceFighter(base, f1, sx, sy, sz, whip_yaw);
      const std::string t = fmt::format("whip test: fighter 0 whips fighter 1 into {} (from ({:.1f}, {:.1f}), act {}){}", p.name, sx,
                                        sz, Rd32(base + f1 + 212) & 0x7FFF, clear ? "" : " - no clear side");
      REXLOG_INFO("hctp: {}", t);
      UpdateLogNote(t);
      break;
    }
  if (whip_t >= 0 && whip_t < 1000)
    if (const uint32_t f1 = Rd32(base + kChars + 4)) {
      const uint32_t act = Rd32(base + f1 + 212) & 0x7FFF;
      const float x = RdF(base + f1 + 288), z = RdF(base + f1 + 296);
      const float dx = whip_to[0] - x, dz = whip_to[1] - z, d = std::sqrt(dx * dx + dz * dz);
      // (still running: the whip run, or its end into the walk family / stance with +1287 kept - whiprun)
      const bool running = act == 59 || (act >= 20500 && act <= 21499) || act == 1700;
      if (!running || ++whip_t > 150 || d < 1.0f) {
        UpdateLogNote(fmt::format("whip test: driving ends after {} updates - act {} at ({:.1f}, {:.1f})", whip_t, act, x, z));
        whip_t = 1000;
      } else {
        constexpr float kWhipPace = 0.9f;  // (a run's pace an update - r2_calib 0.78, b3 0.9)
        base[f1 + 1287] = 1;
        PlaceFighter(base, f1, x + dx / d * kWhipPace, RdF(base + f1 + 292), z + dz / d * kWhipPace, whip_yaw);
      }
    }
  if (g_props_now && frame >= 300)
    for (Prop& p : Cur().props)
      if ((p.kind == "throw" || p.kind == "stack" || p.kind == "drums") && p.state == 0) KnockOver(ctx, base, p, 0);
  // (=props in rooms 31-36: each car loses its door at 300, its bonnet at 420, is crushed at 540; the
  // equipment box jolts at 300; fighter 1 is electrocuted at 360 and thrown into the trailer at 600)
  // (room 31: fighter 0 - the test's pad - stands by the forklift at 1100, after the trailer slam)
  if (g_props_now && HctpRoom() == 31 && frame >= 1100 && frame < 1102)
    if (Prop* fl = FindKind("forklift"); fl && Rd32(base + kChars))
      PlaceFighter(base, Rd32(base + kChars), fl->x - 10.0f * same::cos(fl->ry), 0.0f, fl->z - 10.0f * same::sin(fl->ry), FighterYaw(fl->ry));
  if (g_fork_now && HctpRoom() == 31 && frame >= 300 && !g_fork.rider && g_fork.state == 0 && Rd32(base + kChars))
    if (Prop* fl = FindKind("forklift")) {
      static bool done = false;
      if (!done) {
        done = true;
        const uint32_t f0 = Rd32(base + kChars);
        const float x = fl->x - 10.0f * same::cos(fl->ry), z = fl->z - 10.0f * same::sin(fl->ry);
        PlaceFighter(base, f0, x, 0.0f, z, FighterYaw(fl->ry));
        ForkliftGetOn(ctx, base, *fl, f0, 0, x, z);
      }
    }
  // (room 33: fighter 0 - the test's pad - stands under the helicopter from 600 to 1200)
  if (g_props_now && HctpRoom() == 33 && frame >= 600 && frame < 1200 && !g_heli.rider && Rd32(base + kChars)) {
    float hx, hy, hz, hyaw;
    if (HeliPos(&hx, &hy, &hz, &hyaw)) PlaceFighter(base, Rd32(base + kChars), hx, 0.0f, hz, 0.0f);
  }
  if (g_props_now && HctpRoom() == 33 && frame >= 420 && frame < 422 && !g_poles.empty() && Rd32(base + kChars + 4)) {
    const uint32_t f1 = Rd32(base + kChars + 4);
    PlaceFighter(base, f1, g_poles[0].x, 0.0f, g_poles[0].z + 6.0f, 3.14159265f);
    PoleClimb(ctx, base, f1, 1, g_poles[0].x, 0.0f, g_poles[0].z + 6.0f);
  }
  if (g_props_now && HctpRoom() != 30 && Rd32(base + kChars + 4)) {
    const uint32_t f1 = Rd32(base + kChars + 4);
    const auto at = [frame](uint32_t n) { return frame >= n && frame < n + 2; };
    for (Prop& p : Cur().props) {
      if (p.kind == "car" && (at(300) || at(420)))
        p.cooldown = 0, CarHit(ctx, base, p, f1, 1, 0, 0, 0, false, frame < 400 ? 1 : 2);
      if (p.kind == "car" && at(540)) CarCrush(ctx, base, p, 1);
      if (p.kind == "repeat" && at(300)) RepeatHit(ctx, base, p, f1, 1);
      if (p.kind == "power" && at(360)) PowerHit(ctx, base, p, f1, 1);
      if (p.kind == "hammer" && at(600)) HammerThrow(ctx, base, p, Rd32(base + kChars), f1, RdF(base + f1 + 296));
      // (room 32: a rack 300, the sandbag 300, the wall 420 / 480 (and the TV), a locker 600, the toilet
      // 1100, a shower 1700)
      if (p.kind == "rack" && at(300) && p.hid == 467) RackHit(ctx, base, p, f1, 1);
      if (p.kind == "sandbag" && at(300)) SandbagHit(ctx, base, p, Rd32(base + kChars), 6.0f);
      // (fighter 0 - the test's pad - on the first treadmill at 800: the script mashes A)
      if (p.kind == "treadmill" && at(800) && &p == FindKind("treadmill") && Rd32(base + kChars))
        TreadmillOn(ctx, base, p, Rd32(base + kChars), 0);
      if (p.kind == "brokenwall" && (at(420) || at(480))) p.cooldown = 0, WallHit(ctx, base, p, 0, 1);
      if (p.kind == "locker" && at(600) && &p == FindKind("locker")) LockerHit(ctx, base, p, f1, 1);
      if (p.kind == "toilet" && at(1100)) ToiletHit(ctx, base, p, f1, 1);
      if (p.kind == "shower" && at(1700) && &p == FindKind("shower")) ShowerHit(ctx, base, p, f1, 1);
      // (rooms 35 / 36: fighter 1 climbs the first lion at 300; the fountain throw at 1100)
      if (p.kind == "lion" && at(300) && &p == FindKind("lion") && !p.who) {
        StartAct(ctx, base, f1, {.key = RoomKey(Param(p, 3)), .coll = Coll::Pass}, "climbs a lion (test)");
        PlaceFighter(base, f1, p.x, p.y, p.z, FighterYaw(p.ry));
        p.who = f1, p.timer = 0;
        REXLOG_INFO("hctp: fighter 1 climbs {} (test)", p.name);
      }
      if (p.kind == "fountainthrow" && at(1100) && &p == FindKind("fountainthrow") && p.has_zone) {
        // (both by the basin first: the throw wants its thrower within 60)
        const float cx = (p.zone[0] + p.zone[1]) / 2, cz = (p.zone[4] + p.zone[5]) / 2;
        PlaceFighter(base, f1, cx, 0.0f, cz + 20.0f, 0.0f);
        if (const uint32_t f0 = Rd32(base + kChars)) PlaceFighter(base, f0, cx, 0.0f, cz + 34.0f, 3.14159265f);
        FountainThrow(ctx, base, p, Rd32(base + kChars), f1, cx, cz + 24.0f, 0.0f, -1.0f);
      }
      // (room 33: fighter 1 goes through the first shop window at 300, climbs the first pole at 420)
      if (p.kind == "window" && at(300) && &p == FindKind("window")) WindowHit(ctx, base, p, f1, 1);
    }
  }
  if (g_steam_now && frame >= 300 && frame < 302)
    for (Prop& p : Cur().props)
      if (p.kind == "valve" && p.state == 0) TurnValve(ctx, base, 0, -1, p);
  if (g_roof_now && frame >= 300 &&
      std::any_of(Cur().props.begin(), Cur().props.end(), [](const Prop& p) { return p.kind == "roof" && !p.state; }))
    BreakRoof(ctx, base);
  DropIn(base);
  for (Prop& p : Cur().props) {
    if (p.kind == "stack" || p.kind == "throw" || p.kind == "drums") UpdateFall(ctx, base, p);
    if (p.kind == "wall") UpdateWall(ctx, base, p);
    if (p.cooldown > 0 && p.kind != "wall" && p.kind != "valve") --p.cooldown;
  }
  UpdateLater(ctx, base);
  UpdateRoom26(ctx, base);
  UpdateMoveCar(ctx, base);
  UpdateRoom32(ctx, base);
  UpdateRoom33(ctx, base);
  UpdateForklift(ctx, base);
  UpdateRides(ctx, base);
  UpdateHeli(ctx, base);
  UpdateSeeThrough(ctx, base);
  MovingSolids(ctx, base);  // (the cart, the forklift, the taxis push wrestlers out of where they are now - moving.cpp)
  LightMen(base);
  UpdateShake();
  UpdateTitleMark(ctx, base);
  UpdateLogFighters(base, frame, [base](int i, uint32_t f) {
    // (fade: the door / lights-out overlay's black, 0..1 - the dbg shots don't hold the overlay)
    return StateLogFields(base, i, f) + ActLogFields(i) + LimbLogFields(base, f) + fmt::format(" fade={:.2f}", std::max(g_fade.load(), g_dim.load()));
  });  // (test aid: after this update)
  NoteStates(base);  // (what "the last update" is for the next one)
}


bool hctp::RoomLoad(PPCContext& ctx, uint8_t* base) {
  const int row = RoomRow();
  if (HctpRoomMatch() || row < 0) return false;
  if (g_woken) RoomSleep(ctx, base);
  g_ring_stage = 0;
  if (!StartRooms(ctx, base, BackstageRows()[size_t(row)], false)) return false;
  g_ring_stage = Rd32(base + kStage), g_woken = g_trip_places = false;
  g_bell = true;  // (no bell in here: RoomWake starts what a room's own match starts then)
  Cur().last_frame = Rd32(base + kMatchFrames);
  REXLOG_INFO("hctp: the rooms are loaded with a ring match (stage {:08X}), asleep", g_ring_stage);
  return g_ring_stage != 0;
}

// A world frame's start (frame_rate.cpp, before the game's update): the held placements.
void HctpBeforeFrame(uint8_t* base) {
  StraightStick(base);  // (three of the game's cameras write it themselves as they draw; before the return below: backstage from a ring match too)
  // (nothing outside an HCTP row's match: a held slot from the last match must not write into the next
  // one's wrestlers - they are other objects then)
  if (!HctpRoomActive() || !Cur().loaded || !HctpArenaLive(base)) {
    for (Held& h : g_held) h = {};
    return;
  }
  for (Held& h : g_held)
    if (h.frames > 0 && h.f && !(g_match_paused && Cur().game)) {
      PlaceBody(base, h.f, h.x, h.y, h.z, h.yaw);
      h.put = true;
    }
  // (an arrival's first 20 updates: where each arriving wrestler starts the frame, after the held placing - the
  // coll lines then show him after the game's act update and pose, before / after the collision manager; the
  // 'rebase:' notes the act start's re-base)
  if (const int au = ArrivalUpdates(); au >= 0 && au <= 20 && UpdateLogOn())
    for (int i = 0; i < 8; ++i)
      if (const uint32_t f = Rd32(base + kChars + 4 * uint32_t(i)); f) {
        float sx, sy, sz;
        if (!ArrivalSpot(f, &sx, &sy, &sz)) continue;
        const uint32_t body = Rd32(base + f + 304);
        UpdateLogNote(fmt::format("frame start: fighter {} at ({:.1f}, {:.1f}) body ({:.1f}, {:.1f}) act {} - spot ({:.1f}, {:.1f})",
                                  i, RdF(base + f + 288), RdF(base + f + 296), body ? RdF(base + body) : 0.0f,
                                  body ? RdF(base + body + 8) : 0.0f, Rd32(base + f + 212) & 0x7FFF, sx, sz));
      }
  DoorSceneBeforeFrame(base);  // (a door scene: every pad stopped - doorscene.cpp)
  // (test aid SVR2011_TEST_HCTP_IDLE1=1: wrestler 1 stands. Clearing his input wasn't enough - his CPU walks and
  // grapples by its own way [C b9_doorsB / C]: so on his feet he is held where he stood (a new place once he is more
  // than 10 from it - a door, a throw), his input cleared too; world.cpp keeps him out of the walk-in door rule and
  // room30.cpp vetoes his hits and grabs. He still goes through doors with the others)
  // (=3: all but wrestler 0)
  for (uint32_t i = 1; i < 8; ++i)
    if (const uint32_t f1 = IdleMan(i) ? Rd32(base + kChars + 4 * i) : 0) {
      if (const uint32_t input = svr2011::FighterInput(f1))
        Wr32(base + input + 48, 0), Wr32(base + input + 52, 0), Wr32(base + input + 56, 0xFFFFFFFFu);
      static uint32_t homes_f[8] = {};
      static float homes[8][4];
      uint32_t& home_f = homes_f[i];
      float* const home = homes[i];
      const uint32_t act = Rd32(base + f1 + 212) & 0x7FFF;
      const bool afoot = ((act >= 20500 && act <= 21499) || act == 1700) && !Rd32(base + f1 + 96);  // (21000 up: a hold's loop, somebody has him)
      const float x = RdF(base + f1 + 288), y = RdF(base + f1 + 292), z = RdF(base + f1 + 296);
      // (nor aboard SYM's moving train: held on his spot he stood still while it drove on under him [m4_tour2i u 26992-27060])
      if (g_idle1_free || !afoot || ArrivalActive() || DoorSceneActive() || (i == 1 && g_whip_t >= 0 && g_whip_t < 1000) || svr2011::sym::OnTrain(f1)) {
        home_f = 0;
      } else if (home_f != f1 || (x - home[0]) * (x - home[0]) + (z - home[2]) * (z - home[2]) > 10.0f * 10.0f) {
        home_f = f1, home[0] = x, home[1] = y, home[2] = z, home[3] = RdF(base + f1 + 276);
      } else {
        PlaceBody(base, f1, home[0], home[1], home[2], home[3]);
      }
    }
  // (test aid SVR2011_TEST_HCTP_PARK1=x,z: wrestler 1 held there - walks and collisions with nobody attacking)
  static const char* park = std::getenv("SVR2011_TEST_HCTP_PARK1");
  float px = 0, pz = 0;
  if (park && !g_park_off && std::sscanf(park, "%f,%f", &px, &pz) == 2)
    if (const uint32_t f1 = Rd32(base + 0x82E3CC50 + 4)) {
      const uint32_t m1 = Rd32(base + f1 + 212);
      if (m1 < kSvrAct + 100 || m1 >= kSvrAct + 200) PlaceBody(base, f1, px, 0.0f, pz, 0.0f);
    }
}

void HctpWorldVisibility(PPCContext& ctx, uint8_t* base) {
  // (test aid SVR2011_TEST_HCTP_NOVIS=1 / models / objects: the stock visibility only, for all or that part)
  static const char* off = std::getenv("SVR2011_TEST_HCTP_NOVIS");
  static const bool no_models = off && std::strcmp(off, "objects") != 0, no_objects = off && std::strcmp(off, "models") != 0;
  if (!HctpRoomMatch() || !Cur().loaded || !Rd32(base + kGimmickMgr)) return;  // (a ring match: backstage_access.cpp shows and hides)
  BehindDoors(ctx, base);  // (hidden again once the scene is over, after a restart too)
  if (no_models && no_objects) return;
  const auto saved = ctx;
  // (one room on its own: nothing of other rooms to hide, but what ShowRec hid stays hidden here too - the gym wall's
  // cracked and broken pieces were drawn over the whole one [C build 30 a32a, a32b])
  if (!World()) {
    for (const auto& [rec, shown] : Cur().rec_shown)
      if (const uint32_t e = !shown && !no_objects ? Element(ctx, base, rec) : 0)
        for (uint32_t at : {100u, 104u})
          if (const uint32_t obj = Rd32(base + e + at)) {
            ctx.r3.u64 = obj, ctx.r4.u64 = 0;
            sub_824B4198(ctx, base);
          }
    ctx = saved;
    return;
  }
  const auto models = [&](uint32_t lo, uint32_t hi, bool show) {
    ctx.r3.u64 = lo, ctx.r4.u64 = hi, ctx.r5.u64 = show ? 1 : 0;
    sub_8252FF40(ctx, base);
  };
  if (!no_models) {
    int last = 199;  // (an eleventh room has 200 to 219)
    for (const Room& r : g_rooms) last = std::max(last, r.model_hi);
    models(0, uint32_t(std::min(last, 398)), false);
    models(uint32_t(Cur().model_lo), uint32_t(Cur().model_hi), true);
  }
  // (objects: the stock update shows / hides id ranges by its own rooms - the current room's are
  // as ShowRec left them, the others' hidden)
  for (size_t k = 0; k < g_rooms.size() && !no_objects; ++k)
    for (const Prop& p : g_rooms[k].props) {
      if (k != g_cur && p.kind == "weaponshadow") continue;  // (the same records in every room: the shadows under weapons)
      for (int rec : p.recs) {
        bool show = k == g_cur;
        if (show)
          if (const auto it = Cur().rec_shown.find(rec); it != Cur().rec_shown.end()) show = it->second;
        const uint32_t e = Element(ctx, base, rec);
        if (!e) continue;
        for (uint32_t at : {100u, 104u})
          if (const uint32_t obj = Rd32(base + e + at)) {
            ctx.r3.u64 = obj, ctx.r4.u64 = show ? 1 : 0;
            sub_824B4198(ctx, base);
          }
      }
    }
  ctx = saved;
}

}  // namespace svr2011
