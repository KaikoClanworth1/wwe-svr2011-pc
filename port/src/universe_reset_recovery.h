#pragma once
#include "universe_save_fingerprint.h"
#include <string>

namespace svr2011 {
inline std::filesystem::path UniverseResetMarker(const std::filesystem::path& saves){
 return saves/".universe-reset.pending";
}

inline bool StartUniverseResetRecovery(const std::filesystem::path& saves,const std::string& stamp,std::error_code& ec){
 auto temp=UniverseResetMarker(saves);temp+=".tmp";
 std::ofstream out(temp,std::ios::trunc);
 out<<"SVRRESET1 "<<stamp<<'\n';
 out.close();
 if(!out)return false;
 std::filesystem::rename(temp,UniverseResetMarker(saves),ec);
 return !ec;
}

enum class UniverseResetRecovery { None, Restored, Saved, Failed };

inline UniverseResetRecovery RecoverUniverseReset(const std::filesystem::path& saves){
 namespace fs=std::filesystem;
 const auto marker=UniverseResetMarker(saves);
 std::error_code ec;
 if(!fs::exists(marker,ec))return ec?UniverseResetRecovery::Failed:UniverseResetRecovery::None;
 std::string magic,stamp,extra;
 {
  std::ifstream in(marker);
  if(!(in>>magic>>stamp) || magic!="SVRRESET1" || stamp.size()>20 ||
      stamp.find_first_not_of("0123456789")!=std::string::npos || (in>>extra) || !in.eof())
   return UniverseResetRecovery::Failed;
 }
 const auto backup=saves.parent_path()/"Backups"/"UniverseReset"/stamp;
 const auto native=saves/"SaveData.dat";
 const auto active=UniverseCachedSaveHash(native),original=UniverseCachedSaveHash(backup/"SaveData.dat");
 if(!active || !original)return UniverseResetRecovery::Failed;
 if(active!=original){
  fs::remove(marker,ec);
  return ec?UniverseResetRecovery::Failed:UniverseResetRecovery::Saved;
 }

 const auto side=saves/".universe",snapshot=backup/"universe";
 const auto parked=backup/"interrupted",staged=backup/"universe.restore";
 const bool side_exists=fs::exists(side,ec);if(ec)return UniverseResetRecovery::Failed;
 const bool parked_exists=fs::exists(parked,ec);if(ec)return UniverseResetRecovery::Failed;
 // With both folders present, the previous attempt completed the swap.
 if(!side_exists || !parked_exists){
  const bool original_side=fs::exists(snapshot,ec);if(ec)return UniverseResetRecovery::Failed;
  if(original_side){
   if(!fs::is_directory(snapshot,ec) || ec)return UniverseResetRecovery::Failed;
   // Re-copy over the staging directory so an interrupted copy can be retried.
   fs::copy(snapshot,staged,fs::copy_options::recursive|fs::copy_options::overwrite_existing,ec);
   if(ec)return UniverseResetRecovery::Failed;
  }
  if(side_exists){
   fs::rename(side,parked,ec);
   if(ec)return UniverseResetRecovery::Failed;
  }
  if(original_side){
   fs::rename(staged,side,ec);
   if(ec)return UniverseResetRecovery::Failed;
  }
 }
 fs::remove(marker,ec);
 return ec?UniverseResetRecovery::Failed:UniverseResetRecovery::Restored;
}
}
