// test_values.txt on the card: the port's test values (SVR2011_TEST_...) for a console, which has no environment to set them in.
// One NAME=value a line, as on a PC; empty lines and lines with # are left out. Any other name is refused: folders, settings and
// the online test have their own files. No std:: here: it is read before the program's own constructors run.
#pragma once

#include <cstdio>
#include <cstring>

namespace nx_test_values {

enum class Line { kEmpty, kValue, kRefused };

// Splits `line` in place (its end cut off).
inline Line Read(char* line, const char** name, const char** value) {
  if (!strncmp(line, "\xEF\xBB\xBF", 3)) line += 3;  // (Windows' Notepad)
  while (*line == ' ' || *line == '\t') ++line;
  size_t n = strlen(line);
  while (n && strchr(" \t\r\n", line[n - 1])) line[--n] = 0;
  if (!n || *line == '#') return Line::kEmpty;
  static const char kPrefix[] = "SVR2011_TEST_";
  char* at = strchr(line, '=');
  if (!at || strncmp(line, kPrefix, sizeof(kPrefix) - 1)) return Line::kRefused;
  char* end = at;
  while (end > line && (end[-1] == ' ' || end[-1] == '\t')) --end;
  if (end - line <= static_cast<long>(sizeof(kPrefix) - 1)) return Line::kRefused;
  for (const char* c = line; c < end; ++c)
    if (!((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_')) return Line::kRefused;
  *end = 0;
  for (++at; *at == ' ' || *at == '\t';) ++at;
  *name = line, *value = at;
  return Line::kValue;
}

// Reads `path`, hands every value to `set(name, value)` and writes what was done into `text`, a line each. False: no such file.
template <typename Set>
bool Load(const char* path, char* text, size_t size, Set set) {
  FILE* f = fopen(path, "r");
  if (!f) return false;
  size_t used = 0;
  text[0] = 0;
  auto say = [&](const char* what, const char* a, const char* b) {
    const int n = snprintf(text + used, size - used, "%s%s%s\n", what, a, b);
    if (n > 0 && used + n < size) used += n;
    else text[used] = 0;  // (no room: a whole line or none)
  };
  char line[256];
  int number = 0, values = 0;
  while (fgets(line, sizeof(line), f)) {
    ++number;
    char where[24];
    snprintf(where, sizeof(where), "%d", number);
    if (!strchr(line, '\n') && strlen(line) == sizeof(line) - 1) {
      for (int c; (c = fgetc(f)) != EOF && c != '\n';) {}
      say("not used, too long: line ", where, "");
      continue;
    }
    const char *name = nullptr, *value = nullptr;
    const Line kind = Read(line, &name, &value);
    if (kind == Line::kRefused) say("not used, not a SVR2011_TEST_ value: line ", where, "");
    if (kind != Line::kValue) continue;
    if (++values > 32) {
      say("not used, more than 32 values: from line ", where, " on");
      break;
    }
    char pair[260];
    snprintf(pair, sizeof(pair), "%s=%s", name, value);
    set(name, value);
    say(pair, "", "");
  }
  fclose(f);
  if (!values) say("no values", "", "");
  return true;
}

}  // namespace nx_test_values
