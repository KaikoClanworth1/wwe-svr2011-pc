// Staff mods (the referee and the ring announcer an arena brings - superstar_mods.cpp LoadStaffMods): the biggest
// body model each role takes. The game loads these people into small fixed model windows of their own (the referee:
// 0x70000 bytes at 1B6C0000 in a test log), not into a wrestler's 768 KB budget; a ported superstar's model (4.8 MB
// EMD) crashed the match load there (23 Nov, Umaga's port as the referee: "heap 35 ... FAILED", lr 8215A008). So a
// staff model may be no bigger than the role's own stock model (its EMD body entry, as on the disc: pac\ch\ch255.pac
// 1986304 bytes, ch187.pac 1409280, ch188.pac 1184000 - the ring announcer is either, so the smaller). One number
// each, read by the game (refuses a bigger one at start-up) and the Mod Maker (its check).
#pragma once

#include <cstdint>
#include <cstring>

namespace svrfmt {

constexpr uint32_t kStaffRefereeBodyMax = 1986304;        // (pac\ch\ch255.pac EMD 00025500)
constexpr uint32_t kStaffRingAnnouncerBodyMax = 1184000;  // (pac\ch\ch188.pac EMD 00018800, the smaller of 187 / 188)

// The body limit for a staff role ("referee", "ring_announcer"); 0: a role no staff mod can take.
inline uint32_t StaffBodyMax(const char* role) {
  if (!role) return 0;
  if (!std::strcmp(role, "referee")) return kStaffRefereeBodyMax;
  if (!std::strcmp(role, "ring_announcer")) return kStaffRingAnnouncerBodyMax;
  return 0;
}

}  // namespace svrfmt
