#include "universe_locale.h"
// Host input and arena thumbnail textures for the native editor.
#include "universe_native_editor.h"
#include "universe_match_stakes.h"
#include "universe_shows.h"
#include "pad_icons.h"
#include "universe_native_editor_model.h"
#include "universe_appearance.h"
#include "universe_schedule_native.h"
#include "keyboard_typing.h"
#include <rex/ui/immediate_drawer.h>
#include <algorithm>
#include <map>
#include <tuple>
#include <rex/input/input_system.h>
#include <rex/ui/imgui_dialog.h>
#include <imgui.h>
#include <chrono>
#include <cctype>
#include <cmath>
namespace svr2011 {
namespace {
ImFont* editor_font=nullptr;
class EditorInput final:public rex::ui::ImGuiDialog {
 public:EditorInput(rex::ui::ImGuiDrawer* d,rex::ui::ImmediateDrawer* graphics,rex::input::InputSystem* i):ImGuiDialog(d),input(i),graphics(graphics){}
 private:
  rex::input::InputSystem* input;uint16_t previous=0;bool was_open=false,arming=false;
  std::chrono::steady_clock::time_point next{};
  rex::ui::ImmediateDrawer* graphics;
  using ArenaKey=std::tuple<int,std::string,bool>;
  std::map<ArenaKey,std::unique_ptr<rex::ui::ImmediateTexture>> thumbnails;
  bool typing=false;
  rex::ui::ImmediateTexture* Thumbnail(int arena,const std::string& mod,bool logo=false){
    const ArenaKey key{arena,mod,logo};
    if(auto it=thumbnails.find(key);it!=thumbnails.end())return it->second.get();
    const auto image=LoadUniverseArenaPreview(arena,mod,logo);
    auto texture=image.rgba.empty()?nullptr:graphics->CreateTexture(image.width,image.height,
      rex::ui::ImmediateTextureFilter::kLinear,false,image.rgba.data());
    return thumbnails.emplace(key,std::move(texture)).first->second.get();
  }
  std::map<const UniverseNativeImage*,std::unique_ptr<rex::ui::ImmediateTexture>> editor_textures;
  void DrawEditorArtwork(const ImGuiIO& io){
    if(!graphics)return;
    const auto artwork=UniverseNativeEditorArtwork();const auto outlines=UniverseNativeEditorOutlines();
    if(artwork.empty() && outlines.empty())return;
    const float scale=std::min(io.DisplaySize.x/640.f,io.DisplaySize.y/360.f);
    const float ox=(io.DisplaySize.x-640*scale)*.5f,oy=(io.DisplaySize.y-360*scale)*.5f;
    auto* draw=ImGui::GetForegroundDrawList();
    for(const auto& item:artwork){
      if(!item.image || item.width<=0 || item.height<=0)continue;
      const auto& pixels=item.image->image;
      auto found=editor_textures.find(item.image);
      if(found==editor_textures.end())found=editor_textures.emplace(item.image,
        graphics->CreateTexture(pixels.width,pixels.height,rex::ui::ImmediateTextureFilter::kLinear,false,pixels.rgba.data())).first;
      if(!found->second)continue;
      const float fit=std::min(item.width/float(pixels.width),item.height/float(pixels.height));
      const float width=pixels.width*fit,height=pixels.height*fit;
      const float left=item.left+(item.width-width)*.5f,top=item.top+(item.height-height)*.5f;
      const ImVec2 clip_min(ox+item.left*scale,oy+item.top*scale),clip_max(clip_min.x+item.width*scale,clip_min.y+item.height*scale);
      draw->PushClipRect(clip_min,clip_max,true);
      draw->AddImage(reinterpret_cast<ImTextureID>(found->second.get()),
        ImVec2(ox+left*scale,oy+top*scale),ImVec2(ox+(left+width)*scale,oy+(top+height)*scale),
        ImVec2(0,0),ImVec2(1,1),IM_COL32(255,255,255,int(std::clamp(item.alpha,0.f,1.f)*255)));
      draw->PopClipRect();
    }
    for(const auto& box:outlines){
      const float blink=.675f+.325f*std::cos(float(std::fmod(ImGui::GetTime(),1.2)*5.23598776));
      const float l=ox+box.left*scale,t=oy+box.top*scale,r=l+box.width*scale,b=t+box.height*scale,cut=3.f*scale;
      const ImVec2 points[]={{l+cut,t},{r,t},{r,b-cut},{r-cut,b},{l,b},{l,t+cut}};
      draw->AddPolyline(points,6,IM_COL32(255,48,56,int(std::clamp(box.alpha*blink,0.f,1.f)*255)),ImDrawFlags_Closed,1.6f*scale);
    }
  }
  void DrawTournamentMenu(const ImGuiIO& io){
    const auto menu=UniverseNativeEditorTournamentArtwork();
    if(menu.rows.empty())return;
    const float scale=std::min(io.DisplaySize.x/640.f,io.DisplaySize.y/360.f);
    const float ox=(io.DisplaySize.x-640*scale)*.5f,oy=(io.DisplaySize.y-360*scale)*.5f;
    const auto at=[&](float x,float y){return ImVec2(ox+x*scale,oy+y*scale);};
    const auto tint=[&](int r,int g,int b,int a=255){return IM_COL32(r,g,b,int(a*menu.opacity));};
    auto* draw=ImGui::GetForegroundDrawList();
    const auto label=[&](const std::string& text,float x,float y,float size,float max_width,ImU32 color){
      auto value=UniverseUiText(text);
      for(char& ch:value)if(ch>='a' && ch<='z')ch-=32;
      auto* font=editor_font?editor_font:ImGui::GetFont();
      const auto width=font->CalcTextSizeA(size*scale,1.e9f,0,value.c_str()).x;
      const auto em=width>max_width*scale?size*scale*(max_width*scale/width):size*scale;
      const auto from=draw->VtxBuffer.Size;
      draw->AddText(font,em,at(x,y),color,value.c_str());
      for(int n=from;n<draw->VtxBuffer.Size;++n)
        draw->VtxBuffer[n].pos.x+=(oy+y*scale+em-draw->VtxBuffer[n].pos.y)*.19f;
    };
    const auto chrome=[&](float x,float y,float w,float h,bool selected){
      const auto p=at(x,y),q=at(x+w,y+h);
      draw->AddRectFilled(p,q,tint(10,13,21),6*scale);
      draw->PushClipRect(at(x+3,y+3),at(x+w-3,y+h-3),true);
      const auto light=selected?tint(72,7,12):tint(31,42,60);
      const auto dark=selected?tint(19,4,7):tint(8,11,18);
      draw->AddRectFilledMultiColor(p,q,light,dark,light,dark);
      for(float k=x-h;k<x+w;k+=3)
        draw->AddLine(at(k,y+h),at(k+h*1.5f,y),tint(163,176,201,12),scale);
      for(float dy=5;dy<h-3;dy+=3.4f)
        for(float dx=w-82;dx<w-5;dx+=3.4f)
          draw->AddCircleFilled(at(x+dx,y+dy),.65f*scale,tint(111,140,195,int(64*(dx-w+82)/77)));
      draw->PopClipRect();
      draw->AddRect(p,q,tint(49,59,80),6*scale,0,3.2f*scale);
      draw->AddRect(p,q,tint(177,196,225),6*scale,0,1.35f*scale);
      draw->AddLine(at(x+7,y+1),at(x+w-7,y+1),tint(247,250,255,210),scale);
      if(selected){
        for(int glow=7;glow>1;--glow)draw->AddRect(p,q,tint(255,14,29,28),6*scale,0,glow*scale);
        draw->AddRect(p,q,tint(255,206,214),6*scale,0,1.3f*scale);
      }
    };
    const auto slash=[&](float x,float y,float height,float width){
      const ImVec2 points[]={at(x+height*.28f,y),at(x+height*.28f+width,y),
                             at(x+width,y+height),at(x,y+height)};
      draw->AddConvexPolyFilled(points,4,tint(226,18,31));
    };
    const auto crown=[&](float x,float y,float width,float height){
      const ImVec2 shape[]={at(x,y+height*.14f),at(x+width*.24f,y+height*.46f),
        at(x+width*.5f,y),at(x+width*.76f,y+height*.46f),at(x+width,y+height*.14f),
        at(x+width*.84f,y+height*.88f),at(x+width*.16f,y+height*.88f)};
      draw->AddConcavePolyFilled(shape,7,tint(187,119,23));
      draw->AddPolyline(shape,7,tint(255,223,127),ImDrawFlags_Closed,1.1f*scale);
      draw->AddRectFilled(at(x+width*.16f,y+height*.8f),at(x+width*.84f,y+height),tint(233,173,47),scale);
      draw->AddCircleFilled(at(x+width*.5f,y+height*.61f),height*.13f*scale,tint(172,14,29));
    };
    const auto portrait=[&](float x,float y,float w,float h){
      if(!graphics || !menu.king)return;
      const auto& pixels=menu.king->image;
      if(!pixels.width || !pixels.height || pixels.rgba.empty())return;
      auto texture=editor_textures.find(menu.king);
      if(texture==editor_textures.end())texture=editor_textures.emplace(menu.king,
        graphics->CreateTexture(pixels.width,pixels.height,rex::ui::ImmediateTextureFilter::kLinear,false,pixels.rgba.data())).first;
      if(!texture->second)return;
      const float width=h*float(pixels.width)/pixels.height;
      draw->PushClipRect(at(x-w*.5f,y),at(x+w*.5f,y+h),true);
      draw->AddImage(reinterpret_cast<ImTextureID>(texture->second.get()),at(x-width*.5f,y),at(x+width*.5f,y+h),
                     {0,0},{1,1},tint(255,255,255));
      draw->PopClipRect();
    };
    draw->PushClipRect(at(0,0),at(640,285),true);
    draw->AddRectFilledMultiColor(at(0,0),at(640,285),tint(5,13,31,219),tint(25,9,28,224),
                                  tint(3,9,22,231),tint(13,6,26,224));
    chrome(30,5,580,26,false);
    slash(36,8,20,8);
    label(menu.title,62,6,20,menu.edition?486:537,tint(255,255,255));
    if(menu.edition)crown(559,8,27,18);
    draw->AddRectFilled(at(27,38),at(613,278),tint(5,7,13),10*scale);
    draw->AddRect(at(27,38),at(613,278),tint(195,210,231),10*scale,0,1.8f*scale);
    draw->AddRect(at(30,41),at(610,275),tint(58,72,96),8*scale,0,scale);
    for(unsigned i=0;i<menu.rows.size();++i){
      const auto& row=menu.rows[i];
      const bool selected=i==menu.focus;
      const float x=menu.edition || !i?40.f:40.f+282*((i-1)%2);
      const float y=menu.edition?46.f+37*i:(!i?48.f:121.f+70*((i-1)/2));
      const float w=menu.edition || !i?560.f:278.f;
      const float h=menu.edition?33.f:(!i?62.f:63.f);
      chrome(x,y,w,h,selected && !row.disabled);
      if(selected && row.disabled)
        draw->AddRect(at(x,y),at(x+w,y+h),tint(194,56,65),6*scale,0,1.4f*scale);
      const float text_x=x+(menu.edition?164.f:38.f);
      if(menu.edition){
        draw->PushClipRect(at(x+3,y+2),at(x+152,y+h-2),true);
        const auto silver=tint(196,209,229,147);
        if(i<=2)for(float offset:{22.f,112.f}){
          draw->AddLine(at(x+offset,y+9),at(x+offset+16,y+9),silver,scale);
          draw->AddLine(at(x+offset,y+25),at(x+offset+16,y+25),silver,scale);
          draw->AddLine(at(x+offset+16,y+9),at(x+offset+16,y+25),silver,scale);
          draw->AddLine(at(x+offset+16,y+17),at(x+offset+25,y+17),silver,scale);
        }
        const auto center=x+79;
        if(i==0)crown(center-19,y+4,38,23);
        if(i==1){
          draw->AddLine(at(center-9,y+26),at(center+10,y+7),tint(250,192,63),6*scale);
          draw->AddLine(at(center+7,y+10),at(center+10,y+7),tint(234,76,86),6*scale);
        }
        if(i==2){
          draw->AddLine(at(center-9,y+7),at(center+9,y+26),tint(241,40,53),4*scale);
          draw->AddLine(at(center+9,y+7),at(center-9,y+26),tint(241,40,53),4*scale);
        }
        if(i==3){
          draw->AddRectFilled(at(center-16,y+7),at(center+16,y+26),tint(188,199,214),2*scale);
          draw->AddRectFilled(at(center-16,y+7),at(center+16,y+12),tint(218,27,43),scale);
          for(int col=-2;col<=2;++col)
            draw->AddLine(at(center+col*5,y+15),at(center+col*5,y+23),tint(79,90,111),scale);
        }
        if(i==4){portrait(center-17,y+1,83,31);crown(center+19,y+5,29,19);}
        if(i==5){
          draw->AddTriangleFilled(at(center-18,y+17),at(center-6,y+7),at(center-6,y+27),tint(169,185,208));
          draw->AddRectFilled(at(center-6,y+13),at(center+16,y+21),tint(169,185,208));
        }
        draw->PopClipRect();
        draw->AddLine(at(x+155,y+3),at(x+145,y+h-3),tint(219,23,38),1.6f*scale);
      }else{
        slash(x+9,y+6,h-12,10);
        if(i)draw->AddLine(at(text_x,y+33),at(x+w-35,y+33),tint(216,25,36,185),scale);
      }
      const auto normal=row.disabled?tint(180,188,200):tint(255,255,255);
      const float available=x+w-text_x-12;
      label(row.title,text_x,y+(menu.edition?2.f:7.f),menu.edition?15.f:i?16.f:25.f,available,normal);
      label(row.description,text_x,y+(menu.edition?19.f:i?39.f:36.f),menu.edition?9.f:i?12.f:13.f,available,normal);
    }
    if(!menu.notice.empty())label(menu.notice,44,270,8,552,tint(255,204,115));
    draw->PopClipRect();
  }
  void DrawArena(const ImGuiIO& io){
    if(!graphics)return;
    const auto gallery=UniverseNativeEditorArenaGallery();
    int arena=-1;std::string mod;
    const bool preview=UniverseNativeEditorArenaPreview(arena,mod);
    if(gallery.empty() && !preview)return;
    const float scale=std::min(io.DisplaySize.x/640.f,io.DisplaySize.y/360.f);
    const float x=(io.DisplaySize.x-640*scale)*.5f,y=(io.DisplaySize.y-360*scale)*.5f;
    auto point=[&](float px,float py){return ImVec2(x+px*scale,y+py*scale);};
    auto* draw=ImGui::GetForegroundDrawList();
    const auto fit=[&](rex::ui::ImmediateTexture* image,float left,float top,float width,float height,ImU32 color=IM_COL32_WHITE){
      const float ratio=std::min(width/float(image->width),height/float(image->height));
      const float w=image->width*ratio,h=image->height*ratio;
      const float px=left+(width-w)*.5f,py=top+(height-h)*.5f;
      draw->AddImage(reinterpret_cast<ImTextureID>(image),point(px,py),point(px+w,py+h),ImVec2(0,0),ImVec2(1,1),color);
    };
    if(!gallery.empty()){
      for(uint32_t i=0;i<gallery.size();++i){
        const auto& choice=gallery[i];if(choice.arena<0)continue;
        const float left=263.f+(i%4)*75.f,top=87.f+(i/4)*52.f;
        if(auto* texture=Thumbnail(choice.arena,choice.mod,choice.logo_image))fit(texture,left,top,65,33);
        else {
          const auto label=choice.name.substr(0,10);
          draw->AddText(ImGui::GetFont(),10*scale,point(left,top+6),IM_COL32(225,225,225,255),label.c_str());
        }
      }
    }else if(preview){
      if(auto* texture=Thumbnail(arena,mod))fit(texture,420,103,126,61);
      else draw->AddText(point(428,132),IM_COL32(210,210,210,255),UniverseUiText("No preview available").c_str());
    }
    UniverseArenaChoice logo;
    if(UniverseNativeEditorLogoPreview(logo))if(auto* image=Thumbnail(logo.arena,logo.mod,true)){
      draw->AddRectFilled(point(269,103),point(395,164),IM_COL32(7,8,11,255));
      fit(image,269,103,126,61);
    }
  }
  double simulation_started=-1;
  template<class Popup>
  void DrawMatchPopup(const ImGuiIO& io,const Popup& popup,bool stakes=false,bool edit=false){
    if(popup.rows.empty()){simulation_started=-1;return;}
    const double now=ImGui::GetTime();
    if(simulation_started<0)simulation_started=now;
    const float progress=std::clamp(float((now-simulation_started)/.18),0.f,1.f);
    const float ease=1.f-(1.f-progress)*(1.f-progress);
    const float scale=std::min(io.DisplaySize.x/640.f,io.DisplaySize.y/360.f);
    const float ox=(io.DisplaySize.x-640*scale)*.5f,oy=(io.DisplaySize.y-360*scale)*.5f;
    auto point=[&](float x,float y){return ImVec2(ox+x*scale,oy+y*scale);};
    auto* draw=ImGui::GetForegroundDrawList();
    const auto color=[ease](int r,int g,int b,int a=255){return IM_COL32(r,g,b,int(a*ease));};
    auto center=[&](const std::string& source,float y,float size,float max_width,ImU32 tint){
      const auto label=UniverseUiText(source);
      auto* font=editor_font?editor_font:ImGui::GetFont();
      float em=size*scale;
      float width=font->CalcTextSizeA(em,1.e9f,0,label.c_str()).x;
      if(width>max_width*scale){em*=max_width*scale/width;width=max_width*scale;}
      const auto pos=point(320,y);
      draw->AddText(font,em,{pos.x-width*.5f,pos.y},tint,label.c_str());
    };
    const auto count=uint32_t(popup.rows.size());
    const auto visible=std::min(8u,count);
    const auto start=std::min(popup.focus>=visible?popup.focus-visible+1:0u,count-visible);
    constexpr float left=21.f,right=619.f;
    // Keep the native ticker and its SELECT / BACK legend in front.
    draw->AddRectFilled(point(0,0),point(640,285),color(0,0,0,246));
    center(edit?"ATTENTION":stakes?"MATCH STAKES":"SIMULATE MATCH",7,13,580,color(255,255,255));
    draw->AddLine(point(left,24),point(right,24),color(146,146,146),1.5f*scale);
    const bool tournament_settings=edit && popup.rows.front()=="NORMAL";
    center(tournament_settings?"CHOOSE THE TOURNAMENT STIPULATION":edit?"How would you like to edit this match?":stakes?"CHOOSE WHAT IS AT STAKE":"CHOOSE THE WINNER",33,10,580,color(209,209,209));
    for(uint32_t row=start;row<start+visible;++row){
      const float top=53.f+24.f*(row-start)+6.f*(1.f-ease);
      const float bottom=top+19.f;
      if(row==popup.focus){
        const ImVec2 outline[]={point(left+7,top),point(right,top),point(right,bottom-4),
                                point(right-7,bottom),point(left,bottom),point(left,top+4)};
        draw->AddConvexPolyFilled(outline,6,color(181,4,13));
        draw->AddPolyline(outline,6,color(255,244,244),ImDrawFlags_Closed,1.4f*scale);
      }else{
        draw->AddRectFilled(point(left,top),point(right,bottom),color(12,12,12));
        draw->AddRect(point(left,top),point(right,bottom),color(53,53,53),0,0,scale);
      }
      auto label=UniverseUiText(popup.rows[row]);
      for(auto& ch:label)if(static_cast<unsigned char>(ch)<128)ch=char(std::toupper(static_cast<unsigned char>(ch)));
      center(label,top+3,12,570,color(255,255,255));
    }
    if(count>visible)
      center(std::to_string(start+1)+" - "+std::to_string(start+visible)+" / "+std::to_string(count),
             253,10,580,color(209,209,209));
    if constexpr(requires{popup.notice;}){
      if(!popup.notice.empty())center(popup.notice,count==1?125.f:261.f,9,580,color(255,213,138));
      center("A / Q  SELECT     B / ESC  BACK",269,10,580,color(230,230,230));
    }
  }
  double play_as_started=-1;
  // Player colours (1P-4P) and a small vector picture of each controller type.
  static ImU32 PlayerColor(int port,int alpha=255){
    static const int rgb[4][3]={{214,28,36},{38,112,226},{40,170,74},{232,184,28}};
    const auto& c=rgb[std::clamp(port,0,3)];
    return IM_COL32(c[0],c[1],c[2],alpha);
  }
  static void DrawPadIcon(ImDrawList* draw,ImVec2 at,float size,uint8_t type,ImU32 tint){
    // type: 1 Xbox, 2 PlayStation, 3 keyboard (svr2011::PadType)
    const float w=size*1.6f,h=size;
    if(type==3){
      draw->AddRect(at,{at.x+w,at.y+h},tint,size*.12f,0,std::max(1.f,size*.09f));
      const float kw=w/6.f,kh=h/4.f;
      for(int row=0;row<2;++row)for(int k=0;k<5;++k){
        const ImVec2 a(at.x+kw*.5f+k*kw,at.y+kh*.6f+row*kh*1.05f);
        draw->AddRectFilled(a,{a.x+kw*.7f,a.y+kh*.7f},tint);
      }
      draw->AddRectFilled({at.x+w*.25f,at.y+h*.72f},{at.x+w*.75f,at.y+h*.86f},tint);
      return;
    }
    const ImVec2 c(at.x+w*.5f,at.y+h*.48f);
    draw->AddCircleFilled({at.x+w*.26f,at.y+h*.62f},h*.38f,tint);
    draw->AddCircleFilled({at.x+w*.74f,at.y+h*.62f},h*.38f,tint);
    draw->AddRectFilled({at.x+w*.22f,at.y+h*.18f},{at.x+w*.78f,at.y+h*.7f},tint,h*.2f);
    const ImU32 hole=IM_COL32(10,10,10,255);
    // d-pad and buttons (PlayStation: a ring, Xbox: four dots)
    draw->AddRectFilled({c.x-w*.27f,c.y-h*.04f},{c.x-w*.15f,c.y+h*.06f},hole);
    draw->AddRectFilled({c.x-w*.235f,c.y-h*.1f},{c.x-w*.185f,c.y+h*.12f},hole);
    const float r=h*.055f;
    if(type==2)draw->AddCircle({c.x+w*.21f,c.y+h*.01f},h*.13f,hole,12,std::max(1.f,h*.06f));
    else{
      draw->AddCircleFilled({c.x+w*.21f,c.y-h*.1f},r,hole);draw->AddCircleFilled({c.x+w*.21f,c.y+h*.12f},r,hole);
      draw->AddCircleFilled({c.x+w*.15f,c.y+h*.01f},r,hole);draw->AddCircleFilled({c.x+w*.27f,c.y+h*.01f},r,hole);
    }
  }
  static const char* PadName(uint8_t type){return type==1?"XBOX":type==2?"PLAYSTATION":type==3?"KEYBOARD":"CONTROLLER";}
  void DrawPlayAs(const ImGuiIO& io,const UniversePlayAsPopup& popup){
    if(popup.rows.empty()){play_as_started=-1;return;}
    const double now=ImGui::GetTime();
    if(play_as_started<0)play_as_started=now;
    const float ease=1.f-std::pow(1.f-std::clamp(float((now-play_as_started)/.18),0.f,1.f),2.f);
    const float scale=std::min(io.DisplaySize.x/640.f,io.DisplaySize.y/360.f);
    const float ox=(io.DisplaySize.x-640*scale)*.5f,oy=(io.DisplaySize.y-360*scale)*.5f;
    auto point=[&](float x,float y){return ImVec2(ox+x*scale,oy+y*scale);};
    auto* draw=ImGui::GetForegroundDrawList();
    auto* font=editor_font?editor_font:ImGui::GetFont();
    const auto color=[ease](int r,int g,int b,int a=255){return IM_COL32(r,g,b,int(a*ease));};
    const auto text=[&](const std::string& source,float x,float y,float size,ImU32 tint,int align=0,float max_width=560.f){
      const auto label=UniverseUiText(source);
      float em=size*scale;
      float width=font->CalcTextSizeA(em,1.e9f,0,label.c_str()).x;
      if(width>max_width*scale){em*=max_width*scale/width;width=max_width*scale;}
      auto pos=point(x,y);
      if(align==1)pos.x-=width*.5f;else if(align==2)pos.x-=width;
      draw->AddText(font,em,pos,tint,label.c_str());
      return width/scale;
    };
    constexpr float left=21.f,right=619.f;
    draw->AddRectFilled(point(0,0),point(640,300),color(0,0,0,246));
    text("PLAY AS",320,7,13,color(255,255,255),1);
    draw->AddLine(point(left,24),point(right,24),color(146,146,146),1.5f*scale);
    text("CHOOSE WHO EACH CONTROLLER PLAYS",320,29,9,color(209,209,209),1);
    // Controller index: every connected player, its number and device.
    const float slot_w=std::min(148.f,(right-left)/float(std::max<size_t>(popup.pads.size(),1)));
    float x=320.f-slot_w*float(popup.pads.size())*.5f;
    for(const auto& pad:popup.pads){
      const float top=44.f;
      draw->AddRectFilled(point(x+3,top),point(x+slot_w-3,top+22),color(18,18,20));
      draw->AddRect(point(x+3,top),point(x+slot_w-3,top+22),PlayerColor(pad.port,int(255*ease)),0,0,1.2f*scale);
      draw->AddRectFilled(point(x+3,top),point(x+27,top+22),PlayerColor(pad.port,int(255*ease)));
      text(std::to_string(pad.port+1)+"P",x+15,top+5,11,color(255,255,255),1);
      DrawPadIcon(draw,point(x+32,top+5),12.f*scale,pad.type,color(235,235,235));
      text(PadName(pad.type),x+56,top+7,8,color(209,209,209),0,slot_w-60);
      x+=slot_w;
    }
    const auto count=uint32_t(popup.rows.size());
    const float row_step=popup.has_partners?23.f:26.f;
    for(uint32_t row=0;row<count;++row){
      const float top=78.f+row_step*row+6.f*(1.f-ease);
      const float bottom=top+21.f;
      if(row==popup.focus){
        const ImVec2 outline[]={point(left+7,top),point(right,top),point(right,bottom-4),
                                point(right-7,bottom),point(left,bottom),point(left,top+4)};
        draw->AddConvexPolyFilled(outline,6,color(181,4,13));
        draw->AddPolyline(outline,6,color(255,244,244),ImDrawFlags_Closed,1.4f*scale);
      }else{
        draw->AddRectFilled(point(left,top),point(right,bottom),color(12,12,12));
        draw->AddRect(point(left,top),point(right,bottom),color(53,53,53),0,0,scale);
      }
      auto label=popup.rows[row].name;
      for(auto& ch:label)if(static_cast<unsigned char>(ch)<128)ch=char(std::toupper(static_cast<unsigned char>(ch)));
      text(label,left+14,top+4,12,color(255,255,255),0,400);
      // Controller badge: the player's number and device, or CPU.
      const int port=popup.EffectivePort(popup.rows[row]);
      const float bx=right-118,by=top+3;
      if(port>=0){
        uint8_t type=0;
        for(const auto& pad:popup.pads)if(pad.port==port)type=pad.type;
        draw->AddRectFilled(point(bx,by),point(right-8,bottom-3),color(16,16,18));
        draw->AddRectFilled(point(bx,by),point(bx+30,bottom-3),PlayerColor(port,int(255*ease)));
        draw->AddRect(point(bx,by),point(right-8,bottom-3),PlayerColor(port,int(255*ease)),0,0,1.2f*scale);
        text(std::to_string(port+1)+"P",bx+15,by+2,11,color(255,255,255),1);
        DrawPadIcon(draw,point(bx+38,by+2.5f),11.f*scale,type,color(240,240,240));
        text(popup.rows[row].port<0?"PARTNER":"PLAYER",bx+59,by+3.5f,8,color(230,230,230),0,50);
      }else{
        draw->AddRect(point(bx,by),point(right-8,bottom-3),color(90,90,90),0,0,scale);
        text("CPU",(bx+right-8)*.5f,by+2,11,color(150,150,150),1);
      }
    }
    const auto option=[&](uint32_t row,const char* label){
      const float top=78.f+row_step*row+6.f*(1.f-ease);
      const bool focused=popup.focus==row;
      draw->AddRectFilled(point(left,top),point(right,top+21),focused?color(181,4,13):color(12,12,12));
      draw->AddRect(point(left,top),point(right,top+21),focused?color(255,244,244):color(90,90,90));
      text(label,320,top+4,12,color(255,255,255),1);
    };
    if(popup.has_partners)option(count,popup.control_partners?"CONTROL PARTNERS: ON":"CONTROL PARTNERS: OFF");
    option(count+unsigned(popup.has_partners),"WATCH CPU VS CPU");
    if(!popup.notice.empty())text(popup.notice,320,263,9,color(255,213,138),1);
    text("UP / DOWN  SELECT     A / Q  CONFIRM     START / ENTER  START MATCH     B / ESC  BACK",
         320,278,9,color(230,230,230),1,600);
  }
  double rank_started=-1;
  void DrawRankEditor(const ImGuiIO& io,const UniverseRankingPopup& ranking){
    if(ranking.title.empty()){rank_started=-1;return;}
    const double now=ImGui::GetTime();
    if(rank_started<0)rank_started=now;
    const float open=std::clamp(float((now-rank_started)/.19),0.f,1.f);
    const float lift=4.f*(1.f-open)*(1.f-open);
    const float scale=std::min(io.DisplaySize.x/640.f,io.DisplaySize.y/360.f);
    const float ox=(io.DisplaySize.x-640*scale)*.5f,oy=(io.DisplaySize.y-360*scale)*.5f;
    constexpr float footer_top=284.f;
    const auto point=[&](float x,float y){return ImVec2(ox+x*scale,oy+(y*.95f+lift)*scale);};
    auto* draw=ImGui::GetForegroundDrawList();
    const auto accent=IM_COL32(255,28,43,255);
    const auto white=IM_COL32(247,247,249,255), muted=IM_COL32(179,183,194,255);
    const auto rect=[&](float x,float y,float width,float height,ImU32 color){
      draw->AddRectFilled(point(x,y),point(x+width,y+height),color);
    };
    const auto ramp=[&](float x,float y,float width,float height,ImU32 left,ImU32 right){
      draw->AddRectFilledMultiColor(point(x,y),point(x+width,y+height),left,right,right,left);
    };
    const auto label=[&](const std::string& text,float x,float y,float size,float width,ImU32 tint,bool centered=false){
      auto* font=editor_font?editor_font:ImGui::GetFont();
      auto upper=UniverseUiText(text);
      for(auto& ch:upper)if(ch>='a' && ch<='z')ch-=32;
      const auto measured=font->CalcTextSizeA(size*scale,1.e9f,0,upper.c_str()).x;
      const auto fit=measured>width*scale?width*scale/measured:1.f;
      auto pos=point(x,y);if(centered)pos.x-=measured*fit*.5f;
      const int start=draw->VtxBuffer.Size;
      draw->AddText(font,size*scale*fit,pos,tint,upper.c_str());
      const float bottom=pos.y+size*scale*fit;
      for(int v=start;v<draw->VtxBuffer.Size;++v)draw->VtxBuffer[v].pos.x+=(bottom-draw->VtxBuffer[v].pos.y)*.18f;
    };
    const auto art=[&](const UniverseNativeImage* image,float x,float y,float width,float height){
      if(!image || !graphics)return;
      const auto& pixels=image->image;
      if(!pixels.width || !pixels.height || pixels.rgba.empty())return;
      auto found=editor_textures.find(image);
      if(found==editor_textures.end())found=editor_textures.emplace(image,
        graphics->CreateTexture(pixels.width,pixels.height,rex::ui::ImmediateTextureFilter::kLinear,false,pixels.rgba.data())).first;
      if(!found->second)return;
      const float fit=std::min(width/float(pixels.width),height/float(pixels.height));
      const float w=pixels.width*fit,h=pixels.height*fit;
      draw->AddImage(reinterpret_cast<ImTextureID>(found->second.get()),point(x-w*.5f,y-h*.5f),point(x+w*.5f,y+h*.5f));
    };

    const auto chrome=[&](float x,float y,float w,float h,float radius=5.f){
      draw->AddRect(point(x,y),point(x+w,y+h),IM_COL32(11,14,21,255),radius*scale,0,5*scale);
      draw->AddRect(point(x,y),point(x+w,y+h),IM_COL32(178,187,201,255),radius*scale,0,1.6f*scale);
      draw->AddRect(point(x+2,y+2),point(x+w-2,y+h-2),IM_COL32(60,71,89,255),radius*scale,0,scale);
      draw->AddLine(point(x+radius,y+1),point(x+w-radius,y+1),IM_COL32(240,245,255,205),scale);
    };
    const auto brushed=[&](float x,float y,float w,float h,bool dots=true){
      draw->PushClipRect(point(x,y),point(x+w,y+h),true);
      for(float k=x-h;k<x+w;k+=3)
        draw->AddLine(point(k,y+h),point(k+h,y),IM_COL32(144,160,187,12),scale);
      if(dots){
        for(float dy=4;dy<h-3;dy+=4){
          for(float dx=w-62;dx<w-5;dx+=4){
            const float horizontal=std::min((dx-(w-62))/22.f,(w-5-dx)/15.f);
            const float vertical=std::min(dy,h-dy)/10.f;
            const float opacity=std::clamp(horizontal,0.f,1.f)*std::clamp(vertical,0.f,1.f);
            if(opacity>0.f)
              draw->AddCircleFilled(point(x+dx,y+dy),(.55f+.3f*opacity)*scale,
                                    IM_COL32(90,112,153,int(60*opacity)));
          }
        }
      }
      draw->PopClipRect();
    };
    // Keep the existing game background and native guide bar visible.
    draw->PushClipRect({ox,oy},{ox+640*scale,oy+footer_top*scale},true);
    draw->AddRectFilled({ox,oy},{ox+640*scale,oy+footer_top*scale},IM_COL32(3,4,7,130));
    ramp(25,5,590,25,IM_COL32(24,28,37,255),IM_COL32(4,7,13,255));
    chrome(25,5,590,25);
    brushed(29,7,580,21);
    const ImVec2 slash[]={point(36,8),point(44,8),point(37,27),point(29,27)};
    draw->AddConvexPolyFilled(slash,4,accent);
    label("EDIT RANKINGS",49,8,22,465,white);
    if(ranking.brand_logo)art(ranking.brand_logo,567,17,76,23);
    else label(ranking.brand,560,11,11,95,muted,true);

    ramp(25,39,590,76,IM_COL32(13,17,25,255),IM_COL32(48,8,14,255));
    // Keep the portrait area clear. The pattern sits in the lower background band.
    brushed(29,41,582,72,false);
    brushed(29,101,582,12);
    chrome(25,39,590,76,7);
    const ImVec2 tab[]={point(137,32),point(505,32),point(520,49),point(124,49)};
    draw->AddConvexPolyFilled(tab,4,IM_COL32(62,3,9,255));
    draw->AddPolyline(tab,4,IM_COL32(172,182,198,255),ImDrawFlags_Closed,scale);
    for(int g=5;g>0;--g)draw->AddLine(point(128,49),point(515,49),IM_COL32(255,0,16,22),g*scale);
    draw->AddLine(point(128,49),point(515,49),accent,scale);
    draw->PushClipRect(point(144,33),point(498,48),true);
    label(ranking.title,321,33.5f,13,344,white,true);
    draw->PopClipRect();
    art(ranking.belt,104,81,127,65);
    draw->AddLine(point(197,58),point(194,102),IM_COL32(211,219,228,255),scale);
    label("CHAMPION",216,59,13,260,IM_COL32(255,199,58,255));
    label(ranking.champion,213,77,25,ranking.champion_partner?252.f:290.f,white);
    art(ranking.champion_first,ranking.champion_partner?520.f:558.f,81,94,68);
    art(ranking.champion_partner,577,81,72,68);
    ramp(24,119,592,174,IM_COL32(7,10,16,255),IM_COL32(2,3,6,255));
    chrome(24,119,592,174,6);

    constexpr auto visible=UniverseRankingPopup::visible_rows;
    const auto count=uint32_t(ranking.rows.size()),first=ranking.first_visible;
    for(uint32_t i=first;i<std::min(first+visible,count);++i){
      const float y=125+31.f*(i-first);
      const bool selected=i==ranking.held,focused=i==ranking.focus;
      ramp(31,y,567,29,selected||focused?IM_COL32(79,8,20,255):IM_COL32(28,33,44,255),
           selected||focused?IM_COL32(31,6,14,255):IM_COL32(7,11,19,255));
      brushed(33,y+2,563,25);
      chrome(31,y,567,29,3);
      const ImVec2 badge[]={point(32,y+1),point(83,y+1),point(78,y+28),point(32,y+28)};
      draw->AddConvexPolyFilled(badge,4,IM_COL32(3,6,12,220));
      draw->AddLine(point(83,y+2),point(78,y+27),muted,scale);
      if(focused || selected){
        const float pulse=.8f+.2f*std::cos(float(now*6.28));
        for(int g=6;g>0;--g)draw->AddRect(point(31,y),point(598,y+29),IM_COL32(255,12,33,int(25*pulse)),3*scale,0,g*scale);
        draw->AddRect(point(31,y),point(598,y+29),selected?white:accent,3*scale,0,1.5f*scale);
      }
      label(std::to_string(i+1),56,y+3,23,40,white,true);
      const auto& row=ranking.rows[i];
      art(row.first,row.partner?103.f:120.f,y+14.5f,42,29);
      art(row.partner,134,y+14.5f,42,29);
      const auto rank_number="#"+std::to_string(i+1);
      label(UniverseSpanish()?UniverseUiText("CONTENDER")+" "+rank_number:rank_number+" CONTENDER",
            167,y+2,9,355,muted);
      label(row.label,165,y+12,16,418,white);
    }
    if(!count)label("NO ELIGIBLE CONTENDERS",320,162,12,470,muted,true);
    if(count>visible){
      constexpr float track=151;
      const float thumb=std::max(13.f,track*visible/count);
      rect(604,125,4,track,IM_COL32(49,52,64,255));
      rect(604,125+(track-thumb)*first/(count-visible),4,thumb,accent);
      label(std::to_string(ranking.focus+1)+" / "+std::to_string(count),575,282,11,65,white,true);
    }
    if(!ranking.notice.empty()){
      const auto line=ranking.notice.find('\n');
      const auto alert=IM_COL32(255,157,144,255);
      if(line==std::string::npos)label(ranking.notice,310,280,10,460,alert,true);
      else{
        label(ranking.notice.substr(0,line),310,274,10,460,alert,true);
        label(ranking.notice.substr(line+1),310,285,10,460,alert,true);
      }
    }
    draw->PopClipRect();
  }
  void DrawStakesAnnouncement(const ImGuiIO& io){
    const auto banner=UniverseMatchStakesFallbackBanner();
    if(!banner.edited)return;
    // Some VS themes render the title strip through a different native
    // layout. Cover just the old announcement, leaving the models and menus.
    const float scale=std::min(io.DisplaySize.x/640.f,io.DisplaySize.y/360.f);
    if(scale<=0)return;
    const float ox=(io.DisplaySize.x-640*scale)*.5f,oy=(io.DisplaySize.y-360*scale)*.5f;
    const auto point=[&](float x,float y){return ImVec2(ox+x*scale,oy+y*scale);};
    auto* draw=ImGui::GetForegroundDrawList();
    auto* font=editor_font?editor_font:ImGui::GetFont();
    draw->AddRectFilled(point(113,219),point(607,262),IM_COL32(5,5,7,255),2.f*scale);
    const auto center=[&](const std::string& source,float y,float size){
      if(source.empty())return;
      const auto value=UniverseUiText(source);
      auto em=size*scale;
      auto bounds=font->CalcTextSizeA(em,1.e9f,0.f,value.c_str());
      if(bounds.x>468.f*scale){
        em*=468.f*scale/bounds.x;
        bounds=font->CalcTextSizeA(em,1.e9f,0.f,value.c_str());
      }
      auto pos=point(360,y);
      pos.x-=bounds.x*.5f;
      draw->AddText(font,em,pos,IM_COL32(255,245,175,255),value.c_str());
    };
    const auto match=banner.MatchLabel(banner.stipulation);
    if(!banner.championship.empty()){
      center(banner.championship,222.f,17.f);
      center(match,242.f,13.f);
    }else if(!banner.contender_title.empty()){
      center(match,222.f,17.f);
      center(banner.contender_title,242.f,13.f);
    }else center(match,231.f,20.f);
  }
  void DrawMatchOrder(const ImGuiIO& io,const UniverseMatchOrderPopup& popup){
    if(!popup.visible)return;
    const float scale=std::min(io.DisplaySize.x/640.f,io.DisplaySize.y/360.f);
    const float left=(io.DisplaySize.x-640*scale)*.5f,top=(io.DisplaySize.y-360*scale)*.5f;
    const auto point=[&](float x,float y){return ImVec2(left+x*scale,top+y*scale);};
    auto* draw=ImGui::GetForegroundDrawList();
    auto* font=editor_font?editor_font:ImGui::GetFont();
    const auto label=[&](float x,float y,float em,const std::string& source,ImU32 color,float limit){
      const auto text=UniverseUiText(source);
      const float width=font->CalcTextSizeA(em*scale,1.e9f,0,text.c_str()).x;
      if(width>limit*scale)em*=limit*scale/width;
      draw->AddText(font,em*scale,point(x,y),color,text.c_str());
    };
    const auto image=[&](const UniverseNativeImage* source,float x,float y,float w,float h){
      if(!source || !graphics)return;
      const auto& pixels=source->image;
      auto it=editor_textures.find(source);
      if(it==editor_textures.end())it=editor_textures.emplace(source,
        graphics->CreateTexture(pixels.width,pixels.height,rex::ui::ImmediateTextureFilter::kLinear,
                                 false,pixels.rgba.data())).first;
      if(!it->second)return;
      const float fit=std::min(w/float(pixels.width),h/float(pixels.height));
      const float dx=(w-pixels.width*fit)*.5f,dy=(h-pixels.height*fit)*.5f;
      draw->AddImage(reinterpret_cast<ImTextureID>(it->second.get()),point(x+dx,y+dy),
                     point(x+w-dx,y+h-dy));
    };
    constexpr ImU32 text=IM_COL32(248,248,250,255),light=IM_COL32(177,181,190,255);
    constexpr ImU32 red=IM_COL32(255,35,48,255),gold=IM_COL32(255,224,34,255);
    const auto gradient=[&](float x,float y,float w,float h,ImU32 a,ImU32 b){
      draw->AddRectFilledMultiColor(point(x,y),point(x+w,y+h),a,a,b,b);
    };
    const auto chrome=[&](float x,float y,float w,float h){
      draw->AddRect(point(x,y),point(x+w,y+h),IM_COL32(46,51,62,255),5*scale,0,4*scale);
      draw->AddRect(point(x,y),point(x+w,y+h),IM_COL32(168,173,183,255),5*scale,0,1.2f*scale);
      draw->AddRect(point(x+2,y+2),point(x+w-2,y+h-2),IM_COL32(56,62,75,255),4*scale);
    };
    // Shear the existing game editor font instead of shipping a mismatched UI font.
    const auto italic=[&](float x,float y,float em,std::string value,ImU32 color,float width,bool centered){
      value=UniverseUiText(value);
      for(auto& c:value)if(c>='a' && c<='z')c-=32;
      const float measured=font->CalcTextSizeA(em*scale,1.e9f,0,value.c_str()).x/scale;
      if(measured>width)em*=width/measured;
      const float actual=font->CalcTextSizeA(em*scale,1.e9f,0,value.c_str()).x/scale;
      const int start=draw->VtxBuffer.Size;
      draw->AddText(font,em*scale,point(x+(centered?(width-actual)*.5f:0),y),color,value.c_str());
      const float bottom=point(0,y+em).y;
      for(int v=start;v<draw->VtxBuffer.Size;++v)draw->VtxBuffer[v].pos.x+=(bottom-draw->VtxBuffer[v].pos.y)*.18f;
    };
    draw->AddRectFilled(point(0,0),point(640,360),IM_COL32(0,0,0,175));
    gradient(12,13,616,336,IM_COL32(18,21,28,252),IM_COL32(2,3,5,253));
    chrome(12,13,616,336);
    gradient(18,18,604,44,IM_COL32(26,30,38,255),IM_COL32(5,6,10,255));
    for(float y=21;y<47;y+=4)for(float x=23;x<610;x+=4)
      draw->AddCircleFilled(point(x,y),.85f*scale,IM_COL32(70,77,91,65));
    italic(36,20,22,"MATCH ORDER",text,470,true);
    italic(38,46,12,"EDIT SHOW MATCH CARD",light,460,true);
    italic(531,44,10,std::to_string(popup.rows.size())+" MATCHES",light,83,false);
    for(int g=5;g>0;--g)draw->AddLine(point(25,44),point(520,44),IM_COL32(255,10,23,18),g*scale);
    draw->AddLine(point(25,44),point(520,44),red,scale);
    constexpr uint32_t visible=5;
    const uint32_t first=popup.rows.size()>visible?
        std::min(popup.focus>2?popup.focus-2:0,uint32_t(popup.rows.size())-visible):0;
    for(uint32_t i=first;i<std::min<uint32_t>(first+visible,uint32_t(popup.rows.size()));++i){
      const auto& row=popup.rows[i];
      const bool current=i==popup.focus,main=i+1==popup.rows.size();
      const bool raised=current && popup.held && popup.notice.empty();
      const float x=22.f,y=68.f+47.f*float(i-first),w=596.f,h=43.f;
      gradient(x,y,w,h,current?IM_COL32(73,9,14,255):IM_COL32(29,31,36,255),IM_COL32(3,4,7,255));
      // Angled steel position badge, diagonal brushed highlights and chrome edging.
      draw->PushClipRect(point(x,y),point(x+w,y+h),true);
      for(float stripe=x-40;stripe<x+w;stripe+=9)
        draw->AddLine(point(stripe,y+h),point(stripe+70,y),IM_COL32(100,110,128,10),scale);
      const ImVec2 badge[]={point(x,y),point(x+79,y),point(x+55,y+h),point(x,y+h)};
      draw->AddConvexPolyFilled(badge,4,IM_COL32(67,70,78,160));
      draw->AddLine(point(x+79,y),point(x+55,y+h),light,scale);
      draw->PopClipRect();
      chrome(x,y,w,h);
      if(current){
        for(int g=7;g>0;--g)draw->AddRect(point(x,y),point(x+w,y+h),IM_COL32(255,8,24,25),5*scale,0,g*scale);
        draw->AddRect(point(x,y),point(x+w,y+h),raised?text:red,5*scale,0,1.5f*scale);
      }
      const std::string position=main?"MAIN EVENT":i==0?"OPENER":UniverseUiText("MATCH")+" "+std::to_string(i+1);
      italic(x+7,y+16,10,position,main?gold:text,61,false);
      const float portraitStep=std::min(32.f,115.f/std::max<size_t>(1,row.portraits.size()));
      for(uint32_t p=0;p<row.portraits.size();++p)image(row.portraits[p],x+72+portraitStep*p,y+1,42,h-2);
      const float contentX=x+201,contentW=row.belt?303.f:385.f;
      italic(contentX,y+4,12,row.name,text,contentW,true);
      italic(contentX,y+18,10,row.type,light,contentW,true);
      if(row.belt)image(row.belt,531,y+2,78,h-4);
      if(!row.stakes.empty())italic(contentX,y+30,10,row.stakes,gold,contentW,true);
      if(row.played)italic(x+8,y+30,7,"PLAYED",light,57,false);
    }
    const float railTop=68,railHeight=231;
    draw->AddRectFilled(point(623,railTop),point(625,railTop+railHeight),IM_COL32(60,64,72,255));
    if(!popup.rows.empty()){
      const float size=railHeight*std::min(1.f,5.f/popup.rows.size());
      const float offset=popup.rows.size()>5?(railHeight-size)*first/(popup.rows.size()-5):0;
      draw->AddRectFilled(point(623,railTop+offset),point(625,railTop+offset+size),red);
    }
    const std::string instructions=popup.notice.empty()?
      (popup.held?"A / Q  PLACE    UP / DOWN  MOVE    B / ESC  DISCARD    START / ENTER  SAVE":
                  "A / Q  PICK    B / ESC  DISCARD    START / ENTER  SAVE"):popup.notice+"    B / ESC  BACK";
    gradient(22,314,596,26,IM_COL32(39,42,49,255),IM_COL32(7,8,12,255));
    label(32,322,10,instructions,popup.notice.empty()?text:gold,570);
  }
  void OnDraw(ImGuiIO& io)override{
    DrawArena(io);
    DrawEditorArtwork(io);
    DrawTournamentMenu(io);
    DrawStakesAnnouncement(io);
    if(const auto notice=UniverseUiText(UniverseCardParticipantNotice());!notice.empty()){
      auto* draw=ImGui::GetForegroundDrawList();
      const auto width=ImGui::CalcTextSize(notice.c_str()).x;
      const ImVec2 position((io.DisplaySize.x-width)*.5f,io.DisplaySize.y*.74f);
      draw->AddRectFilled({position.x-12,position.y-6},{position.x+width+12,position.y+22},IM_COL32(13,16,22,242));
      draw->AddText(position,IM_COL32(255,214,138,255),notice.c_str());
    }
    const auto order=UniverseNativeEditorMatchOrder();
    DrawMatchOrder(io,order);
    const auto simulation=UniverseNativeEditorSimulationPopup();
    const auto play_as=UniverseNativeEditorPlayAsPopup();
    const auto stakes=UniverseMatchStakesMenu();
    if(!stakes.rows.empty())DrawMatchPopup(io,stakes,true);
    else DrawMatchPopup(io,simulation,false,UniverseNativeEditorCardEditOpen());
    DrawPlayAs(io,play_as);
    const auto rankings=UniverseNativeEditorRankingPopup();
    const bool rank_available=UniverseNativeEditorRankAvailable();
    DrawRankEditor(io,rankings);
    const bool name=UniverseNativeEditorNameOpen();
    if(name!=typing){typing=name;SetOverlayTyping(typing);}
    if(name){
      for(auto ch:io.InputQueueCharacters)UniverseNativeEditorType(ch);
      if(ImGui::IsKeyPressed(ImGuiKey_Backspace,true))UniverseNativeEditorType(8);
      if(ImGui::IsKeyPressed(ImGuiKey_Enter,false))UniverseNativeEditorInput(EditorAcceptName);
    }
    using namespace rex::input;
    X_INPUT_STATE state{};uint16_t buttons=0;
    if(input && input->HeldState(0,&state)){
      buttons=state.gamepad.buttons;
      if(state.gamepad.thumb_lx>16000)buttons|=X_INPUT_GAMEPAD_DPAD_RIGHT;
      if(state.gamepad.thumb_lx<-16000)buttons|=X_INPUT_GAMEPAD_DPAD_LEFT;
      if(state.gamepad.thumb_ly>16000)buttons|=X_INPUT_GAMEPAD_DPAD_UP;
      if(state.gamepad.thumb_ly<-16000)buttons|=X_INPUT_GAMEPAD_DPAD_DOWN;
    }
    const bool open=UniverseNativeEditorFormOpen() || UniverseNativeEditorActive() || !stakes.rows.empty();
    if(open && !was_open)arming=true;
    was_open=open;
    if(!buttons){
      UniverseNativeEditorInputReleased();
      UniverseMatchStakesInputReleased();
    }
    const auto pressed=uint16_t(buttons&~previous);previous=buttons;
    if(!stakes.rows.empty()){
      if(arming){if(!buttons)arming=false;return;}
      const bool up=(pressed&X_INPUT_GAMEPAD_DPAD_UP) || ImGui::IsKeyPressed(ImGuiKey_UpArrow,true);
      const bool down=(pressed&X_INPUT_GAMEPAD_DPAD_DOWN) || ImGui::IsKeyPressed(ImGuiKey_DownArrow,true);
      const bool confirm=(pressed&X_INPUT_GAMEPAD_A) || ImGui::IsKeyPressed(ImGuiKey_Q,false) ||
                         ImGui::IsKeyPressed(ImGuiKey_Enter,false);
      const bool keep=(pressed&X_INPUT_GAMEPAD_B) || ImGui::IsKeyPressed(ImGuiKey_Escape,false);
      if(up || down || confirm || keep)UniverseMatchStakesInput(int(down)-int(up),confirm,keep);
      return;
    }
    if(!open){
      if(UniverseMatchStakesAvailable() && (pressed&X_INPUT_GAMEPAD_Y)){
        UniverseMatchStakesRequest();
        return;
      }
      if(UniverseNativeEditorCardAvailable() &&
         ((pressed&X_INPUT_GAMEPAD_RIGHT_SHOULDER) || ImGui::IsKeyPressed(ImGuiKey_R,false))){
        UniverseNativeEditorRequestCardEdit();
        return;
      }
      if(UniverseNativeEditorCardAvailable() &&
         ((pressed&X_INPUT_GAMEPAD_Y) || ImGui::IsKeyPressed(ImGuiKey_T,false))){
        UniverseNativeEditorRequestCardOrder();
        return;
      }
      if(rank_available && ((pressed&X_INPUT_GAMEPAD_X) || ImGui::IsKeyPressed(ImGuiKey_Delete,false)))
        UniverseNativeEditorRequestRank();
      return;
    }
    if(arming){if(!buttons)arming=false;return;}
    auto action=pressed;
    constexpr uint16_t arrows=X_INPUT_GAMEPAD_DPAD_UP|X_INPUT_GAMEPAD_DPAD_DOWN|X_INPUT_GAMEPAD_DPAD_LEFT|X_INPUT_GAMEPAD_DPAD_RIGHT;
    const auto now=std::chrono::steady_clock::now();
    if(pressed&arrows)next=now+std::chrono::milliseconds(350);
    else if((buttons&arrows) && now>=next){action|=buttons&arrows;next=now+std::chrono::milliseconds(140);}
    uint32_t command=0;
    if(action&X_INPUT_GAMEPAD_DPAD_UP)command|=EditorUp;
    if(action&X_INPUT_GAMEPAD_DPAD_DOWN)command|=EditorDown;
    if(action&X_INPUT_GAMEPAD_DPAD_LEFT)command|=EditorLeft;
    if(action&X_INPUT_GAMEPAD_DPAD_RIGHT)command|=EditorRight;
    if((action&X_INPUT_GAMEPAD_X) || (open && ImGui::IsKeyPressed(ImGuiKey_Delete,false)))command|=EditorRemove;
    if(action&X_INPUT_GAMEPAD_Y)command|=EditorSwap;
    if(action&X_INPUT_GAMEPAD_START)command|=EditorAcceptName; // name accept; save in roster pickers
    if(action&X_INPUT_GAMEPAD_LEFT_SHOULDER)command|=EditorPrevMonth;
    if(action&X_INPUT_GAMEPAD_RIGHT_SHOULDER)command|=EditorNextMonth;
    if((action&X_INPUT_GAMEPAD_A) && !(name && ImGui::IsKeyPressed(ImGuiKey_Enter,false)))command|=EditorConfirm;
    if((action&(X_INPUT_GAMEPAD_B|X_INPUT_GAMEPAD_BACK)) || ImGui::IsKeyPressed(ImGuiKey_Escape,false))command|=EditorBack;
    if(UniverseNativeEditorTournamentOpen() && !name){
      if(ImGui::IsKeyPressed(ImGuiKey_UpArrow,true))command|=EditorUp;
      if(ImGui::IsKeyPressed(ImGuiKey_DownArrow,true))command|=EditorDown;
      if(ImGui::IsKeyPressed(ImGuiKey_LeftArrow,true))command|=EditorLeft;
      if(ImGui::IsKeyPressed(ImGuiKey_RightArrow,true))command|=EditorRight;
      if(ImGui::IsKeyPressed(ImGuiKey_Q,false))command|=EditorConfirm;
      if(ImGui::IsKeyPressed(ImGuiKey_T,false))command|=EditorSwap;
      if(ImGui::IsKeyPressed(ImGuiKey_PageUp,false))command|=EditorPrevMonth;
      if(ImGui::IsKeyPressed(ImGuiKey_PageDown,false))command|=EditorNextMonth;
      if(ImGui::IsKeyPressed(ImGuiKey_Enter,false))command|=EditorAcceptName;
    }
    if(!rankings.title.empty()){
      if(ImGui::IsKeyPressed(ImGuiKey_UpArrow,true))command|=EditorUp;
      if(ImGui::IsKeyPressed(ImGuiKey_DownArrow,true))command|=EditorDown;
      if(ImGui::IsKeyPressed(ImGuiKey_Q,false))command|=EditorConfirm;
      if(ImGui::IsKeyPressed(ImGuiKey_Y,false))command|=EditorSwap;
      if(ImGui::IsKeyPressed(ImGuiKey_Enter,false))command|=EditorAcceptName;
    }
    if(order.visible){
      if(ImGui::IsKeyPressed(ImGuiKey_Q,false))command|=EditorConfirm;
      if(ImGui::IsKeyPressed(ImGuiKey_UpArrow,true))command|=EditorUp;
      if(ImGui::IsKeyPressed(ImGuiKey_DownArrow,true))command|=EditorDown;
      if(ImGui::IsKeyPressed(ImGuiKey_Enter,false))command|=EditorAcceptName;
    }
    if(!play_as.rows.empty()){
      if(ImGui::IsKeyPressed(ImGuiKey_UpArrow,true))command|=EditorUp;
      if(ImGui::IsKeyPressed(ImGuiKey_DownArrow,true))command|=EditorDown;
      if(ImGui::IsKeyPressed(ImGuiKey_LeftArrow,true))command|=EditorLeft;
      if(ImGui::IsKeyPressed(ImGuiKey_RightArrow,true))command|=EditorRight;
      if(ImGui::IsKeyPressed(ImGuiKey_Q,false))command|=EditorConfirm;
      if(ImGui::IsKeyPressed(ImGuiKey_Enter,false))command|=EditorAcceptName;
    }
    if(!simulation.rows.empty()){
      if(ImGui::IsKeyPressed(ImGuiKey_UpArrow,true))command|=EditorUp;
      if(ImGui::IsKeyPressed(ImGuiKey_DownArrow,true))command|=EditorDown;
      if(ImGui::IsKeyPressed(ImGuiKey_Q,false) || ImGui::IsKeyPressed(ImGuiKey_Enter,false))command|=EditorConfirm;
    }
    if(command)UniverseNativeEditorInput(command);
  }
};
}
void SetUniverseEditorFont(ImFont* font){editor_font=font;}
void InstallUniverseEditorInput(rex::ui::ImGuiDrawer* drawer,rex::ui::ImmediateDrawer* graphics,rex::input::InputSystem* input){new EditorInput(drawer,graphics,input);}
}
