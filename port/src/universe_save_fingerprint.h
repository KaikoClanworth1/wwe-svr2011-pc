#pragma once
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <cstdint>
namespace svr2011 {
class UniverseSaveHashCache {
 struct Entry {std::filesystem::file_time_type time;uintmax_t size;uint64_t hash;};
 std::mutex mutex;std::map<std::filesystem::path,Entry> entries;uint64_t reads=0;
 public:
 uint64_t Reads()const{return reads;}
 void Invalidate(const std::filesystem::path& path){std::lock_guard lock(mutex);entries.erase(path.lexically_normal());}
 uint64_t Get(const std::filesystem::path& path){
  std::lock_guard lock(mutex);const auto key=path.lexically_normal();std::error_code ec;
  const auto time=std::filesystem::last_write_time(path,ec);if(ec){entries.erase(key);return 0;}
  const auto size=std::filesystem::file_size(path,ec);if(ec){entries.erase(key);return 0;}
  if(const auto it=entries.find(key);it!=entries.end()&&it->second.time==time&&it->second.size==size)return it->second.hash;
  std::ifstream in(path,std::ios::binary);if(!in)return 0;
  ++reads;uint64_t hash=14695981039346656037ull;char data[8192];
  while(in){in.read(data,sizeof(data));for(std::streamsize i=0;i<in.gcount();++i)hash=(hash^uint8_t(data[i]))*1099511628211ull;}
  if(!in.eof())return 0;
  const auto after_time=std::filesystem::last_write_time(path,ec);if(ec||after_time!=time)return 0;
  const auto after_size=std::filesystem::file_size(path,ec);if(ec||after_size!=size)return 0;
  entries[key]={time,size,hash};return hash;
 }
};
inline UniverseSaveHashCache& UniverseSaveHashes(){static UniverseSaveHashCache cache;return cache;}
inline uint64_t UniverseCachedSaveHash(const std::filesystem::path& path){return UniverseSaveHashes().Get(path);}
inline void UniverseInvalidateSaveHash(const std::filesystem::path& path){UniverseSaveHashes().Invalidate(path);}
}
