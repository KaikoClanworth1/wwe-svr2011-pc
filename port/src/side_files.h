// Files the game writes beside a match (its recording) go to disk on a thread of their own (side_files.cpp).
#pragma once

#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>

namespace svr2011 {

// The four below only queue: done in their order, on disk about half a second later. After CloseLater the file is the queue's.
void WriteLater(FILE* file, std::string bytes);
void AppendLater(const std::filesystem::path& file, std::string bytes);  // (opened, added to its end, closed)
void CloseLater(FILE* file);
void DoLater(std::function<void()> work);  // (any other work with files, in the same order)

// Waits until all that was queued is on disk (3 s at most). No lock taken: a crash may have happened under it.
void SideFilesWritten();

}  // namespace svr2011
