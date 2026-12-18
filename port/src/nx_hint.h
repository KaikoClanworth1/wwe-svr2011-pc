// The host pages' button names on Switch: its controllers read as Xbox ones, so the pages showed the Xbox 360's
// coloured discs and LB / RB / LT / RT. Here they become the Switch's - grey discs, L / R / ZL / ZR / + / -.
// Every other platform: nothing changes.
#pragma once
#include <cctype>
#include <cstring>
#include <string>

#include <imgui.h>

namespace svr2011 {
// The Switch's name, or the other platforms'.
constexpr const char* NxOr([[maybe_unused]] const char* nx, [[maybe_unused]] const char* other) {
#if defined(__SWITCH__)
  return nx;
#else
  return other;
#endif
}

// A button hint: a coloured disc (or bar) with the button's letter.
inline void NxHint([[maybe_unused]] const char*& button, [[maybe_unused]] ImU32& colour) {
#if defined(__SWITCH__)
  static const char* const kNames[][2] = {{"LB", "L"}, {"RB", "R"}, {"LT", "ZL"}, {"RT", "ZR"}};
  for (const auto& n : kNames)
    if (!std::strcmp(button, n[0])) {
      button = n[1];
      break;
    }
  colour = IM_COL32(64, 64, 72, 255);
#endif
}

// A text with button names in it, whole words only: "LB / RB" -> "L / R". (BACK only as a button held with another:
// alone it is mostly the word.)
inline std::string NxText(const char* text) {
#if defined(__SWITCH__)
  static const char* const kNames[][2] = {{"BACK +", "- +"}, {"LB", "L"},        {"RB", "R"},       {"LT", "ZL"},
                                          {"RT", "ZR"},      {"L3", "LS PRESS"}, {"R3", "RS PRESS"}};
  const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; };
  std::string out;
  for (const char* p = text; *p;) {
    const char* const from = p;
    if (p == text || !word(p[-1]))
      for (const auto& n : kNames)
        if (const size_t size = std::strlen(n[0]); !std::strncmp(p, n[0], size) && !word(p[size])) {
          out += n[1], p += size;
          break;
        }
    if (p == from) out += *p++;
  }
  return out;
#else
  return text;
#endif
}
}  // namespace svr2011
