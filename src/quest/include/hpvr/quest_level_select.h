#pragma once
// Campaign level select and between-level summary.
// Pure data and policy: chapters, retail FELevSelectPage slots, unlocks,
// pages, owned hpmenu.int text and the report-card summary model. Menu
// drawing and input live in quest_level_select_ui.h.
#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::levels {

// Lock rows that no save has reached. false lists every reachable row as open
// (the pre-chapter behaviour); the developer map switch always unlocks.
inline constexpr bool kLevelSelectLocksByProgress=true;
// Retail TriggerReportCard only logs and relays TriggerToSendWhenDone (the
// report-card popup is disabled in HPMenu), so retail shows nothing between
// levels. HPVR shows a short summary panel on every campaign exit instead,
// because a headset player has no other moment to see the house standings.
inline constexpr bool kShowLevelSummaryBetweenLevels=true;
// Lumos takes lesson slot 4 (quest_campaign_progress.h).
inline constexpr unsigned kLumosLessonSlot=campaign::kLumosLesson;

// Retail HPMenu FELevSelectPage levSelectButtonsDef index of every campaign
// id. Its tens digit is the chapter (1x tutorial term ... 5x the Stone).
// 0: retail has no button (Lev3_PreTroll, Snapes_Office); the row joins the
// chapter before it. Snapes_Office (29, the end-game folio) has a 0 entry in chapter 5.
inline constexpr std::array<unsigned,30> kLevelSelectSlots{
    10,11,12,13,14,
    20,21,22,23,24,25,26,27,28,
    30,31,32,33,34,0,35,36,
    40,41,
    50,51,52,53,54,0};
static_assert(kLevelSelectSlots.size()==kQuestMaps.size()&&kLevelSelectSlots.front()!=0,"one FELevSelectPage slot per campaign row");

struct CampaignChapter { unsigned number; std::string_view title; };
// Original HPVR chapter names; retail groups the buttons by slot only.
inline constexpr std::array<CampaignChapter,5> kCampaignChapters{{
    {1,"FIRST LESSONS"},{2,"THE GROUNDS"},{3,"THE DUNGEONS"},{4,"THE TOWER"},{5,"THE STONE"}}};

constexpr unsigned LevelSelectSlot(unsigned map_id){return map_id<kLevelSelectSlots.size()?kLevelSelectSlots[map_id]:0U;}
// 1-based chapter of a campaign map; 0 for an unknown id.
constexpr unsigned ChapterOfMap(unsigned map_id){
    if(map_id>=kLevelSelectSlots.size())return 0;
    while(map_id>0&&!kLevelSelectSlots[map_id])--map_id;
    return kLevelSelectSlots[map_id]/10U;
}
constexpr const CampaignChapter* FindChapter(unsigned number){
    for(const auto& chapter:kCampaignChapters)if(chapter.number==number)return &chapter;
    return nullptr;
}
constexpr bool ValidLevelSelectSlots(){
    unsigned previous=0;
    for(unsigned id=0;id<kLevelSelectSlots.size();++id){
        if(!FindChapter(ChapterOfMap(id)))return false;
        if(id&&ChapterOfMap(id)<ChapterOfMap(id-1))return false;
        if(!kLevelSelectSlots[id])continue;
        if(kLevelSelectSlots[id]<=previous)return false;
        previous=kLevelSelectSlots[id];
    }
    return true;
}
static_assert(ValidLevelSelectSlots(),"slots ascend in campaign order and name a chapter");

// Listed in level select: shipped rows, or every declared row while the
// developer map switch is on (rows it cannot enter are shown as not ported).
inline bool LevelListed(unsigned map_id){return IsShippedQuestMap(map_id)||(IsSupportedQuestMap(map_id)&&DeveloperQuestMapsEnabled());}

// The first map after `map_id` that this build can enter; 0 when none.
inline unsigned NextReachableMap(unsigned map_id){
    for(const auto& map:kQuestMaps)if(map.id>map_id&&IsReachableQuestMap(map.id))return map.id;
    return 0;
}

enum class LevelRowStatus : std::uint8_t { open, completed, locked, not_ported };
inline constexpr std::array<LevelRowStatus,4> kLevelRowStatuses{
    LevelRowStatus::open,LevelRowStatus::completed,LevelRowStatus::locked,LevelRowStatus::not_ported};

// Progress of the three save slots, folded together.
struct LevelUnlocks {
    std::uint32_t reached=0;   // Maps some save stands on or has completed.
    std::uint32_t completed=0; // Maps some save has left through its exit.
    std::uint32_t unlocked=1;  // Rows level select may start (map 0 always).
    bool unlock_all=false;
};
// A map unlocks once a save stands on it, has completed it, or has completed
// the map before it. "Before" skips rows this build cannot enter, so a map
// released ahead of its predecessor still unlocks from the last shipped one.
inline LevelUnlocks ComputeLevelUnlocks(std::uint32_t reached,std::uint32_t completed,bool unlock_all){
    LevelUnlocks u;u.reached=reached|completed;u.completed=completed;u.unlock_all=unlock_all;
    u.unlocked=1U|u.reached;
    for(const auto& map:kQuestMaps)if(completed&(1U<<map.id))
        if(const auto next=NextReachableMap(map.id))u.unlocked|=1U<<next;
    return u;
}
inline LevelRowStatus RowStatus(unsigned map_id,const LevelUnlocks& u){
    if(!IsReachableQuestMap(map_id))return LevelRowStatus::not_ported;
    if(map_id<32&&(u.completed&(1U<<map_id)))return LevelRowStatus::completed;
    if(!kLevelSelectLocksByProgress||u.unlock_all||DeveloperQuestMapsEnabled())return LevelRowStatus::open;
    return map_id<32&&(u.unlocked&(1U<<map_id))?LevelRowStatus::open:LevelRowStatus::locked;
}
constexpr bool RowStartable(LevelRowStatus status){return status==LevelRowStatus::open||status==LevelRowStatus::completed;}
constexpr std::string_view RowStatusTag(LevelRowStatus status){
    switch(status){
    case LevelRowStatus::open:return "";
    case LevelRowStatus::completed:return "DONE";
    case LevelRowStatus::locked:return "LOCKED";
    case LevelRowStatus::not_ported:return "NOT PORTED";
    }
    return "";
}

// One level-select page per chapter that lists at least one map.
struct LevelSelectPage { unsigned chapter=0; std::vector<unsigned> maps; };
inline std::vector<LevelSelectPage> LevelSelectPages(){
    std::vector<LevelSelectPage> pages;
    for(const auto& map:kQuestMaps){
        if(!LevelListed(map.id))continue;
        const auto chapter=ChapterOfMap(map.id);
        if(pages.empty()||pages.back().chapter!=chapter)pages.push_back({chapter,{}});
        pages.back().maps.push_back(map.id);
    }
    return pages;
}
// Rows on the tallest page plus BACK; the panel layout is sized for this.
inline constexpr unsigned kLevelSelectMaxRows=10;
// Page and row of a listed map; nullopt when the map is not listed.
struct LevelSelectPosition { unsigned page=0,row=0; };
inline std::optional<LevelSelectPosition> FindLevelSelectRow(const std::vector<LevelSelectPage>& pages,unsigned map_id){
    for(unsigned p=0;p<pages.size();++p)for(unsigned r=0;r<pages[p].maps.size();++r)
        if(pages[p].maps[r]==map_id)return LevelSelectPosition{p,r};
    return std::nullopt;
}

// Owned strings from system/hpmenu.int [text]: level_name_NN, objective_NN
// (NN = Dobby.int n_<map>, the row's dobby_index) and report_card_01..05.
struct LevelText { std::string title,objective; };
struct LevelTextTable {
    std::map<unsigned,LevelText> by_index;
    std::array<std::string,5> report_card; // Report Card, Wizard Cards, House Points, Beans, Gryffindor House Points.
};
// Feeds one hpmenu.int line; `section` is the current lower-case section
// header. Returns true when the line was a level or report-card string.
bool AcceptHpMenuLine(std::string_view section,std::string_view line,LevelTextTable* table);
// Owned title (upper case) and objective of a campaign row. The table's
// menu_title stays the row label: owned names repeat (three "Hogwarts Grounds").
LevelText LookupLevelText(const LevelTextTable& table,unsigned map_id);
std::string ReportCardLabel(const LevelTextTable& table,unsigned index,std::string_view fallback);

// Learned-spell seed for a map started from level select: the perfect prior story clear, plus
// Lumos from Lev3_Lumos (id 15) on.
inline std::optional<campaign::LevelStart> LevelSelectStart(unsigned map_id){
    auto start=campaign::PerfectPriorProgress(map_id);
    if(start&&map_id>=15&&start->lesson_best[kLumosLessonSlot]==0){
        start->lesson_best[kLumosLessonSlot]=100;start->lesson_points[kLumosLessonSlot]=campaign::LessonPoints(4);
        campaign::AddHousePoints(start->house_points,campaign::LessonPoints(4),0x48505660U+kLumosLessonSlot);
    }
    return start;
}

// A skipped level teaches what its exit would have: the spells the next level starts with.
template<class Progress>
bool LearnSkippedLessons(Progress& p,unsigned to_map){
    const auto start=LevelSelectStart(to_map);
    if(!start)return false;
    for(unsigned i=0;i<start->lesson_best.size();++i)if(p.lesson_best[i]==0)p.lesson_best[i]=start->lesson_best[i];
    p.lesson_passes=std::max(p.lesson_passes,start->lesson_passes);
    return true;
}

// Travel inventory as Harry arrived on the current map (see ObserveLevelEntry).
struct LevelEntry {
    bool valid=false,fresh=false; // fresh: captured before anything was earned on the map.
    unsigned map_id=0,beans=0,cards=0;
    std::uint64_t generation=0;
    std::array<unsigned,4> houses{};
};
// The between-level panel. Values are clamped to the 7 digits the panel shows.
struct LevelSummary {
    unsigned from_map=0,to_map=0;
    std::array<unsigned,4> houses{}; // Ravenclaw, Hufflepuff, Slytherin, Gryffindor.
    unsigned points_earned=0,beans=0,beans_earned=0,cards=0,cards_earned=0,stars=0;
    bool earned_known=false; // Entry was captured fresh on this map.
};
inline constexpr unsigned kSummaryFieldCount=10;
inline constexpr unsigned kSummaryDigitPlaces=7;
// Field order: 0-3 house totals, 4 points earned, 5 beans, 6 beans earned,
// 7 cards, 8 cards earned, 9 stars.
inline unsigned SummaryField(const LevelSummary& s,unsigned field){
    unsigned v=0;
    if(field<4)v=s.houses[field];
    else switch(field){
        case 4:v=s.points_earned;break;case 5:v=s.beans;break;case 6:v=s.beans_earned;break;
        case 7:v=s.cards;break;case 8:v=s.cards_earned;break;case 9:v=s.stars;break;default:break;
    }
    return v>9999999U?9999999U:v;
}

struct LevelSelectState {
    unsigned page=0;
    LevelUnlocks unlocks;
    LevelEntry entry;
    LevelSummary summary;
};

} // namespace hpvr::quest::levels
