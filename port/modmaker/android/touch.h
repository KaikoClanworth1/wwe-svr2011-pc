// The Mod Maker on Android: fingers as the mouse the pages are written for (touch.cpp), for shell.cpp.
#pragma once

union SDL_Event;

namespace mm::android {

void TouchInit(float ui_scale);
// A finger event: true when it was one (the shell then keeps it from ImGui's own SDL handling).
bool TouchEvent(const SDL_Event& ev);
void TouchBeforeFrame();    // before ImGui::NewFrame: long press, cancelled taps, the glide after a scroll
void TouchDrawOverlay();    // inside the frame: the Ctrl switch
void TouchHideCtrl(bool hide);  // a question is on the screen: no Ctrl switch over it
void TouchCancel();         // the app went to the background: no finger is down any more
bool TouchBusy();           // a finger is down or a list is still gliding

}  // namespace mm::android
