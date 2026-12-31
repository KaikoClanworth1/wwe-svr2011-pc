// The Mod Maker on Android: the shell - the window (SDL3), drawing (OpenGL ES 3 under Dear ImGui), touch as the
// mouse the pages are written for, and what the stand-in windows.h (compat/) promises. One file set for every page:
// no page knows it runs on a phone.
#pragma once

#include <functional>
#include <string>

struct ID3D11ShaderResourceView;

namespace mm::android {

// ---- the frame (shell.cpp). The page framework gives the shell what to draw each frame and what to do with a
// window message posted from another thread (PostMessageW in compat/windows.h).
struct Hooks {
  std::function<void()> start;                                        // once, after ImGui and the GPU are up
  std::function<void()> frame;                                        // between NewFrame and Render
  std::function<void(unsigned msg, uintptr_t w, intptr_t l)> message;  // a posted message, on the UI thread
  std::function<void(const std::string& path)> open_file;             // "Open with" / a shared .svrmod
  std::function<bool()> may_close;                                    // Back at the top level: false keeps it open
};
// Runs until the window closes; the process's exit code.
int Run(const Hooks& hooks);

// A dialog that answers before its caller goes on (the file picker, a yes / no question), also when the caller is
// in the middle of drawing its frame: `frame` draws the dialog each frame in an ImGui context of its own and
// returns false when it is done. UI thread only.
void RunModal(const std::function<bool()>& frame);
float UiScaleUsed();
// How far up the picture is drawn while the keyboard is open (pixels; touch.cpp adds it to a finger's place).
float ViewShift();
// A 3D view's picture was drawn in the last frame: its place on the screen (left, top, right, bottom).
bool View3dOnScreen(float rect[4]);

// The GL texture of a picture (0 for none): what ImGui's OpenGL backend wants as its texture id.
unsigned GlTexture(const ID3D11ShaderResourceView* v);
// A picture's GL texture from RGBA pixels (UI thread only; nullptr elsewhere or for no pixels).
ID3D11ShaderResourceView* MakeGlTexture(const unsigned char* rgba, int width, int height);
// A GL texture let go of on any thread: deleted on the UI thread, where the context is.
void DeleteTextureLater(unsigned gl);
bool OnUiThreadNow();

// ---- touch (touch.cpp)
// A 3D view's canvas (an InvisibleButton the view orbits with): a drag that starts on it is the view's, never a
// scroll of the window around it. Called right after the item, each frame.
void TouchItemTakesDrag();
// The "Ctrl" switch at the screen's edge is on (multi-select, typing a slider's value).
bool CtrlHeld();

// ---- where things are
std::string GameFolder();     // /storage/emulated/0/games/WWE SmackDown vs. Raw 2011 ("" = not installed)
std::string OwnFolder();      // the app's own files folder (settings, log, work files): %APPDATA%'s stand-in
std::string DownloadFolder();
// All-files access is allowed (the game's folder is shared storage). False: the first screen says so and opens
// Android's settings page for it.
bool StorageAllowed();
void AskStorage();
// The game's own app brought to the front (nothing happens when it is not installed).
void StartGameApp();
// A phone's photo (JPEG, HEIC, WebP) written as a PNG, turned as its rotation tag says (Android's own decoder).
bool PictureToPng(const std::string& in, const std::string& out);
// The app closes after this frame (the pages' own "close now": a posted WM_CLOSE).
void Quit();
// "The game may be running": a hint, not a lock. The game's renderer writes a line into its newest log
// (games/<folder>/logs/svr2011_NNN.log) about every 5 s while it draws (Android chat, 29 Dec 2026: largest gap 5.3 s),
// and stops drawing once this app is in front. So the log's age is looked at when this app starts and each time it
// comes to the front: written less than 20 s before = the game was open a moment ago and may still be. The hint
// then stays until the user says the game is closed (GameClosedByUser) - nothing here can see that by itself.
// A killed game leaves the same fresh log for those seconds, hence "may".
bool GameMayBeRunning();
void GameClosedByUser();
// Free memory as Android reports it, in MB (MemAvailable; 0 = unknown).
int FreeMemoryMb();

}  // namespace mm::android
