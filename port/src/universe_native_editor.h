#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "universe_appearance.h"
struct PPCContext;
struct ImFont;
namespace rex::memory {class Memory;}
namespace rex::ui {class ImGuiDrawer; class ImmediateDrawer;}
namespace rex::input {class InputSystem;}
namespace svr2011 {
struct UniverseNativeImage;
void UniverseNativeCalendarCard(uint8_t*,uint32_t,const UniverseNativeImage*,float,float,bool selected=false,float alpha=1.f,float size=40.f);
void SetUniverseEditorFont(ImFont*);
void InstallUniverseEditorInput(rex::ui::ImGuiDrawer*,rex::ui::ImmediateDrawer*,rex::input::InputSystem*);
bool UniverseNativeEditorFormOpen();
bool UniverseNativeEditorTournamentOpen();
bool UniverseNativeEditorTournamentEditionOpen();
struct UniverseSimulationPopup {
  std::vector<std::string> rows;
  uint32_t focus=0;
};
UniverseSimulationPopup UniverseNativeEditorSimulationPopup();
// PLAY AS (Universe VS screen, before the match starts): who each controller
// plays. port: 0-3 = 1P-4P (the players' own order), -1 = CPU.
// pad type: 1 Xbox, 2 PlayStation, 3 keyboard (svr2011::PadType).
struct UniversePlayAsPopup {
  struct Row {std::string name;int port=-1;uint32_t side=255;};
  struct Pad {int port=0;uint8_t type=0;};
  std::vector<Row> rows;
  std::vector<Pad> pads;
  uint32_t focus=0;
  std::string notice;
  bool has_partners=false,control_partners=false;
  int EffectivePort(const Row& row) const {
    if(row.port>=0 || !control_partners || row.side>=6)return row.port;
    int port=-1;
    for(const auto& teammate:rows){
      if(teammate.side!=row.side || teammate.port<0)continue;
      if(port>=0)return -1; // Keep an unassigned teammate on CPU if players share the side.
      port=teammate.port;
    }
    return port;
  }
};
UniversePlayAsPopup UniverseNativeEditorPlayAsPopup();
void UniverseCommitPlayAs(PPCContext&,uint8_t*);
struct UniverseMatchOrderRow {
 std::string name,type,stakes;
 std::vector<const UniverseNativeImage*> portraits;
 const UniverseNativeImage* belt=nullptr;
 bool played=false;
};
struct UniverseMatchOrderPopup {
 std::vector<UniverseMatchOrderRow> rows;
 std::string notice;
 uint32_t focus=0;
 bool visible=false,held=false;
};
UniverseMatchOrderPopup UniverseNativeEditorMatchOrder();
bool UniverseNativeEditorCardAvailable();
void UniverseNativeEditorRequestCardOrder();
void UniverseNativeEditorRequestCardEdit();
bool UniverseNativeEditorCardEditOpen();
void UniverseNativeEditorRestoreMatchFocus(uint8_t*,uint32_t screen);
bool UniverseOpenNativeCardCustomization(PPCContext&,uint8_t*,uint32_t root,uint32_t screen);

struct UniverseRankingRow {
 std::string label;
 const UniverseNativeImage* first=nullptr;
 const UniverseNativeImage* partner=nullptr;
};
struct UniverseRankingPopup {
 std::string title,champion,notice;
 std::vector<UniverseRankingRow> rows;
 const UniverseNativeImage* belt=nullptr;
 const UniverseNativeImage* brand_logo=nullptr;
 const UniverseNativeImage* champion_first=nullptr;
 const UniverseNativeImage* champion_partner=nullptr;
 std::string brand;
 static constexpr uint32_t visible_rows=5;
 uint32_t first_visible=0;
 uint32_t focus=0,held=512;
 bool swap=false;
};
UniverseRankingPopup UniverseNativeEditorRankingPopup();
bool UniverseNativeEditorRankAvailable();
void UniverseNativeEditorRequestRank();
void UniverseNativeEditorRankPaint(uint8_t*,uint32_t screen);
bool UniverseNativeEditorFullscreen();
void UniverseNativeEditorFrameBegin();
void UniverseNativeEditorFrameEnd(uint8_t*,uint32_t root);
struct UniverseEditorArtwork {
 const UniverseNativeImage* image=nullptr;
 float left=0,top=0,width=0,height=0,alpha=1;
};
struct UniverseEditorOutline {float left=0,top=0,width=0,height=0,alpha=1;};
std::vector<UniverseEditorOutline> UniverseNativeEditorOutlines();
std::vector<UniverseEditorArtwork> UniverseNativeEditorArtwork();
struct UniverseTournamentMenuArtwork {
 struct Row {std::string title,description;bool disabled=false;};
 std::string title,notice;
 std::vector<Row> rows;
 const UniverseNativeImage* king=nullptr;
 uint32_t focus=0;
 float opacity=0;
 bool edition=false;
};
UniverseTournamentMenuArtwork UniverseNativeEditorTournamentArtwork();
enum class UniverseEditorFooter { None, Menu, Event, Gallery, Name, Waiting, Remove, RankAvailable, RankEdit, RankMove, RankSwap, DivisionPicker, MatchStakes, MatchEdit, MatchCard, TournamentHub, TournamentBracket, TournamentCalendar, TournamentHistory,
 TournamentContinue, TournamentToggleContinue, TournamentToggle, TournamentPick, TournamentSeeds,
 TournamentChooseEvent, TournamentReplace, TournamentMixedSeeds, TournamentEventReview, TournamentRules, TournamentName, TournamentSave, RosterBrand, RosterBrandRemove };
UniverseEditorFooter UniverseNativeEditorFooter();
bool UniverseNativeEditorNameOpen();
void UniverseNativeEditorType(uint32_t character);
std::vector<UniverseArenaChoice> UniverseNativeEditorArenaGallery();
bool UniverseNativeEditorLogoPreview(UniverseArenaChoice& choice);
bool UniverseNativeEditorArenaPreview(int& arena,std::string& mod);
bool UniverseNativeEditorHoldsInput();
void UniverseNativeEditorInput(uint32_t actions);
void UniverseNativeEditorInputReleased();
void InstallUniverseNativeEditor(rex::memory::Memory*);
void UniverseNativeEditorOpen(PPCContext&,uint8_t*,uint32_t root);
bool OpenUniverseThirdRank(PPCContext&,uint8_t*,uint32_t root);
void UniverseNativeEditorTick(PPCContext&,uint8_t*,uint32_t root);
void UniverseNativeEditorReset();
bool UniverseNativeEditorActive();
bool UniverseNativeEditorConfirm(PPCContext&,uint8_t*,uint32_t screen);
bool UniverseNativeEditorNavigate(uint8_t*,uint32_t screen);
bool UniverseNativeEditorBack();
bool UniverseNativeEditorSkip(uint8_t*,uint32_t ui,uint32_t element);
void UniverseSelectionBrandQuery(const PPCContext&,uint8_t*,uint32_t id,uint32_t native,uint32_t caller);
void UniverseMainSelectionBadge(PPCContext&,uint8_t*,uint32_t cursor);
const UniverseNativeImage* UniverseMainSelectionReadyLogo(PPCContext&,uint8_t*,uint32_t cursor);
void UniverseMainSelectionBackground(PPCContext&,uint8_t*,uint32_t cursor);
bool DrawUniverseSelectionBrand(PPCContext&,uint8_t*,uint32_t ui,uint32_t element);
bool DrawUniverseProfileBrand(PPCContext&,uint8_t*,uint32_t ui,uint32_t element);
bool DrawUniverseBrandText(PPCContext&,uint8_t*,uint32_t ui,uint32_t element,bool painting);
void UniverseNativeEditorRankPreview(PPCContext&,uint8_t*,uint32_t ui,uint32_t font,bool selected);
void UniverseNativeEditorPreview(PPCContext&,uint8_t*,uint32_t ui,uint32_t font);
void UniverseNativeEditorDraw(PPCContext&,uint8_t*,uint32_t ui,uint32_t element);
bool UniverseNativeEditorHelpSlots(uint8_t* slots, unsigned count);
uint32_t UniverseNativeEditorString(uint32_t id);
}
