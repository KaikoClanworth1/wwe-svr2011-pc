// 3D files the Room Maker can't read itself (.blend, .glb, .gltf, .stl, .ply, .usd ..., .abc) through the user's own Blender, unseen:
// Blender opens the file (its scripts off) and writes an FBX with the pictures in it.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace mm {

bool IsModelFile(const std::wstring& file);     // any kind that can come in
bool NeedsBlender(const std::wstring& file);    // not FBX or OBJ
std::wstring BlenderExe();                      // the one picked in Settings while it is there, else BlenderExeFound
std::wstring BlenderExeFound();                 // the newest one installed ("" none)
// The version in the program's own version information. false: the file can't be read or is not Blender.
bool BlenderVersion(const std::wstring& exe, int& major, int& minor);
// done(the FBX's path, or "" and why) on the UI thread; false: something else is running.
bool ConvertWithBlender(const std::wstring& file, std::function<void(std::wstring fbx, std::string why)> done);

}  // namespace mm
