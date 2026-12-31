#include "motion_fbx.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

#include "../rig_map.h"
#include "ufbx.h"

namespace svrfmt {
namespace {

// The 21 bones a 2011 motion turns; those before kNeeded must be in the file.
const char* const kBones[] = {"root", "l_ninoude", "l_kote", "l_te", "r_ninoude", "r_kote", "r_te", "l_momo", "l_sune", "l_ashi", "r_momo", "r_sune", "r_ashi",
                              "atama", "kubi", "koshi", "mune", "l_sakotsu", "r_sakotsu", "l_tsumasaki", "r_tsumasaki"};
constexpr int kNeeded = 14;

struct Person {
  std::string name, rig;
  std::vector<const ufbx_node*> nodes;            // the armature's bones
  std::map<std::string, const ufbx_node*> bone;   // 2011 name -> bone
  std::vector<const ufbx_anim_stack*> takes;
};

std::string Text(const ufbx_string& s) { return {s.data, s.length}; }

struct Scene {
  ufbx_scene* s = nullptr;
  std::vector<Person> people;
  ~Scene() { ufbx_free_scene(s); }
};

bool Open(const std::string& path, Scene& sc, std::string& err) {
  ufbx_load_opts lo = {};  // (the file's own axes and units)
  lo.ignore_geometry = true, lo.ignore_embedded = true;
  lo.ignore_missing_external_files = true;
  ufbx_error ue;
  sc.s = ufbx_load_file(path.c_str(), &lo, &ue);
  if (!sc.s) return err = "This file can't be read as an FBX (" + Text(ue.description) + ").", false;
  std::set<const ufbx_node*> skinned;
  for (size_t i = 0; i < sc.s->skin_clusters.count; ++i)
    if (const ufbx_node* n = sc.s->skin_clusters.data[i]->bone_node) skinned.insert(n);
  const auto is_bone = [&](const ufbx_node* n) { return n->bone || skinned.count(n); };
  std::vector<std::pair<const ufbx_node*, std::vector<const ufbx_node*>>> groups;  // by what the topmost bone hangs on
  for (size_t i = 0; i < sc.s->nodes.count; ++i) {
    const ufbx_node* n = sc.s->nodes.data[i];
    if (n->is_root || !is_bone(n)) continue;
    const ufbx_node* top = n;
    for (const ufbx_node* p = n->parent; p; p = p->parent)
      if (is_bone(p)) top = p;
    if (top->parent && !top->parent->is_root) top = top->parent;
    auto g = std::find_if(groups.begin(), groups.end(), [&](const auto& a) { return a.first == top; });
    if (g == groups.end()) groups.push_back({top, {}}), g = std::prev(groups.end());
    g->second.push_back(n);
  }
  std::string lacks;
  bool still = false;
  for (auto& [top, nodes] : groups) {
    std::vector<mm::RigBone> rig;
    std::map<const ufbx_node*, int> at;
    for (const ufbx_node* n : nodes) {
      mm::RigBone b;
      b.name = Text(n->name);
      for (const ufbx_node* p = n->parent; p && b.parent < 0; p = p->parent)
        if (const auto it = at.find(p); it != at.end()) b.parent = it->second;
      at[n] = int(rig.size());
      rig.push_back(std::move(b));
    }
    Person p;
    p.name = Text(top->name), p.nodes = nodes, p.rig = mm::DetectRig(rig);
    const std::vector<std::string> map = mm::MapRig(rig);
    for (size_t i = 0; i < map.size(); ++i)
      if (!map[i].empty()) p.bone.emplace(map[i], nodes[i]);
    std::string missing;
    for (int k = 0; k < kNeeded; ++k)
      if (!p.bone.count(kBones[k])) {
        static const std::map<std::string, const char*> kSay = {{"root", "hips"}, {"ninoude", "upper arm"}, {"kote", "forearm"}, {"te", "hand"}, {"momo", "thigh"}, {"sune", "shin"}, {"ashi", "foot"}, {"atama", "head"}};
        const std::string b = kBones[k];
        const bool side = b.size() > 2 && b[1] == '_';
        missing += (missing.empty() ? "" : ", ") + std::string(side ? b[0] == 'l' ? "left " : "right " : "") + kSay.at(side ? b.substr(2) : b);
      }
    if (!missing.empty()) {
      if (nodes.size() >= 10 && lacks.empty()) lacks = missing;
      continue;
    }
    // his takes: those that really turn or move his bones (Blender writes every action for everybody in the file)
    std::set<const ufbx_element*> mine;
    for (const ufbx_node* n : nodes)
      for (const ufbx_node* q = n; q; q = q->parent) mine.insert(&q->element);
    for (size_t i = 0; i < sc.s->anim_stacks.count; ++i) {
      const ufbx_anim_stack* st = sc.s->anim_stacks.data[i];
      bool moves = false;
      for (size_t l = 0; l < st->layers.count && !moves; ++l)
        for (size_t k = 0; k < st->layers.data[l]->anim_props.count && !moves; ++k) {
          const ufbx_anim_prop& a = st->layers.data[l]->anim_props.data[k];
          if (!mine.count(a.element) || !a.anim_value) continue;
          for (const ufbx_anim_curve* c : a.anim_value->curves) moves |= c && c->max_value - c->min_value > 1.0;  // (degrees or cm)
        }
      if (moves && st->time_end - st->time_begin > 0.05) p.takes.push_back(st);
    }
    if (p.takes.empty()) still = true;
    else sc.people.push_back(std::move(p));
  }
  if (!sc.people.empty()) return true;
  err = still          ? "The body in this file has no animation. In Blender, tick Bake Animation when you export it."
        : !lacks.empty() ? "The body's bones aren't recognised by their names. Not found: " + lacks + "."
                         : "There is no body with bones in this file.";
  return false;
}

std::string TakeName(const ufbx_anim_stack* st, size_t i) {
  std::string n = Text(st->name);
  if (const size_t bar = n.rfind('|'); bar != std::string::npos) n = n.substr(bar + 1);  // (Blender: Armature|Action)
  return n.empty() ? "Animation " + std::to_string(i + 1) : n;
}

void Put(std::vector<float>& out, const ufbx_matrix& m) {
  out.push_back(float(m.cols[3].x)), out.push_back(float(m.cols[3].y)), out.push_back(float(m.cols[3].z));
  double c[3][3];
  for (int k = 0; k < 3; ++k) {
    const ufbx_vec3 v = m.cols[k];
    const double len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    c[k][0] = v.x / std::max(1e-12, len), c[k][1] = v.y / std::max(1e-12, len), c[k][2] = v.z / std::max(1e-12, len);
  }
  for (int r = 0; r < 3; ++r)
    for (int k = 0; k < 3; ++k) out.push_back(float(c[k][r]));
}

}  // namespace

std::vector<FbxPerson> FbxPeople(const std::string& path, std::string& err) {
  Scene sc;
  std::vector<FbxPerson> out;
  if (!Open(path, sc, err)) return out;
  for (const auto& p : sc.people) {
    FbxPerson o;
    o.name = p.name, o.rig = p.rig;
    for (size_t i = 0; i < p.takes.size(); ++i) o.takes.push_back({TakeName(p.takes[i], i), p.takes[i]->time_end - p.takes[i]->time_begin});
    const auto low = [](std::string s) {
      for (char& c : s) c = char(c >= 'A' && c <= 'Z' ? c + 32 : c);
      return s;
    };
    o.best = int(out.size()) < int(o.takes.size()) && !out.empty() ? int(out.size()) : 0;
    for (size_t i = o.takes.size(); i-- > 0 && !o.name.empty();)
      if (low(o.takes[i].name).find(low(o.name)) != std::string::npos) o.best = int(i);
    out.push_back(std::move(o));
  }
  return out;
}

bool WriteFbxMotion(const std::string& path, int person, int take, const std::string& out, std::string& err) {
  Scene sc;
  if (!Open(path, sc, err)) return false;
  if (person < 0 || person >= int(sc.people.size()) || take < 0 || take >= int(sc.people[size_t(person)].takes.size()))
    return err = "The file has changed since it was picked: pick it again.", false;
  const Person& p = sc.people[size_t(person)];
  const ufbx_anim_stack* st = p.takes[size_t(take)];
  std::vector<std::pair<std::string, const ufbx_node*>> use;
  for (const char* b : kBones)
    if (const auto it = p.bone.find(b); it != p.bone.end()) use.push_back({b, it->second});

  // the rest pose: the file's bind pose, else the skin's; a bone in neither goes with the nearest one above it that is
  std::map<const ufbx_node*, ufbx_matrix> rest;
  for (size_t i = 0; i < sc.s->skin_clusters.count; ++i) {
    const ufbx_skin_cluster* c = sc.s->skin_clusters.data[i];
    if (c->bone_node) rest.emplace(c->bone_node, c->bind_to_world);
  }
  for (size_t i = 0; i < sc.s->poses.count; ++i) {
    const ufbx_pose* q = sc.s->poses.data[i];
    if (!q->is_bind_pose) continue;
    for (size_t k = 0; k < q->bone_poses.count; ++k)
      if (q->bone_poses.data[k].bone_node) rest.emplace(q->bone_poses.data[k].bone_node, q->bone_poses.data[k].bone_to_world);
  }
  int bound = 0;
  for (const auto& [b, n] : use) bound += int(rest.count(n));
  const bool has_rest = bound >= 8;
  std::vector<float> data;
  for (const auto& [b, n] : use) {
    ufbx_matrix m = n->node_to_world;
    if (has_rest)
      for (const ufbx_node* q = n; q; q = q->parent)
        if (const auto it = rest.find(q); it != rest.end()) {
          const ufbx_matrix inv = ufbx_matrix_invert(&q->node_to_world), rel = ufbx_matrix_mul(&inv, &n->node_to_world);
          m = q == n ? it->second : ufbx_matrix_mul(&it->second, &rel);
          break;
        }
    Put(data, m);
  }
  const int frames = std::min(900, int(std::floor((st->time_end - st->time_begin) * 60 + 0.5)) + 1);
  for (int f = 0; f < frames; ++f) {
    ufbx_error ue;
    ufbx_scene* s = ufbx_evaluate_scene(sc.s, st->anim, st->time_begin + f / 60.0, nullptr, &ue);
    if (!s) return err = "The animation can't be read (" + Text(ue.description) + ").", false;
    for (const auto& [b, n] : use) Put(data, s->nodes.data[n->typed_id]->node_to_world);
    ufbx_free_scene(s);
  }
  for (const float v : data)
    if (!std::isfinite(v)) return err = "The animation holds broken numbers.", false;
  static const int kUp[][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  std::string head = "{\"frames\":" + std::to_string(frames) + ",\"rest\":" + (has_rest ? "true" : "false");
  if (const int up = int(sc.s->settings.axes.up); up >= 0 && up < 6)
    head += ",\"up\":[" + std::to_string(kUp[up][0]) + "," + std::to_string(kUp[up][1]) + "," + std::to_string(kUp[up][2]) + "]";
  head += ",\"joints\":[";
  for (size_t i = 0; i < use.size(); ++i) head += (i ? ",\"" : "\"") + use[i].first + "\"";
  head += "]}\n";
  std::ofstream f(std::filesystem::u8path(out), std::ios::binary);
  f.write(head.data(), std::streamsize(head.size()));
  f.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size() * 4));
  f.close();
  if (!f) return err = "The animation can't be written to the game folder's Mods.", false;
  return true;
}

}  // namespace svrfmt
