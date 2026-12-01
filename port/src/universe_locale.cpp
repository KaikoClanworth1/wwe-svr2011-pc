#include "svr2011_pch.h"
#include "universe_locale.h"
#include <unordered_map>
namespace svr2011 {
bool UniverseSpanish(){
 // Native game language changes apply on restart. Keep our UI in the same
 // startup language, even if the graphics language setting changes mid-game.
 static const bool spanish=UniverseLanguageSpanish(rex::cvar::Query<uint32_t>("user_language"));
 return spanish;
}
std::string UniverseUiText(std::string_view text){
 if(!UniverseSpanish())return std::string(text);
 // Forms draw every frame; cache complete captions without sharing host/guest
 // UI thread state. Never write translated values back to configuration files.
 thread_local std::unordered_map<std::string,std::string> captions;
 const std::string key(text);if(auto found=captions.find(key);found!=captions.end())return found->second;
 auto value=UniverseTranslateFor(text,true);if(captions.size()>=4096)captions.clear();
 captions.emplace(key,value);return value;
}
}
