// Lev3_PreTroll (map 19) retail-fidelity scene glue: placed-Harry
// spawn, triggers the captured Harry fires on cutscene walks (CT_Box Trigger2
// -> MU1 music, Trigger1 at LoadLevel), Ron's AnyProximity Trigger0
// (stage-right doors) and the Ron fast-forward behind the VR soft gate.
// Portable source-wiring checks always; owned-data checks with an install root.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;

namespace {
std::string ReadSource(const char* name){
    const auto directory=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp";
    std::ifstream input(directory/name);if(!input.good())throw std::runtime_error(std::string("missing source ")+name);
    return {std::istreambuf_iterator<char>(input),{}};
}
const ChallengeSpatial* Zone(const ChallengeRuntime& c,const hpvr::wand::Hp1ActorVisualCensus& census,std::string_view object){
    for(const auto& a:census.actors)if(AsciiFold(a.object_name)==object)
        for(const auto& z:c.spatial)if(z.reference==a.actor_reference)return &z;
    return nullptr;
}
std::int32_t Reference(const hpvr::wand::Hp1ActorVisualCensus& census,std::string_view object){
    for(const auto& a:census.actors)if(AsciiFold(a.object_name)==object)return a.actor_reference;
    return 0;
}
const IntroCutscene* Scene(const ChallengeRuntime& c,std::string_view object){
    for(const auto& [ref,scene]:c.scenes)if(AsciiFold(scene.object_name)==object)return &scene;
    return nullptr;
}
std::optional<std::array<float,3>> Mark(const IntroCutscene& scene,std::string_view alias){
    for(const auto& loc:scene.locations){auto name=AsciiFold(loc.alias);while(!name.empty()&&name.back()==' ')name.pop_back();
        if(name==alias)return loc.position;}
    return std::nullopt;
}
// Captured-walk containment as AdvanceChallenge tests it (body = feet + capsule half height).
bool WalkCrosses(const ChallengeSpatial& zone,std::array<float,3> from,std::array<float,3> to){
    for(unsigned k=0;k<=400;++k){
        const float f=k/400.0F;
        std::array<float,3> body{from[0]+(to[0]-from[0])*f,zone.position[1],from[2]+(to[2]-from[2])*f};
        if(SpatialContainsXZ(zone,SubtractVector(body,zone.position)))return true;
    }
    return false;
}
}  // namespace

int main(int argc,char** argv){try{
    unsigned checks=0;
    const auto check=[&](bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);};
    {
        // Source wiring: every hook the runtime needs is called from the hot files.
        const auto scene=ReadSource("quest_scene.cpp"),runtime=ReadSource("quest_challenge_runtime.inl");
        check(scene.find("state.placed_spawn=PreTrollPlacedSpawn(state.troll,state.character_draws,player_start_yaw);")!=std::string::npos,
              "scene load takes the PreTroll spawn from Harry1");
        check(scene.find("MarkPreTrollTriggers(state.challenge,quest_census,state.troll,player_start_yaw,state.placed_spawn.feet)")!=std::string::npos,
              "scene load flags the PreTroll triggers");
        check(runtime.find("if(s.placed_spawn.valid){")!=std::string::npos,  // Lev3_Intro harry0
              "new game / arrival uses the placed spawn on PreTroll");
        const auto start=runtime.find("void QuestScene::StartChallengeScene(");
        const auto ff=runtime.find("FastForwardPreTrollRon(s.troll,s.challenge.scenes,s.troll.gate.Skipped(found->second.object_name),s.character_draws);",start);
        const auto started=runtime.find("s.troll.gate.Started(found->second.object_name);",start);
        check(ff!=std::string::npos&&started!=std::string::npos&&ff<started,"Ron is fast-forwarded before the gate jumps");
        check(runtime.find("TouchPawnProximityTriggers(c,s.character_draws);")!=std::string::npos,"pawn proximity triggers are ticked");
        const auto release=runtime.find("if(PreTrollUncapturedScene(s.troll,scene)){scene.harry_released=scene.control_released=true;",start);
        check(release!=std::string::npos&&release<runtime.find("void QuestScene::AdvanceChallenge(",start),"an uncaptured Ron step leaves the player in control");
        check(runtime.find("!IsPreTrollMap(s.map_id)/* a touched Ron step waits for Ron's running step */")!=std::string::npos,"a touched Ron step does not cut Ron's running step");
    }
    {
        // Portable: pawn touches fire once on entry, ignore the player, and an unflagged zone is inert.
        ChallengeRuntime c;CharacterDraw ron;ron.enabled=true;ron.collision_radius=.2F;
        ChallengeSpatial zone;zone.reference=1;zone.radius=1;zone.height=1;zone.pawn_touch=true;c.spatial.push_back(zone);
        ChallengeSpatial plain=zone;plain.reference=2;plain.pawn_touch=false;c.spatial.push_back(plain);
        ron.base_origin={5,0,0};
        check(TouchPawnProximityTriggers(c,{ron})==0,"pawn outside: no touch");
        ron.base_origin={1.1F,0,0};  // inside once Ron's own radius is added
        check(TouchPawnProximityTriggers(c,{ron})==1&&c.spatial[0].pawn_inside&&!c.spatial[0].inside,"pawn entry touches once");
        check(TouchPawnProximityTriggers(c,{ron})==0,"no retouch while inside");
        auto harry=ron;harry.player=true;harry.base_origin={0,0,0};
        c.spatial[0].pawn_inside=false;
        check(TouchPawnProximityTriggers(c,{harry})==0,"the player is left to the player loop");
        TrollChapterRuntime none;std::vector<CharacterDraw> cast{ron};
        check(!FastForwardPreTrollRon(none,c.scenes,{"cutscene2"},cast)&&!PreTrollPlacedSpawn(none,cast,0).valid,"non-PreTroll runtime is inert");
    }
    if(argc==2){
        const std::filesystem::path root(argv[1]),map=root/"Maps/Lev3_PreTroll.unr";
        hpvr::wand::Hp1PackageReadScope read_cache;
        hpvr_hp1_player_start_report start{};
        check(hpvr_hp1_load_player_start_utf8(map.string().c_str(),kMetersPerUnrealUnit,0,&start)==0,"owned PreTroll player start");
        const float yaw=start.rotation_units[1]*kTau/65536;
        const auto census=hpvr::wand::inspect_hp1_actor_visuals(map);
        ChallengeRuntime c;
        check(LoadChallengeMetadata(census,start,yaw,c,0,false,false,UsesRetailDispatcherDelays(kLev3PreTrollMapId))&&c.scenes.size()==4,
              "owned PreTroll scenes and graph");
        TrollChapterRuntime t;std::string error;
        check(LoadTrollChapterRuntime(kLev3PreTrollMapId,census,start,yaw,t,&error)&&t.pre,"owned PreTroll layout");
        const auto& pre=t.pre_layout;
        // Trigger0/1/2/7/8/22: Harry fires them; Trigger11/12 wait for gen_fem_1 (holding room).
        check(pre.harry_triggers.size()==6,"six triggers Harry fires");
        for(const char* dead:{"trigger11","trigger12"})
            check(std::ranges::none_of(pre.harry_triggers,[&](const auto& h){return h.reference==Reference(census,dead);}),"gen_fem_1 triggers excluded");
        const auto pawns=std::ranges::count_if(pre.harry_triggers,[](const auto& h){return h.pawns;});
        check(pawns==1&&std::ranges::any_of(pre.harry_triggers,[&](const auto& h){return h.pawns&&h.reference==Reference(census,"trigger0");}),
              "only Trigger0 (AnyProximity) fires for pawns");
        check(pre.harry_reference==Reference(census,"harry1")&&pre.harry_yaw_units==-2624,"placed Harry1 and its yaw");
        std::array<float,3> harry1{};
        for(const auto& a:census.actors)if(a.actor_reference==pre.harry_reference)harry1=ActorLocalPosition(a,start,yaw);
        auto harry1_feet=harry1;harry1_feet[1]-=kPlayerCapsuleHalfHeightMeters;
        check(MarkPreTrollTriggers(c,census,t,yaw,harry1_feet)==6,"six zones resolved");
        // captured_walk only where a captured Harry walk goes: never the repeatable ambience Trigger7/8.
        for(const char* ambience:{"trigger7","trigger8"}){const auto* z=Zone(c,census,ambience);
            check(z&&!z->captured_walk,"ambience triggers stay with the player loop");}
        const auto* trigger2=Zone(c,census,"trigger2");
        check(trigger2&&trigger2->captured_walk&&trigger2->box&&std::abs(trigger2->width-125*kMetersPerUnrealUnit)<1e-4F&&
              std::abs(trigger2->radius-10*kMetersPerUnrealUnit)<1e-4F,"Trigger2 keeps its CT_Box r10 x w125");
        const auto* trigger0=Zone(c,census,"trigger0");const auto* trigger1=Zone(c,census,"trigger1");
        check(trigger0&&trigger0->pawn_touch&&trigger1&&trigger1->captured_walk&&!trigger1->pawn_touch,"Trigger0 pawn, Trigger1 captured walk");
        // CutScene0: the captured Harry walks Harry1 -> Loc0 across Trigger2. From
        // PlayerStart0 the same walk misses it, which is why the spawn matters.
        const auto* intro=Scene(c,"cutscene0");check(intro!=nullptr,"CutScene0");
        const auto loc0=Mark(*intro,"loc0");check(loc0.has_value(),"Loc0");
        check(WalkCrosses(*trigger2,harry1,*loc0),"Harry1 -> Loc0 crosses Trigger2");
        check(!WalkCrosses(*trigger2,{0,0,0},*loc0),"PlayerStart0 -> Loc0 misses Trigger2");
        // Trigger2 -> MU1 -> MusicEvent0 (JS_Quirrell3).
        (void)c.graph.DrainEffects();
        check(c.graph.Touch(trigger2->reference),"Trigger2 touch accepted");
        const auto music=c.graph.DrainEffects();
        check(std::ranges::any_of(music,[](const auto& e){return e.kind==MapEventKind::music&&e.tag=="mu1";}),"Trigger2 starts MU1");
        // CutScene5: Ron runs TurnAtDoor -> ThroughDoor through Trigger0, which toggles Mover2/3.
        const auto* exit=Scene(c,"cutscene5");check(exit!=nullptr,"CutScene5");
        const auto from=Mark(*exit,"turnatdoor"),to=Mark(*exit,"throughdoor"),load=Mark(*exit,"loadlevel");
        check(from&&to&&load,"CutScene5 marks");
        CharacterDraw ron;ron.enabled=true;ron.actor_reference=pre.ron_reference;ron.base_origin=*from;ron.collision_radius=.3F;
        unsigned touches=0;
        for(unsigned k=0;k<=200;++k){const float f=k/200.0F;
            ron.cutscene_offset=ScaleVector(SubtractVector(*to,*from),f);touches+=TouchPawnProximityTriggers(c,{ron});}
        check(touches==1,"Ron fires Trigger0 once");
        const auto doors=c.graph.DrainEffects();
        const auto mover2=Reference(census,"mover2"),mover3=Reference(census,"mover3");
        check(std::ranges::count_if(doors,[&](const auto& e){return e.kind==MapEventKind::mover_trigger&&(e.actor_reference==mover2||e.actor_reference==mover3);})==2,
              "Trigger0 stageright toggles Mover2 and Mover3");
        // Harry's walk ends at LoadLevel inside Trigger1 (Harry class), which re-toggles them.
        check(SpatialContainsXZ(*trigger1,SubtractVector(*load,trigger1->position)),"LoadLevel lies inside Trigger1");
        // Trigger22 (spawn) -> MainDoor1 stays inert: Mover18/19 are BumpOpenTimed.
        check(IsTrollInertDoor(t,"MainDoor1"),"MainDoor1 inert");
        // Spawn: Harry1's grounded feet and facing.
        CharacterDraw harry;harry.player=true;harry.actor_reference=pre.harry_reference;harry.base_origin=harry1;
        const auto spawn=PreTrollPlacedSpawn(t,{harry},yaw);
        check(spawn.valid&&spawn.feet==harry1&&std::hypot(harry1[0],harry1[2])>4,"spawn at Harry1, not PlayerStart0");
        // Soft gate: CutScene4 touched with CutScene2 walked around puts Ron at TurnAtCorner first.
        const auto* step2=Scene(c,"cutscene2");check(step2!=nullptr,"CutScene2");
        const auto corner=Mark(*step2,"turnatcorner");check(corner.has_value(),"TurnAtCorner");
        std::array<float,3> before{};
        check(PreTrollRonStepEnd(*step2,pre.ron_reference,&before)==corner&&Mark(*step2,"atcorner")==before,"CutScene2 ends AtCorner -> TurnAtCorner");
        check(t.gate.Skipped("cutscene4")==std::vector<std::string>{"cutscene2"},"CutScene4 skips CutScene2");
        std::vector<CharacterDraw> cast{ron};cast[0].cutscene_offset={};
        check(FastForwardPreTrollRon(t,c.scenes,t.gate.Skipped("cutscene4"),cast)&&
              std::hypot(AddVector(cast[0].base_origin,cast[0].cutscene_offset)[0]-(*corner)[0],
                         AddVector(cast[0].base_origin,cast[0].cutscene_offset)[2]-(*corner)[2])<1e-4F,"Ron fast-forwards to TurnAtCorner");
        check(!FastForwardPreTrollRon(t,c.scenes,t.gate.Skipped("cutscene2"),cast),"the next step needs no fast-forward");
        // CutScene2/4 capture nobody (retail: the player keeps control while Ron runs); CutScene0/5 capture Harry.
        const auto* step3=Scene(c,"cutscene4");check(step3!=nullptr,"CutScene4");TrollChapterRuntime inert;
        check(PreTrollUncapturedScene(t,*step2)&&PreTrollUncapturedScene(t,*step3)&&!PreTrollUncapturedScene(t,*intro)&&
              !PreTrollUncapturedScene(t,*exit)&&!PreTrollUncapturedScene(inert,*step2),"only the Ron steps are uncaptured");
        // Player inside Trigger8 (amb4) when CutScene4 starts on the landing: the
        // two AdvanceChallenge edge loops must not touch it again when it ends.
        // The player draw is still at CutScene0's Loc0 (no Harry track in CutScene4).
        const auto* trigger8=Zone(c,census,"trigger8");check(trigger8!=nullptr,"Trigger8");
        const auto run=[&](bool released,bool flagged){
            auto zone=*trigger8;zone.captured_walk=flagged||zone.captured_walk;unsigned touches=0;
            const auto tick=[&](bool captured,const std::array<float,3>& body){
                const auto d=SubtractVector(body,zone.position);
                const bool inside=SpatialContainsXZ(zone,d)&&std::abs(d[1])<=zone.height+kPlayerCapsuleHalfHeightMeters;
                if(captured&&!zone.captured_walk)return;  // gated: zone.inside stays frozen
                if(inside&&!zone.inside)++touches;
                zone.inside=inside;
            };
            const auto inside=zone.position;tick(false,inside);  // walked in: the one retail touch
            auto scene=*step3;scene.playing=true;
            if(PreTrollUncapturedScene(t,scene)&&released)scene.harry_released=scene.control_released=true;
            const bool captured=scene.playing&&!scene.control_released;  // IsCutscenePlaying
            for(unsigned k=0;k<10;++k)tick(captured,captured?*loc0:inside);
            tick(false,inside);  // control back, player never left
            return touches;
        };
        check(run(true,false)==1,"Trigger8 fires once across CutScene4");
        check(run(false,true)==2,"the pre-fix capture with a flagged Trigger8 re-fired (guard)");
        std::cout<<"OWNED_PRETROLL_SCENE=PASS triggers="<<pre.harry_triggers.size()<<" pawns="<<pawns<<"\n";
    }
    std::cout<<"PRETROLL_SCENE_TESTS=PASS checks="<<checks<<"\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"PRETROLL_SCENE_TESTS=FAIL "<<e.what()<<"\n";return 1;}}
