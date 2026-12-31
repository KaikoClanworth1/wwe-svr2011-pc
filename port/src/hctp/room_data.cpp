// HCTP rooms: the room data (the mod's hctp.txt), the room's random numbers and its first-frame setup.
#include "hctp/arena_gate.h"
#include "hctp/hctp.h"
#include "sym/sym.h"
#include "weapon_mods.h"

#include <fmt/ranges.h>

#include <set>

namespace svr2011::hctp {

// 'blow act head body arms legs': what 2011's act takes, in the numbers of the room's own game (the converter reads them from its disc). One list for the
// file. A line that isn't four whole numbers, 0 to 31 and not all 0, for an act 3000 to 3999 or 660 (a man grabbed in the air: lying.cpp), is refused.
static std::map<uint32_t, uint32_t> g_blows;
static int g_blows_refused = 0;
static void BlowLineRead(std::istream& ls) {
  int act = 0, n[4] = {};
  std::string more;
  ls >> act >> n[0] >> n[1] >> n[2] >> n[3];
  const bool bad = !ls || ls >> more || (act != 660 && (act < 3000 || act > 3999)) || std::any_of(n, n + 4, [](int v) { return v < 0 || v > 31; }) || !(n[0] | n[1] | n[2] | n[3]);
  if (bad) {
    if (g_blows_refused++ < 5) REXLOG_WARN("hctp: a blow line refused (act {}): four whole numbers 0 to 31, not all 0, for an act 3000 to 3999 or 660", act);
    return;
  }
  g_blows[uint32_t(act)] = uint32_t(n[0]) << 27 | uint32_t(n[1]) << 22 | uint32_t(n[2]) << 17 | uint32_t(n[3]) << 12;
}
// 'comreverse state level blow grapple armed special': the base of a computer man's chance to press for a reversal, from the room's own game's disc (reversal.cpp).
// One table for the set: all 16 lines right, or none counts.
static int g_com_reverse[4][4][4];
static uint32_t g_com_reverse_seen = 0;
static bool g_com_reverse_bad = false;
static void ComReverseLineRead(std::istream& ls) {
  int state = -1, level = -1, n[4] = {};
  std::string more;
  ls >> state >> level >> n[0] >> n[1] >> n[2] >> n[3];
  if (!ls || ls >> more || state < 0 || state > 3 || level < 0 || level > 3 || std::any_of(n, n + 4, [](int v) { return v < -100 || v > 100; }) ||
      (g_com_reverse_seen >> (4 * state + level) & 1)) {
    if (!g_com_reverse_bad) REXLOG_WARN("hctp: a comreverse line refused (state {}, level {}): the computer reverses as in 2011", state, level);
    g_com_reverse_bad = true;
    return;
  }
  std::copy(n, n + 4, g_com_reverse[state][level]);
  g_com_reverse_seen |= 1u << (4 * state + level);
}
const int* ComReverseLine(int state, int level) {
  return g_com_reverse_seen == 0xFFFFu && !g_com_reverse_bad ? g_com_reverse[std::clamp(state, 0, 3)][std::clamp(level, 0, 3)] : nullptr;
}
uint32_t BlowLine(uint32_t act) {
  const auto it = g_blows.find(act);
  return it == g_blows.end() ? 0 : it->second;
}

// A weapon in a line: a stock model's number, or one of HCTP's own by its mod's folder (0: not there).
static int WeaponNamed(const std::string& s) {
  if (!s.empty() && std::isdigit(uint8_t(s[0]))) return std::atoi(s.c_str());
  const int id = WeaponModId(s);
  if (!id) REXLOG_WARN("hctp: weapon '{}' isn't in Mods/Backstage/_hctp_weapons - left out", s);
  return id;
}

// (at most n lines a second per site)
bool Allow(int& budget, std::chrono::steady_clock::time_point& t0, int n) {
  const auto now = std::chrono::steady_clock::now();
  if (now - t0 > std::chrono::seconds(1)) {
    t0 = now;
    budget = n;
  }
  return budget-- > 0;
}

bool HctpRoomMatch() {
  const int r = svr2011::g_active_row;
  return r >= 0 && size_t(r) < svr2011::BackstageRows().size() && svr2011::BackstageRows()[size_t(r)].hctp > 0;
}
bool HctpRoomLoaded() { return HctpRoomMatch() || svr2011::BackstageRoomRow() >= 0; }
bool HctpRoomActive() { return HctpRoomMatch() || svr2011::BackstageRoomAwake(); }
bool RoomMan(const uint8_t* base, uint32_t man) {
  if (HctpRoomMatch()) return !AnywhereUnseen(base, man);
  if (!man || !svr2011::BackstageRoomAwake() || svr2011::BackstageAccessHolds(base, man)) return false;
  // (Arriving: the game may put him back where he was for an update, until the arrival holds; SYM's 123: the train goes past the line)
  return svr2011::AccessRoomPlace(RdF(base + man + 288), RdF(base + man + 296)) || Arriving(man) || svr2011::sym::OnTrain(man);
}
int StageModel(int own) { return HctpRoomMatch() ? own : svr2011::BackstageRoomModel(own); }
bool RoomNumbers() {
  constexpr bool kInRingMatchToo = false;
  return HctpRoomMatch() || (kInRingMatchToo && HctpRoomActive());
}
int RoomRow() { return HctpRoomMatch() ? svr2011::g_active_row : svr2011::BackstageRoomRow(); }

// Offline always from 1 (a match played again from its inputs draws the same); online from the session's number, which both sides have, so
// that not every session's taxis come the same way.
static bool g_room_online = false;
bool RoomMatchOnline() { return g_room_online; }
void StartRoomRand() {
  const svr2011::P2PLobby lobby = svr2011::P2PMatchLobby();
  g_room_online = lobby.in;
  g_room_rng = lobby.in ? uint32_t(lobby.session ^ lobby.session >> 32) | 1u : 1u;
  REXLOG_INFO("hctp: the rooms' random row starts from {}", g_room_rng);
}

int RoomRand() {
  g_room_rng = g_room_rng * 1103515245u + 12345u;
  return int((g_room_rng >> 16) & 0x7FFF);
}
int HctpRoom() {
  if (!HctpRoomActive()) return 0;
  return World() ? Cur().number : svr2011::BackstageRows()[size_t(RoomRow())].hctp;
}

static std::vector<const RoomGame*>& RoomGames() {
  static std::vector<const RoomGame*> all;
  return all;
}
void RegisterRoomGame(const RoomGame* g) { RoomGames().push_back(g); }
void RoomGamesFresh(PPCContext& ctx, uint8_t* base) {
  for (const RoomGame* g : RoomGames())
    if (g->fresh) g->fresh(ctx, base, -1);
}
void ForgetRoomGames() {
  for (const RoomGame* g : RoomGames())
    if (g->forget) g->forget();
}

static std::vector<int> Ints(const std::string& s) {
  std::vector<int> out;
  size_t at = 0;
  while (at < s.size()) {
    const size_t end = std::min(s.find(',', at), s.size());
    out.push_back(std::atoi(s.substr(at, end - at).c_str()));
    at = end + 1;
  }
  return out;
}

// The climbable cage panels of the current room.
void ClimbAttrs() {
  std::fill(std::begin(g_climb_attr), std::end(g_climb_attr), false);
  for (const Prop& p : Cur().props)
    if (p.kind == "wall") g_climb_attr[p.attr] = true;
}

bool LoadRoom(const std::string& dir, int start) {
  g_rooms.assign(1, Room{});
  ForgetRoomGames();
  g_cam_params.clear();
  g_men_lights.clear();
  ForgetLight();
  ForgetTitleMark();
  g_cur = 0;
  Cur().dir = dir;
  g_climb_from_walls = false, g_com_rides = true;
  g_blows.clear(), g_blows_refused = 0;
  g_com_reverse_seen = 0, g_com_reverse_bad = false;
  bool first_room = true;
  std::ifstream in(std::filesystem::path(dir) / "hctp.txt");
  if (!in) {
    REXLOG_WARN("hctp: no hctp.txt in {}", dir);
    return false;
  }
  // (the room the row starts in is the first: its lines, down to the next 'room', go before the first 'room' as they are read, so that
  // whoever keeps things by a room's place - SYM's props, lights, glass - has them right from the start)
  std::vector<std::string> lines;
  std::vector<std::pair<size_t, int>> rooms;  // (where each begins, its number)
  for (std::string l; std::getline(in, l);) {
    std::istringstream ls(l);
    int number = 0;
    if (std::string what; ls >> what && what == "room" && ls >> number) rooms.push_back({lines.size(), number});
    lines.push_back(std::move(l));
  }
  if (rooms.size() > 1 && start > 0 && rooms[0].second != start) {
    const auto at = std::find_if(rooms.begin(), rooms.end(), [&](const auto& r) { return r.second == start; });
    if (at == rooms.end()) {
      REXLOG_WARN("hctp: no room {} in {}: it starts in room {}", start, dir, rooms[0].second);
    } else {
      const auto line_at = [&](size_t n) { return lines.begin() + std::ptrdiff_t(n); };
      std::rotate(line_at(rooms[0].first), line_at(at->first), at + 1 == rooms.end() ? lines.end() : line_at((at + 1)->first));
    }
  }
  for (const std::string& line : lines) {
    std::istringstream ls(line);
    std::string what;
    ls >> what;
    if (what == "room") {  // (world: a new room starts)
      if (!first_room) g_rooms.push_back(Room{}), g_cur = g_rooms.size() - 1, Cur().dir = dir;
      first_room = false;
      Room& r = Cur();
      ls >> r.number >> r.model_lo >> r.model_hi >> r.obj_lo >> r.obj_hi >> r.obj_act >> r.area[0] >> r.area[1] >>
          r.area[2] >> r.area[3] >> r.tri_lo >> r.tri_hi >> r.spot_lo >> r.spot_hi;
    } else if (what == "cam") {  // (the room's camera numbers: camera.cpp)
      int room = 0;
      ls >> room;
      CamParams c;
      c.from_line = true;
      std::string kv;
      while (ls >> kv) {
        const auto eq = kv.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = kv.substr(0, eq), val = kv.substr(eq + 1);
        float a = 0, b = 0;
        const int n = std::sscanf(val.c_str(), "%f,%f", &a, &b);
        if (n < 1) continue;
        if (key == "yaw") c.yaw = a;
        if (key == "pitch") c.pitch = a;  // (its first number: normal play)
        if (key == "dist" && n == 2) c.dmin = a, c.dmax = b;
        if (key == "k") c.k = a;
        if (key == "slow") c.slow = a != 0;
        if (key == "pad") c.pad = a;
        if (key == "solo") c.solo = a;
        if (key == "ease") c.ease = a;
        if (key == "fit") c.fit = a != 0;
        if (key == "zero" && n == 2) c.zero[0] = a, c.zero[1] = b, c.has_zero = true;
        if (key == "pivot") c.turns = std::sscanf(val.c_str(), "%f,%f,%f", &c.pivot[0], &c.pivot[1], &c.pivot[2]) == 3;
      }
      g_cam_params[room] = c;
    } else if (what == "light") {  // (HCTP's light on the wrestlers: light.cpp)
      ReadLight(ls);
    } else if (what == "titlemark") {  // (one for all rooms: objects.cpp)
      ReadTitleMark(ls);
    } else if (what == "show") {  // (its changes in play: light.cpp)
      ReadShow(ls);
    } else if (what == "spawn") {
      std::array<float, 5> w{};
      std::string what_one;
      ls >> what_one >> w[1] >> w[2] >> w[3];
      if (!(ls >> w[4])) w[4] = 0.0f;
      w[0] = float(WeaponNamed(what_one));
      if (w[0] > 0) {
        ls.clear();  // (the turn may be left out)
        std::string few;
        if (ls >> few && few == "h") Cur().spawns_few.push_back(Cur().spawns.size());
        Cur().spawns.push_back(w);
      }
    } else if (what == "door") {
      Door d;
      ls >> d.id >> d.to >> d.x >> d.y >> d.z;
      if (line.find(';') != std::string::npos) {  // (a gate: act, way out, 8 'x,z' spots, way in)
        std::string spots;
        ls >> d.act >> d.oyaw >> spots >> d.eyaw;
        std::istringstream ss(spots);
        std::array<float, 2> s{};
        char c = 0;
        while (ss >> s[0] >> c >> s[1]) {
          d.spots.push_back(s);
          ss >> c;  // (';')
        }
        if (!d.spots.empty()) d.ex = d.spots[0][0], d.ez = d.spots[0][1];
        // (the door scene's fields, newer lines: leaf prop or '-', its key, fade at, fade frames, black at)
        std::string leaf;
        if (ls >> leaf >> d.leaf_key >> d.fade_at >> d.fade_frames >> d.black_at) {
          d.leaf = leaf == "-" ? "" : leaf;
        } else {
          d.leaf.clear(), d.leaf_key = 0, d.fade_at = -1, d.fade_frames = 0, d.black_at = 0;
        }
      } else {
        ls >> d.ex >> d.ez >> d.eyaw;
      }
      Cur().doors.push_back(d);
    } else if (what == "prop") {
      Prop p;
      int attr = 0;
      ls >> p.name >> p.hid >> p.kind >> attr >> p.x >> p.y >> p.z >> p.ry;
      p.attr = uint8_t(attr);
      std::string kv;
      while (ls >> kv) {
        if (kv.rfind("recs=", 0) == 0) p.recs = Ints(kv.substr(5));
        if (kv.rfind("tris=", 0) == 0) p.tris = Ints(kv.substr(5));
        if (kv.rfind("still=", 0) == 0) p.still = Ints(kv.substr(6));
        if (kv == "off=1") p.off = true;
        if (kv.rfind("mry=", 0) == 0) p.has_mry = std::sscanf(kv.c_str() + 4, "%f", &p.mry) == 1;
        if (kv.rfind("zone=", 0) == 0)
          p.has_zone = std::sscanf(kv.c_str() + 5, "%f,%f,%f,%f,%f,%f", &p.zone[0], &p.zone[1], &p.zone[2],
                                   &p.zone[3], &p.zone[4], &p.zone[5]) == 6;
        if (kv.rfind("box=", 0) == 0)
          p.has_box = std::sscanf(kv.c_str() + 4, "%f,%f,%f,%f,%f,%f", &p.box[0], &p.box[1], &p.box[2], &p.box[3],
                                  &p.box[4], &p.box[5]) == 6;
        if (kv.rfind("p=", 0) == 0) {
          std::istringstream ps(kv.substr(2));
          std::string v;
          while (std::getline(ps, v, ',')) p.params.push_back(float(std::atof(v.c_str())));
        }
        if (kv.rfind("m=", 0) == 0) p.models = Ints(kv.substr(2));
        if (kv.rfind("blend=", 0) == 0) {
          std::istringstream bs(kv.substr(6));
          std::string v;
          while (std::getline(bs, v, ',')) {
            int model = 0, mode = 0;
            if (std::sscanf(v.c_str(), "%d:%d", &model, &mode) == 2 && (mode == 0 || mode == 1)) p.blend.emplace_back(model, mode);
            else REXLOG_WARN("hctp: {}: blend={} not read (<model>:<0 or 1>)", p.name, v);
          }
        }
        if (kv.size() > 2 && kv[0] == 'h' && std::isdigit(uint8_t(kv[1]))) {
          std::array<float, 6> b{};
          const int id = std::atoi(kv.c_str() + 1);
          const size_t eq = kv.find('=');
          if (eq != std::string::npos && std::sscanf(kv.c_str() + eq + 1, "%f,%f,%f,%f,%f,%f", &b[0], &b[1], &b[2],
                                                     &b[3], &b[4], &b[5]) == 6)
            p.shapes[id] = b;
        }
      }
      // (a vehicle that is driven: the box is where it was parked, for sym/vehicles.cpp to measure it by; nobody else is to find it there)
      if (p.kind == "sym" && p.name.rfind("veh_", 0) == 0) p.has_box = false;
      Cur().props.push_back(std::move(p));
    } else if (what == "weapon_slots") {
      for (std::string s; ls >> s;) Cur().weapon_slots += s[0];
    } else if (what == "weapon_spheres") {
      std::string which;
      ls >> which;
      const int id = WeaponNamed(which);
      for (std::array<float, 4> b{}; ls >> b[0] >> b[1] >> b[2] >> b[3];)
        if (id > 0) Cur().weapon_balls[id].push_back(b);
    } else if (what == "weapon_rest") {
      std::string which;
      float under = NAN;
      ls >> which >> under;
      const int id = WeaponNamed(which);
      if (!ls || !(std::fabs(under) <= 5.0f)) REXLOG_WARN("hctp: weapon_rest {} not read (<folder> <y, -5 to 5>)", which);
      else if (id > 0) Cur().weapon_rest[id] = under;
    } else if (what == "stand_way") {  // (from 0 0 0 0 at the round's start to its last frame; straight between the points)
      std::string which;
      ls >> which;
      const int id = WeaponNamed(which);
      std::vector<std::array<float, 4>> way;
      bool good = true;
      for (std::array<float, 4> b{}; ls >> b[0] >> b[1] >> b[2] >> b[3]; way.push_back(b)) {
        good &= way.empty() ? b == std::array<float, 4>{} : b[0] > way.back()[0];
        good &= b[0] <= 2000.0f && std::fabs(b[1]) <= 60.0f && std::fabs(b[2]) <= 60.0f && std::fabs(b[3]) <= 360.0f;
      }
      if (!good || way.size() < 2 || way.size() > 64 || !ls.eof()) REXLOG_WARN("hctp: stand_way {} not read (<folder>, then <frame> <x> <z> <degrees> from 0 0 0 0 on)", which);
      else if (id > 0) Cur().stand_ways[id] = std::move(way);
    } else if (what == "weapon_shadow") {
      std::string which;
      std::array<float, 7> b{};
      ls >> which;
      for (float& v : b) ls >> v;
      const int id = WeaponNamed(which);
      if (!ls || b[0] < 0.1f || b[0] > 100.0f) REXLOG_WARN("hctp: weapon_shadow {} not read (<folder> <size> <x y z> <x y z>)", which);
      else if (id > 0) Cur().weapon_blobs[id] = b;
    } else if (what == "weapon") {
      WeaponSpot w{};
      std::string which;
      ls >> w.hid >> which >> w.x >> w.y >> w.z;
      if (!(ls >> w.yaw)) w.yaw = 0.0f;
      w.model = WeaponNamed(which);
      w.own = !which.empty() && !std::isdigit(uint8_t(which[0]));
      if (w.model > 0) Cur().weapons.push_back(w);
    } else if (what == "steam") {
      Steam st;
      ls >> st.pid >> st.valve >> st.x >> st.y >> st.z >> st.dx >> st.dz >> st.len >> st.hw >> st.hh;
      Cur().steam.push_back(st);
    } else if (what == "heli") {
      std::array<float, 5> k{};
      ls >> k[0] >> k[1] >> k[2] >> k[3] >> k[4];
      Cur().heli.push_back(k);
    } else if (what == "pole") {
      int id = 0;
      std::array<float, 3> q{};
      ls >> id >> q[0] >> q[1] >> q[2];
      Cur().poles.push_back(q);
    } else if (what == "fx") {  // (a placed HCTP emitter's 2011 effect)
      FxSpot s;
      int always = 0;
      ls >> s.row >> s.slot >> s.id >> s.x >> s.y >> s.z >> s.yaw >> always;
      s.always = always != 0;
      if (ls) Cur().fx.push_back(s);
    } else if (what == "lamp") {
      Lamp l;
      if (ls >> l.hid >> l.model >> l.rest >> l.run) Cur().lamps.push_back(l);
    } else if (what == "stagefade") {
      StageFade s;
      if (ls >> s.model >> s.x0 >> s.x1 >> s.z0 >> s.z1 >> s.alpha) Cur().stagefades.push_back(s);
    } else if (what == "sound") {  // (one of the mod's own sounds)
      int se = 0;
      std::string wav;
      if (ls >> se >> wav) Cur().sounds[se] = wav;
    } else if (what == "doorcam") {  // (a door shot: id, from frame, eye, target or @0, fov)
      DoorCam c;
      std::string tx;
      ls >> c.door >> c.from >> c.eye[0] >> c.eye[1] >> c.eye[2] >> tx;
      if (tx == "@0") {
        c.follow = true;
        ls >> c.fov;
      } else {
        c.target[0] = float(std::atof(tx.c_str()));
        ls >> c.target[1] >> c.target[2] >> c.fov;
      }
      if (ls) Cur().doorcams.push_back(c);
    } else if (what == "doorpath") {  // (one place of a door's moving shot: id, act frame, eye, target, fov, camera)
      DoorCam c;
      ls >> c.door >> c.from >> c.eye[0] >> c.eye[1] >> c.eye[2] >> c.target[0] >> c.target[1] >> c.target[2] >> c.fov;
      if (ls) {
        if (!(ls >> c.cam)) c.cam = 0;
        Cur().doorpaths.push_back(c);
      }
    } else if (what == "behind") {  // (doorscene.cpp BehindDoors)
      for (int model = -1; ls >> model;)
        if (model >= 0 && model < 399) Cur().behind.push_back(model);
    } else if (what == "areacam") {  // (an area with its own fixed camera: areacam.cpp)
      AreaCam a;
      ls >> a.at[0] >> a.at[1] >> a.at[2] >> a.r;
      for (std::array<float, 3> e; ls >> e[0] >> e[1] >> e[2];) a.eyes.push_back(e);
      if (a.r > 0 && !a.eyes.empty()) Cur().areacams.push_back(std::move(a));
    } else if (what == "climbattr") {  // (the collision carries HCTP's attribute bytes: climbs from walls, no T22)
      int on = 0;
      ls >> on;
      g_climb_from_walls = on != 0;
    } else if (what == "whipdir") {
      WhipFloor w;
      ls >> w.way >> w.y;
      for (float& v : w.at) ls >> v;
      if (ls && w.way >= 247 && w.way <= 255) Cur().whip_floors.push_back(w);
    } else if (what == "comarea") {
      ComAreaLineRead(ls);
    } else if (what == "blow") {
      BlowLineRead(ls);
    } else if (what == "comreverse") {
      ComReverseLineRead(ls);
    } else if (what == "comrides") {
      int on = 1;
      ls >> on;
      g_com_rides = on != 0;
    } else if (what == "key") {
      uint32_t k = 0;
      int n = 0;
      ls >> k >> n;
      Cur().frames[k] = n;
    } else if (what == "name") {
      std::getline(ls >> std::ws, Cur().name);
      while (!Cur().name.empty() && uint8_t(Cur().name.back()) <= ' ') Cur().name.pop_back();
    } else if (what == "game") {
      std::string name;
      ls >> name;
      for (const RoomGame* g : RoomGames())
        if (name == g->name) Cur().game = g;
      if (!Cur().game) REXLOG_WARN("hctp: this build has no code for a 'game {}' room: its own objects do nothing", name);
    } else if (Cur().game && Cur().game->line) {
      Cur().game->line(what, ls);
    }
  }
  // (the converted motions' lengths are one list: every room knows them all)
  std::map<uint32_t, int> frames;
  for (const Room& r : g_rooms) frames.insert(r.frames.begin(), r.frames.end());
  for (Room& r : g_rooms) r.frames = frames, r.loaded = true;
  g_cur = 0;
  // (the first room's weapons are the match's own, from the row's weapons=, not its spawn lines)
  // (a ring match has none of them: there its own lines count, RoomWake)
  if (World() && HctpRoomMatch()) g_rooms[0].spawns.clear(), g_rooms[0].spawns_few.clear();
  // (a door whose other side no room here has: no way through and no prompt, else he plays its exit act, the picture goes
  // black and he is still where he was)
  std::set<int> ids;
  for (const Room& r : g_rooms)
    for (const Door& d : r.doors) ids.insert(d.id);
  for (Room& r : g_rooms)
    for (size_t k = r.doors.size(); k-- > 0;)
      if (!ids.count(r.doors[k].to)) {
        REXLOG_WARN("hctp: room {}: door {} leads to door {}, which no room has - left out", r.number, r.doors[k].id, r.doors[k].to);
        r.doors.erase(r.doors.begin() + std::ptrdiff_t(k));
      }
  // (HCTP's gate 201, up the ramp to the arena: it leads to no room - arena_gate.cpp. Its place and the ways as at the access' gate, its times as the
  // other gates of that act have them [C re_doors.md 3: black at 123])
  if (ArenaGateOn())
    for (Room& r : g_rooms)
      if (r.number == 30 && std::none_of(r.doors.begin(), r.doors.end(), [](const Door& d) { return d.id == kArenaDoor; })) {
        Door d;
        d.id = kArenaDoor, d.to = 0, d.x = 92.0f, d.y = 0.0f, d.z = -435.5f, d.act = 12919, d.oyaw = kPi / 2, d.eyaw = -kPi / 2;
        d.spots = {{117.0f, -444.5f}, {117.0f, -426.5f}, {133.0f, -444.5f}, {133.0f, -426.5f}, {125.0f, -447.5f}, {125.0f, -423.5f}, {125.0f, -435.5f}, {135.0f, -421.5f}};
        d.ex = d.spots[0][0], d.ez = d.spots[0][1], d.fade_at = 93, d.fade_frames = 30, d.black_at = 123;
        r.doors.push_back(d);
      }
  ClimbAttrs();
  REXLOG_INFO("blow: {} lines read, {} refused", g_blows.size(), g_blows_refused);
  if (g_com_reverse_seen) REXLOG_INFO("hctp: the computer's reversals: {}", ComReverseLine(0, 0) ? "the room's own chance" : "as in 2011 (not all 16 comreverse lines are right)");
  if (g_climb_from_walls) REXLOG_INFO("hctp: climbattr 1 - climbs from the touched wall (HCTP's attribute bytes), no T22 spots");
  for (const Room& r : g_rooms)
    REXLOG_INFO("hctp: room data (room {}): {} props, {} weapon spots, {} doors, {} motions", r.number,
                r.props.size(), r.weapons.size(), r.doors.size(), r.frames.size());
  AudioLoad(dir);  // (its music / amb lines: audio.cpp)
  return true;
}

// First frame: the closing shutter (HCTP syattar2) and the steam puffs hidden.

// One still record (no rest key places it) put at its prop's place and turn, once per room load, when its
// element is there. MoveRec's rebuild (sub_824B9C40) shows the objects again (sub_824B4198(obj, 1)) and sets the
// element's active state from its params: a record ShowRec hid is hidden again. No key plays (the params name
// none: no rest key), and the pose copy stays stopped. "Built" = the object's place copy (+288, which 9C40 writes)
// is its element's place (+32); after a room switch a record is placed again only if that no longer holds, at its
// element's own place and turn - a prop moved since (forklift, cars) keeps where it is.
static bool Near(float a, float b) { return std::fabs(a - b) < 0.01f; }
static void PlaceStill(PPCContext& ctx, uint8_t* base, const Prop& p, int rec) {
  const uint32_t e = Element(ctx, base, rec);
  const uint32_t obj = e ? Rd32(base + e + 100) : 0;
  if (!obj) return;
  const bool built = Near(RdF(base + obj + 288), RdF(base + e + 32)) && Near(RdF(base + obj + 292), RdF(base + e + 36)) &&
                     Near(RdF(base + obj + 296), RdF(base + e + 40));
  Room& r = Cur();
  const float ry = p.Drawn();  // (the turn its records are drawn with)
  if (r.still_done.count(rec)) {
    if (built) return;
    ++r.still_again;
    MoveRec(ctx, base, rec, RdF(base + e + 32), RdF(base + e + 36), RdF(base + e + 40), RdF(base + e + 48),
            RdF(base + e + 52), RdF(base + e + 56));
  } else {
    r.still_done[rec] = true;
    if (!built) ++r.still_unbuilt;
    if (!Near(RdF(base + e + 52), ry) || !Near(RdF(base + e + 32), p.x) || !Near(RdF(base + e + 40), p.z)) {
      r.still_turned.push_back(rec);
      REXLOG_INFO("hctp: still record {} ({}): element at ({:.1f}, {:.1f}, {:.1f}) turn {:.3f}, hctp.txt ({:.1f}, "
                  "{:.1f}, {:.1f}) turn {:.3f}",
                  rec, p.name, RdF(base + e + 32), RdF(base + e + 36), RdF(base + e + 40), RdF(base + e + 52), p.x,
                  p.y, p.z, ry);
    }
    MoveRec(ctx, base, rec, p.x, p.y, p.z, 0, ry, 0);
  }
  if (const auto it = r.rec_shown.find(rec); it != r.rec_shown.end() && !it->second) ShowRecRaw(ctx, base, rec, false);
}

// How many of the current room's records the game has not built yet.
static size_t RecordsMissing(PPCContext& ctx, uint8_t* base) {
  size_t n = 0;
  for (const Prop& p : Cur().props)
    for (int rec : p.recs) n += Element(ctx, base, rec) == 0;
  return n;
}

static bool g_set_up_late = false;  // (the match's first room: its objects were not built in its 30 set-up updates)

static void SetUpObjects(PPCContext& ctx, uint8_t* base, bool late);

void SetUp(PPCContext& ctx, uint8_t* base) {
  // (again for the room's first frames: the elements may not be there yet
  // on the first one)
  if (Cur().set_up_frames == 0) g_set_up_late = false;
  if (Cur().set_up_frames >= 30) return;
  ++Cur().set_up_frames;
  SetUpObjects(ctx, base, false);
  if (Cur().set_up_frames < 30) return;
  if (const size_t n = RecordsMissing(ctx, base)) {
    g_set_up_late = true;
    REXLOG_INFO("hctp: room {}: {} object records not built yet - set up again when they are", Cur().number, n);
  }
}

// A match's first room runs its 30 set-up updates as soon as it is loaded, often before the game has built the objects: nothing was placed or
// hidden then, so the closing shutter of room 30 hung across it from the start [C: "still records placed 0 of 30" in the user's match of 28 Dec].
// The updates stay as they are, for both sides of an online match to count alike; the objects are set up when they are there. Called each time.
void SetUpLate(PPCContext& ctx, uint8_t* base) {
  if (!g_set_up_late || g_cur != 0 || Cur().set_up_frames < 30) return;
  if (const size_t n = RecordsMissing(ctx, base)) {
    if (Cur().last_frame < 600) return;
    REXLOG_WARN("hctp: room {}: {} object records still not built at match frame {} - the others set up without them", Cur().number, n, Cur().last_frame);
  }
  g_set_up_late = false;
  SetUpObjects(ctx, base, true);
  REXLOG_INFO("hctp: room {}: objects set up at match frame {}", Cur().number, Cur().last_frame);
}

// late: at another moment on each PC of an online match, and the match may be going on by then. So only the picture is put right: what the match reads (the
// cart's place, the collision, the motion of an object that has been knocked over) stays as the 30 counted updates left it and the match has it now.
static void SetUpObjects(PPCContext& ctx, uint8_t* base, bool late) {
  NoteRest(ctx, base);  // (before anything below moves one)
  // (a record with no rest key isn't built until a key plays or a move rebuilds its nodes: drawn off its
  // spot - a lion as a long streak - so put each in place first; the cases below still hide or move theirs)
  for (Prop& p : Cur().props)
    for (int rec : p.still)
      if (!late || p.state == 0) PlaceStill(ctx, base, p, rec);
  if (Cur().set_up_frames >= 30) {
    size_t n = 0;
    for (const Prop& p : Cur().props) n += p.still.size();
    if (n)
      REXLOG_INFO("hctp: room {}: still records placed {} of {} ({} not built before, {} again after a room switch, "
                  "{} with an element place/turn not hctp.txt's: {})",
                  Cur().number, Cur().still_done.size(), n, Cur().still_unbuilt, Cur().still_again,
                  Cur().still_turned.size(), fmt::join(Cur().still_turned, ","));
  }
  // (a prop that starts off - room 30's 221 / 222, the broken roof's 0xDB climb-out boxes round each roof half - has
  // its collision out until turned on: solid from the start it boxed in whoever stood on the roof [C
  // b3_room30_212_roof_knockdowns: both CPUs held 25 apart either side of it for 100 s]. Once per room entry: the
  // room's own switch puts its triangles back as they were when it left)
  for (Prop& p : Cur().props)
    if (!late && p.off && p.state == 0 && p.saved_y.empty() && !p.tris.empty()) DropCollision(base, p);
  if (Prop* sh = FindKind("shutter"); sh && sh->recs.size() > 1 && !(late && Cur().cycle == 5)) ShowRec(ctx, base, sh->recs[1], false);
  for (Prop& p : Cur().props) {
    if (p.kind == "car" && p.models.size() > 1 && !p.body) ShowModel(ctx, base, p, p.models[1], false);
    if ((p.kind == "window" || p.kind == "traffic") && p.state == 0) ShowProp(ctx, base, p, false);
    if (p.kind == "brokenwall" && p.state == 0)
      for (size_t k = 1; k < p.models.size(); ++k) BrokenWallShow(ctx, base, p, k, false);
    if (p.kind == "movecar")
      for (int mdl : p.models) ShowModel(ctx, base, p, mdl, false);
    // (the first SvR's broken windows wait under the floor: wagon, limo)
    if (p.kind == "svrpart" && (p.hid == 622 || p.hid == 604) && !p.recs.empty()) MoveRec(ctx, base, p.recs[0], p.x, 1000.0f, p.z, 0, p.ry, 0);
  }
  // (the steam puffs wait under the floor: an object hidden and shown again
  // isn't drawn while no key plays on it)
  for (Prop& p : Cur().props)
    if (p.kind == "puff")
      for (int rec : p.recs) MoveRec(ctx, base, rec, p.x, 1000.0f, p.z);
  // (the cart has no rest key: until a move rebuilds its node it's drawn
  // off its spot, a grey plank by the cage - put it in place now)
  if (Prop* cart = FindKind("cart"); cart && !(late && Cur().cycle > 2)) {  // (after that it has faded)
    if (!late) Cur().cart_z = cart->z;
    for (int rec : cart->recs) MoveRec(ctx, base, rec, cart->x, cart->y, Cur().cart_z, 0, cart->Drawn(), 0);
  }
}

}  // namespace svr2011::hctp

namespace svr2011 {
bool HctpInRoom() { return hctp::HctpRoomActive(); }  // (match_types.h: for the shared files)
bool HctpInRoomMatch() { return hctp::HctpRoomMatch(); }
bool HctpInRoomLoaded() { return hctp::HctpRoomLoaded(); }
int HctpRoomRow() { return hctp::RoomRow(); }
}  // namespace svr2011
