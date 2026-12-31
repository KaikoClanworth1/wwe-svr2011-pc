// The Mod Maker on Android: a question that is answered before the caller goes on (a Windows message box's
// stand-in), drawn over the page with the shell's RunModal. UI thread only.
#pragma once
#include <string>
#include <vector>

namespace mm::android {
// The index of the button pressed (Back = the last button). `tick`: a checkbox under the text, its state in *ticked.
int Ask(const std::string& title, const std::string& text, const std::vector<std::string>& buttons, const char* tick = nullptr,
        bool* ticked = nullptr);
}  // namespace mm::android
