#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <algorithm>
#include <iterator>
namespace svr2011 {
inline constexpr bool UniverseLanguageSpanish(uint32_t language){return language==5;}
struct UniverseTranslation {std::string_view english,spanish;};
inline constexpr UniverseTranslation kUniverseSpanish[]={
#include "universe_locale_es.inc"
};
inline size_t UniverseTextLength(std::string_view text){size_t n=0;for(unsigned char c:text)n+=(c&0xC0)!=0x80;return n;}
inline size_t UniverseTextColumns(std::string_view text){size_t longest=0;while(true){const auto end=text.find('\n');longest=std::max(longest,UniverseTextLength(text.substr(0,end)));if(end==std::string_view::npos)return longest;text.remove_prefix(end+1);}}
inline std::string UniverseTranslateFor(std::string_view text,bool spanish,unsigned depth=0){
 if(!spanish || text.empty() || depth>20)return std::string(text);
 for(const auto& row:kUniverseSpanish)if(text==row.english)return std::string(row.spanish);
 if(text.ends_with(":"))return UniverseTranslateFor(text.substr(0,text.size()-1),true,depth+1)+":";
 if(text.starts_with("< ") && text.ends_with(" >"))return "< "+UniverseTranslateFor(text.substr(2,text.size()-4),true,depth+1)+" >";
 // Translate complete UI fragments. No word-by-word replacements in names.
 const UniverseTranslation* prefix=nullptr;const UniverseTranslation* suffix=nullptr;
 for(const auto& row:kUniverseSpanish){const auto key=row.english;if(key.size()<4 || key==row.spanish)continue;
  if(key.back()==' ' && text.starts_with(key) && (!prefix||key.size()>prefix->english.size()))prefix=&row;
  if(key.front()==' ' && text.ends_with(key) && (!suffix||key.size()>suffix->english.size()))suffix=&row;
 }
 if(prefix)return std::string(prefix->spanish)+UniverseTranslateFor(text.substr(prefix->english.size()),true,depth+1);
 if(suffix)return UniverseTranslateFor(text.substr(0,text.size()-suffix->english.size()),true,depth+1)+std::string(suffix->spanish);
 for(const auto& row:kUniverseSpanish){const auto key=row.english;
  if(key.size()<5 || key==row.spanish || (key.front()!=' '&&key.back()!=' '))continue;
  const auto pos=text.find(key);if(pos!=std::string_view::npos)
   return UniverseTranslateFor(text.substr(0,pos),true,depth+1)+std::string(row.spanish)+UniverseTranslateFor(text.substr(pos+key.size()),true,depth+1);
 }
 for(const auto separator:{std::string_view("\n"),std::string_view("  "),std::string_view(" / "),std::string_view(" | "),std::string_view(": "),std::string_view(" - ")}){
  const auto pos=text.find(separator);if(pos==std::string_view::npos)continue;
  return UniverseTranslateFor(text.substr(0,pos),true,depth+1)+std::string(separator)+UniverseTranslateFor(text.substr(pos+separator.size()),true,depth+1);
 }
 const auto sentence=text.find(". ");if(sentence!=std::string_view::npos)
  return UniverseTranslateFor(text.substr(0,sentence+1),true,depth+1)+" "+UniverseTranslateFor(text.substr(sentence+2),true,depth+1);
 // Trim only for lookup; preserve native layout whitespace exactly.
 const auto first=text.find_first_not_of(' '),last=text.find_last_not_of(' ');
 if(first!=std::string_view::npos && (first || last+1<text.size()))
  return std::string(text.substr(0,first))+UniverseTranslateFor(text.substr(first,last-first+1),true,depth+1)+std::string(text.substr(last+1));
 return std::string(text);
}
bool UniverseSpanish();
std::string UniverseUiText(std::string_view);
}
