// Fewer people in the seats (CROWD DENSITY; weak phones: Mali mode). arena_crowd = auto (off in Mali mode) /
// on / medium / quarter / off (quarter: medium's copies, and only every fourth crowd section drawn - CROWD DENSITY QUARTER;
// not "low": the GRAPHICS page calls off LOW). Off and medium: the arena files the game opens are copies
// with all or about half of the crowd's people emptied (one vertex, no triangles - the game still finds them),
// made once in the background and kept in Mods/ArenaCrowdless (medium's named half_...).
#pragma once

#include <filesystem>
#include <functional>

namespace svr2011::crowd {

// The crowd for this run, read once: 0 none, 1 about half (medium, and quarter), 2 everyone (arena_crowd, or Mali mode
// for auto).
int Level();
// arena_crowd quarter: about a quarter of the people (Level() 1, medium's copies, three sections in four not drawn).
bool Quarter();
// Whether arena files are served as copies (Level() below 2).
bool UsesCopies();

// The file to serve for arena file `source` (BGnn.PAC): its copy for this level
// once made, else `source` itself - and the copy is then made in the
// background; `ready` runs (on that thread) when it is there.
std::filesystem::path Serve(const std::filesystem::path& source, const std::filesystem::path& cache_dir,
                            std::function<void()> ready);

// The copies asked for and not made yet (the one being made included): an install-only run waits for them
// (preinstall.h), a normal start doesn't - the game plays the originals meanwhile.
size_t Pending();

}  // namespace svr2011::crowd
