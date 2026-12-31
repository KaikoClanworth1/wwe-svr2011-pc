// When the way backstage opens and shuts online (src/online_access_core.h), without the game: 2 to 4 games in lockstep, messages lost, late and
// out of order, answers alike or not, a room that goes in the middle, one match after another in a session with words still under way, each
// game coming to the next match at another moment. The way may never be open in one game and not in another at the same step of a match, nor
// where two games have loaded different things, nor after a room has gone.
//   clang++ -std=c++20 -O1 port/tools/dev/test_online_access.cpp -o test_online_access && ./test_online_access
#include <cstdio>
#include <cstdlib>
#include <random>

#include "../../src/online_access_core.h"
using namespace svr2011::access;

int main(int argc, char** argv) {
  const int sessions = argc > 1 ? std::atoi(argv[1]) : 8000;
  std::mt19937 rng(1);
  const auto roll = [&](int n) { return int(rng() % uint32_t(n)); };
  int bad = 0, opened = 0, alike = 0, still_shut = 0, matches = 0, went = 0, shut_again = 0;
  const auto check = [&](bool ok, const char* what) {
    if (!ok && ++bad < 20) std::printf("BAD: %s\n", what);
  };
  for (int s = 0; s < sessions; ++s) {
    const int n = 2 + roll(3), loss = roll(90);
    struct Game {
      Way w;
      std::string has;
      int begins = 0, ready = 0, stick = 0, goes = -1;
      uint32_t number = 0;
      bool told = false;
    };
    struct Post {
      int at, to;
      std::vector<uint8_t> bytes;
    };
    std::vector<Game> g(static_cast<size_t>(n));
    for (auto& x : g) x.number = rng();
    std::vector<Post> post;
    int now = 0;
    // (a word is taken some steps after it was made, as the game's own delay has it)
    const int delay = 1 + roll(6);
    std::vector<std::vector<uint32_t>> way(size_t(delay), std::vector<uint32_t>(size_t(n), 0u));
    uint32_t clock = 0;
    for (int match = 0; match < 3; ++match) {
      ++matches;
      bool same = true, any_goes = false;
      const int bell = 120 + roll(200), slow = roll(200);  // (the last match's clock stands until 60, then 0 until the bell)
      for (int i = 0; i < n; ++i) {
        Game& x = g[size_t(i)];
        x.begins = roll(55), x.told = false;
        x.has = roll(8) ? "a" : "b", x.ready = 62 + roll(400) + (i ? 0 : slow), x.stick = roll(4) ? 0 : 300;
        x.goes = roll(6) ? -1 : x.ready + roll(600);
        same = same && x.has == g[0].has, any_goes = any_goes || x.goes >= 0;
      }
      int first = -1, first_shut = -1, after = 0;
      for (int t = 0; t < 4000; ++t, ++now) {
        for (size_t i = 0; i < post.size();) {
          if (post[i].at > now) { ++i; continue; }
          uint64_t session, from;
          Answer a;
          if (Read(post[i].bytes.data(), post[i].bytes.size(), uint64_t(post[i].to) + 1, &session, &from, &a)) g[size_t(post[i].to)].w.Heard(from, a);
          post.erase(post.begin() + long(i));
        }
        if (t == 60) clock = 0;
        if (t > bell) ++clock;
        std::vector<uint32_t> next(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
          Game& x = g[size_t(i)];
          if (t == x.begins) x.w.Begin(++x.number);
          if (t >= x.ready && !x.told) x.w.mine = x.has, x.told = true;
          if (t == x.goes) x.w.Gone();
          if (!x.w.mine.empty() && !x.w.open && (now + 7 * i) % 30 == 0)
            for (int to = 0; to < n; ++to)
              if (to != i && roll(100) >= loss) post.push_back({now + roll(80), to, Write(5, 77, uint64_t(i) + 1, x.w)});
          std::vector<uint64_t> others;
          for (int k = 0; k < n; ++k)
            if (k != i) others.push_back(uint64_t(k) + 1);
          const uint32_t pad = (t < x.stick ? 0x80u + uint32_t(roll(128)) : 0u) << 24 | uint32_t(rng() & 0xFFFFFF);
          next[size_t(i)] = x.w.Put(pad, x.w.Same(others));
          check((next[size_t(i)] & 0xFFFFFF) == (pad & 0xFFFFFF), "the mark changed the rest of the word");
          check(!(pad >> 24) || next[size_t(i)] == pad || x.w.gone, "the mark changed the right stick");
        }
        way.push_back(next);
        const std::vector<uint32_t> come = way.front();
        way.erase(way.begin());
        int open = 0;
        for (int i = 0; i < n; ++i) {
          Way& w = g[size_t(i)].w;
          for (int k = 0; k < n; ++k) {
            const uint32_t got = w.Take(uint32_t(k), come[size_t(k)]);
            check(!(got >> 24) || got >> 24 >= 8, "a mark got through to the game");
          }
          w.Step((1u << n) - 1, clock);
          open += w.open;
        }
        if (t <= bell) {  // (nobody can go before the bell; the last match's way counts for nothing here)
          check(!clock ? open == 0 : true, "open before the bell");
          continue;
        }
        check(open == 0 || open == n, "open in one game and not in another");
        if (open && first < 0) first = t;
        for (const Game& x : g) check(!(open && x.goes >= 0 && t >= x.goes + delay), "open after a room has gone");
        if (first >= 0 && !open && first_shut < 0) first_shut = t;
        check(!(first_shut >= 0 && open), "open again after it was shut");
        if (first >= 0 && ++after > 30 + (any_goes ? 1100 : 0)) break;
      }
      check(first < 0 || same, "open with different answers");
      opened += first >= 0, alike += same, still_shut += same && !any_goes && first < 0, went += any_goes, shut_again += first_shut >= 0;
    }
  }
  std::printf("%d matches, %d alike, %d opened, %d alike and still shut at the end, %d with a room that went, %d of them shut again after they were open, %d bad\n",
              matches, alike, opened, still_shut, went, shut_again, bad);
  return bad != 0;
}
