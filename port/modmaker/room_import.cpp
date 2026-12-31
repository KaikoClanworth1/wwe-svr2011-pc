#include "room_import.h"

#include <algorithm>
#include <memory>

#include "app.h"
#include "tool_run.h"

namespace mm {

namespace {

const char* kScript = R"PY(import bpy, os, sys, addon_utils
src, out, tmp = sys.argv[sys.argv.index('--') + 1:]
ext = os.path.splitext(src)[1].lower()
if ext == '.blend':
    bpy.ops.wm.open_mainfile(filepath=src, use_scripts=False)
else:
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    if ext in ('.glb', '.gltf'):
        addon_utils.enable('io_scene_gltf2')
        bpy.ops.import_scene.gltf(filepath=src)
    elif ext == '.stl':
        bpy.ops.wm.stl_import(filepath=src)
    elif ext == '.ply':
        bpy.ops.wm.ply_import(filepath=src)
    elif ext in ('.usd', '.usda', '.usdc', '.usdz'):
        bpy.ops.wm.usd_import(filepath=src)
    elif ext == '.abc':
        bpy.ops.wm.alembic_import(filepath=src, as_background_job=False)
    else:
        sys.exit('this kind of file is not supported')
bpy.context.view_layer.update()
if bpy.context.object and bpy.context.object.mode != 'OBJECT':
    bpy.ops.object.mode_set(mode='OBJECT')
solid = [o for o in bpy.context.view_layer.objects if o.type in ('MESH', 'CURVE', 'SURFACE', 'FONT', 'META') and o.visible_get() and not o.hide_render]
if not solid:
    print('ROOM-ERROR there is no visible 3D object in it')
    sys.exit(3)
# (every picture as a small PNG beside the FBX: the exporter puts those in; packed ones have no file of their own)
for n, im in enumerate(bpy.data.images):
    if im.source not in ('FILE', 'GENERATED') or not im.size[0]:
        continue
    try:
        w, h = im.size
        big = max(w, h)
        if big > 1024:
            im.scale(max(1, w * 1024 // big), max(1, h * 1024 // big))
        im.filepath_raw = os.path.join(tmp, 'picture%d.png' % n)
        im.file_format = 'PNG'
        im.save()
        if im.packed_file:
            im.unpack(method='REMOVE')
    except Exception as e:
        print('picture', im.name, e)
# (the exporter knows an image wired straight into the colour; a mix or a gradient becomes the first image behind it)
for m in bpy.data.materials:
    if not m.node_tree:
        continue
    for b in [n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED']:
        c = b.inputs['Base Color']
        seen, todo = set(), [l.from_node for l in c.links]
        while todo:
            n = todo.pop(0)
            if n in seen:
                continue
            seen.add(n)
            if n.type == 'TEX_IMAGE' and n.image:
                m.node_tree.links.new(n.outputs['Color'], c)
                break
            todo += [l.from_node for i in n.inputs for l in i.links]
for o in bpy.context.view_layer.objects:
    o.select_set(o in solid)
addon_utils.enable('io_scene_fbx')
bpy.ops.export_scene.fbx(filepath=out, use_selection=True, object_types={'MESH', 'OTHER'}, use_mesh_modifiers=True, bake_anim=False,
                         path_mode='COPY', embed_textures=True, add_leaf_bones=False)
print('ROOM-OK')
)PY";

std::string ExtOf(const std::wstring& f) { return Lower(PathStr(fs::path(f).extension())); }

}  // namespace

bool NeedsBlender(const std::wstring& f) {
  static const char* kAll[] = {".blend", ".glb", ".gltf", ".stl", ".ply", ".usd", ".usda", ".usdc", ".usdz", ".abc"};
  return std::find(std::begin(kAll), std::end(kAll), ExtOf(f)) != std::end(kAll);
}
bool IsModelFile(const std::wstring& f) { return ExtOf(f) == ".fbx" || ExtOf(f) == ".obj" || ExtOf(f) == ".mdl" || NeedsBlender(f); }

bool BlenderVersion(const std::wstring& exe, int& major, int& minor) {
  major = minor = 0;
  DWORD zero = 0;
  const DWORD n = GetFileVersionInfoSizeW(exe.c_str(), &zero);
  if (!n) return false;
  std::vector<uint8_t> info(n);
  if (!GetFileVersionInfoW(exe.c_str(), 0, n, info.data())) return false;
  VS_FIXEDFILEINFO* fixed = nullptr;
  UINT len = 0;
  if (!VerQueryValueW(info.data(), L"\\", reinterpret_cast<void**>(&fixed), &len) || !fixed || len < sizeof *fixed) return false;
  struct Lang {
    WORD lang, page;
  }* langs = nullptr;
  if (!VerQueryValueW(info.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&langs), &len) || !langs || len < sizeof *langs) return false;
  wchar_t key[64];
  swprintf(key, 64, L"\\StringFileInfo\\%04x%04x\\ProductName", langs[0].lang, langs[0].page);
  wchar_t* product = nullptr;
  if (!VerQueryValueW(info.data(), key, reinterpret_cast<void**>(&product), &len) || !product || std::wstring(product, wcsnlen(product, len)) != L"Blender") return false;
  major = HIWORD(fixed->dwFileVersionMS), minor = LOWORD(fixed->dwFileVersionMS);
  return true;
}

std::wstring BlenderExe() {
  std::error_code ec;
  if (!g_settings.blender_exe.empty() && fs::is_regular_file(g_settings.blender_exe, ec)) return g_settings.blender_exe;
  return BlenderExeFound();
}

std::wstring BlenderExeFound() {
  std::vector<std::pair<std::vector<int>, fs::path>> all;
  std::error_code ec;
  for (const wchar_t* var : {L"ProgramFiles", L"ProgramW6432", L"ProgramFiles(x86)"}) {
    const wchar_t* root = _wgetenv(var);
    if (!root) continue;
    for (const auto& e : fs::directory_iterator(fs::path(root) / L"Blender Foundation", ec)) {
      const fs::path exe = e.path() / L"blender.exe";
      if (!fs::is_regular_file(exe, ec)) continue;
      std::vector<int> v = {0};
      for (wchar_t c : e.path().filename().wstring())
        if (c >= L'0' && c <= L'9') v.back() = v.back() * 10 + (c - L'0');
        else if (c == L'.') v.push_back(0);
      all.push_back({v, exe});
    }
    if (const fs::path steam = fs::path(root) / L"Steam" / L"steamapps" / L"common" / L"Blender" / L"blender.exe"; fs::is_regular_file(steam, ec)) all.push_back({{0}, steam});
  }
  if (all.empty()) {  // (the one .blend files open with)
    wchar_t cmd[1024];
    DWORD n = sizeof cmd;
    for (const wchar_t* key : {L"blendfile\\shell\\open\\command", L"Applications\\blender.exe\\shell\\open\\command"}) {
      n = sizeof cmd;
      if (RegGetValueW(HKEY_CLASSES_ROOT, key, nullptr, RRF_RT_REG_SZ, nullptr, cmd, &n) != ERROR_SUCCESS) continue;
      std::wstring p = cmd;
      if (!p.empty() && p[0] == L'"') p = p.substr(1, p.find(L'"', 1) - 1);
      if (fs::path exe = fs::path(p).parent_path() / L"blender.exe"; fs::is_regular_file(exe, ec)) return exe.wstring();
    }
    return L"";
  }
  return std::max_element(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; })->second.wstring();
}

bool ConvertWithBlender(const std::wstring& file, std::function<void(std::wstring, std::string)> done) {
  if (Busy()) return Status("Wait for the running job to finish, then drop the file again."), false;
  const std::wstring exe = BlenderExe();
  if (exe.empty())
    return done(L"", "Opening " + FileName(file) + " needs Blender, a free program from blender.org. Install it and drop the file again, or save your model as FBX."), true;
  RunInBackground([=] {
    Progress("Blender is opening " + FileName(file));
    std::error_code ec;
    size_t tag = std::hash<std::wstring>()(fs::path(file).lexically_normal().wstring());
    const fs::path dir = fs::path(g_game) / L"Mods" / L".convert" / L"rooms" / (fs::path(file).stem().wstring() + L"_" + std::to_wstring(tag % 100000));
    fs::create_directories(dir / L"pictures", ec);
    const fs::path py = dir / L"to_fbx.py", part = dir / L"part.fbx", out = dir / (fs::path(file).stem().wstring() + L".fbx");
    const std::string text = kScript;
    std::string why, log;
    fs::remove(part, ec);
    if (!svrfmt::WriteFile(PathStr(py), Bytes(text.begin(), text.end()))) {
      why = "the Mods folder can't be written to";
    } else {
      const std::wstring q = L"\"";
      const int code = RunWait(q + exe + L"\" --background --factory-startup --disable-autoexec --python-exit-code 4 --python \"" + py.wstring() + L"\" -- \"" + file +
                                   L"\" \"" + part.wstring() + L"\" \"" + (dir / L"pictures").wstring() + q, log);
      if (log.find("ROOM-ERROR") != std::string::npos) why = "there is no visible 3D object in it";
      else if (code || log.find("ROOM-OK") == std::string::npos || !fs::is_regular_file(part, ec)) why = "Blender could not open it";
      if (!why.empty()) Log("blender (" + std::to_string(code) + "): " + log.substr(log.size() > 3000 ? log.size() - 3000 : 0));
    }
    fs::remove(py, ec);
    fs::remove_all(dir / L"pictures", ec);
    if (why.empty()) {
      fs::rename(part, out, ec);
      if (ec) why = "the converted file can't be written";
    }
    fs::remove(part, ec);
    OnUiThread([=] { done(why.empty() ? out.wstring() : L"", why.empty() ? "" : FileName(file) + ": " + why + "."); });
  });
  return true;
}

}  // namespace mm
