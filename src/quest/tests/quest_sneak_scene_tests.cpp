#define HPVR_QUEST_CPU_ONLY
#include "hpvr/quest_sneak_session.h"
// quest_scene.cpp includes quest_sneak_runtime.inl itself.
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

// Host compile and behaviour check for the staged Android sneak glue: it must
// build against the real scene types before quest_scene.cpp includes it.
using namespace hpvr;
using namespace hpvr::quest;
namespace {
wand::Hp1ClassDefaultProperty NameP(std::string n,std::string v){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);p.text_value=std::move(v);p.text_value_serialized=true;return p;
}
wand::Hp1ClassDefaultProperty BoolP(std::string n,bool v){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);p.boolean_value=v;p.boolean_value_serialized=true;return p;
}
wand::Hp1ActorVisual Actor(std::int32_t ref,std::string cls,std::string object,std::array<float,3> at,std::string tag={}){
    wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=std::move(cls);a.object_name=std::move(object);
    a.location_unreal={at[0],at[1],at[2]};a.tag=std::move(tag);return a;
}
struct RecordingAudio {
    unsigned dialogue=0,effects=0;
    bool PlayDialogue(std::size_t){++dialogue;return true;}
    bool PlayWorldEffect(std::size_t,float){++effects;return true;}
};
}  // namespace

int main(){try{
    unsigned checks=0;auto check=[&](bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);};
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    auto harry=Actor(1,"Hub4.InvisibleHarry","InvisibleHarry0",{-500,0,0});harry.serialized_properties={BoolP("bHasCloak",true)};
    auto filch=Actor(10,"Hub4.SneakFilch","SneakFilch0",{0,0,0},"room1_filch");
    filch.serialized_properties={BoolP("bSneakActive",false),BoolP("bFollowPatrolPoints",true),NameP("firstPatrolPointTag","pp0")};
    auto point=Actor(100,"Engine.PatrolPoint","PatrolPoint0",{300,0,0},"pp0");point.serialized_properties={NameP("EventToSend","corner")};
    census.actors={harry,filch,point};
    std::vector<CharacterDraw> draws(1);draws[0].actor_reference=10;draws[0].clips["walk"].duration=1;draws[0].clips["breathe"].duration=1;
    SneakRuntime runtime;
    check(LoadSneakRuntime(runtime,census,draws)&&runtime.draw_of_guard.size()==1&&runtime.draw_of_guard[0]==0,"glue binds guard draws");
    MapEventGraph graph;check(graph.Load(census),"graph with sneak receivers");
    check(graph.Dispatch("room1_filch"),"dispatch guard tag");
    bool consumed=false;for(const auto& e:graph.DrainEffects())consumed=TriggerSneakActor(runtime,e.actor_reference)||consumed;
    check(consumed,"actor_trigger consumed by sneak glue");
    RecordingAudio audio;FrontAssets assets;
    const auto far=sneak::ToSceneMeters({-4000,0,0});
    SneakFrame frame;
    for(unsigned i=0;i<90;++i)frame=AdvanceSneakRuntime(runtime,1.F/60,far,false,sneak::Surface::Stone,false,draws,graph,audio,assets);
    check(draws[0].active_clip=="walk"&&std::abs(draws[0].cutscene_offset[2]+1.5F)<.05F,
          "guard draw follows the AI in scene metres");
    check(frame.hand_alpha==.5F&&!frame.frozen&&!frame.restart,"cloaked hands, free player");
    const auto close=sneak::ToSceneMeters(runtime.session.world().guards()[0].location);
    frame=AdvanceSneakRuntime(runtime,1.F/60,close,false,sneak::Surface::Stone,false,draws,graph,audio,assets);
    check(frame.frozen,"bump catch freezes the player");
    bool restart=false;
    for(unsigned i=0;i<60*7;++i)restart=AdvanceSneakRuntime(runtime,1.F/60,close,false,sneak::Surface::Stone,false,draws,graph,audio,assets).restart||restart;
    check(restart,"caught requests the checkpoint restart");
    {
        // A yawed player start (Lev4_Sneak2 PlayerStart1) round-trips scene <-> Unreal.
        SneakRuntime framed;check(LoadSneakRuntime(framed,census,draws,{1.5F,.2F,-3},1.1F),"framed glue loads");
        const sneak::Vec3 u{1234,-567,89};const auto back=framed.FromScene(framed.ToScene(u));
        check(std::abs(back[0]-u[0])<.05F&&std::abs(back[1]-u[1])<.05F&&std::abs(back[2]-u[2])<.05F,"scene frame inverts");
    }
    {
        // Retail playeraiming: a held wand counts in every casting mode, locked on a
        // target or not; never while tracking is lost, in a cutscene or a menu.
        check(SneakPlayerAiming(true,false,true,false,false),"untargeted held wand is aiming");
        check(SneakPlayerAiming(false,true,true,false,false),"charging basic cast is aiming");
        check(!SneakPlayerAiming(false,false,true,false,false),"lowered wand is not aiming");
        check(!SneakPlayerAiming(true,false,false,false,false)&&!SneakPlayerAiming(true,false,true,true,false)&&
              !SneakPlayerAiming(true,false,true,false,true),"lost tracking, cutscene and menu are not aiming");
        // A seeing guard catches an aiming (cloak-visible) Harry at sight range, but
        // not the same cloaked, lowered-wand Harry.
        auto seen_census=census;
        seen_census.actors[1].serialized_properties={BoolP("bSneakActive",true),BoolP("bFollowPatrolPoints",true),NameP("firstPatrolPointTag","pp0")};
        auto run_guard=[&](bool aiming_now){
            SneakRuntime guard_runtime;auto guard_draws=draws;
            if(!LoadSneakRuntime(guard_runtime,seen_census,guard_draws))throw std::runtime_error("seeing guard loads");
            MapEventGraph guard_graph;(void)guard_graph.Load(seen_census);
            const auto& g=guard_runtime.session.world().guards()[0];
            const auto ahead=sneak::ToSceneMeters({g.location[0]+std::cos(g.yaw)*250,g.location[1]+std::sin(g.yaw)*250,g.location[2]});
            return AdvanceSneakRuntime(guard_runtime,1.F/60,ahead,aiming_now,sneak::Surface::Stone,false,guard_draws,guard_graph,audio,assets).frozen;
        };
        check(run_guard(SneakPlayerAiming(true,false,true,false,false)),"untargeted held wand in view gets caught");
        check(!run_guard(false),"cloaked, lowered wand in view is not an instant catch");
    }
    {
        // TakeAllBeans spends from Harry's current total: 10 banked + 30 picked up
        // on map 23 = 40 -> 15, with banked beans left as they are.
        QuestFrontEnd front;front.progress.map_id=kLev4Sneak2MapId;front.progress.banked_beans=10;
        for(std::int32_t r=1;r<=30;++r)front.progress.collected_beans.push_back(r);
        check(front.ReportValue(0)==40,"bean total includes this map's pickups");
        SpendTakeAllBeans(front);
        check(front.ReportValue(0)==15&&front.progress.banked_beans==10&&front.progress.spent_beans==25,"TakeAllBeans -25 of the current total");
        SpendTakeAllBeans(front);
        check(front.ReportValue(0)==0&&front.progress.spent_beans==40,"TakeAllBeans clamps at zero");
        SpendTakeAllBeans(front);
        check(front.ReportValue(0)==0&&front.progress.spent_beans==40,"TakeAllBeans on zero spends nothing");
    }
    check(SneakVaseBreaksSilently(true,true)&&!SneakVaseBreaksSilently(false,true)&&!SneakVaseBreaksSilently(true,false),
          "only breakable vases on sneak maps skip their Event");
    {
        // Both CHALLENGE_WORLD writers (level-start snapshot and the authored
        // SaveCheckpoint) end with the sneak bank, the token RestoreTransferredProgress
        // requires on kMapSneak rows.
        const auto directory=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp";
        const auto read=[](const std::filesystem::path& path){std::ifstream input(path);
            if(!input.good())throw std::runtime_error("scene source available");return std::string{std::istreambuf_iterator<char>(input),{}};};
        const auto scene=read(directory/"quest_scene.cpp"),runtime_src=read(directory/"quest_challenge_runtime.inl");
        const std::string token="if(IsSneakQuestMap(state.map_id))physical<<' '<<std::quoted(SaveSneakRuntime(state.sneak));";
        const auto save=scene.find("void QuestScene::SaveCheckpoint(bool authored)");
        const auto grounds=scene.find("physical<<' '<<std::quoted(SaveGrounds(state.grounds));",save);
        const auto sneak_token=scene.find(token,save),world=scene.find("saved.world_state=physical.str();",save);
        check(save!=std::string::npos&&grounds<sneak_token&&sneak_token<world&&world!=std::string::npos,
              "authored SaveCheckpoint writes the sneak bank after grounds");
        const auto initial=runtime_src.find("InitialChallengeWorldSnapshot(");
        const auto initial_grounds=runtime_src.find("std::quoted(SaveGrounds(state.grounds));",initial);
        const auto initial_token=runtime_src.find(token,initial),initial_end=runtime_src.find("return physical.str();",initial);
        check(initial!=std::string::npos&&initial_grounds<initial_token&&initial_token<initial_end&&initial_end!=std::string::npos,
              "level-start snapshot writes the sneak bank after grounds");
        const auto restore=runtime_src.find("RestoreSneakRuntime(sneak_runtime,saved)");
        check(restore!=std::string::npos&&runtime_src.rfind("RestoreGrounds(grounds,saved)",restore)!=std::string::npos,
              "restore parses the sneak bank after grounds");
    }
    std::cout<<"SNEAK_SCENE_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"SNEAK_SCENE_TESTS=FAIL "<<e.what()<<'\n';return 1;}}
