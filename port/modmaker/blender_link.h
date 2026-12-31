// The Blender link (docs/BLENDER_COMPANION.md): the Mod Maker's side of the companion add-on
// (tools/blender_addon/svr2011_companion). A listener on 127.0.0.1 only, not opened at all until the player switches
// it on (Settings.blender_link); a new pairing code each time, proved both ways without being sent; frames that are
// not HTTP; a fixed table of named requests. Nothing that comes over the link is run: a request names files inside
// its job folder (<game>\Mods\.convert\blender_link\<job>) and the pages read them with their normal importers.
#pragma once

#include <functional>
#include <string>

#include "json.h"

namespace blender_link {

struct Request {
  std::string name;
  mm::Json args;
  std::wstring job;  // the job folder ("" when the request names none)
};
// The answer: ok, the extra JSON fields ("\"issues\":[...]", no braces; "" none), or the error in plain words.
struct Reply {
  bool ok = true;
  std::string fields, error;
};
// A request Blender may send. The handler runs on the UI thread and calls done once (now or later, any thread).
using Handler = std::function<void(const Request&, std::function<void(Reply)> done)>;
void On(const std::string& name, Handler h);

// A request to the paired Blender (args: a JSON object's text). false when none is paired. done on the UI thread.
bool Send(const std::string& name, const std::string& args, std::function<void(bool ok, const mm::Json&)> done = {});

bool Listening();  // the listener is open
bool Paired();  // a Blender has proved the code
int Port();
std::string Code();

// A new job folder ("" when there is no game folder or it can't be made): <kind>_<n>, with before\ for the copies
// Send back keeps. JobName: its last part, what requests carry as "job".
std::wstring NewJob(const std::string& kind);
std::string JobName(const std::wstring& job);
// <job>\<rel> for a name a request gave: "" when it leaves the folder (.., a drive, a root) or the job is unknown.
std::wstring JobFile(const std::wstring& job, const std::string& rel);

// Starts Blender with the add-on loaded for that session and the link's port and code in its environment (nothing
// is installed into the player's Blender). false + why when Blender or the add-on isn't found. When a Blender is
// paired already nothing starts (true): Send reaches it.
bool StartBlender(std::string& why, const std::wstring& blend_file = L"");
// Send now when paired, else StartBlender and send when it has paired (given up after two minutes).
bool SendWhenPaired(const std::string& name, const std::string& args);

std::string Quote(const std::string& s);  // a JSON string, with its quotes

void Init();           // after LoadSettings: opens the listener when the setting (or the test aid) says so
void Shutdown();
void Tick();           // each frame
void TopBarButton();   // the "Blender" button and its popup (the switch, the code, who is connected)
void SetOn(bool on);   // the switch itself: saved, the listener opened or closed
void SettingsSection();  // Settings > Blender integration: the same switch, and which blender.exe (5.2 or newer)
// A file a page still uses inside a job folder ("" none): that job is not cleared when newer ones of its kind come.
void InUse(std::function<std::wstring()> file);

}  // namespace blender_link
