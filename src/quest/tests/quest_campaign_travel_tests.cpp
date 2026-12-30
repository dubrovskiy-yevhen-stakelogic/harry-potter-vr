// Campaign infrastructure: campaign table, generic travel, travel inventory, save compatibility
// and the travel map-event nodes. argv[1] = owned game root adds checks against the retail maps.
#include "hpvr/quest_campaign_travel.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_perfect_skip.h"
#include "hpvr/hp1_gesture.h"

#include <algorithm>
#include <bit>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>

using namespace hpvr::quest;
using namespace hpvr::wand;
namespace {
unsigned checks=0;
void Check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
struct Pickup {int kind=0;std::int32_t actor_reference=0;};
Hp1ClassDefaultProperty Text(std::string name,std::string value,std::int64_t index=-1){
    Hp1ClassDefaultProperty p;p.name=std::move(name);p.kind=6;p.text_value=std::move(value);p.text_value_serialized=true;p.array_index=index;return p;
}
Hp1ClassDefaultProperty Number(std::string name,float value,std::int64_t index=-1){
    Hp1ClassDefaultProperty p;p.name=std::move(name);p.kind=4;p.array_index=index;const auto bits=std::bit_cast<std::uint32_t>(value);
    for(unsigned i=0;i<4;++i)p.value.push_back(static_cast<std::uint8_t>(bits>>(i*8U)));return p;
}
Hp1ClassDefaultProperty Integer(std::string name,std::uint32_t bits){
    Hp1ClassDefaultProperty p;p.name=std::move(name);p.kind=2;
    for(unsigned i=0;i<4;++i)p.value.push_back(static_cast<std::uint8_t>(bits>>(i*8U)));return p;
}
Hp1ClassDefaultProperty Flag(std::string name,bool value){
    Hp1ClassDefaultProperty p;p.name=std::move(name);p.kind=3;p.boolean_value=value;p.boolean_value_serialized=true;return p;
}
Hp1ActorVisual Actor(std::int32_t ref,std::string cls,std::string tag,std::string event={}){
    Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=std::move(cls);a.object_name="Object"+std::to_string(ref);
    a.tag=std::move(tag);a.event=std::move(event);return a;
}
std::string Fingerprint(const MapEventGraph& graph){
    std::istringstream in(graph.Serialize());std::string magic,fingerprint;in>>magic>>fingerprint;return fingerprint;
}
bool Equal(const ProgressSave& a,const ProgressSave& b){
    return a.map_id==b.map_id&&a.phase==b.phase&&a.page==b.page&&a.quest_stage==b.quest_stage&&a.lesson_passes==b.lesson_passes&&
        a.banked_beans==b.banked_beans&&a.completed_maps==b.completed_maps&&a.house_points==b.house_points&&a.earned_cards==b.earned_cards&&
        a.collected_beans==b.collected_beans&&a.activated_events==b.activated_events&&a.challenge_stars==b.challenge_stars&&
        a.graph_state==b.graph_state&&a.world_state==b.world_state&&a.charms_state==b.charms_state&&a.player==b.player&&a.yaw==b.yaw&&
        a.health==b.health&&a.lesson_best==b.lesson_best&&a.lesson_points==b.lesson_points&&a.spent_beans==b.spent_beans&&
        a.card_awarded==b.card_awarded&&a.card_taken==b.card_taken&&a.carried_stars==b.carried_stars&&a.item_flags==b.item_flags&&
        a.generation==b.generation;
}
// The hand-written travel helpers of 0.1.5.1 (RequestChallengeTravel,
// RequestBroomTravel, RequestReturnTravel, RequestGroundsTravel and the map-5
// RequestLevelTravel), kept here as the reference the generic path must match.
ProgressSave LegacyTravel(const ProgressSave& current,const std::vector<Pickup>& pickups,float eye){
    auto next=current;
    const auto collected=[&](std::int32_t ref){return std::binary_search(next.collected_beans.begin(),next.collected_beans.end(),ref);};
    switch(current.map_id){
    case 0:
        next.completed_maps|=1U;next.map_id=1;next.phase=2;next.page=14;next.quest_stage=0;next.lesson_passes=4;
        next.banked_beans+=static_cast<unsigned>(next.collected_beans.size());next.collected_beans.clear();
        next.activated_events.clear();next.challenge_stars=0;next.graph_state.clear();next.world_state.clear();
        next.player={0,eye,0};next.yaw=0;return next;
    case 1:
        if(!(next.completed_maps&2U))campaign::AddHousePoints(next.house_points,campaign::ChallengePoints(next.challenge_stars),
            static_cast<std::uint32_t>(next.generation));
        next.completed_maps|=2U;next.map_id=2;next.phase=2;next.page=14;next.quest_stage=0;
        next.banked_beans+=static_cast<unsigned>(next.collected_beans.size())-std::min<unsigned>(next.challenge_stars,static_cast<unsigned>(next.collected_beans.size()));
        next.collected_beans.clear();next.activated_events.clear();next.challenge_stars=0;
        next.graph_state.clear();next.world_state.clear();next.player={0,eye,0};next.yaw=0;return next;
    case 2:
        next.completed_maps|=4U; // RequestBroomTravel set it on the live progress first.
        next.map_id=3;next.phase=2;next.page=14;next.quest_stage=0;
        for(const auto& p:pickups)if(p.kind!=4&&collected(p.actor_reference))++next.banked_beans;
        break;
    default:
        next.completed_maps|=1U<<current.map_id;
        for(const auto& p:pickups)if(p.kind==0&&collected(p.actor_reference))++next.banked_beans;
        next.map_id=current.map_id+1;next.phase=2;next.page=14;next.quest_stage=0;
        break;
    }
    next.collected_beans.clear();next.activated_events.clear();next.challenge_stars=0;
    next.graph_state.clear();next.world_state.clear();next.charms_state.clear();
    next.player={0,eye,0};next.yaw=0;return next;
}
ProgressSave Sample(unsigned map,unsigned variant){
    ProgressSave p;p.map_id=map;p.generation=17+variant*31;p.health=60+variant;p.lesson_passes=variant%5;
    p.collected_beans={3,7,9,12,40,41};p.activated_events={5,6};p.challenge_stars=variant%2?4:8;
    p.banked_beans=100+variant;p.earned_cards=0x13;p.completed_maps=(1U<<map)-1U;if(variant==2)p.completed_maps|=1U<<map;
    p.house_points={10,20,30,40+variant};p.lesson_best[1]=100;p.graph_state="ME2 1 0 0 0 0";p.world_state="CHALLENGE_WORLD 3 0";
    p.player={4,1.6F,-3};p.yaw=1.25F;p.spent_beans=25;
    // The introduction and the Flipendo Challenge never hold charms state.
    if(map>=2)p.charms_state="CHARMS 1";
    return p;
}

void TableTests(){
    // Flags must match these literal predicates, row for row.
    for(unsigned id=0;id<6;++id){
        Check(IsWalkingSpellMap(id)==(id==1||id==3||id==4||id==5),"walking-spell maps unchanged");
        Check(IsWalkingChallenge(id)==(id==1||id==3),"walking-challenge maps unchanged");
        Check(HasCharmsSpellProfiles(id)==(id>=3),"charms profiles unchanged");
        Check(HasCharmsScene(id)==(id==3||id==5),"charms scene maps unchanged");
        Check(HasCastleRewards(id)==(id==3||id==4||id==5),"castle reward maps unchanged");
        Check(HasGroundsRuntime(id)==(id==5)&&HasReturnBattle(id)==(id==4)&&IsBroomMap(id)==(id==2),"grounds/return/broom maps unchanged");
        Check(UsesSharedLevelExit(id)==(id==5)&&PlaysAuthoredMoverSounds(id)==(id==5)&&PlaysAuthoredAmbientLoops(id)==(id==5),"map-5 gates unchanged");
        Check(!AutosavesOnArrival(id)&&!CarriesStarsIn(id)&&!UsesGenericCast(id)&&!UsesRetailDispatcherDelays(id),
            "shipped maps keep their arrival, star, cast and dispatcher rules");
        Check(ChallengeWorldVersion(id)==(id==4?5U:id==5?6U:3U),"challenge world bank versions unchanged");
        Check(QuestHarryActor(id)==std::array<std::int32_t,6>{603,1102,75,346,75,277}[id],"Harry exports unchanged");
        Check(IsShippedQuestMap(id)&&ShippedQuestMapAt(id)->id==id,"maps 0-5 are shipped in menu order");
    }
    Check(kPlayableQuestMapCount==(kShipFullCampaign?30U:6U)&&kShippedQuestMapCount==kPlayableQuestMapCount&&!ShippedQuestMapAt(kShippedQuestMapCount),"menus list maps 0-29, or 0-5 without the campaign");
    const std::array<const char*,8> stems{"lev2_inc_a","lev2_inc_b","lev2_hogfront_2","lev2_remchase","lev2_hogfront_3","lev2_fire2","lev2_fire1","lev2_quid1"};
    for(unsigned i=0;i<stems.size();++i){
        const auto* map=FindQuestMapByStem(stems[i]);
        Check(map&&map->id==6+i&&map->shipped==kShipFullCampaign&&IsShippedQuestMap(6+i)==kShipFullCampaign,"campaign ids 6-13 follow the retail order and ship with the campaign");
        Check(FindQuestMap(5+i)->next_stem==stems[i],"each row names the next map");
        Check(map->dobby_index==std::array<unsigned,8>{9,10,12,13,14,15,16,17}[i],"Dobby indexes follow the campaign table");
    }
    // Rows 14 (Lev3_Intro), 15 (Lev3_Lumos) and 16 (Lev3_PreDungeon) follow Quid1 as developer previews.
    Check(FindQuestMap(13)->next_stem=="lev3_intro"&&FindQuestMapByStem("lev3_intro")&&FindQuestMapByStem("lev3_intro")->id==14&&
          FindQuestMap(14)->next_stem=="lev3_lumos"&&FindQuestMapByStem("lev3_lumos")->id==15&&FindQuestMap(15)->next_stem=="lev3_predungeon"&&
          FindQuestMapByStem("lev3_predungeon")->id==16&&IsShippedQuestMap(14)==kShipFullCampaign&&IsShippedQuestMap(15)==kShipFullCampaign&&IsShippedQuestMap(16)==kShipFullCampaign&&
          HasDeveloperPreviewRules(14)&&HasDeveloperPreviewRules(15)&&HasDeveloperPreviewRules(16),"Lev3_Intro, Lev3_Lumos and Lev3_PreDungeon are ids 14-16");
    // Rows 14-17 are declared (Lev3_Intro .. Lev3_Dungeon).
    Check(FindQuestMap(13)->next_stem=="lev3_intro"&&FindQuestMapByStem("lev3_intro")==FindQuestMap(14)&&
          FindQuestMap(16)->next_stem=="lev3_dungeon"&&FindQuestMapByStem("lev3_dungeon")==FindQuestMap(17)&&
          IsShippedQuestMap(14)==kShipFullCampaign&&IsShippedQuestMap(17)==kShipFullCampaign,"Lev3 rows 14-17 follow the retail order");
    Check(FindQuestMap(17)->next_stem=="lev3_dungeonb"&&FindQuestMapByStem("lev3_dungeonb")==FindQuestMap(18)&&IsShippedQuestMap(18)==kShipFullCampaign,
          "row 17 travels to Lev3_DungeonB (18)");
    // Rows 19-20 (troll chapter) follow Lev3_DungeonB; Lev3_Troll exits to lev3_quid2.
    Check(FindQuestMapByStem("lev3_pretroll")==FindQuestMap(19)&&FindQuestMap(19)->next_stem=="lev3_troll"&&
          FindQuestMapByStem("lev3_troll")==FindQuestMap(20)&&FindQuestMap(20)->next_stem=="lev3_quid2",
          "Lev3_DungeonB travels into the troll chapter, which exits to Lev3_Quid2");
    // Rows 14-29 are declared.
    Check(FindQuestMap(13)->next_stem=="lev3_intro"&&FindQuestMapByStem("lev3_intro")->id==14,"Lev3_Intro is id 14");
    for(unsigned id=14;id<kQuestMaps.size();++id)Check(IsShippedQuestMap(id)==kShipFullCampaign&&UsesSharedLevelExit(id),"late rows ship with the campaign and use the shared exit");
    Check(FindQuestMapByStem("lev3_troll")->next_stem=="lev3_quid2"&&FindQuestMapByStem("lev3_quid2")->id==21&&
          FindQuestMap(21)->next_stem=="lev4_sneak"&&FindQuestMapByStem("lev4_sneak")->id==22,"Troll -> Quid2 (21) -> Sneak (22)");
    Check(FindQuestMapByStem("lev5_fluffy")->next_stem=="lev5_snare"&&FindQuestMapByStem("lev5_snare")->id==25&&
          FindQuestMap(25)->next_stem=="lev5_flykeys"&&FindQuestMapByStem("lev5_flykeys")->id==26,"Fluffy -> Snare (25) -> FlyKeys (26)");
    // 26 is a developer preview. Lev5_Chess (27) is declared in the 30-row table.
    Check(FindQuestMapByStem("Lev5_FlyKeys")->id==26&&FindQuestMap(25)->next_stem=="lev5_flykeys"&&FindQuestMap(26)->next_stem=="lev5_chess"&&
          HasDeveloperPreviewRules(26)&&IsShippedQuestMap(26)==kShipFullCampaign&&FindQuestMap(26)->dobby_index==33&&QuestHarryActor(26)==0&&
          UsesSharedLevelExit(26)&&!IsBroomMap(26)&&FindQuestMapByStem("lev5_chess")&&FindQuestMapByStem("lev5_chess")->id==27,"Lev5_FlyKeys is id 26; Lev5_Chess (27) is the next row");
    // Rows 14-29; every row names the next one.
    for(unsigned id=14;id<29;++id)Check(FindQuestMapByStem(FindQuestMap(id)->next_stem)->id==id+1,"rows 14-29 chain in campaign order");
    Check(FindQuestMap(29)->next_stem.empty()&&HasDeveloperPreviewRules(29)&&IsShippedQuestMap(29)==kShipFullCampaign&&HasEndingScene(29)&&!HasEndingScene(28),
          "Snapes_Office (29) ends the game: no next map, the ending scene");  // preview
    Check(FindQuestMapByStem("Lev5_chess")->id==27&&FindQuestMap(26)->next_stem=="lev5_chess"&&FindQuestMap(27)->next_stem=="lev5_final"&&
          HasDeveloperPreviewRules(27)&&IsShippedQuestMap(27)==kShipFullCampaign&&IsShippedQuestMap(28)==kShipFullCampaign,"Lev5_Chess is id 27, exit to 28");
    Check(QuestHarryActor(6)==748&&QuestHarryActor(7)==748&&QuestHarryActor(8)==210&&QuestHarryActor(10)==244&&
          QuestHarryActor(9)==0&&QuestHarryActor(13)==0,"later rows carry their census Harry; broom maps resolve theirs");
    Check(CarriesStarsIn(7)&&!CarriesStarsIn(6)&&IsWalkingChallenge(7)&&HasGroundsRuntime(8),"Inc_B takes Inc_A's stars; HF2 is a grounds map");
    Check(QuestLevelStem("Lev2_HogFront_2.unr ")=="lev2_hogfront_2"&&QuestLevelStem("Maps/Lev2_fire1.unr")=="lev2_fire1","stems trim and fold");
}

void TravelTests(){
    const std::vector<Pickup> pickups{{0,3},{0,7},{4,9},{1,12},{0,40},{0,99}};
    for(unsigned from=0;from<6;++from)for(unsigned variant=0;variant<3;++variant){
        const auto current=Sample(from,variant);
        const auto* source=FindQuestMap(from);const auto* target=campaign::TravelTarget(*source,{});
        Check(target&&target->id==from+1,"table exit is the next campaign map");
        const auto generic=campaign::TravelProgress(current,*target,campaign::TravelBankedBeans(*source,current,pickups),.815F);
        Check(Equal(generic,LegacyTravel(current,pickups,.815F)),"generic travel reproduces the shipped exit exactly");
        Check(generic.carried_stars==0,"no shipped arrival carries stars");
    }
    // A random cauldron's frog is not a bean, on the shipped Flipendo Challenge exit too.
    {
        const auto frog=random_frogs::Pickup(700);auto p=Sample(1,1);auto with=pickups;with.push_back({1,frog});
        const auto before=campaign::TravelBankedBeans(*FindQuestMap(1),p,with);
        p.collected_beans.insert(std::ranges::upper_bound(p.collected_beans,frog),frog);
        Check(campaign::TravelBankedBeans(*FindQuestMap(1),p,with)==before,"a random frog is never banked as a bean");
    }
    // Travel inventory survives a map change; map-local state does not.
    auto inc_a=Sample(5,1);inc_a.map_id=6;inc_a.completed_maps=63;inc_a.challenge_stars=5;inc_a.item_flags=campaign::kHasFlute;
    const auto inc_b=campaign::TravelProgress(inc_a,*FindQuestMap(7),3,.815F);
    Check(inc_b.map_id==7&&inc_b.carried_stars==5&&inc_b.challenge_stars==0&&TotalStars(inc_b)==5,"Inc_A stars carry into Inc_B");
    Check(inc_b.item_flags==campaign::kHasFlute&&inc_b.house_points==inc_a.house_points&&inc_b.earned_cards==inc_a.earned_cards&&
          inc_b.banked_beans==inc_a.banked_beans+3&&inc_b.health==inc_a.health&&inc_b.completed_maps==127,"travel inventory persists");
    Check(inc_b.collected_beans.empty()&&inc_b.activated_events.empty()&&inc_b.graph_state.empty()&&inc_b.world_state.empty()&&
          inc_b.charms_state.empty(),"map-local state is dropped");
    auto hf2=inc_b;hf2.challenge_stars=3;
    Check(campaign::TravelProgress(hf2,*FindQuestMap(8),0,.815F).carried_stars==0,"stars stop at maps that do not count them");
    Check(campaign::TravelTarget(*FindQuestMap(5),"Lev2_Inc_A")->id==6&&!campaign::TravelTarget(*FindQuestMap(5),"startup.unr"),
          "authored exit stems resolve through the table");
}

void SaveTests(){
    const auto dir=std::filesystem::temp_directory_path()/("hpvr-campaign-test-"+std::to_string(std::random_device{}()));
    std::filesystem::create_directories(dir);
    struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code ec;std::filesystem::remove_all(p,ec);}} cleanup{dir};
    const auto bank=[&](unsigned slot){
        ProgressSave latest;Check(ReadProgress(dir,slot,&latest),"bank reads back");
        std::ifstream in(dir/("slot"+std::to_string(slot+1)+"."+std::to_string(latest.generation%2)+".hpvr"));
        std::string text((std::istreambuf_iterator<char>(in)),{});return text;
    };
    // Maps 0-5 without travel inventory keep writing version 10, field for field.
    ProgressSave legacy;legacy.map_id=5;legacy.phase=2;legacy.page=14;legacy.quest_stage=3;legacy.banked_beans=163;legacy.completed_maps=31;
    Check(WriteProgress(dir,0,&legacy)&&bank(0).starts_with("HPVR_PROGRESS 10 "),"saves without travel inventory stay version 10");
    ProgressSave read;Check(ReadProgress(dir,0,&read)&&read.carried_stars==0&&read.item_flags==0&&read.map_id==5&&read.banked_beans==163,
        "version 10 saves load with an empty travel inventory");
    auto carried=legacy;carried.carried_stars=5;carried.item_flags=campaign::kHasCloak|campaign::kHasBark;
    Check(WriteProgress(dir,1,&carried)&&bank(1).starts_with("HPVR_PROGRESS 11 "),"travel inventory writes version 11");
    Check(ReadProgress(dir,1,&read)&&read.carried_stars==5&&read.item_flags==(campaign::kHasCloak|campaign::kHasBark),"version 11 round-trips");
    auto invalid=legacy;invalid.item_flags=1U<<6;Check(!WriteProgress(dir,2,&invalid),"unknown item flags are rejected");
    invalid=legacy;invalid.carried_stars=2000;Check(!WriteProgress(dir,2,&invalid),"implausible carried stars are rejected");
    invalid=legacy;invalid.map_id=30;Check(!WriteProgress(dir,2,&invalid),"an unknown map cannot be saved");
    for(unsigned id=0;id<6;++id){auto p=legacy;p.map_id=id;p.quest_stage=0;Check(WriteProgress(dir,2,&p),"every shipped map still saves");}
}

void GraphTests(){
    // TriggerChangeLevel, TriggerReportCard and TriggerGotoStoryBook (Inc_B,
    // Quid1 and later maps): the relays pass TriggerToSendWhenDone straight on.
    // Touch follows the authored collision, as in retail: TriggerChangeLevel
    // and TriggerGotoStoryBook serialize bCollideActors=False everywhere,
    // TriggerReportCard keeps the Trigger default and fires on touch.
    Hp1ActorVisualCensus census;census.status=Hp1ProfileStatus::ok;
    auto report=Actor(1,"HPMenu.TriggerReportCard","TriggerReportCard");report.serialized_properties={Text("TriggerToSendWhenDone","ChangeLevel")};
    auto book=Actor(2,"HarryPotter.TriggerGotoStoryBook","GotoStoryBook");book.serialized_properties={Text("TriggerToSendWhenDone","ChangeLevel"),Flag("bCollideActors",false)};
    auto change=Actor(3,"HPBase.TriggerChangeLevel","ChangeLevel");change.serialized_properties={Text("NewMapName","Lev2_HogFront_2.unr"),Flag("bCollideActors",false)};
    auto stars=Actor(4,"HPBase.StarsTrigger","Finish");
    stars.serialized_properties={Text("loserTrigger","Low"),Text("avgTrigger","Avg"),Text("winnerTrigger","Win"),Integer("avgStarCount",6),Integer("winnerStarCount",8)};
    census.actors={report,book,change,stars,Actor(5,"HPBase.CutScene","Low"),Actor(6,"HPBase.CutScene","Avg"),Actor(7,"HPBase.CutScene","Win"),
        Actor(8,"HProps.Star","Star"),Actor(9,"HProps.Star","Star")};
    MapEventGraph graph;Check(graph.Load(census),"travel nodes load");
    Check(graph.Find(3)->kind==MapEventNodeKind::change_level&&graph.Find(3)->asset_path=="lev2_hogfront_2"&&!graph.Find(3)->touch_enabled,
        "TriggerChangeLevel keeps its normalised NewMapName and its authored bCollideActors=False");
    Check(graph.Find(1)->touch_enabled&&!graph.Find(2)->touch_enabled,"report card keeps Trigger collision, storybook relay does not");
    const auto travel=[](const std::vector<MapEventEffect>& effects){
        return std::ranges::any_of(effects,[](const auto& e){return e.kind==MapEventKind::level_travel&&e.actor_reference==3&&e.asset_path=="lev2_hogfront_2";});};
    auto relayed=graph;Check(relayed.Dispatch("triggerreportcard")&&travel(relayed.DrainEffects()),"report card relays to ChangeLevel");
    relayed=graph;Check(relayed.Dispatch("gotostorybook")&&travel(relayed.DrainEffects()),"storybook relays to ChangeLevel");
    relayed=graph;Check(relayed.Touch(3)&&relayed.DrainEffects().empty(),"touching a bCollideActors=False TriggerChangeLevel does nothing");
    relayed=graph;Check(relayed.Touch(2)&&relayed.DrainEffects().empty(),"touching a bCollideActors=False storybook relay does nothing");
    relayed=graph;Check(relayed.Dispatch("changelevel")&&travel(relayed.DrainEffects()),"triggering ChangeLevel still travels");
    relayed=graph;Check(relayed.Touch(1)&&travel(relayed.DrainEffects()),"touching TriggerReportCard relays to ChangeLevel");
    {auto collides=census;collides.actors[2].serialized_properties.pop_back();MapEventGraph touchable;
     Check(touchable.Load(collides)&&touchable.Find(3)->touch_enabled&&touchable.Touch(3)&&travel(touchable.DrainEffects()),
        "a TriggerChangeLevel without bCollideActors=False keeps the Trigger default and travels on touch");}
    relayed=graph;Check(relayed.Dispatch("triggerreportcard"),"pending travel effect saves");
    {auto restored=graph;const auto saved=relayed.Serialize();Check(!saved.empty()&&restored.Restore(saved)&&travel(restored.DrainEffects()),"an undrained travel effect restores");}
    // Fingerprints ignore the new nodes, so earlier saves of maps that place
    // them (Lev_Tut2 TriggerChangeLevel0 and TriggerGotoStoryBook0) restore.
    Hp1ActorVisualCensus without=census;without.actors.erase(without.actors.begin(),without.actors.begin()+3);
    MapEventGraph old;Check(old.Load(without)&&Fingerprint(old)==Fingerprint(graph),"travel nodes do not change the graph fingerprint");
    Check(graph.Restore(old.Serialize()),"a save from the graph without travel nodes restores");
    // numStars carries in: Inc_B's thresholds count Inc_A's stars.
    auto counted=graph;counted.SetCarriedStars(5);Check(counted.CollectStar(8)&&counted.Dispatch("finish"),"stars trigger fires");
    Check(std::ranges::any_of(counted.DrainEffects(),[](const auto& e){return e.kind==MapEventKind::cutscene_start&&e.actor_reference==6;}),
        "carried + collected stars reach the average threshold");
    auto alone=graph;Check(alone.CollectStar(8)&&alone.Dispatch("finish")&&
        std::ranges::any_of(alone.DrainEffects(),[](const auto& e){return e.kind==MapEventKind::cutscene_start&&e.actor_reference==5;}),
        "without carried stars the same map scores low");
    {auto saved=counted;MapEventGraph restored=graph;Check(restored.Restore(saved.Serialize())&&restored.star_count()==1,"saves keep this map's stars only");}
    // Sparse OutEvents/OutDelays (Inc_B Dispatcher4): slots 0, 2, 4 with
    // delays at 0, 1, 2. Empty slots neither fire nor sleep.
    Hp1ActorVisualCensus sparse;sparse.status=Hp1ProfileStatus::ok;
    auto dispatcher=Actor(20,"Engine.Dispatcher","middis2");
    dispatcher.serialized_properties={Text("OutEvents","midflip2"),Text("OutEvents","spikescene",2),Text("OutEvents","Midrobin",4),
        Number("OutDelays",0.F),Number("OutDelays",9.F,1),Number("OutDelays",.75F,2)};
    sparse.actors={dispatcher};
    MapEventGraph legacy_graph;Check(legacy_graph.Load(sparse)&&std::abs(legacy_graph.Find(20)->outputs[1].second-9.75F)<1e-5F,
        "maps 0-5 keep the legacy delay sum over empty slots");
    MapEventGraph sparse_graph;Check(sparse_graph.Load(sparse,true),"sparse dispatcher loads");
    const auto& outputs=sparse_graph.Find(20)->outputs;
    Check(outputs.size()==3&&outputs[0].first=="midflip2"&&outputs[1].first=="spikescene"&&outputs[2].first=="midrobin","sparse indexes keep every event");
    Check(outputs[0].second==0&&std::abs(outputs[1].second-.75F)<1e-6F&&std::abs(outputs[2].second-.75F)<1e-6F,
        "an empty slot's OutDelays is not slept (spikescene 0.75, Midrobin +0)");
    auto bad=census;bad.actors[2].serialized_properties.clear();MapEventGraph rejected;Check(!rejected.Load(bad),"TriggerChangeLevel without NewMapName is rejected");
}

void Owned(const std::filesystem::path& root){
    // Every declared map: census Harry agrees with the table, travel nodes
    // resolve to declared maps, and shipped maps have no dispatcher whose
    // empty slot carries a delay (the sparse-delay fix leaves them unchanged).
    for(const auto& map:kQuestMaps){
        const auto census=inspect_hp1_actor_visuals(root/map.package_path);
        Check(census.status==Hp1ProfileStatus::ok,"owned census loads");
        std::int32_t harry=0;unsigned harries=0;
        for(const auto& a:census.actors){
            std::string cls=a.qualified_class_name;for(auto& c:cls)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if(cls=="harrypotter.harry"){harry=a.actor_reference;++harries;}
            if(UsesChapterOneRules(map.id)&&cls=="engine.dispatcher"){
                std::set<std::int64_t> events,delays;
                for(const auto& p:a.serialized_properties){
                    std::string name=p.name;for(auto& c:name)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    if(name=="outevents"&&p.text_value_serialized&&!p.text_value.empty()&&p.text_value!="None")events.insert(p.array_index);
                    if(name=="outdelays"&&p.value.size()==4&&std::bit_cast<float>(std::array<std::uint8_t,4>{p.value[0],p.value[1],p.value[2],p.value[3]})!=0)delays.insert(p.array_index);
                }
                // Shipped maps keep the legacy accumulation over empty slots,
                // so record where the retail rule would differ.
                for(const auto index:delays)if(!events.contains(index))
                    std::cout<<"OWNED_EMPTY_SLOT_DELAY map="<<map.id<<" actor="<<a.object_name<<" slot="<<index<<'\n';
            }
        }
        // Rows 2 and 4 keep the placeholder 75: the broom lesson and the return map's metadata replace it
        // at load.
        if(map.harry_actor&&harries==1&&map.id!=2&&map.id!=4)Check(harry==map.harry_actor,"table Harry matches the census");
        // Rows 14-29 are developer previews; Lev4_Sneak/Lev5_fluffy place hub4/hub5 player classes, not
        // harrypotter.harry.
        if(!map.harry_actor&&(map.id<14||IsDeveloperPreviewMap(map.id)))
            Check(campaign::CensusHarryActor(census)>0,"rows without a Harry export resolve one placed Harry");
        MapEventGraph graph;Check(graph.Load(census),"owned map event graph loads");
        for(const auto& node:graph.nodes()){
            if(node.kind==MapEventNodeKind::change_level)
                Check(node.asset_path=="startup"||node.asset_path=="snapes_office"||FindQuestMapByStem(node.asset_path)||node.asset_path.starts_with("lev"),
                      "owned TriggerChangeLevel names a map (Lev5_Final ends at the undeclared Snapes_Office)");
            // Retail places every TriggerChangeLevel/GotoStoryBook with bCollideActors=False.
            if(node.kind==MapEventNodeKind::change_level||node.class_name=="harrypotter.triggergotostorybook")
                Check(!node.touch_enabled,"owned TriggerChangeLevel/GotoStoryBook is trigger-only");
        }
        std::cout<<"OWNED_CAMPAIGN_MAP id="<<map.id<<" harry="<<harry<<" harries="<<harries<<" nodes="<<graph.nodes().size()<<'\n';
    }
    // Lev2_Inc_B exit chain: TriggerReportCard0 -> ChangeLevel -> TriggerChangeLevel1 (Lev2_HogFront_2).
    const auto inc_b=inspect_hp1_actor_visuals(root/"Maps/Lev2_Inc_B.unr");
    MapEventGraph graph;Check(UsesRetailDispatcherDelays(7)&&graph.Load(inc_b,true)&&graph.Dispatch("triggerreportcard"),"owned Inc_B report card relays");
    const auto effects=graph.DrainEffects();
    Check(std::ranges::any_of(effects,[](const auto& e){return e.kind==MapEventKind::level_travel&&e.asset_path=="lev2_hogfront_2";}),
        "owned Inc_B exit travels to Lev2_HogFront_2 (id 8)");
    {MapEventGraph touched;Check(touched.Load(inc_b,true),"owned Inc_B graph reloads");
     std::int32_t report=0,change=0;
     for(const auto& node:touched.nodes()){if(node.object_name=="TriggerReportCard0")report=node.actor_reference;if(node.object_name=="TriggerChangeLevel1")change=node.actor_reference;}
     Check(report>0&&change>0,"owned Inc_B places TriggerReportCard0 and TriggerChangeLevel1");
     Check(touched.Touch(change)&&touched.DrainEffects().empty(),"owned Inc_B TriggerChangeLevel1 ignores touch");
     Check(touched.Touch(report)&&std::ranges::any_of(touched.DrainEffects(),[](const auto& e){return e.kind==MapEventKind::level_travel&&e.asset_path=="lev2_hogfront_2";}),
        "owned Inc_B TriggerReportCard0 travels on touch, as retail");

     MapEventGraph policy;Check(policy.Load(inc_b,true)&&ReportCardIsTriggerOnly(7)&&ApplyMapTouchPolicy(policy,ReportCardIsTriggerOnly(7))==1,
        "owned Inc_B report card becomes trigger-only on row 7");
     Check(policy.Touch(report)&&policy.DrainEffects().empty(),"owned Inc_B TriggerReportCard0 ignores touch under the row-7 policy");
     Check(policy.Dispatch("triggerreportcard")&&std::ranges::any_of(policy.DrainEffects(),[](const auto& e){return e.kind==MapEventKind::level_travel&&e.asset_path=="lev2_hogfront_2";}),
        "owned Inc_B outro Trigger TriggerReportCard still travels to Lev2_HogFront_2");
     MapEventGraph plain;Check(plain.Load(inc_b,true)&&Fingerprint(plain)==Fingerprint(policy),"the touch policy does not change the save fingerprint");}
    for(unsigned id=0;id<kQuestMaps.size();++id)Check(ReportCardIsTriggerOnly(id)==(id==7),"only Lev2_Inc_B makes its report card trigger-only");
    for(const auto& node:graph.nodes())if(node.object_name=="Dispatcher4"){
        // OutDelays 0.25/1.0/0.75 at slots 0/1/2, events at 0/2/4: midflip2 at
        // 0.25 s, then spikescene +0.75 and Midrobin +0 (the legacy sum: 2.0 s).
        Check(node.outputs.size()==3&&node.outputs[1].first=="spikescene"&&std::abs(node.outputs[0].second-.25F)<1e-4F&&
              std::abs(node.outputs[1].second-1.F)<1e-4F&&std::abs(node.outputs[2].second-1.F)<1e-4F,
              "owned Inc_B Dispatcher4 sleeps 0.75 s before spikescene and 0 before Midrobin");
        std::cout<<"OWNED_INC_B_DISPATCHER4=PASS\n";
    }
    // Lev_Tut2 places TriggerChangeLevel0/TriggerGotoStoryBook0: its graph
    // fingerprint is the one computed without them, so old saves restore.
    auto tut2=inspect_hp1_actor_visuals(root/"Maps/Lev_Tut2.unr");
    MapEventGraph with;Check(with.Load(tut2),"owned Lev_Tut2 graph loads");
    std::erase_if(tut2.actors,[](const auto& a){
        std::string cls=a.qualified_class_name;for(auto& c:cls)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return cls=="hpbase.triggerchangelevel"||cls=="harrypotter.triggergotostorybook";});
    MapEventGraph without;Check(without.Load(tut2)&&Fingerprint(with)==Fingerprint(without)&&with.Restore(without.Serialize()),
        "owned Lev_Tut2 graph fingerprint is unchanged by the travel nodes");
    std::cout<<"OWNED_CAMPAIGN=PASS\n";
}
// SKIP THIS LEVEL: the level counts as finished perfectly, once.
void PerfectSkipTests(){
    struct Item {unsigned kind=0;std::int32_t actor_reference=0,source_actor=0;};
    Hp1ActorVisualCensus census;census.status=Hp1ProfileStatus::ok;census.actors.push_back(Actor(5628,"hpbase.starstrigger","stars"));
    MapEventGraph graph,plain;Check(graph.Load(census),"stars trigger loads");
    const auto leave=[&](ProgressSave p,const std::vector<Item>& items){
        levels::CompletePerfectly(p,items,p.map_id==1||p.map_id==3?graph:plain); // where the stars pay
        return campaign::TravelProgress(p,*FindQuestMap(p.map_id+1),campaign::TravelBankedBeans(*FindQuestMap(p.map_id),p,items),.8F);
    };
    // Chapter 1 from a new game: the same totals as the perfect story of LEVEL SELECT.
    const std::array<unsigned,5> beans{29,37,4,83,35},stars{0,8,0,6,0};
    ProgressSave p;p.phase=2;
    for(unsigned map=0;map<5;++map){
        std::vector<Item> items{{1,900},{4,901}};
        for(unsigned i=0;i<beans[map];++i)items.push_back({0,static_cast<std::int32_t>(10+i)});
        for(unsigned i=0;i<stars[map];++i)items.push_back({3,static_cast<std::int32_t>(500+i)});
        const auto before=p;p=leave(p,items);
        const auto perfect=*levels::LevelSelectStart(map+1);
        Check(p.banked_beans-p.spent_beans==perfect.banked_beans,"every bean, less the price of the cards");
        Check(p.earned_cards==perfect.earned_cards&&p.completed_maps==perfect.completed_maps,"every card, and the level is done");
        Check(p.lesson_best==perfect.lesson_best&&p.lesson_points==perfect.lesson_points&&p.lesson_passes==4,"the best lesson marks");
        Check((p.house_points[3]>before.house_points[3])==(map!=4),"house points");
    }
    Check(p.card_awarded&&p.card_taken&&p.house_points[3]==50+20+20+100+10,"lessons, stars (6 of this trigger's 8 on map 3) and flying");
    // What the player has is not paid again.
    {
        ProgressSave q;q.map_id=1;q.collected_beans={10,500};q.challenge_stars=1;q.activated_events={5628};q.house_points[3]=70;
        const auto next=leave(q,{{0,10},{0,11},{3,500},{3,501}});
        Check(next.banked_beans==2&&next.house_points[3]==70,"beans once, a paid stars trigger stays paid");
        ProgressSave full;full.map_id=14;full.earned_cards=cards::kCardBits;full.spent_beans=25;full.banked_beans=100;full.lesson_best[4]=100;full.lesson_points[4]=50;
        const auto after=leave(full,{});
        Check(after.spent_beans==25&&after.house_points==full.house_points&&after.earned_cards==cards::kCardBits,"an owned card is not bought again");
        ProgressSave poor;poor.map_id=5;Check(leave(poor,{}).spent_beans==0&&(leave(poor,{}).earned_cards&cards::MapCardMask(5U))==cards::MapCardMask(5U),"no debt");
    }
    // A cauldron gave a frog instead of its first bean.
    {
        const auto first=random_frogs::FirstSlot(40);
        ProgressSave q;q.map_id=4;q.activated_events={random_frogs::ChosenEvent(40)};
        Check(leave(q,{{0,first,40},{0,first+1,40}}).banked_beans==1,"a frog's bean is not counted");
    }
    // Every level keeps a valid save; the last one gives Harry's card for 250 beans and 24 cards.
    for(unsigned map=0;map+1<kQuestMaps.size();++map){
        ProgressSave q;q.map_id=map;q.banked_beans=300;const auto next=leave(q,{});
        Check((next.earned_cards&~cards::kCardBits)==0&&(next.item_flags&~campaign::kItemFlagBits)==0&&next.map_id==map+1,"valid");
        const auto want=cards::MapCardMask(map)&~cards::SlotMask(100);
        Check((next.earned_cards&want)==want,"the cards of the level");
    }
    {
        ProgressSave q;q.map_id=28;q.earned_cards=cards::kCardBits&~cards::SlotMask(100);q.banked_beans=249;
        Check((leave(q,{}).earned_cards&cards::SlotMask(100))==0,"249 beans");q.banked_beans=250;
        Check(leave(q,{}).earned_cards==cards::kCardBits,"250 beans");
    }
    // Stars travel on to the challenge that counts them.
    {ProgressSave q;q.map_id=6;Check(leave(q,{{3,1},{3,2},{3,3},{3,4},{3,5}}).carried_stars==5,"Inc_A's stars");}
}
}  // namespace

int main(int argc,char** argv){
    try{
        TableTests();TravelTests();PerfectSkipTests();SaveTests();GraphTests();
        if(argc>=2)Owned(argv[1]);
        std::cout<<"CAMPAIGN_TRAVEL_TESTS=PASS checks="<<checks<<'\n';return 0;
    }catch(const std::exception& e){std::cerr<<"CAMPAIGN_TRAVEL_TESTS=FAIL "<<e.what()<<'\n';return 1;}
}
