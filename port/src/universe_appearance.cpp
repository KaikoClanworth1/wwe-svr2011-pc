#include "universe_tournaments.h"
#include "universe_edit_transaction.h"
#include "universe_appearance.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"
#include "universe_ppv_model.h"
#include "universe_ppv.h"
#include <fstream>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <iomanip>
#include <map>
#include <set>
#include <mutex>
#include <tuple>
#include <cstdio>
#include <array>
#include <rex/filesystem.h>
#include "../modmaker/svrfmt/pac.h"
#include "../modmaker/svrfmt/texture.h"
namespace svr2011 {
namespace {
std::mutex guard;
std::filesystem::path file,paint_saves;
std::vector<UniverseArenaChoice> paint_choices;
bool paint_scanned=false;
using Key=std::pair<uint32_t,uint32_t>;
std::map<Key,ShowAppearance> entries;
bool readable=true;
Key ShowKey(uint32_t show,uint32_t day){return {show,(show==5 || show==6)?day:0};}
bool Valid(const Key& key,const ShowAppearance& value){
  const auto [show,day]=key;
  return (show==1 || show==2 || show==4 || (show==6 && day<7) || (show==5 && day<100000 && day%7>=5 && (!PpvProtectedDate(day) || value.name.empty()))) &&
    value.name.size()<=kUniverseEventNameLimit && value.name.find_first_of("\r\n") == std::string::npos &&
    value.arena_mod.size()<=128 && value.arena_mod.find_first_of("/\\\r\n") == std::string::npos &&
    value.logo>=-1 && value.logo<17 && value.logo_mod.size()<=128 && value.logo_mod.find_first_of("/\\:\r\n")==std::string::npos && value.arena>=-1 && (value.arena<20 || value.arena==50 || value.arena==51);
}
}
namespace {
thread_local const UniverseNativeImage* drawing_image=nullptr;
}
std::function<void()> UniverseCaptureAppearanceEdit(uint8_t* b){
 std::lock_guard lock(guard);
 return [keep_entries=entries,keep_readable=readable]{std::lock_guard lock(guard);entries=keep_entries;readable=keep_readable;};
}
const UniverseNativeImage* UniverseDrawingImage(){return drawing_image;}
UniverseImageScope::UniverseImageScope(const UniverseNativeImage* image):previous(drawing_image){drawing_image=image;}
UniverseImageScope::~UniverseImageScope(){drawing_image=previous;}
const UniverseNativeImage* UniverseImage(const UniverseArenaChoice& choice,bool cover){
  if(choice.arena<0)return nullptr;
  using Key=std::tuple<int,std::string,bool,bool>;
  static std::mutex image_mutex;
  static std::map<Key,UniverseNativeImage> images;
  std::lock_guard lock(image_mutex);
  const Key key{choice.arena,choice.mod,choice.logo_image,cover};
  if(auto it=images.find(key);it!=images.end())return it->second.image.rgba.empty()?nullptr:&it->second;
  auto picture=LoadUniverseArenaPreview(choice.arena,choice.mod,choice.logo_image);
  auto it=images.emplace(key,UniverseNativeImage{std::move(picture),cover}).first;
  return it->second.image.rgba.empty()?nullptr:&it->second;
}
const UniverseNativeImage* UniverseSettingsThumbnail(uint32_t index){
  if(index>=3)return nullptr;
  // Embedded original PNGs: portable builds need no extra installed folders.
  static const auto pictures=[]{
    std::array<UniverseNativeImage,3> result;
#ifdef _WIN32
    const auto module=GetModuleHandleW(nullptr);
    for(uint32_t i=0;i<result.size();++i){
      const auto resource=FindResourceW(module,MAKEINTRESOURCEW(3101+i),MAKEINTRESOURCEW(10));
      if(!resource)continue;
      const auto handle=LoadResource(module,resource);
      const auto bytes=static_cast<const unsigned char*>(LockResource(handle));
      const auto size=SizeofResource(module,resource);
      int w=0,h=0,n=0;
      auto* pixels=bytes?stbi_load_from_memory(bytes,int(size),&w,&h,&n,4):nullptr;
      if(!pixels)continue;
      result[i].image={uint32_t(w),uint32_t(h),std::vector<uint8_t>(pixels,pixels+size_t(w)*h*4)};
      stbi_image_free(pixels);
    }
#endif
    return result;
  }();
  return pictures[index].image.rgba.empty()?nullptr:&pictures[index];
}
const UniverseNativeImage* UniverseCalendarLogo(uint32_t month){
  if(month>=16)return nullptr;
  static const auto pictures=[]{
    std::array<UniverseNativeImage,16> result;
    constexpr const char* names[]={"calender_rr","calender_cham","calender_WM","calender_back",
      "calender_ex","calender_bash","calender_Noc","calender_summer","calender_hell",
      "calender_brag_","calender_sur","calender_TLC","calender_RAW","calender_SD","calender_super","calender_ECW"};
    svrfmt::Bytes bytes;svrfmt::Epac archive;
    const auto path=rex::filesystem::GetExecutableFolder()/"pac/menu/menuHD.pac";
    if(!svrfmt::ReadFile(path.string(),bytes) || !svrfmt::EpacRead(bytes,archive))return result;
    for(const auto& group:archive.groups)for(const auto& entry:group.entries){
      if(entry.name!="USMI")continue;
      std::vector<svrfmt::PachEntry> children;
      if(!svrfmt::PachRead(entry.data,children))continue;
      for(const auto& child:children){
        std::vector<svrfmt::BundleTexture> textures;
        if(!svrfmt::BundleRead(svrfmt::Unpack(child.data),textures))continue;
        for(const auto& texture:textures)for(uint32_t i=0;i<16;++i)if(texture.name==names[i] && result[i].image.rgba.empty()){
          svrfmt::Image image;
          if(svrfmt::DdsDecode(texture.data,image))
            {result[i].image={uint32_t(image.w),uint32_t(image.h),std::move(image.rgba)};result[i].native_resolution=true;}
        }
      }
    }
    return result;
  }();
  return pictures[month].image.rgba.empty()?nullptr:&pictures[month];
}
const UniverseNativeImage* UniversePresentationImage(const UniverseArenaChoice& choice,bool background){
  if(choice.arena<0)return nullptr;
  using Key=std::tuple<int,std::string,bool>;
  static std::mutex image_mutex;
  static std::map<Key,UniverseNativeImage> images;
  std::lock_guard lock(image_mutex);
  const Key key{choice.arena,choice.mod,background};
  if(auto it=images.find(key);it!=images.end())return it->second.image.rgba.empty()?nullptr:&it->second;
  auto picture=LoadUniverseArenaPresentation(choice.arena,choice.mod,!background);
  auto it=images.emplace(key,UniverseNativeImage{std::move(picture),background}).first;
  return it->second.image.rgba.empty()?nullptr:&it->second;
}
namespace {
struct SelectionSurfaceAssets {std::map<std::string,UniverseNativeImage> images;std::set<uint64_t> hashes,badge_hashes;};
const SelectionSurfaceAssets& SelectionSurfaces(){
 static const auto assets=[]{
  SelectionSurfaceAssets result;svrfmt::Bytes bytes;svrfmt::Epac archive;
  const auto file=rex::filesystem::GetExecutableFolder()/"pac/menu/menuHD.pac";
  if(!svrfmt::ReadFile(file.string(),bytes) || !svrfmt::EpacRead(bytes,archive))return result;
  for(const auto& group:archive.groups)for(const auto& entry:group.entries){
   if(entry.name!="CHSI")continue;std::vector<svrfmt::PachEntry> children;if(!svrfmt::PachRead(entry.data,children))continue;
   for(const auto& child:children){std::vector<svrfmt::BundleTexture> textures;if(!svrfmt::BundleRead(svrfmt::Unpack(child.data),textures))continue;
    for(const auto& texture:textures){auto name=texture.name;if(name.ends_with(".dds"))name.resize(name.size()-4);
     const bool badge=name=="brandlogo_RAW" || name=="brandlogo_SD" || name=="brandlogo_ECW" || name=="brandlogo_FA" || name=="brandlogo_LGD" || name=="brandlogo_WCW";
     if(!badge && name!="SSBG01_RAW" && name!="SSBG01_SD" && name!="SSBG01_ECW" && name!="SSBG01_FA" && name!="SSBG01_LGD" && name!="SSBG01_WCW")continue;
     const size_t size=256*(badge?64:256);const auto& dds=texture.data;if(dds.size()<128+size || std::memcmp(dds.data()+84,"DXT5",4))continue;
     uint64_t hash=14695981039346656037ull;for(size_t i=128;i<128+size;++i)hash=(hash^dds[i])*1099511628211ull;
     if(badge){result.badge_hashes.insert(hash);continue;}result.hashes.insert(hash);
     if(result.images.contains(name))continue;svrfmt::Image decoded;if(!svrfmt::DdsDecode(dds,decoded) || decoded.w!=256 || decoded.h!=256)continue;
     UniverseNativeImage image;image.image={256,256,std::move(decoded.rgba)};image.selection_panel_only=true;result.images.emplace(name,std::move(image));
    }
   }
  }
  return result;
 }();return assets;
}
}
bool UniverseSelectionNativeTexture(uint32_t width,uint32_t height,uint64_t hash){return width==256 && height==256 && hash && SelectionSurfaces().hashes.contains(hash);}
bool UniverseSelectionNativeBadgeTexture(uint32_t width,uint32_t height,uint64_t hash){return width==256 && height==64 && hash && SelectionSurfaces().badge_hashes.contains(hash);}
const UniverseNativeImage* UniverseSelectionBadgeImage(const UniverseNativeImage* source){
 if(!source)return nullptr;static std::mutex mutex;static std::map<const UniverseNativeImage*,UniverseNativeImage> images;std::lock_guard lock(mutex);
 if(auto it=images.find(source);it!=images.end())return &it->second;
 auto image=*source;image.selection_panel_only=false;image.selection_badge_only=true;return &images.emplace(source,std::move(image)).first->second;
}
const UniverseNativeImage* UniverseSelectionPanelImage(const UniverseArenaChoice& choice){
 if(choice.mod.empty() && choice.arena>=0 && choice.arena<=2){
  const char* names[]={"SSBG01_SD","SSBG01_RAW","SSBG01_ECW"};const auto& images=SelectionSurfaces().images;const auto it=images.find(names[choice.arena]);if(it!=images.end())return &it->second;
 }
 return UniverseSelectionBackground(UniversePresentationImage(choice,false));
}
const UniverseNativeImage* UniverseSelectionBackground(const UniverseNativeImage* logo){
 if(!logo || logo->image.rgba.empty())return nullptr;
 static std::mutex mutex;static std::map<const UniverseNativeImage*,UniverseNativeImage> cache;std::lock_guard lock(mutex);
 if(auto it=cache.find(logo);it!=cache.end())return &it->second;
 // The original panel's mesh supplies perspective, lighting and its frame.
 // Use a neutral opaque steel plate so a previous brand cannot show through.
 UniverseNativeImage result;result.selection_panel_only=true;auto& image=result.image;image.width=image.height=512;image.rgba.resize(512*512*4);
 for(unsigned y=0;y<512;++y)for(unsigned x=0;x<512;++x){
  const unsigned light=18+(512-unsigned(std::abs(int(x)-256))*2)*14/512;
  const unsigned grain=((x*13+y*7)%11)/3;auto* px=&image.rgba[(y*512+x)*4];
  px[0]=light+grain;px[1]=light+grain;px[2]=light+grain+3;px[3]=255;
 }
 const auto& src=logo->image;int l=src.width,t=src.height,right=0,bottom=0;
 for(unsigned y=0;y<src.height;++y)for(unsigned x=0;x<src.width;++x)if(src.rgba[(size_t(y)*src.width+x)*4+3]>16){l=std::min(l,int(x));t=std::min(t,int(y));right=std::max(right,int(x)+1);bottom=std::max(bottom,int(y)+1);}
 if(right>l && bottom>t){
  // Center-crop to the panel's aspect before resizing: fill every UV without
  // allocating an oversized intermediate for very wide or tall custom logos.
  const int side=std::min(right-l,bottom-t);l+=(right-l-side)/2;t+=(bottom-t-side)/2;
  svrfmt::Image cropped{side,side,std::vector<uint8_t>(size_t(side)*side*4)};
  for(int y=0;y<side;++y)std::memcpy(cropped.rgba.data()+size_t(y)*side*4,src.rgba.data()+(size_t(y+t)*src.width+l)*4,side*4);
  const auto fitted=svrfmt::Resize(cropped,512,512);
  for(size_t p=0;p<image.rgba.size();p+=4){const auto* in=&fitted.rgba[p];auto* out=&image.rgba[p];for(int c=0;c<3;++c)out[c]=(unsigned(in[c])*in[3]+unsigned(out[c])*(255-in[3]))/255;}
 }
 return &cache.emplace(logo,std::move(result)).first->second;
}
const UniverseNativeImage* UniverseFreeAgentLogo(){
  static const auto logo=[]{
    UniverseNativeImage result;
    svrfmt::Bytes bytes;
    svrfmt::Epac archive;
    const auto path=rex::filesystem::GetExecutableFolder()/"pac/menu/menuHD.pac";
    if(!svrfmt::ReadFile(path.string(),bytes) || !svrfmt::EpacRead(bytes,archive))return result;
    for(const auto& group:archive.groups)for(const auto& entry:group.entries){
      if(entry.name!="UMSI")continue;
      std::vector<svrfmt::PachEntry> children;
      if(!svrfmt::PachRead(entry.data,children))continue;
      for(const auto& child:children){
        std::vector<svrfmt::BundleTexture> textures;
        if(!svrfmt::BundleRead(svrfmt::Unpack(child.data),textures))continue;
        for(const auto& texture:textures){
          if(texture.name!="brandlogo_FA")continue;
          svrfmt::Image decoded;
          if(!svrfmt::DdsDecode(texture.data,decoded))continue;
          // The original asset is a padded brand strip. Fit its visible logo.
          int left=decoded.w,top=decoded.h,right=0,bottom=0;
          for(int y=0;y<decoded.h;++y)for(int x=0;x<decoded.w;++x){
            if(decoded.rgba[(y*decoded.w+x)*4+3]<12)continue;
            left=std::min(left,x);top=std::min(top,y);
            right=std::max(right,x+1);bottom=std::max(bottom,y+1);
          }
          if(left>=right || top>=bottom)continue;
          result.image={uint32_t(right-left),uint32_t(bottom-top),{}};
          for(int y=top;y<bottom;++y){
            const auto start=decoded.rgba.begin()+(y*decoded.w+left)*4;
            result.image.rgba.insert(result.image.rgba.end(),start,start+(right-left)*4);
          }
          return result;
        }
      }
    }
    return result;
  }();
  return logo.image.rgba.empty()?nullptr:&logo;
}
const UniverseNativeImage* UniverseProfileBrandCard(const UniverseNativeImage* logo){
 if(!logo || logo->image.rgba.empty())return nullptr;
 static std::mutex mutex;static std::map<const UniverseNativeImage*,UniverseNativeImage> cards;std::lock_guard lock(mutex);
 if(auto found=cards.find(logo);found!=cards.end())return &found->second;
 auto& out=cards[logo];out.image={384,160,std::vector<uint8_t>(384*160*4)};
 // Translucent blue-grey native-style card with a bevel, never an opaque black tile.
 for(unsigned y=0;y<160;++y)for(unsigned x=0;x<384;++x){auto* px=out.image.rgba.data()+(y*384+x)*4;
  if(x+y<14 || (383-x)+(159-y)<14)continue;
  const bool edge=x<3 || x>=381 || y<3 || y>=157 || x+y<17 || (383-x)+(159-y)<17;
  px[0]=edge?98:12;px[1]=edge?115:28;px[2]=edge?130:43;px[3]=edge?190:65;
 }
 const auto& source=logo->image;const float scale=std::min(320.f/source.width,118.f/source.height);
 const auto fit=svrfmt::Resize({int(source.width),int(source.height),source.rgba},std::max(1,int(source.width*scale)),std::max(1,int(source.height*scale)));
 const int left=(384-fit.w)/2,top=(160-fit.h)/2;
 for(int y=0;y<fit.h;++y)for(int x=0;x<fit.w;++x){const auto at=(y*fit.w+x)*4,dst=((top+y)*384+left+x)*4;const auto a=unsigned(fit.rgba[at+3]),ba=unsigned(out.image.rgba[dst+3]),oa=a+ba*(255-a)/255;
  for(int k=0;k<3;++k)out.image.rgba[dst+k]=oa?uint8_t((unsigned(fit.rgba[at+k])*a+unsigned(out.image.rgba[dst+k])*ba*(255-a)/255)/oa):0;
  out.image.rgba[dst+3]=uint8_t(oa);}
 return &out;
}
const UniverseNativeImage* UniverseCalendarCard(uint32_t show,uint32_t day){
 const auto look=GetUniverseAppearance(show,day);auto logo=UniverseShowLogo(show,day);
 // An ordinary PPV's default is its own event theme, never Superstars.
 if(show==5 && !UniverseMinorAt(day) && look.logo<0 && look.logo_mod.empty()){
  const auto settings=UniversePpvSettings();const auto event=PpvAt(settings,day);
  return UniverseCalendarLogo(event?PpvNativeTemplate(event->template_month):(day/28)%12);
 }
 if(look.logo_mod.empty()){
  if(look.logo>=3 && look.logo<15)return UniverseCalendarLogo(look.logo-3);
  const auto index=look.logo==0?12u:look.logo==1?13u:look.logo==16?14u:look.logo==15?15u:show==1?12u:show==2?13u:show==4?15u:14u;
  if(look.logo!=2)if(const auto authored=UniverseCalendarLogo(index))return authored;
  // Unmodified native RAW/SD calendar widgets already have authored cards.
  if((show==1 && (look.logo<0 || look.logo==0)) || (show==2 && (look.logo<0 || look.logo==1)))return nullptr;
 }
 static std::mutex mutex;static std::map<std::pair<int,std::string>,UniverseNativeImage> cards;
 std::lock_guard lock(mutex);const auto key=std::make_pair(logo.arena,logo.mod);
 if(auto found=cards.find(key);found!=cards.end())return &found->second;
 if(!logo.mod.empty() && !logo.mod.starts_with("paint-") && !logo.mod.starts_with("builtin-")){
  const auto preview=LoadUniverseArenaPreview(logo.arena,logo.mod,false);
  if(!preview.rgba.empty())return &cards.emplace(key,UniverseNativeImage{preview,true,false,true}).first->second;
 }
 const auto background=UniversePresentationImage(logo,true),foreground=UniversePresentationImage(logo,false);
 if(!background || !foreground)return nullptr;
 auto& result=cards[key];auto& out=result.image;out={128,128,std::vector<uint8_t>(128*128*4)};result.cover=true;result.native_resolution=true;
 const auto& bg=background->image;const float scale=std::max(128.f/bg.width,128.f/bg.height);
 const auto resized=svrfmt::Resize({int(bg.width),int(bg.height),bg.rgba},std::max(128,int(bg.width*scale)),std::max(128,int(bg.height*scale)));
 for(int y=0;y<128;++y)for(int x=0;x<128;++x){const auto src=((y+(resized.h-128)/2)*resized.w+x+(resized.w-128)/2)*4,dst=(y*128+x)*4;for(int k=0;k<3;++k)out.rgba[dst+k]=uint8_t(resized.rgba[src+k]*.72f);out.rgba[dst+3]=255;}
 const auto& fg=foreground->image;const float fit=std::min(116.f/fg.width,78.f/fg.height);
 const auto stamp=svrfmt::Resize({int(fg.width),int(fg.height),fg.rgba},std::max(1,int(fg.width*fit)),std::max(1,int(fg.height*fit)));
 const int left=(128-stamp.w)/2,top=(128-stamp.h)/2;
 for(int y=0;y<stamp.h;++y)for(int x=0;x<stamp.w;++x){const auto src=(y*stamp.w+x)*4,dst=((top+y)*128+left+x)*4;const unsigned a=stamp.rgba[src+3];for(int k=0;k<3;++k)out.rgba[dst+k]=uint8_t((stamp.rgba[src+k]*a+out.rgba[dst+k]*(255-a))/255);}
 return &result;
}
namespace {
constexpr size_t kPaintSlotBytes=0x604CC;
uint32_t PaintU32(const uint8_t* p){return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];}
std::string PaintKey(unsigned page,unsigned slot){char text[24];std::snprintf(text,sizeof(text),"paint-p%02u-s%02u",page,slot);return text;}
bool PaintSlot(unsigned page,unsigned slot,std::vector<uint8_t>& bytes){
 if(page<1||page>10||slot<1||slot>20||paint_saves.empty())return false;
 const bool first=page==1;char name[24];std::snprintf(name,sizeof(name),"p%02u_s%02u.bin",page,slot);
 std::ifstream in(first?paint_saves/"00PaintTool.pt":paint_saves/".paint"/name,std::ios::binary|std::ios::ate);if(!in)return false;
 if(in.tellg()!=std::streamoff(first?8+20*kPaintSlotBytes+4:kPaintSlotBytes))return false;
 if(first){uint8_t head[8];in.seekg(0);in.read((char*)head,8);if(PaintU32(head)!=0x02A78E9A||PaintU32(head+4)!=3)return false;}
 in.seekg(first?8+(slot-1)*kPaintSlotBytes:0);bytes.resize(kPaintSlotBytes);in.read((char*)bytes.data(),bytes.size());
 return bool(in)&&PaintU32(bytes.data()+28)!=0&&PaintU32(bytes.data()+36)==256&&PaintU32(bytes.data()+40)==256;
}
}
std::vector<UniverseArenaChoice> UniverseLogoChoices(){
 auto result=UniverseArenaChoices();
 result.push_back({5,"builtin-breaking-point","BREAKING POINT",true});
 result.push_back({13,"builtin-judgment-day","JUDGMENT DAY",true});
 if(std::any_of(result.begin(),result.end(),[](const auto& c){return c.arena==51 && c.mod.empty();}))result.push_back({51,"builtin-wcw-nitro","WCW NITRO",true});
 std::lock_guard lock(guard);
 if(!paint_scanned){paint_scanned=true;std::vector<uint8_t> bytes;
  for(unsigned page=1;page<=10;++page)for(unsigned slot=1;slot<=20;++slot)if(PaintSlot(page,slot,bytes))
   paint_choices.push_back({1,PaintKey(page,slot),"PAINT TOOL "+std::to_string(page)+" / "+std::to_string(slot),true});
 }
 result.insert(result.end(),paint_choices.begin(),paint_choices.end());return result;
}
UniversePreviewImage LoadUniversePaintLogo(const std::string& key){
 unsigned page=0,slot=0;if(std::sscanf(key.c_str(),"paint-p%u-s%u",&page,&slot)!=2||key!=PaintKey(page,slot))return {};
 std::lock_guard lock(guard);std::vector<uint8_t> bytes;if(!PaintSlot(page,slot,bytes))return {};
 UniversePreviewImage image{256,256,std::vector<uint8_t>(256*256*4)};
 // Slot-relative +44 is the lossless ARGB editing canvas (+52 in the whole-file slot view).
 for(unsigned i=0;i<256*256;++i){const auto p=bytes.data()+44+i*4;auto q=image.rgba.data()+i*4;q[0]=p[1];q[1]=p[2];q[2]=p[3];q[3]=p[0];}
 return image;
}
UniverseArenaChoice UniverseShowLogo(uint32_t show,uint32_t day){
 const auto look=GetUniverseAppearance(show,day);
 if(!look.logo_mod.empty())for(auto choice:UniverseLogoChoices())if(choice.mod==look.logo_mod){choice.logo_image=true;return choice;}
 constexpr int arenas[]={1,0,50,9,10,11,12,16,15,14,4,6,18,7,8,2,17};
 return {look.logo>=0 && look.logo<17?arenas[look.logo]:show==1?1:show==2?0:show==4?50:17,look.logo_mod,UniverseEventDisplayName(show,day,look),true};
}
std::string UniverseEventDisplayName(uint32_t show,uint32_t day,const ShowAppearance& look){
  if(!look.name.empty())return look.name;
  if(!look.logo_mod.empty())for(const auto& choice:UniverseLogoChoices())if(choice.mod==look.logo_mod)return choice.name;
  if(look.logo==15)return "ECW";
  if(look.logo==16)return "SUPERSTARS";
  constexpr const char* weekly[]={"RAW","SMACKDOWN","NXT"};
  if(look.logo>=0 && look.logo<3)return weekly[look.logo];
  if(look.logo>=3 && look.logo<15)return PpvTemplateName(look.logo-3);
  if(show==6 || (show==5 && UniverseMinorAt(day)))return "MINOR SHOW";
  if(show==5)return PpvTemplateName((day/28)%12);
  return show==1?weekly[0]:show==2?weekly[1]:weekly[2];
}
namespace {
std::mutex universe_ticker_mutex;
svrfmt::Bytes universe_ticker_atlas;
}
void UniverseRememberTickerAtlas(std::span<const uint8_t> bytes){
  std::lock_guard lock(universe_ticker_mutex);
  if(universe_ticker_atlas.empty())universe_ticker_atlas.assign(bytes.begin(),bytes.end());
}
const UniverseNativeImage* UniverseTickerImage(const UniverseArenaChoice& choice){
  using Key=std::pair<int,std::string>;
  static std::mutex mutex;
  static std::map<Key,UniverseNativeImage> images;
  std::lock_guard lock(mutex);
  const Key key{choice.arena,choice.mod};
  if(auto it=images.find(key);it!=images.end())return it->second.image.rgba.empty()?nullptr:&it->second;
  const auto source=LoadUniverseArenaPresentation(choice.arena,choice.mod,true);
  if(source.rgba.empty())return nullptr;
  svrfmt::Image atlas;
  svrfmt::Bytes bytes;
  {
    std::lock_guard lock(universe_ticker_mutex);
    bytes=universe_ticker_atlas;
  }
  if(!svrfmt::DdsDecode(bytes,atlas) || atlas.w!=512 || atlas.h!=512)return nullptr;
  // E147 occupies this rectangle; the ASCII and all other logo glyphs remain intact.
  for(int y=120;y<224;++y)std::fill_n(atlas.rgba.data()+(y*512)*4,288*4,0);
  const float scale=std::min(220.f/source.width,44.f/source.height);
  const auto fitted=svrfmt::Resize({int(source.width),int(source.height),source.rgba},
    std::max(1,int(source.width*scale)),std::max(1,int(source.height*scale)));
  const int x=(288-fitted.w)/2,y=164+(44-fitted.h)/2;
  for(int row=0;row<fitted.h;++row)std::memcpy(atlas.rgba.data()+((y+row)*512+x)*4,
    fitted.rgba.data()+row*fitted.w*4,fitted.w*4);
  UniverseNativeImage result{{512,512,std::move(atlas.rgba)},false,true};
  return &images.emplace(key,std::move(result)).first->second;
}
void LoadUniverseAppearance(const std::filesystem::path& saves){
  std::lock_guard lock(guard);
  file=saves/".universe"/"appearance.cfg";paint_saves=saves;paint_choices.clear();paint_scanned=false;
  entries.clear();readable=true;
  if(!std::filesystem::exists(file))return;
  std::ifstream in(file);std::string magic;
  if(!(in>>magic) || (magic!="SVRLOOK1" && magic!="SVRLOOK2")){readable=false;return;}
  std::map<Key,ShowAppearance> loaded;
  while(in>>std::ws && in.peek()!=EOF){
    Key key;ShowAppearance value;
    if(!(in>>key.first>>key.second>>value.logo>>value.arena>>std::quoted(value.name)>>std::quoted(value.arena_mod)) ||
       (magic=="SVRLOOK2" && !(in>>std::quoted(value.logo_mod))) || !Valid(key,value) || loaded.size()>=2048 || !loaded.emplace(key,value).second){readable=false;return;}
  }
  if(!in.eof()){readable=false;return;}
  entries=std::move(loaded);
}
static ShowAppearance GetUniverseAppearanceImpl(uint32_t show,uint32_t day,bool hide_tournament){
  if(show==5 && UniverseMinorAt(day)){show=6;day%=7;}
  std::lock_guard lock(guard);
  const auto name=show==5 && !hide_tournament?UniverseTournamentEventName(day):std::string{};
  const auto display=[&](ShowAppearance value){
    if(!name.empty()){
      value.name=name;
      constexpr auto kotr="king_of_the_ring_1998_wwe13";
      const auto arenas=UniverseArenaChoices();
      if(std::ranges::any_of(arenas,[&](const auto& choice){return choice.mod==kotr;})){
       value.arena_mod=kotr;value.logo_mod=kotr;
      }
    }
    return value;
  };
  auto it=entries.find(ShowKey(show,day));
  if(it!=entries.end())return display(it->second);
  const ShowAppearance* prior=nullptr;uint32_t latest=0;
  if(show==5)for(const auto& [key,value]:entries)
    if(key.first==5 && key.second<day && key.second%336==day%336 && (!prior || key.second>latest)){
      prior=&value;latest=key.second;
    }
  return display(prior?*prior:ShowAppearance{});
}
ShowAppearance GetUniverseAppearance(uint32_t show,uint32_t day){
  return GetUniverseAppearanceImpl(show,day,false);
}
ShowAppearance UniverseAppearanceWithoutTournament(uint32_t show,uint32_t day){
  return GetUniverseAppearanceImpl(show,day,true);
}
bool SaveUniverseAppearance(uint32_t show,uint32_t day,const ShowAppearance& value){
  std::lock_guard lock(guard);
  const auto key=ShowKey(show,day);
  if(!readable || file.empty() || !Valid(key,value))return false;
  auto next=entries;
  if(value==ShowAppearance{} && show!=5)next.erase(key);else next[key]=value;
  if(next.size()>2048)return false;
  std::error_code error;std::filesystem::create_directories(file.parent_path(),error);
  if(error)return false;
  auto temporary=file;temporary+=".tmp";
  std::ofstream out(temporary);out<<"SVRLOOK2\n";
  for(const auto& [id,entry]:next)out<<id.first<<' '<<id.second<<' '<<entry.logo<<' '<<entry.arena<<' '
    <<std::quoted(entry.name)<<' '<<std::quoted(entry.arena_mod)<<' '<<std::quoted(entry.logo_mod)<<'\n';
  out.close();if(!out)return false;
  std::filesystem::rename(temporary,file,error);if(error)return false;
  entries=std::move(next);return true;
}
}
