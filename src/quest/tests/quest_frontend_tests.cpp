#include "hpvr/quest_frontend.h"
#include "hpvr/quest_level_select_ui.h"
#include "hpvr/quest_view.h"
#include "hpvr/quest_voice_spells.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <chrono>
#include <limits>
#include <algorithm>
#include <cmath>
using namespace hpvr::quest;
static void Check(bool good,const char* message){if(!good)throw std::runtime_error(message);}
int main(){
 try{
    {
        FrontAssets assets;assets.story.resize(14);assets.gameplay_audio.resize(134);
        for(const auto& map:kQuestMaps){
            assets.map_id=map.id;
            std::vector<int> configured(5); // Introductory dialogue.
            for(const auto& page:assets.story){(void)page;configured.push_back(0);}
            for(std::size_t i=0;i<assets.gameplay_audio.size();++i)if(i!=1)configured.push_back(0);
            configured.push_back(0); // Frog PCM, present on every map.
            if(map.id==kHogwartsReturnMapId)configured.push_back(0); // Scroll PCM.
            Check(ExpectedSceneAudioClipCount(assets)==configured.size(),"scene validation counts all configured PCM and MPEG clips");
            if(map.id==kHogwartsReturnMapId){
                Check(configured.size()==154,"return map includes separate scroll PCM");
                Check(configured.size()!=19+assets.gameplay_audio.size(),"reproduces build 80 audio-count rejection");
            }else Check(configured.size()==153,"earlier map audio layout remains unchanged");
        }
    }
    const auto dir=std::filesystem::temp_directory_path()/("hpvr-progress-test-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(dir);
    ProgressSave s,r;
    {
        QuestFrontEnd front;front.assets.star_icon=42;
        for(unsigned count=0;count<=8;++count){
            const auto quads=front.StarPickupQuads(count);
            Check(quads.size()==2&&quads[0].texture==42,"star pickup is StarHudItem's own plaque and the count");
        }
        Check(front.StarPickupQuads(12).size()==3,"star pickup supports multi-digit counts");
        // Level HUD elements: retail 640x480 positions, inside the canvas, unique keys.
        Check(front.LevelHudBakes().empty(),"a row without HUD art bakes none");
        front.assets.has_key_bar=true;auto& hud=front.assets.hud;
        hud.has_timer=hud.has_seed=hud.has_catch=hud.has_boss=true;hud.seed_icon=7;hud.hands={1,2,3,4};
        std::map<std::string,std::vector<FrontQuad>> bakes;
        for(auto& [key,quads]:front.LevelHudBakes())Check(bakes.emplace(key,std::move(quads)).second,"unique HUD key");
        Check(bakes.size()==101+83+160+1+4+256+160+100,"every HUD element is baked");
        for(const auto& [key,quads]:bakes){
            Check(!quads.empty(),"HUD element has quads");
            for(const auto& q:quads)Check(q.x>=0&&q.x+q.w<=640&&q.y>=0&&q.w>0,"HUD element stays on the canvas");
        }
        Check(bakes.at("timer_bar_0")[1].w==97&&bakes.at("timer_bar_159")[1].w==256&&bakes.at("timer_bar_0")[1].x==376&&
              bakes.at("timer_bar_0")[1].y==320,"DrawCountdown crops TimerBarFull after its 97-px clock");
        Check(bakes.at("boss_bar_159")[1].y==316&&bakes.at("catch_target_0")[0].x==128&&bakes.at("catch_target_255")[0].x==383,
              "boss bar at SizeY-VSize/2-36; the prize slides from xpos-64");
        Check(bakes.at("seed_count_21").size()==3&&bakes.at("seed_count_21")[0].texture==7&&bakes.at("seed_count_21")[0].x==160,"SeedHudItem at SizeX/4");
        Check(HudBarPixels(0)==0&&HudBarPixels(.5F)==80&&HudBarPixels(1)==159&&HudBarPixels(2)==159&&HudBarPixels(NAN)==0,"bar fill clamps");
    }
    {
        QuestFrontEnd front;front.screen=FrontScreen::Game;front.selection=2;
        front.ShowError("Could not load - MAP 3 CHARMS TRAINING - LAST STEP FRONTEND_READY_AUDIO_BEGIN");
        Check(front.screen==FrontScreen::Main&&front.selection==0&&front.message==front.error_notice&&
              !front.error_notice.empty(),"errors return to a visible main-menu notice");
        const auto lines=ErrorNoticeLines(front.error_notice+" "+std::string(200,'x')+" caf\xc3\xa9");
        Check(lines.size()>=4&&lines.size()<=kErrorNoticeLines,"notice is wrapped within the panel");
        for(const auto& line:lines){
            Check(!line.empty()&&line.size()<=kErrorNoticeColumns,"notice lines fit the menu width");
            Check(std::ranges::all_of(line,[](unsigned char ch){return ch>=32&&ch<127&&!(ch>='a'&&ch<='z');}),"notice uses menu glyphs");
        }
        Check(lines[1].starts_with("COULD NOT LOAD - MAP 3"),"notice text is upper-cased after the header");
        Check(lines.back().ends_with("?"),"non-ASCII text becomes a placeholder");
        const auto overflow=ErrorNoticeLines(std::string(2000,'y'));
        Check(overflow.size()==kErrorNoticeLines&&overflow.back().ends_with("..."),"overflow is marked");
        front.BeginGame();
        Check(front.error_notice.empty(),"entering a game clears the notice");
    }
    {
        HousePointHud counter;
        counter.Advance(100,.05F,false);Check(counter.remaining==0&&counter.Value()==100,"loaded points do not replay awards");
        counter.Advance(105,.05F,false);Check(counter.remaining>0&&counter.Value()<105,"award starts visible counting crest");
        for(unsigned i=0;i<20;++i)counter.Advance(105,.05F,false);
        Check(counter.Value()==105,"crest counter reaches exact total");
        const float remaining=counter.remaining;counter.Advance(105,1,true);
        Check(counter.remaining==remaining,"pause retains award notification");
        counter.Advance(115,.05F,false);counter.Advance(120,.05F,false);
        for(unsigned i=0;i<100;++i)counter.Advance(120,.05F,false);
        Check(counter.Value()==120&&counter.remaining==0,"consecutive awards accumulate and notification expires");
        counter.Advance(90,.05F,false);Check(counter.Value()==90&&counter.remaining==0,"checkpoint rollback does not replay lost points");
    }
    {
        ProgressSave charms;charms.map_id=3;charms.phase=2;
        charms.collected_beans={1568,0x20000000+1730*16,0x30000000+2576};
        Check(WriteProgress(dir,2,&charms)&&ReadProgress(dir,2,&r)&&r.collected_beans==charms.collected_beans,
              "charms book persists frog, chest and knight spawner rewards");
        for(unsigned map:{0U,1U,2U}){charms.map_id=map;Check(!WriteProgress(dir,2,&charms),"spawner rewards cannot enter another map");}
        charms.map_id=3;charms.collected_beans={0x30000000+100001};
        Check(!WriteProgress(dir,2,&charms),"out-of-range spawner rejected");
        std::filesystem::remove(dir/"slot3.1.hpvr");
    }
    {
        ProgressSave returning;returning.map_id=kHogwartsReturnMapId;returning.phase=2;
        returning.spent_beans=25;
        returning.collected_beans={45,0x20000000+500*16,0x30000000+1102};
        Check(WriteProgress(dir,2,&returning)&&ReadProgress(dir,2,&r)&&r.map_id==kHogwartsReturnMapId&&
            r.collected_beans==returning.collected_beans&&r.spent_beans==25,"return book retains purchases, map, chest and triggered card reward IDs");
        returning.map_id=kHogwartsGroundsMapId;
        Check(WriteProgress(dir,2,&returning)&&ReadProgress(dir,2,&r)&&r.map_id==kHogwartsGroundsMapId&&r.collected_beans==returning.collected_beans,
            "grounds checkpoint retains chest and merchant-created reward identities");
        // SpawnThingy repeats: per-instance pickup and activation identities.
        returning.collected_beans={45,0x30000000+1102,0x30000000+1102+0x100000};
        returning.activated_events={1102,0x30000000+1102+0x100000};
        Check(WriteProgress(dir,2,&returning)&&ReadProgress(dir,2,&r)&&r.collected_beans==returning.collected_beans&&
            r.activated_events==returning.activated_events,"grounds checkpoint keeps repeated spawner pickups");
        returning.activated_events={1102,0x30000000+1102};Check(!WriteProgress(dir,2,&returning),"first spawn is never an activation marker");
        returning.activated_events={1102};returning.collected_beans={0x30000000+1102+8*0x100000};
        Check(!WriteProgress(dir,2,&returning),"spawn repeats are bounded");
        returning.collected_beans={0x30000000+1102};returning.activated_events={0x30000000+1102+0x100000};
        returning.map_id=1;Check(!WriteProgress(dir,2,&returning),"spawn repeats only on castle reward maps");
        returning.map_id=kHogwartsGroundsMapId;returning.activated_events.clear();returning.collected_beans={45,0x20000000+500*16,0x30000000+1102};
        returning.map_id=30;Check(!WriteProgress(dir,2,&returning),"unknown map cannot create a save");
        std::filesystem::remove(dir/"slot3.0.hpvr");std::filesystem::remove(dir/"slot3.1.hpvr");
    }
    Check(!ReadProgress(dir,0,&r),"empty save");
    s.page=4;s.player={2,1.4F,-8};
    Check(WriteProgress(dir,0,&s)&&s.generation==1,"first durable write");
    s.page=8;Check(WriteProgress(dir,0,&s)&&s.generation==2,"second bank");
    Check(ReadProgress(dir,0,&r)&&r.page==8,"latest generation");
    {std::ofstream bad(dir/"slot1.0.hpvr",std::ios::binary);bad<<"truncated";}
    Check(ReadProgress(dir,0,&r)&&r.page==4,"recover prior bank after corruption");
    s.page=14;s.phase=2;s.cast[0]={1,2,3,0.6F};
    s.quest_stage=3;s.cast[2]={4,5,6,0.9F};
    Check(WriteProgress(dir,1,&s)&&ReadProgress(dir,1,&r)&&r.phase==2&&r.cast[0]==s.cast[0],"slot isolation and actor pose");
    Check(r.quest_stage==3&&r.cast[2]==s.cast[2],"Ron quest and pose journaled");
    s.quest_stage=7;s.cast[3]={3,4,5,0.2F};s.cast[4]={5,6,7,0.7F};s.collected_beans={2145,2369};
    Check(WriteProgress(dir,1,&s)&&ReadProgress(dir,1,&r)&&r.collected_beans==s.collected_beans&&
        r.cast[3]==s.cast[3]&&r.cast[4]==s.cast[4]&&r.quest_stage==7,"twins and beans durable");
    for(unsigned stage=8;stage<=23;++stage){
        s.quest_stage=stage;Check(WriteProgress(dir,1,&s)&&ReadProgress(dir,1,&r)&&r.quest_stage==stage,"jump quest checkpoint");
    }
    s.collected_beans={2145,2145};Check(!WriteProgress(dir,1,&s),"duplicate beans rejected");
    s.collected_beans={2369,2145};Check(!WriteProgress(dir,1,&s),"unsorted beans rejected");
    s.collected_beans={2145};
    s.peeves_phase=2;s.twins_departed=true;s.filch_resume_stage=18;s.filch_seen=true;
    Check(WriteProgress(dir,1,&s)&&ReadProgress(dir,1,&r)&&r.peeves_phase==2&&r.twins_departed&&r.filch_resume_stage==18&&r.filch_seen,"V5 side encounters durable");
    s.peeves_phase=4;Check(!WriteProgress(dir,1,&s),"invalid Peeves phase rejected");s.peeves_phase=2;
    s.health=85;s.lesson_passes=3;s.frog_taken=true;s.card_awarded=true;s.card_taken=true;
    Check(WriteProgress(dir,1,&s)&&ReadProgress(dir,1,&r)&&r.health==85&&r.lesson_passes==3&&r.frog_taken&&r.card_taken,"V6 tutorial state durable");
    ProgressSave tutorial;tutorial.quest_stage=12;
    for(int i=1;i<=24;++i)tutorial.collected_beans.push_back(i);
    Check(!TutorialRewardReady(tutorial),"24 beans cannot open reward gate");
    tutorial.collected_beans.push_back(25);Check(TutorialRewardReady(tutorial),"25 beans allow card scene");
    tutorial.card_awarded=true;Check(!TutorialRewardReady(tutorial),"reward cannot repeat");
    ApplyTutorialDamage(tutorial);Check(tutorial.health==90,"Peeves contact damages normalized health");
    tutorial.health=1;ApplyTutorialDamage(tutorial);Check(tutorial.health==1,"tutorial contact cannot underflow health");
    std::ostringstream legacy4;legacy4<<"HPVR_PROGRESS 4 7 2 14 1 2 3 0.5 ";
    for(unsigned i=0;i<44;++i)legacy4<<"0 ";legacy4<<"1 1 16 0\n";
    std::uint32_t hash4=2166136261U;for(unsigned char c:legacy4.str())hash4=(hash4^c)*16777619U;
    {std::ofstream old(dir/"slot3.1.hpvr",std::ios::binary);old<<legacy4.str()<<'#'<<std::hex<<hash4<<'\n';}
    Check(ReadProgress(dir,2,&r)&&r.quest_stage==16&&r.peeves_phase==3&&!r.filch_seen,"V4 keeps Draco progress and restores optional Filch");
    const std::string legacy3="HPVR_PROGRESS 3 7 2 14 1 2 3 0.5 0 0 0 0 1 2 3 4 4 5 6 0.9 3 4 5 0.2 5 6 7 0.7 1 1 12 2 2145 2369\n";
    std::uint32_t hash3=2166136261U;for(unsigned char c:legacy3)hash3=(hash3^c)*16777619U;
    {std::ofstream old(dir/"slot3.1.hpvr",std::ios::binary);old<<legacy3<<'#'<<std::hex<<hash3<<'\n';}
    Check(ReadProgress(dir,2,&r)&&r.quest_stage==12&&r.collected_beans.size()==2&&r.cast[4][0]==5&&r.cast[10][0]==0,"version 3 migration retains twins and beans");
    r.quest_stage=20;r.cast[10]={1,2,3,0.5F};
    Check(WriteProgress(dir,2,&r)&&ReadProgress(dir,2,&s)&&s.cast[10]==r.cast[10],"migrated save writes Quirrell pose");
    std::filesystem::remove(dir/"slot3.0.hpvr");
    const std::string legacy2="HPVR_PROGRESS 2 7 2 14 1 2 3 0.5 0 0 0 0 1 2 3 4 4 5 6 0.9 1 1 4\n";
    std::uint32_t hash2=2166136261U;for(unsigned char c:legacy2)hash2=(hash2^c)*16777619U;
    {std::ofstream old(dir/"slot3.1.hpvr",std::ios::binary);old<<legacy2<<'#'<<std::hex<<hash2<<'\n';}
    Check(ReadProgress(dir,2,&r)&&r.quest_stage==4&&r.collected_beans.empty()&&r.cast[2][0]==4,"version 2 migration keeps Ron progress");
    // A real version-1 layout (two actors) must migrate without redoing the intro.
    const std::string legacy="HPVR_PROGRESS 1 7 2 14 1 2 3 0.5 0 0 0 0 1 2 3 4 1 1\n";
    std::uint32_t hash=2166136261U;for(unsigned char c:legacy)hash=(hash^c)*16777619U;
    {std::ofstream old(dir/"slot3.1.hpvr",std::ios::binary);old<<legacy<<'#'<<std::hex<<hash<<'\n';}
    Check(ReadProgress(dir,2,&r)&&r.phase==2&&r.quest_stage==1&&r.player[1]==2,"version 1 migration");
    std::filesystem::remove(dir/"slot3.1.hpvr");
    Check(ReadProgress(dir,0,&r)&&r.page==4,"other slot unchanged");
    s.player[0]=std::numeric_limits<float>::quiet_NaN();
    Check(!WriteProgress(dir,1,&s),"non-finite rejected");
    Check(!WriteProgress(dir,3,&r),"out of range slot");
    {std::ofstream incomplete(dir/"slot1.0.hpvr.tmp");incomplete<<"unfinished";}
    Check(ReadProgress(dir,0,&r)&&r.page==4,"incomplete temp ignored");
    QuestFrontEnd f;f.saves=dir;f.assets.story.resize(14);f.RefreshSlots();
    Check(f.VoiceAimQuads(0).empty(),"voice hint hidden while disabled");
    for(const auto spell:kVoiceSpells){
        const auto words=VoiceSpokenWords(spell);
        std::size_t letters=3;for(const char c:words)letters+=c!=' ';
        const auto hint=f.VoiceAimQuads(4,words);
        Check(hint.size()==letters&&hint.size()<24,"each spell has its own SAY prompt in one bounded batch");
        for(const auto& quad:hint)Check(quad.x>200&&quad.x+quad.w<440,"the longest spell prompt stays centered");
        for(unsigned other:{1U,2U,3U,5U,6U,7U})
            Check(f.VoiceAimQuads(other,words).size()==f.VoiceAimQuads(other).size(),"other prompts are the same for every spell");
    }
    for(unsigned voice_status:{1U,2U,3U,4U,5U,6U,7U,99U}){
        const auto hint=f.VoiceAimQuads(voice_status);
        Check(!hint.empty()&&hint.size()<24,"voice aim hint remains a single bounded text batch");
        for(const auto& quad:hint)Check(quad.x>200&&quad.x+quad.w<440&&quad.y>=230&&quad.y+quad.h<250,
            "voice hint is centered for its shared world-space transform");
    }
    Check(f.screen==FrontScreen::Main&&f.occupied[0]&&f.occupied[1]&&!f.occupied[2],"menu and slots");
    auto click=[&](){f.Input(0,false,false);return f.Input(0,true,false);};
    Check(click()==FrontAction::None&&f.screen==FrontScreen::Slots,"start opens slots");
    Check(f.Input(0,true,false)==FrontAction::None&&f.screen==FrontScreen::Slots,"held trigger no duplicate");
    click();Check(f.screen==FrontScreen::Slot,"slot selected");
    Check(click()==FrontAction::Continue&&f.progress.page==4,"continue checkpoint page");
    f.selection=1;click();Check(f.screen==FrontScreen::Replace&&f.selection==1,"replace defaults to no");
    click();Check(f.screen==FrontScreen::Slot,"cancel replace retains save");
    f.BeginStory(4);f.progress.page=4;
    Check(f.TickStory(2,5)==FrontAction::None&&f.page==4,"page waits voice");
    Check(f.TickStory(6,5)==FrontAction::None&&f.page==5,"page boundary autosave");
    f.BeginStory(13);
    Check(f.TickStory(20,5)==FrontAction::StoryDone&&f.progress.phase==1&&f.progress.page==14,"story enters intro once");
    Check(ReadProgress(dir,0,&r)&&r.phase==1&&r.page==14,"story complete durable");
    f.paused=FrontScreen::Story;f.BeginGame();
    Check(f.paused==FrontScreen::Game,"loaded game cannot inherit old book pause state");
    // Navigation only; progress locks are covered by quest_level_select_tests.
    f.screen=FrontScreen::Main;f.selection=4;f.vr.unlock_levels=true;click();
    Check(f.screen==FrontScreen::Levels,"level select opens from main menu");
    f.selection=2;click();
    Check(f.screen==FrontScreen::LevelSlots&&f.selected_map==2,"third level selects its stable map ID");
    f.selection=2;click();
    Check(f.screen==FrontScreen::LevelStart&&f.slot==2&&f.selection==1,"third-level overwrite confirmation defaults to keep save");
    click();Check(f.screen==FrontScreen::LevelSlots,"third-level cancel returns without starting or writing");
    f.selection=3;click();Check(f.screen==FrontScreen::Levels&&f.selection==2,"slot back returns to third level row");
    f.selection=levels::LevelSelectRowCount(f)-1;click();
    Check(f.screen==FrontScreen::Main&&f.selection==4,"level-select back is after every map of the chapter");
    for(unsigned page=0;page<levels::LevelSelectPages().size();++page)for(unsigned row=0;row<=levels::LevelSelectPages()[page].maps.size();++row){
        f.screen=FrontScreen::Levels;f.level_ui.page=page;f.selection=row;
        for(const auto& quad:f.Quads())Check(quad.x>=0&&quad.y>=0&&quad.x+quad.w<=640&&quad.y+quad.h<=480,
                                            "supported-level menu fits existing panel");
    }
    f.vr.unlock_levels=false;f.level_ui.unlocks.unlock_all=false;
    // QUIDDITCH -> BROOMSTICK PRACTICE plays in a slot that is never written.
    const auto slot=f.slot;const auto kept=f.progress;
    f.screen=FrontScreen::Main;f.selection=2;click();
    Check(f.screen==FrontScreen::Quidditch,"QUIDDITCH opens its page");
    f.practice_unlocked=false;f.selection=0;click();Check(f.screen!=FrontScreen::Game,"locked practice does not start");
    f.screen=FrontScreen::Quidditch;f.practice_unlocked=true;f.selection=0;
    Check(click()==FrontAction::StartBroomPractice,"unlocked practice starts");
    f.slot=kPracticeSlot;f.progress.map_id=2;Check(f.Save()&&!std::filesystem::exists(dir/"slot4.0.hpvr"),"the practice slot reports success and writes nothing");
    f.slot=slot;f.progress=kept;
    const auto blocked=dir/"not-a-directory";
    {std::ofstream block(blocked);block<<"occupied";}
    f.saves=blocked;f.BeginStory(6);f.progress.page=6;f.progress.phase=0;
    Check(f.TickStory(20,5)==FrontAction::None&&f.page==6&&f.progress.page==6,
        "failed autosave does not advance checkpoint");
    Check(f.screen==FrontScreen::Stub&&f.DrawKey().ends_with("F"),"save failure visible");
    LocomotionState movement;ViewPose local{{0.4F,0.2F,-0.3F},{0,0,0,1}};
    Check(movement.ObserveHead(local),"head sample");
    Check(movement.RestoreHead({4,2,-7},1.1F),"restore pose");
    ViewPose world;Check(movement.MapPose(local,&world),"restored mapping");
    Check(std::abs(world.position[0]-4)<0.00001F&&std::abs(world.position[1]-2)<0.00001F&&
          std::abs(world.position[2]+7)<0.00001F,"restore independent of headset origin");
    std::array<float,3> body{};
    auto capture=[](void* ctx,const std::array<float,3>& center,const std::array<float,3>&,LocomotionMove* out){
        *static_cast<std::array<float,3>*>(ctx)=center;*out={};return true;
    };
    LocomotionInput input;input.move_active=true;input.move_y=1;
    Check(movement.Tick(input,0.01F,capture,&body),"restored movement");
    Check(std::abs(body[1]-(2.0F-0.815F))<0.00001F,"body ground independent of restored tracking Y");
    // Remove only files in the unique directory created by this test.
    std::filesystem::remove_all(dir);
    std::cout<<"FRONTEND_TESTS=PASS journal_corruption=RECOVERED slots=3 story_resume=PASS headset_origin=PASS\n";
    return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
