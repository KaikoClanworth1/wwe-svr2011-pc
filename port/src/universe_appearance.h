#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <span>
#include <vector>
namespace svr2011 {
inline constexpr size_t kUniverseEventNameLimit=24;
struct ShowAppearance {
  std::string name, arena_mod;
  int logo=-1, arena=-1;
  std::string logo_mod;
  bool operator==(const ShowAppearance&) const = default;
};
struct UniversePreviewImage;
struct UniverseArenaChoice { int arena; std::string mod, name; bool logo_image=false; };
void LoadUniverseAppearance(const std::filesystem::path& saves);
ShowAppearance GetUniverseAppearance(uint32_t show,uint32_t day);
ShowAppearance UniverseAppearanceWithoutTournament(uint32_t show,uint32_t day);
bool SaveUniverseAppearance(uint32_t show,uint32_t day,const ShowAppearance& appearance);
std::vector<UniverseArenaChoice> UniverseArenaChoices();
std::vector<UniverseArenaChoice> UniverseLogoChoices();
UniverseArenaChoice UniverseShowLogo(uint32_t show,uint32_t day=0);
UniversePreviewImage LoadUniversePaintLogo(const std::string&);
std::string UniverseEventDisplayName(uint32_t show,uint32_t day,const ShowAppearance&);
struct UniversePreviewImage {uint32_t width=0,height=0;std::vector<uint8_t> rgba;};
UniversePreviewImage LoadUniverseArenaPreview(int arena,const std::string& mod,bool logo=false);
// Image replacement is attached to a native draw command, so its clipping,
 // animation, opacity and modal ordering remain those of the original widget.
struct UniverseNativeImage { UniversePreviewImage image; bool cover=false; bool exact_size=false; bool native_resolution=false; bool selection_panel_only=false; bool selection_badge_only=false; };
const UniverseNativeImage* UniverseImage(const UniverseArenaChoice&,bool cover=false);
const UniverseNativeImage* UniverseSettingsThumbnail(uint32_t index);
const UniverseNativeImage* UniverseCalendarLogo(uint32_t month);
const UniverseNativeImage* UniverseFreeAgentLogo();
const UniverseNativeImage* UniverseSelectionBackground(const UniverseNativeImage* logo);
const UniverseNativeImage* UniverseSelectionPanelImage(const UniverseArenaChoice&);
bool UniverseSelectionNativeTexture(uint32_t width,uint32_t height,uint64_t hash);
bool UniverseSelectionNativeBadgeTexture(uint32_t width,uint32_t height,uint64_t hash);
const UniverseNativeImage* UniverseSelectionBadgeImage(const UniverseNativeImage*);
const UniverseNativeImage* UniverseProfileBrandCard(const UniverseNativeImage* logo);
const UniverseNativeImage* UniverseCalendarCard(uint32_t show,uint32_t day);
const UniverseNativeImage* UniversePresentationImage(const UniverseArenaChoice&,bool background);
UniversePreviewImage LoadUniverseArenaPresentation(int,const std::string&,bool);
void UniverseRememberTickerAtlas(std::span<const uint8_t>);
const UniverseNativeImage* UniverseTickerImage(const UniverseArenaChoice&);
const UniverseNativeImage* UniverseDrawingImage();
class UniverseImageScope {
 public:
  explicit UniverseImageScope(const UniverseNativeImage*);
  ~UniverseImageScope();
 private:
  const UniverseNativeImage* previous;
};
int ApplyUniverseArena(const ShowAppearance&,int fallback);
}
