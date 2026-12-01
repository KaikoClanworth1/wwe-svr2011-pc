#pragma once
#include <filesystem>
#include <fstream>
#include <map>
#include <vector>
#include <string>
#include <functional>
#include <set>
#include <chrono>
#include <cstring>
namespace svr2011 {
// Explicit snapshot of mod-owned files only. Never snapshots/deletes Saves or
// follows symlinks. The durable copy remains available if restoration fails.
class UniverseEditFiles {
 std::filesystem::path folder,backup;
 std::map<std::filesystem::path,std::vector<char>> files;
 std::set<std::filesystem::path> nested;
 public:
 const auto& Backup()const{return backup;}
 bool Capture(const std::filesystem::path& root,std::string& error,const std::vector<std::filesystem::path>& mutable_nested={}){
  folder=root;backup=root.parent_path().parent_path()/"Backups"/"UniverseEdits"/std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  std::error_code ec;std::filesystem::create_directories(backup,ec);if(ec){error="Could not create an edit backup. Nothing changed.";return false;}
  if(std::filesystem::is_symlink(root,ec)){error="Linked Universe settings cannot be edited safely.";return false;}ec.clear();
  std::vector<std::filesystem::path> paths;
  if(std::filesystem::exists(root,ec))for(std::filesystem::directory_iterator it(root,ec),end;it!=end&&!ec;it.increment(ec)){
   if(it->is_symlink(ec)){error="Linked Universe settings cannot be edited safely.";return false;}
   if(it->is_regular_file(ec))paths.push_back(it->path().filename());
  }
  for(const auto& relative:mutable_nested){
   if(relative.empty()||relative.is_absolute()){error="Linked Universe settings cannot be edited safely.";return false;}
   for(const auto& part:relative)if(part==".."){error="Linked Universe settings cannot be edited safely.";return false;}
   nested.insert(relative);if(std::filesystem::exists(root/relative,ec))paths.push_back(relative);
  }
  uint64_t total=0;
  for(const auto& relative:paths){if(ec)break;const auto path=root/relative;
   if(std::filesystem::is_symlink(path,ec)||std::filesystem::is_symlink(path.parent_path(),ec)){error="Linked Universe settings cannot be edited safely.";return false;}
   const auto size=std::filesystem::file_size(path,ec);total+=size;
   if(ec||total>64*1024*1024){error="Universe edit backup is too large or unreadable.";return false;}
   std::ifstream in(path,std::ios::binary);std::vector<char> bytes(size);in.read(bytes.data(),bytes.size());
   if(!in){error="Could not read Universe settings. Nothing changed.";return false;}
   files.emplace(relative,std::move(bytes));std::filesystem::create_directories((backup/relative).parent_path(),ec);
   if(!ec)std::filesystem::copy_file(path,backup/relative,std::filesystem::copy_options::overwrite_existing,ec);
  }
  if(ec){error="Could not complete the edit backup. Nothing changed.";return false;}return true;
 }
 bool Restore(std::string& error)const{
  std::error_code ec;std::vector<std::filesystem::path> extra;
  if(std::filesystem::is_symlink(folder,ec)){error="Universe rollback stopped at a linked root. Backup: "+backup.string();return false;}ec.clear();
  if(std::filesystem::exists(folder,ec))for(std::filesystem::directory_iterator it(folder,ec),end;it!=end&&!ec;it.increment(ec)){
   if(it->is_symlink(ec)){error="Universe rollback stopped at a linked path. Backup: "+backup.string();return false;}
   if(it->is_regular_file(ec)&&!files.contains(it->path().lexically_relative(folder)))extra.push_back(it->path());
  }
  for(const auto& relative:nested)if(!files.contains(relative)&&std::filesystem::exists(folder/relative,ec))extra.push_back(folder/relative);
  for(const auto& path:extra)if(!ec)std::filesystem::remove(path,ec);
  for(const auto& [relative,bytes]:files){if(ec)break;const auto target=folder/relative;std::filesystem::create_directories(target.parent_path(),ec);if(ec)break;
   auto tmp=target;tmp+=".rollback";std::ofstream out(tmp,std::ios::binary|std::ios::trunc);out.write(bytes.data(),bytes.size());out.close();
   if(!out){error="Could not restore Universe settings. Backup: "+backup.string();return false;}
   std::filesystem::rename(tmp,target,ec);
  }
  if(ec){error="Could not restore all Universe settings. Backup: "+backup.string();return false;}return true;
 }
};
inline std::function<void()> UniverseEditBytes(uint8_t* b,uint32_t address,uint32_t size){
 std::vector<uint8_t> bytes;if(address)bytes.assign(b+address,b+address+size);
 return [b,address,bytes=std::move(bytes)]{if(address)std::memcpy(b+address,bytes.data(),bytes.size());};
}
std::function<void()> UniverseCaptureRosterEdit(uint8_t*);
std::function<void()> UniverseCaptureTitleEdit(uint8_t*);
std::function<void()> UniverseCapturePpvEdit(uint8_t*);
std::function<void()> UniverseCaptureAppearanceEdit(uint8_t*);
std::function<void()> UniverseCaptureStoryEdit(uint8_t*);
std::vector<std::filesystem::path> UniverseStoryEditFiles();
bool UniverseBeginEdit(uint8_t*,std::string&);
bool UniverseFinishEdit(bool,std::string&);
}
