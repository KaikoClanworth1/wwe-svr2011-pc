// The Room Maker's live 3D view: the shown room drawn straight from its settings (no build), its effects moving, everything
// picked, dragged, turned and sized with the mouse; and the little pictures of the things one can drag in.
#pragma once

#include <functional>
#include <string>

#include "app.h"
#include "svrfmt/room_build.h"
#include "svrfmt/room_model.h"

namespace mm::room_view {

enum Pick { kNothing, kObject, kWeapon, kDoorEnd, kEffect };

// A dragged palette entry's ImGui payload: text, "object|<what>", "weapon|<id>", "effect|<kind>" or "door|".
inline constexpr const char* kPayload = "ROOMTHING";

struct Spot {
  float x = 0, z = 0;  // metres
  bool on_wall = false;
  svrfmt::Wall wall = svrfmt::Wall::kBack;
  float along = 0;
};
struct Event {
  enum What { kNone, kDropped, kWallClicked, kMoved, kEnterDoor } what = kNone;
  std::string payload;  // kDropped
  Spot spot;            // kDropped, kWallClicked
};

// Draws it w x h and lets the user work in it. Changes to `world` are marked with Touch().
Event Draw(svrfmt::RoomWorld& world, int room, int& pick, int& index, float w, float h);
// The same room to look at only, with a camera of its own (the Preview window): nothing is picked or moved, no marks.
// people draws who stands in it into the scene (view and projection: row vectors, the room's metres); false: not yet,
// and the grey men stand there.
using PeopleFn = std::function<bool(ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, int w, int h, const float view[16], const float proj[16])>;
void DrawStill(svrfmt::RoomWorld& world, int room, float w, float h, const PeopleFn& people);
enum class StillView { kNear, kWhole, kAbove };
void LookStill(StillView v);
void LookAtRoom(bool from_above);  // the camera back to the whole room
extern bool g_show_hits;           // what men bump into, for everything (else: only what is picked)

// The model of a thing, loaded in the background: nullptr until then (or when it can't be: *error says why).
const svrfmt::RoomModel* ModelOf(const std::string& what, int tip = 0, const std::string& picture = "", std::string* error = nullptr);
void ShowWhatItDoes(int object);  // plays what an object of the shown room does when it is hit, once
std::string WeaponWhat(const std::string& weapon);  // a room's weapon -> its model's name
ImTextureID Thumb(const std::string& what, int size = 128);  // its picture (0 until it is loaded)
ImTextureID EffectThumb(const std::string& kind);

// Keeps an object inside the room and out of its walls; one that belongs at a wall and is near one goes flat against it.
void Settle(const svrfmt::RoomSpec& r, svrfmt::RoomObject& o, bool to_wall);
// What it blocks: "" nothing, else "a door" / "the place where the match starts".
std::string InTheWay(const svrfmt::RoomWorld& w, int room, const svrfmt::RoomObject& o);
bool MoveOutOfTheWay(const svrfmt::RoomWorld& w, int room, svrfmt::RoomObject& o);  // to the nearest free place

}  // namespace mm::room_view
