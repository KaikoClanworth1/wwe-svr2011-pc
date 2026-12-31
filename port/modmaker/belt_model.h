// The Championship titles page's "The belt's shape": the belt out to Blender and back (svrfmt/belt_fbx.h).
#pragma once

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "app.h"
#include "svrfmt/belt_fbx.h"

namespace mm {
namespace belt_model {

// Whose belt: filled in by the page.
struct Source {
  std::string key;             // the title (its folder's name)
  std::vector<uint32_t> ids;   // the title's SOBJ ids in the game
  std::vector<ZipEntry> carried;  // an opened mod's belt/<id>.bin files
  int band = 0;                // ... which are copies in this band (a new title's belt); 0: under the game's ids
  bool carried_only = false;   // they are another game's belt: the game's own entries don't belong to it
};

// The belt as it is now, under the game's ids: the game's entries, over them the opened mod's, over them `model`.
// `own` (may be null): the ids that aren't the game's own. false with err.
bool Entries(const Source& src, const svrfmt::BeltEntries& model, svrfmt::BeltEntries& out, std::set<uint32_t>* own, std::string& err);

// The section's buttons and what the last import did. `which`: whose belt it is, in short - another one picked
// meanwhile leaves a running import out. `source`: made when it is needed (it holds the belt's files). `model`: the
// imported shapes (id -> entry); `set`: new ones, on the UI thread.
void Draw(const std::string& which, const std::function<Source()>& source, const svrfmt::BeltEntries& model,
          const std::function<void(svrfmt::BeltEntries)>& set);

// The hidden test's: at once, on this thread, with the result in the log.
bool Export(const Source& src, const svrfmt::BeltEntries& model, const std::wstring& dir);
bool Import(const std::string& which, const Source& src, svrfmt::BeltEntries& model, const std::wstring& path, bool carry);
void Forget();  // (the last import's report: another project)

}  // namespace belt_model
}  // namespace mm
