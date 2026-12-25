#include "hpvr/quest_census_props.h"
#include "hpvr/quest_chest.h"
#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_predungeon.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace hpvr;
using namespace hpvr::quest;

namespace {
wand::Hp1ClassDefaultProperty Text(const char* name,const char* value,std::int64_t index=-1){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.text_value=value;p.text_value_serialized=true;p.array_index=index;return p;
}
wand::Hp1ClassDefaultProperty Flag(const char* name,bool value){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.boolean_value=value;p.boolean_value_serialized=true;return p;
}
wand::Hp1ClassDefaultProperty Int(const char* name,std::int32_t value){
    wand::Hp1ClassDefaultProperty p;p.name=name;
    for(unsigned i=0;i<4;++i)p.value.push_back(static_cast<std::uint8_t>(static_cast<std::uint32_t>(value)>>(8*i)));
    return p;
}
wand::Hp1ClassDefaultProperty Object(const char* name,std::vector<std::string> path,std::int64_t index=-1){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.object_path=std::move(path);p.array_index=index;return p;
}
wand::Hp1ActorVisual Actor(std::int32_t ref,const char* name,const char* cls,const char* tag="",const char* event=""){
    wand::Hp1ActorVisual a;a.actor_reference=ref;a.object_name=name;a.qualified_class_name=cls;a.tag=tag;a.event=event;
    a.location_serialized=true;return a;
}
// A small merchant map: Fred sells a card through a triggered CutScene.
wand::Hp1ActorVisualCensus MerchantFixture(){
    wand::Hp1ActorVisualCensus c;c.status=wand::Hp1ProfileStatus::ok;
    auto fred=Actor(10,"Tut1Fred0","Tut1.Tut1Fred","Tut1Fred");
    fred.serialized_properties={Flag("merchant",true),Int("salePrice",25),Text("saleScene","WizardCardCut")};
    auto scene=Actor(11,"CutScene3","HPBase.CutScene","WizardCardCut");
    scene.serialized_properties={Text("Cast0Script","Talk fred_george_new_93"),Text("Cast3Script","None Preface WizardCard"),
        Text("Cast0Script","  Trigger   SpawnWizardCard ",2),Text("Cast1Script","ChangeLevel Lev3_Dungeon.unr",4)};
    auto spawner=Actor(12,"SpawnThingy0","HPBase.SpawnThingy","SpawnWizardCard");
    spawner.serialized_properties={Object("SpawnClass",{"HProps","WCWildsmith"})};
    c.actors={fred,scene,spawner};
    return c;
}
} // namespace

int main(int argc,char** argv){try{
    unsigned checks=0;
    const auto check=[&](bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);};

    // Campaign row 16: developer preview, reachable only with the switch.
    {
        const auto* row=FindQuestMap(predungeon::kMapId);
        check(row&&row->id==16&&row->shipped==kShipFullCampaign&&HasDeveloperPreviewRules(16)&&IsWalkingSpellMap(16)&&HasCastleRewards(16)&&
              HasGnomes(16)&&UsesSharedLevelExit(16)&&HasCharmsSpellProfiles(16)&&!HasCharmsScene(16)&&!HasCreatureRuntime(16)&&
              !HasGroundsRuntime(16)&&!IsWalkingChallenge(16),"row 16 carries the PreDungeon runtime flags");
        check(FindQuestMapByStem("Lev3_PreDungeon")==row&&row->next_stem=="lev3_dungeon"&&row->dobby_index==21&&
              FindQuestMap(15)&&FindQuestMap(15)->next_stem=="lev3_predungeon","row 16 is entered from 15 and exits to lev3_dungeon");
        check(IsPreDungeonQuestMap(16)&&!IsPreDungeonQuestMap(6)&&!IsPreDungeonQuestMap(5)&&ChallengeWorldVersion(16)==7&&
              ChallengeWorldVersion(6)==3&&ChallengeWorldVersion(5)==6,"PreDungeon checkpoints use their own CHALLENGE_WORLD 7 bank");
        SetDeveloperQuestMaps(false);
        check(IsReachableQuestMap(16)==kShipFullCampaign&&ReachableQuestMapCount()==kShippedQuestMapCount,"release flows reach map 16 with the campaign");
        SetDeveloperQuestMaps(true);
        bool listed=false;for(unsigned i=0;i<ReachableQuestMapCount();++i)listed|=ReachableQuestMapAt(i)->id==16;
        check(IsReachableQuestMap(16)&&listed,"the developer switch lists map 16 in LEVEL SELECT");
        SetDeveloperQuestMaps(false);
        const auto start=campaign::PerfectPriorProgress(16);
        check(start&&start->completed_maps==(1U<<16)-1U,"level select can seed map 16");
    }
    check(chest::RewardCardId("hprops.wcwildsmith")==62&&chest::RewardCardId("hprops.wcollerton")==57,"PreDungeon cards resolve to folio ids");
    check(campaign::CardMask(62)&&campaign::CardMask(57),"PreDungeon cards are campaign cards");
    check(level_scan::NormalizeStem("Lev3_Dungeon")=="lev3_dungeon"&&level_scan::NormalizeStem(" lev2_fire2.unr")=="lev2_fire2"&&
          level_scan::NormalizeStem("Maps/Lev2_Fire1.unr")=="lev2_fire1","ChangeLevel names normalize to stems");

    auto census=MerchantFixture();
    const auto lines=level_scan::ScriptLines(census.actors[1]);
    check(lines.size()==3&&lines[0].op=="talk"&&lines[1].op=="trigger"&&lines[1].argument=="spawnwizardcard"&&lines[2].track==1,
          "script lines are ordered, trimmed and CUT_NONE lines dropped");
    const auto exits=level_scan::ChangeLevelScenes(census);
    check(exits.size()==1&&exits[0].scene==11&&exits[0].stem=="lev3_dungeon","ChangeLevel scene is found");
    const auto sales=merchant::LoadSales(census);
    check(sales&&sales->size()==1&&(*sales)[0].merchant==10&&(*sales)[0].price==25&&(*sales)[0].scene_tag=="wizardcardcut","generic merchant read from any map");
    const auto reward=merchant::FindSaleReward(census,(*sales)[0]);
    check(reward&&reward->scene==11&&reward->spawner==12&&reward->card_id==62,"sale scene leads to the card spawner");
    const auto& sale=(*sales)[0];
    check(!merchant::PurchaseReady(sale,24,false,false)&&merchant::PurchaseReady(sale,25,false,false)&&
          !merchant::PurchaseReady(sale,99,true,false)&&!merchant::PurchaseReady(sale,99,false,true),"fred.bump purchase gate");
    check(merchant::BeansAfterPurchase(sale,31)==6&&merchant::BeansAfterPurchase(sale,3)==3,"sale spends exactly salePrice");
    {
        auto broken=census;broken.actors[0].serialized_properties[1]=Int("salePrice",0);
        check(!merchant::LoadSales(broken),"malformed merchant rejects the map");
        auto twin=census;twin.actors.push_back(twin.actors[2]);twin.actors.back().actor_reference=13;
        check(!merchant::FindSaleReward(twin,sale),"ambiguous card spawner is rejected");
    }
    {
        const auto secrets=level_scan::ParseSecretCounts("2/2/");
        check(secrets&&secrets->cards==2&&secrets->secrets==2&&!level_scan::ParseSecretCounts("x")&&!level_scan::ParseSecretCounts("2-2"),"Dobby secret counts parse like HPConsole");
    }
    check(predungeon::CastClassAllowed("hog1.h202ron")&&predungeon::CastClassAllowed("harrypotter.gen_fem_3")&&
          !predungeon::CastClassAllowed("hub2.h2crabbe"),"PreDungeon cast list");
    check(!predungeon::LoadMetadata(census),"a different map is not accepted as PreDungeon");

    if(argc==2){
        const std::filesystem::path root(argv[1]);
        const auto owned=wand::inspect_hp1_actor_visuals(root/predungeon::kPackagePath);
        check(owned.status==wand::Hp1ProfileStatus::ok,"owned Lev3_PreDungeon census");
        std::string why;
        const auto m=predungeon::LoadMetadata(owned,&why);
        if(!m)std::cerr<<"reject="<<why<<'\n';
        check(m.has_value(),"owned PreDungeon chains validate");
        const auto object=[&](std::int32_t ref){
            for(const auto& a:owned.actors)if(a.actor_reference==ref)return census_props::Fold(a.object_name);
            return std::string{};
        };
        check(object(m->opening_scene)=="cutscene5"&&m->opening_triggers==std::vector<std::string>{"stageleft"},"level-load walk-in through the stageleft doors");
        check(object(m->sale.merchant)=="tut1fred0"&&object(m->sale_reward.scene)=="cutscene3"&&object(m->sale_reward.spawner)=="spawnthingy0","Fred sells WCWildsmith");
        check(object(m->chest_cards[0].chest)=="bronzechest0","bronze chest holds WCOllerton");
        check(object(m->secret_mirror.spell_trigger)=="spelltrigger2"&&object(m->secret_mirror.movers[0])=="mover4","Alohomora reveals SecretMirrorThree");
        check(object(m->padlock_door.spell_trigger)=="spelltrigger1"&&object(m->padlock_door.padlocks[0])=="padlock0","padlock door chain");
        check(object(m->gnome_wake_doors[0])=="mover10","Mover10 wakes the gnomes");
        for(const auto& g:m->gnomes)check(object(g.safespot)==g.safespot_name,"gnome safespot matched by object name");
        check(object(m->exit.scene)=="cutscene4"&&m->exit.stem==predungeon::kNextStem,"exit CutScene4 travels to Lev3_Dungeon");
        check(m->staircase.tag=="turnoffcutscene","Ron staircase scenes share TurnOffCutscene");
        for(const auto* sound:{"HPSounds.Hub1_sfx.statue_gregory2","HPSounds.Hub1_sfx.statue_witch1","HPSounds.Hub1_sfx.magic_mirror_ripple",
                               "HPSounds.Hub1_sfx.wood_door_open2","HPSounds.magic_sfx.spawn_flash"})
            check(std::ranges::any_of(m->sounds,[&](const std::string& s){return census_props::Fold(s)==census_props::Fold(sound);}),"authored map sound is listed for cooking");

        // Drive the authored graph as the runtime does.
        MapEventGraph graph;check(graph.Load(owned),"owned event graph");
        const auto count=[&](MapEventKind kind,std::string_view cls){
            unsigned n=0;
            for(const auto& e:graph.DrainEffects())if(e.kind==kind){
                const auto* node=graph.Find(e.actor_reference);
                if(node&&(cls.empty()||node->class_name==cls))++n;
            }
            return n;
        };
        for(const auto& statue:m->statues){
            unsigned beans=0,hits=0;
            for(unsigned hit=0;hit<8;++hit){
                if(!graph.Spell(statue.spell_trigger))break;
                ++hits;(void)graph.Advance(2.F);
                for(const auto& e:graph.DrainEffects()){
                    const auto* node=graph.Find(e.actor_reference);
                    if(e.kind==MapEventKind::actor_trigger&&node&&node->class_name=="hpbase.spawnthingy"&&
                       std::ranges::any_of(statue.stages,[&](const auto& s){return std::ranges::find(s.bean_spawners,e.actor_reference)!=s.bean_spawners.end();}))++beans;
                }
            }
            check(hits==statue.stages.size()&&beans==statue.Beans(),"statue pays every RoundRobin stage once, then switches off");
        }
        check(graph.Spell(m->secret_mirror.spell_trigger)&&count(MapEventKind::mover_trigger,"")==1,"mirror rises");
        check(!graph.Spell(m->secret_mirror.spell_trigger),"mirror spellTrigger is once-only");
        check(graph.Spell(m->padlock_door.spell_trigger),"Alohomora on the padlock");
        {
            unsigned movers=0,padlocks=0,music=0;
            for(const auto& e:graph.DrainEffects()){
                const auto* node=graph.Find(e.actor_reference);
                if(e.kind==MapEventKind::mover_trigger)++movers;
                if(e.kind==MapEventKind::actor_trigger&&node&&node->class_name=="hprops.padlock")++padlocks;
                if(e.kind==MapEventKind::music&&e.enabled)++music;
            }
            check(movers==2&&padlocks==1&&music==1,"padlock opens both doors, breaks the lock and starts the Phoenix music");
        }
        check(graph.Signal(m->gnome_wake_doors[0])&&count(MapEventKind::actor_trigger,"tut1.tut1gnome")==2,"door finishing opening wakes both gnomes");
        const auto& stairs=m->staircase.members;
        check(graph.Touch(stairs[0].trigger)&&count(MapEventKind::cutscene_start,"hpbase.cutscene")==1,"first staircase starts Ron's scene");
        check(graph.Dispatch(m->staircase.tag)&&graph.Touch(stairs[1].trigger)&&count(MapEventKind::cutscene_start,"")==0,
              "TurnOffCutscene switches off the other staircase");
        check(graph.Dispatch(m->sale.scene_tag)&&count(MapEventKind::cutscene_start,"")==1,"sale starts WizardCardCut");
        check(graph.Dispatch(m->sale_reward.spawn_tag)&&count(MapEventKind::actor_trigger,"hpbase.spawnthingy")==1,"sale spawns the card");
        check(graph.Touch(m->exit.scene)&&count(MapEventKind::cutscene_start,"")==1&&
              graph.Touch(m->exit.scene)&&count(MapEventKind::cutscene_start,"")==0,"exit scene plays once (bPlayOnce default True)");
        const auto bank=graph.Serialize();MapEventGraph restored;
        check(restored.Load(owned)&&restored.Restore(bank)&&restored.Serialize()==bank,"PreDungeon event state survives a checkpoint");

        {
            // PatrolPoint115: bUseLookDir=True, pausetime 4, PauseAnim look, Rotation yaw -15296.
            const auto p115=std::ranges::find(m->patrol.points,std::string("patrolpoint115"),&patrol_loop::Point::object_name);
            check(p115!=m->patrol.points.end()&&p115->use_look_dir&&p115->pause_seconds==4.F&&p115->pause_anim=="look","PatrolPoint115 is a bUseLookDir pause point");
            const double r=-15296.0*6.283185307179586/65536.0;
            check(std::abs(p115->look_yaw-static_cast<float>(std::atan2(std::cos(r),std::sin(r))))<1e-5F,"PatrolPoint115 lookdir = vector(Rotation)");
            for(const auto& w:m->patrol.walkers){
                auto s=patrol_loop::Start(m->patrol,w,m->patrol.points[w.first].position);
                bool faced=false;
                for(unsigned f=0;f<90*120&&!faced;++f){
                    const auto step=patrol_loop::Advance(m->patrol,w,s,1/90.F,false);
                    faced=s.paused&&&m->patrol.points[s.target]==&*p115&&std::abs(step.yaw-p115->look_yaw)<1e-5F;
                }
                check(faced,"students face PatrolPoint115's authored direction during its pause");
            }
            for(const auto& p:m->patrol.points)check(!p.use_look_dir||p.pause_seconds>0,"lookdir only exists on pause points");
        }
        unsigned walkers=0;
        for(const auto& w:m->patrol.walkers){
            auto s=patrol_loop::Start(m->patrol,w,m->patrol.points[w.first].position);
            for(unsigned f=0;f<900;++f)(void)patrol_loop::Advance(m->patrol,w,s,1/90.F,false);
            walkers+=s.target!=w.first||s.paused;
        }
        check(walkers==3,"three students walk the 14-point loop");
        std::cout<<"owned_predungeon=PASS parked="<<m->parked.size()<<" statues="<<m->statues[0].Beans()<<'+'<<m->statues[1].Beans()<<'\n';
    }
    std::cout<<"PREDUNGEON_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"PREDUNGEON_TESTS=FAIL "<<e.what()<<'\n';return 1;}}
