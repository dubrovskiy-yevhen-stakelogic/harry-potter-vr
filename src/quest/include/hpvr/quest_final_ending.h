#pragma once

// What follows the Voldemort fight: StoryBook interludes (book 6 after the
// boss, book 16 = FEBook.EndGame), the end-game folio/credits flow, the
// scrolling credits from the owned hpcredits.int, and Snape's office bean
// spawner velocity rule.
#include "hpvr/quest_maps.h"
#include "hpvr/quest_final_common.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::finale {

// Campaign ids and stems come from the data-driven quest_maps.h table.
inline constexpr unsigned kLev5FinalMapId=28;
inline constexpr unsigned kSnapesOfficeMapId=29;
inline constexpr std::string_view kLev5FinalStem="lev5_final";
inline constexpr std::string_view kSnapesOfficeStem="snapes_office";
inline constexpr std::string_view kStartupStem="startup";
static_assert(FindQuestMap(kLev5FinalMapId)&&FindQuestMap(kLev5FinalMapId)->package_path=="Maps/Lev5_Final.unr"&&
    FindQuestMap(kLev5FinalMapId)->next_stem==kSnapesOfficeStem&&HasFinaleRuntime(kLev5FinalMapId),"quest_maps.h row 28");
// Row 29 (Snapes_Office): only its package is pinned here.
static_assert(FindQuestMap(kSnapesOfficeMapId)&&FindQuestMap(kSnapesOfficeMapId)->package_path=="Maps/Snapes_Office.unr","quest_maps.h row 29");

// baseHarry.Add60HousePointsToGryffindor (the boss defeat): Harry and
// Gryffindor gain the award and Slytherin drops to one point behind whenever it
// would otherwise lead, so Gryffindor wins the House Cup. Not the lesson
// AddHousePoints rule, which keeps Slytherin ahead mid-campaign.
inline void AddFinaleHousePoints(std::array<unsigned,4>& houses,unsigned award){
    constexpr unsigned kGryffindor=3,kSlytherin=2,kLimit=1000000;
    if(!award)return;
    houses[kGryffindor]=std::min(kLimit,houses[kGryffindor]+std::min(award,kLimit));
    if(houses[kSlytherin]>=houses[kGryffindor])houses[kSlytherin]=houses[kGryffindor]?houses[kGryffindor]-1:0;
}

// The campaign stem normaliser ("snapes_office.unr" -> "snapes_office"); its
// result goes straight to QuestScene::RequestLevelTravel.
inline std::string FinaleTravelStem(std::string_view name){return QuestLevelStem(name);}

struct StoryBookPage {std::string graphic,dialog;};
using StoryBooks=std::map<int,std::vector<StoryBookPage>>;

inline constexpr int kAfterBossStoryBook=6;
inline constexpr int kCreditsStoryBook=16;    // FEStoryBookPage CREDITS_STORY_BOOK

// Decodes one serialized StoryBookPage struct: two length-prefixed,
// NUL-terminated strings (Graphic, Dialog).
inline bool DecodeStoryPage(const std::vector<std::uint8_t>& bytes,StoryBookPage& out){
    std::size_t at=0;
    const auto text=[&](std::string& s){
        if(at>=bytes.size())return false;
        const std::size_t n=bytes[at++];
        if(n==0){s.clear();return true;}            // empty FString
        if(n>63||at+n>bytes.size()||bytes[at+n-1]!=0)return false;
        s.assign(reinterpret_cast<const char*>(bytes.data()+at),n-1);at+=n;return true;
    };
    return text(out.graphic)&&text(out.dialog)&&at==bytes.size();
}

enum class InterludeKind : std::uint8_t {Story,EndGame};
struct Interlude {
    InterludeKind kind=InterludeKind::Story;
    int book=0;
    std::vector<StoryBookPage> pages;
    std::string event_when_done;      // fired once the last page closes
};

// FEBook.DoStoryBookInterlude: book 16 opens ENDGAME and drops the event, so
// Snapes_Office's ChangeLevel to startup.unr is never sent in retail.
inline std::optional<Interlude> StoryBookInterlude(const StoryBooks& books,int idx,std::string_view event_when_done){
    Interlude i;i.book=idx;
    if(idx==kCreditsStoryBook){i.kind=InterludeKind::EndGame;return i;}
    const auto found=books.find(idx);
    if(found==books.end()||found->second.empty())return std::nullopt;
    i.pages=found->second;i.event_when_done=std::string(event_when_done);
    return i;
}

struct EndGameResult {
    bool saves_disabled=true;         // FESlotPage.SetSelectedSlot(-1)
    int folio_page=6;
    std::optional<unsigned> secret_card;   // 100 when every folio card is owned
    bool campaign_complete=true;      // VR save marker (not in retail)
};
inline constexpr unsigned kSecretCardId=100;
inline EndGameResult EndGame(unsigned owned_cards,unsigned folio_slots){
    EndGameResult r;
    if(folio_slots>0&&owned_cards==folio_slots)r.secret_card=kSecretCardId;
    return r;
}

// End-game page flow: folio -> (Escape/Space) credits -> (Escape/Space) main.
enum class EndPage : std::uint8_t {Folio,Credits,MainMenu};
inline EndPage NextEndPage(EndPage p){return p==EndPage::Folio?EndPage::Credits:EndPage::MainMenu;}

struct CreditLine {std::string text;bool bold=false;};

// hpcredits.int [all] CREDITS_<n>: "/b" marks a heading font, "/Q" ends the
// roll, empty values are blank lines. Indices must be contiguous from 0.
inline std::optional<std::vector<CreditLine>> ParseCredits(std::string_view file){
    std::map<unsigned,std::string> values;bool in_all=false;
    while(!file.empty()){
        auto end=file.find('\n');auto line=file.substr(0,end);
        file=end==std::string_view::npos?std::string_view{}:file.substr(end+1);
        if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
        if(line.starts_with('[')){in_all=line=="[all]"||line=="[ALL]"||line=="[All]";continue;}
        if(!in_all||!line.starts_with("CREDITS_"))continue;
        const auto eq=line.find('=');if(eq==std::string_view::npos)return std::nullopt;
        unsigned n=0;
        for(char c:line.substr(8,eq-8)){if(c<'0'||c>'9')return std::nullopt;n=n*10+static_cast<unsigned>(c-'0');}
        values[n]=std::string(line.substr(eq+1));
    }
    std::vector<CreditLine> out;
    for(unsigned i=0;;++i){
        const auto v=values.find(i);if(v==values.end())return std::nullopt;
        std::string s=v->second;
        if(s.size()>=2&&s[0]=='/'&&(s[1]=='Q'||s[1]=='q'))break;
        CreditLine c;
        if(s.size()>=2&&s[0]=='/'&&(s[1]=='B'||s[1]=='b')){c.bold=true;s=s.substr(2);}
        c.text=std::move(s);out.push_back(std::move(c));
    }
    return out;
}

// HPCreditsControl.Paint: the roll rises at 30 page-pixels per second from
// the bottom of the window and restarts once the last line leaves the top.
struct CreditsView {float first_line_y=0;bool wrapped=false;unsigned passes=0;};
inline constexpr float kCreditsPixelsPerSecond=30;
inline CreditsView CreditsAt(float seconds,float window_height,float line_height,std::size_t lines){
    CreditsView v;
    const float roll=window_height+line_height*static_cast<float>(lines);
    if(!(seconds>=0)||roll<=0||line_height<=0){v.first_line_y=window_height;return v;}
    const float travelled=seconds*kCreditsPixelsPerSecond;
    v.passes=static_cast<unsigned>(travelled/roll);v.wrapped=v.passes>0;
    v.first_line_y=window_height-std::fmod(travelled,roll);
    return v;
}

// SpawnThingy.Trigger for a directional jelly bean: (96-32+rand(64), 0, 40)
// rotated by the spawner, times fVelocityModifier. rand64 is 0..63.
inline Vec3 BeanLaunchVelocity(int pitch,int yaw,int roll,int rand64,float modifier){
    const Vec3 local{static_cast<float>(64+std::clamp(rand64,0,63)),0,40};
    return Scale(RotateByRotator(local,pitch,yaw,roll),modifier);
}

} // namespace hpvr::quest::finale
