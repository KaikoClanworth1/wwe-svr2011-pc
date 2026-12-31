// The Mod Maker on Android: the converters' tools (Python with numpy, the scripts) made ready in the app's own
// folder, where tool_run.cpp looks for them as on Windows.
#pragma once
#include <functional>
#include <string>

namespace mm::android {
// Unpacks what the APK carries (once per installed build) on a worker thread and sets the environment the
// programs need; `done` runs on that worker when everything is in place ("" = ready, else what went wrong).
// `status` gets a line for the status bar while it works.
void SetUpTools(std::function<void(const std::string& status)> status, std::function<void(const std::string& error)> done);
// The app's own library folder (the only place Android starts programs from).
std::string NativeLibraryDir();
}  // namespace mm::android
