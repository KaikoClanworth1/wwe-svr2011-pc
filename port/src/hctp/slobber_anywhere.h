// HCTP's Slobber Knocker ANYWHERE (slobber_anywhere.cpp): what the other files ask of it.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <rex/ppc.h>

namespace rex::ui {
class ImGuiDrawer;
}
namespace rex::input {
class InputSystem;
}

namespace svr2011::hctp {

// The rooms and the package's slobber.txt are all there: the row can be shown.
bool AnywhereAvailable();
int AnywhereFirstRow();  // (the backstage row of its first room, -1 none)
// A match is set up in the menus (match_types.cpp): wanted, or another one.
void AnywhereWanted(bool wanted);
// One of its rooms is being played (AnywhereOwn: HCTP's course, not the other one below).
bool AnywhereMatch();
bool AnywhereOwn();
// Where person i starts (match_types.cpp, the start places): world place, facing in degrees as start= has it.
bool AnywhereStart(int i, float* x, float* y, float* z, float* facing);
// He begins nothing of his own: one who waits or lies beaten, one who runs in, the first man's first updates.
bool AnywhereHolds(const uint8_t* base, uint32_t man);
bool AnywhereUnseen(const uint8_t* base, uint32_t man);  // (he waits for his turn: not in the room)
bool AnywhereNotBoxed(PPCContext& ctx, uint8_t* base, uint32_t parts);  // (the match's box doesn't go along with him: crowd_fight.cpp)
bool AnywhereBeaten(const uint8_t* base, uint32_t man);
// Before the falls judge (slobber_knocker.cpp).
void AnywhereBeforeJudge(uint8_t* base);
// Each update: before the men are read (also while the match stands), and after the room's own.
void AnywhereHide(uint8_t* base);
void AnywhereUpdate(PPCContext& ctx, uint8_t* base);
// He is out and stands, nobody having him: he falls as HCTP's men do whom a blow knocks out (act 360, one of its four). again: that didn't lay him
// down, he is laid down at once. Both courses.
void AnywhereFalls(PPCContext& ctx, uint8_t* base, uint32_t man, bool again);
// HCTP's course: a special move that is no hold has knocked him out by the draw (lying.cpp), or not (drawn = false: for the log and the test only).
void AnywhereKnockOut(const uint8_t* base, uint32_t man, uint32_t by, const std::string& what, bool drawn = true);
// The gates: may this one be used now; the room it leads to; somebody is through it, under black (true: the room ends here).
bool AnywhereGate(int door);
int AnywhereNextRoom();  // (0: not such a match)
bool AnywhereThrough(uint8_t* base);
bool AnywhereTestGo();  // (test aid: he is sent through it now)
void AnywhereFlow(PPCContext& ctx, uint8_t* base, uint32_t flow);  // (after each update of the match's flow: superstar_mods.cpp)
void AnywhereDown(PPCContext& ctx, uint8_t* base, uint32_t flow);  // (the scene down as QUIT does it, past the results: arena_gate.cpp too)
bool AnywhereLeaving();  // (the room is over, the next one is to be loaded)
// Its clock, the name for a best time and the list. The file is beside the save.
void InstallAnywhere(rex::ui::ImGuiDrawer* drawer, rex::input::InputSystem* input, const std::filesystem::path& saves);
bool AnywhereHoldsInput();  // (the name for a best time, the ten: graphics_page.cpp)
int AnywhereWeapon();       // (the model of the weapon that comes along: it has to load with the room; -1 none)
constexpr uint32_t kAnywhereLabel = 0x0FA0B170, kAnywhereText = 0x0FA0B171;  // (its row's texts)
constexpr uint32_t kAnywhereOtherLabel = 0x0FA0B172, kAnywhereOtherText = 0x0FA0B173;  // (the other course's)
constexpr const char* kAnywhereName = "SLOBBER KNOCKER: ANYWHERE";
constexpr const char* kAnywhereOtherName = "SYM SLOBBER KNOCKER";

// The other course, SYM's (its own file): it says here that it is there, and while its match is on every question above goes to it - the callers know one
// Slobber Knocker ANYWHERE only. No course there, or its match not on: HCTP's as without it. The hooks: one hook a function, so they are asked here too.
struct AnywhereTime {  // (one of the times its list starts with)
  uint32_t updates = 0;  // (60 a second)
  std::string initials, who;
};
struct AnywhereOther {
  virtual ~AnywhereOther() = default;
  // The menu's row (match_types.cpp): is it all there, the backstage row of its first room, chosen or another match.
  virtual bool Available() = 0;
  virtual int FirstRow() = 0;
  virtual void Wanted(bool wanted) = 0;
  // From the loading of its first room to the menus.
  virtual bool Match() = 0;
  virtual bool Leaving() = 0;
  virtual bool Start(int i, float* x, float* y, float* z, float* facing) = 0;
  virtual bool Holds(const uint8_t* base, uint32_t man) = 0;
  virtual bool Unseen(const uint8_t* base, uint32_t man) = 0;
  virtual bool NotBoxed(PPCContext& ctx, uint8_t* base, uint32_t parts) = 0;
  virtual bool Beaten(const uint8_t* base, uint32_t man) = 0;
  virtual void BeforeJudge(uint8_t* base) = 0;
  virtual void Hide(uint8_t* base) = 0;
  virtual void Update(PPCContext& ctx, uint8_t* base) = 0;
  virtual bool Gate(int door) = 0;
  virtual int NextRoom() = 0;
  virtual bool Through(uint8_t* base) = 0;
  virtual bool TestGo() = 0;
  virtual void Flow(PPCContext& ctx, uint8_t* base, uint32_t flow) = 0;
  virtual int Weapon() = 0;
  virtual void DrawEnd(float w, float h) {}  // (its end over the match, from the drawing thread at every picture, its match on or not)
  virtual std::vector<AnywhereTime> First() { return {}; }  // (the ten it starts with)
  virtual const char* Banner() { return ""; }  // (the word for the last fall, won or lost; "": nothing drawn, the table comes at the same moment)
  virtual uint32_t Updates() = 0;  // (its clock, for the time shown over the match; 60 a second)
  // The hooks, one a function (sub_8224F7B0's needs nothing of it).
  virtual bool Load(PPCContext& ctx, uint8_t* base) = 0;     // sub_82575250, before the game's own, at every one, its match on or not; true: it is its
  virtual void Again(PPCContext& ctx, uint8_t* base) = 0;    // sub_822FF280, in its place
  virtual void Phase(PPCContext& ctx, uint8_t* base) = 0;    // sub_822F8078, before the game's own
  virtual void Next(PPCContext& ctx, uint8_t* base) = 0;     // sub_82165290, after the game's own
  virtual bool Restart(PPCContext& ctx, uint8_t* base) = 0;  // sub_82197C98, in its place; false: the game's own
};
void AnywhereOtherIs(AnywhereOther* other);  // (once, before the menus are built; it stays)
AnywhereOther* AnywhereOtherCourse();        // (nullptr: none)
// Its match is over: its banner, a name for a time among its ten best, the table - HCTP's pages with its own list (a file beside the save).
void AnywhereShowAfter(uint8_t* base, bool won, uint32_t updates, uint32_t player);  // (player: the superstar's number)

// (match_types.cpp) the rooms' rule for five: the player against four of one team.
void AnywhereShapeRule(uint8_t* base, uint32_t rule, uint32_t people);
// (meter.cpp) a man's special meter, to take along: points, in stock, earned.
struct MeterKept {
  int points = 0, stock = 0, earned = 0;
};
MeterKept MeterTake(uint8_t* base, uint32_t man);
void MeterPut(uint8_t* base, uint32_t man, const MeterKept& m);

}  // namespace svr2011::hctp
