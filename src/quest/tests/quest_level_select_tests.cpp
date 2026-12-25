// Level select chapters, unlocks, owned hpmenu.int text, bake/overlay
// coverage and the between-level summary.
// argv[1] (optional) = owned game root for the hpmenu.int checks.
#include "hpvr/quest_level_select_ui.h"
#include "hpvr/quest_campaign_travel.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>

using namespace hpvr::quest;
using namespace hpvr::quest::levels;
namespace {
unsigned checks=0;
void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
std::string Lower(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c+('a'-'A'));return s;}

struct TempDir {
    std::filesystem::path path;
    TempDir(){
        path=std::filesystem::temp_directory_path()/("hpvr-level-select-"+
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(path);
    }
    ~TempDir(){std::error_code ec;std::filesystem::remove_all(path,ec);}
};
struct DeveloperMaps {
    explicit DeveloperMaps(bool on){SetDeveloperQuestMaps(on);}
    ~DeveloperMaps(){SetDeveloperQuestMaps(false);}
};

void Click(QuestFrontEnd& f,float move_y=0,float move_x=0){f.Input(0,false,false);f.Input(move_y,false,false,move_x);f.Input(0,false,false);}
FrontAction Press(QuestFrontEnd& f){f.Input(0,false,false);return f.Input(0,true,false);}

void TestCampaignRows(){
    // Rows 14-29 are declared (Snapes_Office is row 29).
    Check(kQuestMaps.size()==30&&kShippedQuestMapCount==(kShipFullCampaign?30U:6U)&&kPlayableQuestMapCount==kShippedQuestMapCount,"30 rows are declared; the campaign ships them all");
    const std::array<std::string_view,16> stems{"lev3_intro","lev3_lumos","lev3_predungeon","lev3_dungeon","lev3_dungeonb",
        "lev3_pretroll","lev3_troll","lev3_quid2","lev4_sneak","lev4_sneak2","lev5_fluffy","lev5_snare","lev5_flykeys",
        "lev5_chess","lev5_final","snapes_office"};
    const std::array<unsigned,16> dobby{18,20,21,22,23,24,25,27,28,29,31,32,33,34,36,38};
    const std::array<std::int32_t,16> harry{1124,779,339,437,643,376,2213,0,291,484,480,166,0,280,233,448};
    for(unsigned i=0;i<stems.size();++i){
        const auto* map=FindQuestMap(14+i);
        Check(map&&QuestLevelStem(map->package_path)==stems[i]&&map->dobby_index==dobby[i]&&map->shipped==kShipFullCampaign,"late row stem, Dobby index and shipped flag");
        // Snapes_Office (The End, level_name_38) has no objective_38; its row has no key.
        Check(map->objective_key==(map->id==29?std::string():"objective_"+std::string(dobby[i]<10?"0":"")+std::to_string(dobby[i])+"="),"objective key follows the Dobby index");
        // Rows 14-28 are developer previews with their own runtime flags;
        // a row with harry_actor 0 resolves its placed pawn from the census.
        Check((map->flags&kCampaign)==kCampaign&&HasDeveloperPreviewRules(map->id)/*29 too*/&&
              (map->harry_actor==harry[i]||map->harry_actor==0),"late rows carry campaign flags and their placed pawn");
        Check(IsReachableQuestMap(map->id)==kShipFullCampaign,"late rows are reachable in a release build with the campaign");
    }
    // The retail chain 6 -> 29 resolves row to row; Snapes_Office ends the game.
    for(unsigned id=6;id<29;++id){
        const auto* next=campaign::TravelTarget(*FindQuestMap(id),{});
        Check(next&&next->id==id+1,"every late exit names the next campaign row");
    }
    Check(!campaign::TravelTarget(*FindQuestMap(29),{}),"Snapes_Office has no exit");
    Check(FindQuestMapByStem("Lev5_chess")->id==27&&FindQuestMapByStem("lev5_snare.unr")->id==25&&
          FindQuestMapByStem("Lev3_Troll")->id==20,"retail ChangeLevel spellings resolve");
    std::set<std::string_view> titles;for(const auto& map:kQuestMaps)titles.insert(map.menu_title);
    Check(titles.size()==kQuestMaps.size(),"every row label is distinct");
    Check(!FindQuestMap(30),"no row past Snapes_Office");
}

void TestChapters(){
    const std::array<unsigned,30> chapters{1,1,1,1,1, 2,2,2,2,2,2,2,2,2, 3,3,3,3,3,3,3,3, 4,4, 5,5,5,5,5,5};
    for(unsigned id=0;id<kQuestMaps.size();++id)Check(ChapterOfMap(id)==chapters[id],"FELevSelectPage tens digit is the chapter");
    Check(LevelSelectSlot(20)==35&&LevelSelectSlot(28)==54&&LevelSelectSlot(19)==0&&LevelSelectSlot(29)==0&&ChapterOfMap(99)==0,"retail slots; PreTroll and Snapes_Office have no button");
    {
        const auto pages=LevelSelectPages();
        Check(pages.size()==(kShipFullCampaign?5U:2U)&&pages[0].chapter==1&&pages[0].maps.size()==5&&pages[1].chapter==2&&pages[1].maps==(kShipFullCampaign?std::vector<unsigned>{5,6,7,8,9,10,11,12,13}:std::vector<unsigned>{5}),
              "release level select: every chapter, or chapter 1 and map 5");
    }
    DeveloperMaps developer(true);
    const auto pages=LevelSelectPages();
    Check(pages.size()==5,"developer switch lists every chapter");
    unsigned listed=0;
    for(const auto& page:pages){listed+=static_cast<unsigned>(page.maps.size());Check(page.maps.size()+1<=kLevelSelectMaxRows,"tallest page fits the panel");}
    Check(listed==kQuestMaps.size(),"developer switch lists every declared row");
    const auto at=FindLevelSelectRow(pages,20);Check(at&&at->page==2&&at->row==6,"troll is row 7 of chapter 3");
}

void TestUnlocks(){
    auto u=ComputeLevelUnlocks(0,0,false);
    Check(RowStatus(0,u)==LevelRowStatus::open&&RowStatus(1,u)==LevelRowStatus::locked&&RowStatus(5,u)==LevelRowStatus::locked,"fresh install: map 0 only");
    Check(RowStatus(6,u)==(kShipFullCampaign?LevelRowStatus::locked:LevelRowStatus::not_ported)&&RowStatus(20,u)==RowStatus(6,u),"later rows wait for the save, or are not ported");
    u=ComputeLevelUnlocks(1U<<3,0x7,false);
    Check(RowStatus(0,u)==LevelRowStatus::completed&&RowStatus(2,u)==LevelRowStatus::completed&&RowStatus(3,u)==LevelRowStatus::open&&
          RowStatus(4,u)==LevelRowStatus::locked,"a save on map 3 unlocks 0-3; 4 waits for map 3");
    u=ComputeLevelUnlocks(1U<<4,0xf,false);
    Check(RowStatus(4,u)==LevelRowStatus::open&&RowStatus(5,u)==LevelRowStatus::locked,"completing map 3 unlocks map 4 only");
    u=ComputeLevelUnlocks(0,0x10,false);
    Check(RowStatus(5,u)==LevelRowStatus::open,"completing map 4 unlocks map 5");
    Check(ComputeLevelUnlocks(0,0,true).unlock_all&&RowStatus(5,ComputeLevelUnlocks(0,0,true))==LevelRowStatus::open,"unlock_all override");
    Check(NextReachableMap(5)==(kShipFullCampaign?6U:0U)&&NextReachableMap(13)==(kShipFullCampaign?14U:0U)&&NextReachableMap(29)==0,"the campaign continues to map 29; without it nothing follows map 5");
    DeveloperMaps developer(true);
    Check(NextReachableMap(5)==6&&NextReachableMap(4)==5,"next reachable map skips nothing on the developer path");
    u=ComputeLevelUnlocks(0,0,false);
    Check(RowStatus(5,u)==LevelRowStatus::open&&RowStatus(6,u)==LevelRowStatus::open&&RowStatus(7,u)==LevelRowStatus::open&&RowStatus(28,u)==LevelRowStatus::open&&
          RowStatus(29,u)==LevelRowStatus::open,
          "developer switch unlocks every enterable row (Snapes_Office is a preview)");
    Check(!RowStartable(LevelRowStatus::locked)&&!RowStartable(LevelRowStatus::not_ported)&&RowStartable(LevelRowStatus::completed),"startable rows");
}

void TestLevelSelectStart(){
    const auto inc_b=LevelSelectStart(7),intro=LevelSelectStart(14),lumos=LevelSelectStart(15),snare=LevelSelectStart(25);
    Check(inc_b&&intro&&lumos&&snare,"level select can seed every declared row");
    Check(inc_b->lesson_best[kLumosLessonSlot]==0&&intro->lesson_best[kLumosLessonSlot]==0,"Lumos is taught on Lev3_Intro");
    Check(lumos->lesson_best[kLumosLessonSlot]==100&&lumos->lesson_points[kLumosLessonSlot]==campaign::LessonPoints(4)&&
          lumos->house_points[campaign::kGryffindor]>intro->house_points[campaign::kGryffindor],"Lumos seeded from Lev3_Lumos on");
    Check(snare->lesson_best[campaign::kIncendioLesson]==100&&snare->completed_maps==(1U<<25)-1U,"Devil's Snare starts with Incendio and maps 0-24");
    Check(!LevelSelectStart(30),"undeclared rows have no preset");
}

void TestHpMenuText(const std::filesystem::path* root){
    LevelTextTable table;
    Check(!AcceptHpMenuLine("[help]","level_name_05=Ignored",&table)&&table.by_index.empty(),"only [text] lines");
    Check(AcceptHpMenuLine("[text]","level_name_05=Wingardium Leviosa Lesson\r",&table)&&
          AcceptHpMenuLine("[TEXT]","Objective_05=Attend Charms.",&table)&&AcceptHpMenuLine("[text]","report_card_03=House Points",&table),"level strings");
    Check(!AcceptHpMenuLine("[text]","objective_lev_tut3=Map keyed",&table)&&!AcceptHpMenuLine("[text]","level_name_x=bad",&table)&&
          !AcceptHpMenuLine("[text]","report_card_09=out of range",&table),"map-keyed and malformed keys are ignored");
    const auto text=LookupLevelText(table,3);
    Check(text.title=="WINGARDIUM LEVIOSA LESSON"&&text.objective=="Attend Charms.","owned title is upper case; objective verbatim");
    Check(LookupLevelText(table,4).title=="RETURN TO HOGWARTS"&&LookupLevelText(table,4).objective.empty(),"missing owned text falls back to the row label");
    Check(ReportCardLabel(table,2,"X")=="House Points"&&ReportCardLabel(table,0,"REPORT CARD")=="REPORT CARD","report-card labels");
    if(!root)return;
    std::ifstream menu(*root/"system/hpmenu.int",std::ios::binary);Check(menu.good(),"owned hpmenu.int opens");
    LevelTextTable owned;std::string line,section;
    while(std::getline(menu,line)){if(!line.empty()&&line.front()=='[')section=line;AcceptHpMenuLine(section,line,&owned);}
    for(const auto& map:kQuestMaps){
        const auto t=LookupLevelText(owned,map.id);
        Check((map.id==29||!t.objective.empty())&&!t.title.empty()&&t.title.size()<=48,"every campaign row has an owned title and objective (The End has none)");
    }
    for(const auto& label:owned.report_card)Check(!label.empty(),"owned report-card labels");
    // Player pawns of the declared late rows: the pinned
    // export is a placed player class; broom rows resolve one from the census.
    for(unsigned id=14;id<kQuestMaps.size();++id){
        const auto* map=FindQuestMap(id);
        const auto census=hpvr::wand::inspect_hp1_actor_visuals(*root/map->package_path);
        Check(census.status==hpvr::wand::Hp1ProfileStatus::ok,"owned late-map census loads");
        if(!map->harry_actor){Check(campaign::CensusHarryActor(census)>0,"unpinned late rows resolve a census Harry");continue;}
        bool found=false;
        for(const auto& a:census.actors)if(a.actor_reference==map->harry_actor){
            const auto cls=Lower(a.qualified_class_name);
            found=cls=="harrypotter.harry"||cls=="hub4.invisibleharry"||cls=="hub5.harryl502";
        }
        Check(found,"pinned late-row Harry is the placed player pawn");
    }
    std::cout<<"OWNED_LEVEL_TEXT rows="<<kQuestMaps.size()<<" troll=\""<<LookupLevelText(owned,20).title<<"\"\n";
}

bool InsidePanel(const std::vector<FrontQuad>& quads){
    for(const auto& q:quads)if(q.x<0||q.y<0||q.x+q.w>640.01F||q.y+q.h>480.01F)return false;
    return true;
}
bool SameQuads(const std::vector<FrontQuad>& a,const std::vector<FrontQuad>& b){
    if(a.size()!=b.size())return false;
    for(std::size_t i=0;i<a.size();++i)if(a[i].x!=b[i].x||a[i].y!=b[i].y||a[i].w!=b[i].w||a[i].h!=b[i].h||a[i].u!=b[i].u||
        a[i].v!=b[i].v||a[i].texture!=b[i].texture||a[i].tint!=b[i].tint)return false;
    return true;
}

// Every runtime state draws exactly the baked page plus baked overlays.
std::size_t CheckBakes(QuestFrontEnd& f,const char* mode){
    QuestFrontEnd layout;layout.assets=f.assets;
    const auto bakes=LevelScreenBakes(layout);
    std::map<std::string,std::vector<FrontQuad>> baked;std::size_t vertices=0;
    for(const auto& [key,quads]:bakes){
        Check(baked.emplace(key,quads).second,"bake keys are unique");
        Check(InsidePanel(quads),"baked level quads fit the panel");vertices+=quads.size()*6;
    }
    const auto verify=[&](){
        auto expected=baked.find(f.DrawKey());
        Check(expected!=baked.end(),"runtime page key is baked");
        auto composed=expected->second;
        for(const auto& key:LevelOverlayKeys(f)){
            const auto overlay=baked.find(key);Check(overlay!=baked.end(),"runtime overlay key is baked");
            composed.insert(composed.end(),overlay->second.begin(),overlay->second.end());
        }
        Check(SameQuads(composed,f.Quads(true)),"page plus overlays equals the live render");
        Check(SameQuads(expected->second,f.Quads(false)),"static page equals its bake");
    };
    f.screen=FrontScreen::Levels;
    const auto pages=LevelSelectPages();
    for(unsigned mask=0;mask<4;++mask){
        f.level_ui.unlocks=ComputeLevelUnlocks(mask&1?0x8U:0U,mask&2?0x3fU:0x3U,false);
        for(unsigned page=0;page<pages.size();++page){f.level_ui.page=page;
            for(unsigned row=0;row<=pages[page].maps.size();++row){f.selection=row;verify();}}
    }
    f.screen=FrontScreen::LevelSummary;
    for(const unsigned seed:{0U,7U,123456U,9999999U,10000000U}){
        auto& s=f.level_ui.summary;s.to_map=seed%29;s.earned_known=seed%2==1;s.stars=seed%9;
        s.houses={seed/3,seed/5,seed+40,seed};s.points_earned=seed%300;s.beans=seed;s.beans_earned=seed%50;s.cards=seed%26;s.cards_earned=seed%3;
        verify();
    }
    std::cout<<"LEVEL_BAKES mode="<<mode<<" keys="<<bakes.size()<<" vertices="<<vertices<<"\n";
    return vertices;
}

void TestFrontEnd(){
    TempDir dir;
    QuestFrontEnd f;f.saves=dir.path;f.assets.map_id=5;
    f.screen=FrontScreen::Main;f.selection=4;Check(Press(f)==FrontAction::None&&f.screen==FrontScreen::Levels,"LEVEL SELECT opens the chapter pages");
    Check(f.level_ui.page==0&&f.selection==0&&LevelSelectRowCount(f)==6,"chapter 1 lists five maps and BACK");
    Click(f,-1);Check(f.selection==1,"stick down moves one row");
    Check(Press(f)==FrontAction::None&&f.screen==FrontScreen::Levels,"a locked row does not open the slot menu");
    Check(f.Quads(true).size()>f.Quads(false).size(),"locked row shows its tag and hint");
    Click(f,1);Press(f);Check(f.screen==FrontScreen::LevelSlots&&f.selected_map==0,"map 0 is always open");
    f.selection=3;Press(f);Check(f.screen==FrontScreen::Levels&&f.level_ui.page==0&&f.selection==0,"slot BACK returns to the map's row");
    // A save that finished map 4 unlocks map 5 on chapter 2.
    ProgressSave save;save.map_id=5;save.phase=2;save.page=14;save.completed_maps=0x1f;
    Check(WriteProgress(dir.path,1,&save),"seed a map-5 save");
    f.screen=FrontScreen::Main;f.selection=4;Press(f);
    Click(f,0,1);Check(f.level_ui.page==1&&LevelSelectRowCount(f)==(kShipFullCampaign?10U:2U),"right push turns to chapter 2");
    for(std::size_t i=1;i<LevelSelectPages().size();++i)Click(f,0,1);
    Check(f.level_ui.page==0,"pages wrap");
    Click(f,0,-1);Check(f.level_ui.page+1==LevelSelectPages().size(),"left push turns back to the last page");
    while(f.level_ui.page!=1)Click(f,0,-1);
    Press(f);Check(f.screen==FrontScreen::LevelSlots&&f.selected_map==5,"map 5 is unlocked by the save");
    f.selection=2;Press(f);Check(f.screen==FrontScreen::LevelStart&&f.slot==2,"slot choice keeps the confirmation");
    f.selection=0;Check(Press(f)==FrontAction::StartSelectedLevel,"confirmed start");
    f.screen=FrontScreen::LevelSlots;f.selection=3;Press(f);Check(f.screen==FrontScreen::Levels&&f.level_ui.page==1&&f.selection==0,"BACK returns to chapter 2");
    f.selection=kShipFullCampaign?9:1;Press(f);Check(f.screen==FrontScreen::Main&&f.selection==4,"BACK row returns to LEVEL SELECT on the main menu");
    f.screen=FrontScreen::Levels;f.Input(0,false,true);Check(f.screen==FrontScreen::Main&&f.selection==4,"B returns to the main menu");
    CheckBakes(f,"release");
    {
        DeveloperMaps developer(true);
        f.screen=FrontScreen::Main;f.selection=4;Press(f);
        Check(LevelSelectPages().size()==5,"developer level select pages");
        Click(f,0,1);Check(f.level_ui.page==1&&LevelSelectRowCount(f)==10,"chapter 2 lists nine maps");
        // Every row 6-28 is a developer preview, so the next chapter-2 row starts too.
        f.selection=2;Press(f);Check(f.screen==FrontScreen::LevelSlots&&f.selected_map>6&&HasDeveloperPreviewRules(f.selected_map)&&IsReachableQuestMap(f.selected_map),"a later developer preview row starts");
        f.screen=FrontScreen::Levels;
        f.selection=1;Press(f);Check(f.screen==FrontScreen::LevelSlots&&f.selected_map==6,"the developer preview starts");
        const auto vertices=CheckBakes(f,"developer");
        Check(vertices<250000,"level select bakes stay well inside the frontend vertex reserve");
    }
    Check(LevelSelectPages().size()==(kShipFullCampaign?5U:2U),"switch off restores the release pages");
    f.level_ui.page=9;Check(CurrentLevelPage(f)==(kShipFullCampaign?4U:1U),"a stale page clamps");
}

void TestSummary(){
    QuestFrontEnd f;f.assets.map_id=5;f.progress.map_id=5;f.progress.house_points={30,20,50,40};f.progress.banked_beans=100;
    f.screen=FrontScreen::Main;f.Input(0,false,false);Check(!f.level_ui.entry.valid,"title menus never capture an entry");
    f.BeginGame();f.Input(0,false,false);
    Check(f.level_ui.entry.valid&&f.level_ui.entry.fresh&&f.level_ui.entry.beans==100&&f.level_ui.entry.houses[3]==40,"first gameplay frame captures the arrival inventory");
    f.progress.house_points[3]=65;f.progress.collected_beans={10,11,12};f.progress.challenge_stars=2;f.progress.carried_stars=3;
    f.progress.generation+=4;f.Input(0,false,false);
    Check(f.level_ui.entry.houses[3]==40,"progress on the same run keeps the entry");
    f.ShowLevelSummary(6);
    const auto& s=f.level_ui.summary;
    Check(f.screen==FrontScreen::LevelSummary&&s.from_map==5&&s.to_map==6&&s.earned_known,"summary opens for the exit");
    Check(s.points_earned==25&&s.beans==103&&s.beans_earned==3&&s.stars==5&&s.houses[2]==50,"points, beans and stars this level");
    Check(f.Visible()&&f.FloatingPanel()&&f.WorldVisible()&&f.PausesWorld(),"summary floats over the paused world");
    Check(InsidePanel(f.Quads(true)),"summary fits the panel");
    Check(f.Input(0,true,false)==FrontAction::None&&f.screen==FrontScreen::LevelSummary,"a held trigger does not dismiss it");
    Check(Press(f)==FrontAction::ContinueTravel&&f.screen==FrontScreen::Game,"trigger continues the travel");
    f.ShowLevelSummary(6);f.Input(0,false,false);
    Check(f.Input(0,false,true)==FrontAction::ContinueTravel,"B continues as well");
    // Continuing a mid-level save: the entry is not fresh, gains are hidden.
    f.screen=FrontScreen::Slot;f.Input(0,false,false);f.BeginGame();f.Input(0,false,false);
    Check(f.level_ui.entry.valid&&!f.level_ui.entry.fresh,"a continued run is not a fresh arrival");
    f.ShowLevelSummary(6);
    Check(!f.level_ui.summary.earned_known&&f.level_ui.summary.points_earned==0,"gains need a fresh arrival");
    const auto keys=LevelOverlayKeys(f);
    Check(std::find(keys.begin(),keys.end(),"sum_earned")==keys.end()&&std::find(keys.begin(),keys.end(),"sum_next_6")!=keys.end()&&
          std::find(keys.begin(),keys.end(),"sum_stars")!=keys.end(),"overlays follow the summary");
    // A new game on the same map resets the generation and captures again.
    f.progress={};f.progress.map_id=5;f.BeginGame();f.Input(0,false,false);
    Check(f.level_ui.entry.fresh&&f.level_ui.entry.generation==0,"a lower generation recaptures");
    // A saved song, a shown help popup and a spent MusicEvent are not progress.
    const auto entry_with=[&](std::vector<std::int32_t> events){
        f.screen=FrontScreen::Slot;f.Input(0,false,false);
        f.progress={};f.progress.map_id=5;f.progress.activated_events=std::move(events);
        f.assets.music_cues={{}};f.assets.music_cues[0].actor_reference=2497;
        f.BeginGame();f.Input(0,false,false);return f.level_ui.entry.fresh;};
    Check(entry_with({2497,61704,81912}),"an early save that only heard a song is a fresh arrival");
    Check(!entry_with({3606,61704}),"an activated event is progress");
}

} // namespace

int main(int argc,char** argv){
    try{
        TestCampaignRows();TestChapters();TestUnlocks();TestLevelSelectStart();
        const std::filesystem::path root=argc>1?argv[1]:"";
        TestHpMenuText(argc>1?&root:nullptr);
        TestFrontEnd();TestSummary();
        std::cout<<"LEVEL_SELECT_TESTS=PASS checks="<<checks<<"\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"LEVEL_SELECT_TESTS=FAIL "<<e.what()<<"\n";return 1;}
}
