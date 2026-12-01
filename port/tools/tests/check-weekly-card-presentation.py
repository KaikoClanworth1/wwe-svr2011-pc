"""Exercise the menu copy and the major-show recovery pass without the game."""
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

src = Path(__file__).resolve().parents[2] / "src"
shows = (src / "universe_shows.cpp").read_text()
stories = (src / "universe_stories.cpp").read_text()
publish = shows[shows.index("static void PublishMatchCardRows("):
                shows.index("void UniverseRefreshMatchStakesCardMenu(")]
recover = stories[stories.index(" const uint32_t limit=std::min(plan_count,kUniversePpvMax);",
                               stories.index(" ApplyBookingDivisions(context,b,object,live,roster,used);")):
                  stories.index(" if(has_tag)return;")]

fixture = r"""
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>
constexpr uint32_t kRecord=88,kUniversePpvMax=12;
constexpr uint8_t kNativeContenderChallenge=101;
struct UniverseProtectedCard {
 uint32_t count=0;
 std::array<uint8_t,kRecord*kUniversePpvMax> data{};
};
struct PPCContext {struct {uint64_t u64=0;} r3;};
uint32_t UniverseMenuRecordCache(uint32_t screen){return screen+3984;}
uint32_t UniverseBookerRecord(uint32_t object,uint32_t slot){return object+slot*256;}
uint32_t Read(uint8_t* b,uint32_t a){uint32_t n;std::memcpy(&n,b+a,4);return n;}
void Write(uint8_t* b,uint32_t a,uint32_t v){std::memcpy(b+a,&v,4);}
void sub_825C6B78(PPCContext& c,uint8_t* b){std::memset(b+c.r3.u64,0,256);}
int CalendarShowIndex(uint32_t show){return show==2?1:-1;}
enum class RosterShowKind {Minor,Major};
struct Person {uint32_t id,brand;bool woman;};
struct Match {
 std::vector<uint32_t> people;
 int title=-1;
 uint32_t brand=0,rivalry=0,billing=0,protected_title=255;
 bool tournament=false;
};
#define UNIVERSE_LOG_INFO(...) ((void)0)
"""
main = r"""
int main(){
 std::array<uint8_t,8192> bytes{};
 auto* b=bytes.data();
 UniverseProtectedCard card;
 card.count=2;
 auto* tag=card.data.data();
 tag[2]=5;tag[3]=1;
 for(unsigned i=0;i<5;++i){
  tag[17+12*i]=100+i;
  tag[19+12*i]=i%2;
  tag[20+12*i]=i+10;
 }
 tag[18+12*4]=1; // manager travels with their side
 auto* free_for_all=tag+88;
 free_for_all[2]=4;free_for_all[3]=1;
 for(unsigned i=0;i<4;++i){free_for_all[17+12*i]=110+i;free_for_all[19+12*i]=i;}
 const auto before=card.data;
 PublishMatchCardRows(b,64,card);
 auto* row=b+UniverseMenuRecordCache(64);
 const std::array<unsigned,5> order{0,2,4,1,3};
 for(unsigned i=0;i<5;++i)assert(std::memcmp(row+16+12*i,tag+16+12*order[i],12)==0);
 assert(std::memcmp(row+88,free_for_all,88)==0 && card.data==before);

 const uint32_t object=32,plan_count=6,plan_show=2;
 std::vector<Person> roster;
 for(unsigned i=0;i<17;++i)roster.push_back({100+i,1,i>=13});
 roster.push_back(roster.back());
 roster.push_back({300,0,false}); // visiting brand cannot fill a gap
 struct {std::vector<Match> matches=std::vector<Match>(6);} plan;
 plan.matches[5].title=4; // preserve a reserved title slot
 struct {struct {RosterShowKind kind=RosterShowKind::Major;} shows[3];} live;
 PPCContext context;
 unsigned next=100;
 for(unsigned slot:{0u,1u,4u}){
  const auto record=UniverseBookerRecord(object,slot);
  Write(b,record+8,1);Write(b,record+16,slot==4?2:4);
  for(unsigned i=0;i<Read(b,record+16);++i){
   Write(b,record+28+i*28,next++);
   Write(b,record+32+i*28,i/2);
  }
 }
 const auto kept=bytes;
 DO_RECOVER
 assert(has_tag);
 assert(std::memcmp(b+object,kept.data()+object,512)==0);
 std::array<bool,512> used{};
 for(unsigned slot:{0u,1u,2u,3u,4u}){
  const auto record=UniverseBookerRecord(object,slot);
  assert(Read(b,record+8)==1);
  for(unsigned i=0;i<Read(b,record+16);++i){
   const auto id=Read(b,record+28+i*28);
   assert(id>=100 && id<117 && !used[id]);
   used[id]=true;
  }
 }
 assert(Read(b,UniverseBookerRecord(object,5)+8)==0);
}
"""

with TemporaryDirectory(prefix="universe-weekly-card-") as temp:
    path = Path(temp)
    cpp = path / "check.cpp"
    exe = path / "check.exe"
    cpp.write_text(fixture + publish + main.replace(" DO_RECOVER", recover))
    subprocess.run(["cl", "/nologo", "/EHsc", "/std:c++20", str(cpp),
                    f"/Fo:{path / 'check.obj'}", f"/Fe:{exe}"], check=True)
    subprocess.run([str(exe)], check=True)
print("PASS: tag display sides, managers, free-for-alls, and 17-person weekly recovery with protected slots")
