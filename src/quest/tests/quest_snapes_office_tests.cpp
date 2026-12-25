// Snapes_Office (campaign map 29): the ending module, its scene glue
// inside the real scene TU, the end-game front end and the playthrough plug-in.
// With an owned install (argv[1] or HPVR_TEST_HP1_DATA_ROOT) it also checks the
// retail layout, the held book-16 relay and the plug-in's end game.
#define HPVR_QUEST_CPU_ONLY
#include "hpvr/quest_playthrough_snapes_office.h"
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
using namespace hpvr::quest;
namespace wand=hpvr::wand;
namespace {
unsigned checks=0;
void Check(bool condition,const std::string& message){++checks;if(!condition)throw std::runtime_error(message);}

ending::EndingLevel SyntheticLevel(){
    ending::EndingLevel level;
    for(std::int32_t i=0;i<2;++i){
        spawn_visuals::Spawner s;s.actor=100+i;s.tag="bean"+std::to_string(i);s.spawn_class="hprops.greenjellybean";
        s.kind=spawn_visuals::SpawnKind::bean;s.directional=true;s.location={0,0,100};s.rotation={0,16384*i,0};s.velocity_modifier=2;
        level.bean_of[s.actor]=level.beans.size();level.beans.push_back(s);
    }
    return level;
}

void TestBarrage(){
    const auto level=SyntheticLevel();
    ending::BeanBarrage barrage;barrage.Load(level,1234);
    unsigned probes=0;
    const auto floor=ending::CachedFloorProbe([&](const spawn_visuals::Vec3&)->std::optional<float>{++probes;return 0.0F;});
    Check(!barrage.Trigger(7,floor),"only bean spawners spawn");
    Check(barrage.Trigger(100,floor)&&barrage.Trigger(100,floor)&&barrage.Trigger(101,floor),"every trigger spawns another bean");
    Check(barrage.spawned()==3&&barrage.spawned_by(100)==2&&barrage.spawned_by(101)==1&&barrage.flights().size()==3,"spawn counts");
    const auto& first=barrage.flights().front();
    Check(first.arc.launch_velocity[0]>0&&first.arc.launch_velocity[2]>0,"a directional bean launches forward and up");
    Check(!first.arc.bounces.empty()&&first.arc.duration>0,"beans bounce on the probed floor and come to rest");
    const auto probes_once=probes;
    (void)floor({1,2,3});(void)floor({2,3,4});
    Check(probes<=probes_once+1,"the floor probe is memoised per 8 uu cell");
    std::vector<ending::BeanBounce> bounces;
    barrage.Advance(5,&bounces);
    Check(!bounces.empty()&&std::ranges::all_of(barrage.flights(),[](const auto& f){return f.age>=f.arc.duration;}),"bean_bounce events and rest");
    Check(std::abs(barrage.flights().front().Position()[2]-10)<1.5F,"a resting bean lies on the floor (collision radius 10)");
    for(unsigned i=0;i<ending::kMaximumBeans+10;++i)(void)barrage.Trigger(101,floor);
    Check(barrage.flights().size()==ending::kMaximumBeans,"the barrage keeps at most kMaximumBeans live beans");
    ending::BeanBarrage again;again.Load(level,1234);(void)again.Trigger(100,floor);
    ending::BeanBarrage other;other.Load(level,1234);(void)other.Trigger(100,floor);
    Check(again.flights().front().arc.launch_velocity==other.flights().front().arc.launch_velocity,"Rand(64) is deterministic per seed");
}

void TestFrontEnd(){
    QuestFrontEnd front;
    front.ShowEndGameFolio(true);
    Check(front.screen==FrontScreen::Cards&&front.end_game_folio&&front.PausesWorld()&&!front.WorldVisible(),"EndGame opens the folio over a paused world");
    Check(front.card_page==6&&front.folio_selected==24,"the finished folio opens on card 100");
    Check(front.Input(0,false,false)==FrontAction::None,"held buttons from the cutscene do not advance");
    Check(front.Input(0,true,false)==FrontAction::EndGameNext,"trigger on the folio asks the flow for the credits");
    (void)front.Input(0,false,false);
    Check(front.Input(0,false,true)==FrontAction::EndGameNext,"B on the folio too (Escape)");
    front.ShowCredits();
    Check(front.screen==FrontScreen::Credits&&!front.end_game_folio,"credits screen");
    const auto fallback=front.Quads();Check(!fallback.empty(),"THE END fallback without hpcredits.int");
    front.assets.credits={{"HARRY POTTER",true},{"",false},{"A CREDIT LINE",false}};
    front.credits_time=1;const auto key1=front.DrawKey();
    front.credits_time=2;Check(front.DrawKey()!=key1,"the credits panel redraws while it scrolls");
    Check(front.Quads().size()>1,"credits draw the roll");
    front.FinishEndGame();Check(front.screen==FrontScreen::Main&&!front.end_game_folio,"MAIN after the credits");

    flow::FrontendFlow f;
    const auto begin=f.OnStoryBook(7,flow::kCreditsStoryBook,{},{},ProgressSave{});
    Check(std::ranges::any_of(begin,[](const auto& c){return c.action==flow::FlowAction::begin_end_game;})&&
          std::ranges::any_of(begin,[](const auto& c){return c.action==flow::FlowAction::complete_relay&&c.relay==7;}),
          "book 16 begins the end game and completes (drops) its relay");
    const auto credits=f.Input(true,false,{});
    Check(std::ranges::any_of(credits,[](const auto& c){return c.action==flow::FlowAction::show_credits;}),"folio -> credits");
    bool main=false;for(int i=0;i<400&&!main;++i)for(const auto& c:f.Tick(.05F,{},10))main|=c.action==flow::FlowAction::return_to_main_menu;
    Check(main&&f.mode()==flow::FrontendFlow::Mode::idle,"the credits return to MAIN after one pass");
}

void TestSceneGlue(){
    hpvr_hp1_player_start_report start{};start.position_m[0]=31.F;start.position_m[1]=-1.6F;start.position_m[2]=-28.F;
    EndingScene e;e.start=start;e.yaw=.4F;
    wand::Hp1ActorVisual a;a.location_unreal={-395.6F,148.8F,-102.9F};
    const auto local=ActorLocalPosition(a,start,e.yaw);
    const auto mine=EndingToScene(e,{-395.6F,148.8F,-102.9F});
    Check(std::abs(local[0]-mine[0])<1e-4F&&std::abs(local[1]-mine[1])<1e-4F&&std::abs(local[2]-mine[2])<1e-4F,"bean frame matches ActorLocalPosition");
    const auto back=EndingToUnreal(e,mine);
    Check(std::abs(back[0]+395.6F)<.01F&&std::abs(back[1]-148.8F)<.01F&&std::abs(back[2]+102.9F)<.01F,"round trip to Unreal units");
    Check(HasEndingScene(kSnapesOfficeMapId)&&IsWalkingSpellMap(kSnapesOfficeMapId)&&HasCastleRewards(kSnapesOfficeMapId)&&
          HasDeveloperPreviewRules(kSnapesOfficeMapId)&&IsShippedQuestMap(kSnapesOfficeMapId)==kShipFullCampaign&&cache::CookRevision(kSnapesOfficeMapId)==4,
          "row 29 is the ending with its own cook revision");
    for(const auto& map:kQuestMaps)if(map.id!=kSnapesOfficeMapId)Check(!HasEndingScene(map.id),"no other row is an ending scene");
    // CutScene1's Harry track waits for CutEnd, which nothing cues: CutScene2 replaces it.
    IntroCutscene scene;scene.tracks.resize(2);
    scene.tracks[0].waiting_for="CutEnd";scene.tracks[0].next_command=4;
    scene.tracks[1].finished=true;
    Check(CutsceneOnlyStuckWaits(scene),"a scene whose only live track waits for an unsent cue is stuck");
    scene.tracks[1].finished=false;scene.tracks[1].commands[0]="Cue CutEnd";
    Check(!CutsceneOnlyStuckWaits(scene),"a pending cue keeps the scene");
    scene.tracks[1].commands[0]="Sleep 1.0";
    Check(!CutsceneOnlyStuckWaits(scene),"a running track keeps the scene");
    // The in-place restore (fresh world bank) resets the ending like the other runtimes.
    {std::ifstream in(std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp/quest_challenge_runtime.inl");
     Check(in.good(),"challenge runtime source available");
     const std::string text{std::istreambuf_iterator<char>(in),{}};
     const auto restore=text.find("void QuestScene::RestoreTransferredProgress(");
     const auto fresh=restore==std::string::npos?restore:
         text.find("    if(p.world_state.empty()){\n        if(HasGroundsRuntime(s.map_id))s.grounds=s.initial_grounds;",restore);
     const auto close=fresh==std::string::npos?fresh:text.find("\n    }\n",fresh);
     Check(restore!=std::string::npos&&fresh!=std::string::npos&&close!=std::string::npos&&
           text.substr(fresh,close-fresh).find("if(HasEndingScene(s.map_id)&&s.ending.active)ResetEndingReplay(s.ending);")!=std::string::npos,
           "RestoreTransferredProgress's fresh-bank branch resets the ending");
     // An ending row never prepares challenge bean emissions.
     Check(text.find("if(HasCastleRewards(s.map_id)&&!HasEndingScene(s.map_id)&&effect.enabled&&")!=std::string::npos,
           "SpawnThingy beans of the ending row never take the challenge emission");
     const auto banks=text.find("const bool ending_replay=EndingReplayUsesInitialBanks(s.map_id,p,s.challenge_initial_checkpoint_valid);",restore);
     Check(banks!=std::string::npos&&banks<fresh&&text.find("graph.Restore(graph_bank)",banks)<fresh&&
           text.find("std::istringstream in(world_bank);",banks)<fresh,"the in-place restore parses the chosen graph and world banks");
     std::ifstream scene_in(std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp/quest_scene.cpp");
     const std::string scene_text{std::istreambuf_iterator<char>(scene_in),{}};
     const auto cont=scene_text.find("case FrontAction::Continue:");
     Check(cont!=std::string::npos&&scene_text.find("if(ContinueReloadsLevel(state.map_id,front.progress)){",cont)<cont+200,
           "FrontAction::Continue reloads an ending row");}
}

// EndingWallProbe (grid, frame round trip, two-sided normal).
CollisionTriangle WallTriangle(std::array<float,3> a,std::array<float,3> b,std::array<float,3> c){
    CollisionTriangle result;result.vertices={a,b,c};result.minimum=result.maximum=a;
    for(const auto& point:result.vertices)for(unsigned axis=0;axis<3;++axis){
        result.minimum[axis]=std::min(result.minimum[axis],point[axis]);result.maximum[axis]=std::max(result.maximum[axis],point[axis]);
    }
    NormalizeVector(CrossVector(SubtractVector(b,a),SubtractVector(c,a)),&result.normal);
    return result;
}
// The arrival autosave of the row holds stage 1 and CutScene1 as used.
void TestArrivalReplay(){
    ProgressSave p;p.map_id=kSnapesOfficeMapId;p.quest_stage=1;p.activated_events={392};p.health=50;p.banked_beans=234;
    Check(EndingReplayUsesInitialBanks(p.map_id,p,true),"empty banks are a replay");
    PrepareEndingReplay(p);
    Check(p.quest_stage==0&&!ChallengeActivated(p,392)&&p.health==50&&p.banked_beans==234,"the replay starts CutScene1 again and keeps the inventory");
    std::ifstream in(std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp/quest_challenge_runtime.inl");
    const std::string text{std::istreambuf_iterator<char>(in),{}};
    const auto fix=text.find("if(EndingReplayUsesInitialBanks(s.map_id,p,true))PrepareEndingReplay(p);");
    Check(fix!=std::string::npos&&fix<text.find("else if(p.quest_stage==0){s.frontend.screen=FrontScreen::Objective;"),"the restore repairs the stage before it opens the level");
}
// A save during a scene's tail stores the walkers at the end of their walk.
void TestSavedSceneOffset(){
    IntroCutscene scene;scene.playing=true;scene.control_released=true;
    scene.locations={{1,"loc6",{1,1,0}},{2,"CutMark19",{2,1,0}},{3,"loc7",{4,1,3}},{4,"Later",{9,1,9}}};
    scene.tracks.resize(2);
    auto& t=scene.tracks[0];t.actor_reference=7;t.moving=true;t.move_target={2,1,0};t.next_command=2;
    t.commands[0]="moveto loc6";t.commands[1]="moveto cutmark19";t.commands[2]="moveto Loc7 ";t.commands[3]="face ron";
    t.commands[4]="waitfor never";t.commands[5]="moveto later";
    std::vector<CollisionTriangle> floor{WallTriangle({-50,.25F,-50},{-50,.25F,50},{50,.25F,-50}),WallTriangle({50,.25F,-50},{-50,.25F,50},{50,.25F,50})};
    CharacterDraw a;a.actor_reference=7;a.enabled=true;a.class_name="HarryPotter.Hermione";a.base_origin={1,0,1};a.cutscene_offset={.5F,.25F,-.5F};
    auto at=mover_riders::SavedSceneOffset(scene,a,floor);
    Check(std::abs(at[0]-3)<1e-4F&&std::abs(at[1]-.25F)<1e-3F&&std::abs(at[2]-2)<1e-4F,"the walker is saved at its last reachable mark, on the floor");
    scene.cues.insert(dialogue::CueKey("never"));at=mover_riders::SavedSceneOffset(scene,a,floor);
    Check(std::abs(at[0]-8)<1e-4F,"a cue already sent opens the lines behind it");scene.cues.clear();
    t.moving=false;t.next_command=4;t.waiting_for="never";
    Check(mover_riders::SavedSceneOffset(scene,a,floor)==a.cutscene_offset,"an actor waiting for a cue stays");
    t.waiting_for.clear();t.next_command=2;t.finished=true;
    Check(mover_riders::SavedSceneOffset(scene,a,floor)==a.cutscene_offset,"a finished track stays");
    t.finished=false;scene.control_released=false;
    Check(mover_riders::SavedSceneOffset(scene,a,floor)==a.cutscene_offset,"a scene that holds Harry restarts from its start");
    scene.control_released=true;a.actor_reference=8;
    Check(mover_riders::SavedSceneOffset(scene,a,floor)==a.cutscene_offset,"an actor outside the scene stays");
    a.actor_reference=7;Check(mover_riders::SavedSceneOffset(scene,a,{})==a.cutscene_offset,"no floor under the mark: unchanged");
    a.player=true;Check(mover_riders::SavedSceneOffset(scene,a,floor)==a.cutscene_offset,"Harry has his own saved pose");
}
void TestEndingWallProbe(){
    hpvr_hp1_player_start_report start{};start.position_m[0]=31.F;start.position_m[1]=-1.6F;start.position_m[2]=-28.F;
    EndingScene e;e.start=start;e.yaw=.4F;
    // Scene metres: a floor at y 0 (walkable: never a wall) and an upright wall x=2 facing -x.
    std::vector<CollisionTriangle> tris{
        WallTriangle({-50,0,-50},{-50,0,50},{50,0,-50}),WallTriangle({50,0,-50},{-50,0,50},{50,0,50}),
        WallTriangle({2,-1,-3},{2,4,-3},{2,-1,3}),WallTriangle({2,4,-3},{2,4,3},{2,-1,3})};
    // Plus a field of random small walls (a deterministic LCG) for the grid against the full scan.
    std::uint32_t r=12345;const auto rnd=[&](float lo,float hi){r=r*1664525U+1013904223U;return lo+(hi-lo)*float(r>>8)/16777216.F;};
    for(unsigned i=0;i<1500;++i){
        const std::array<float,3> a{rnd(-40,40),rnd(-1,4),rnd(-40,40)};
        const float yaw=rnd(0,6.283F),w=rnd(.2F,3),h=rnd(.2F,2.5F);
        const std::array<float,3> b{a[0]+std::cos(yaw)*w,a[1],a[2]+std::sin(yaw)*w},c{a[0],a[1]+h,a[2]};
        tris.push_back(WallTriangle(a,b,c));
    }
    const auto probe=EndingWallProbe(e,tris);
    Check(static_cast<bool>(probe),"the ending wall probe exists");
    // Hit: from x 1 to x 3 at y 1 (scene), through the big wall at x 2. Normal faces the start (-x).
    const auto u0=EndingToUnreal(e,{1,1,.5F}),u1=EndingToUnreal(e,{3,1,.5F});
    const auto hit=probe({u0[0],u0[1],u0[2]},{u1[0],u1[1],u1[2]});
    Check(hit.has_value()&&std::abs(hit->fraction-.5F)<1e-3F,"the wall at x 2 is half way along the segment");
    {const auto o=EndingToScene(e,{0,0,0});const auto n=EndingToScene(e,{hit->normal[0],hit->normal[1],hit->normal[2]});
     const std::array<float,3> scene_n{(n[0]-o[0])/kMetersPerUnrealUnit,(n[1]-o[1])/kMetersPerUnrealUnit,(n[2]-o[2])/kMetersPerUnrealUnit};
     Check(std::abs(scene_n[0]+1)<1e-3F&&std::abs(scene_n[1])<1e-3F&&std::abs(scene_n[2])<1e-3F,"the normal, back in the scene frame, faces the bean (-x)");}
    // The other side: the normal flips (two-sided).
    const auto back=probe({u1[0],u1[1],u1[2]},{u0[0],u0[1],u0[2]});
    Check(back.has_value(),"two-sided wall");
    {const auto o=EndingToScene(e,{0,0,0});const auto n=EndingToScene(e,{back->normal[0],back->normal[1],back->normal[2]});
     Check((n[0]-o[0])>0,"from +x the normal faces +x");}
    // The floor is not a wall: a drop straight through y 0 away from every wall is clear.
    {std::vector<CollisionTriangle> floor_only(tris.begin(),tris.begin()+2);
     const auto floor_probe=EndingWallProbe(e,floor_only);
     const auto a=EndingToUnreal(e,{-10,1,-10}),b=EndingToUnreal(e,{-10,-1,-10});
     Check(!floor_probe({a[0],a[1],a[2]},{b[0],b[1],b[2]}).has_value(),"walkable floors are never walls");}
    // The grid gives the full scan's answer on 4000 bean-sized steps (and long segments).
    unsigned hits=0;
    for(unsigned i=0;i<4000;++i){
        const std::array<float,3> a{rnd(-42,42),rnd(-1,4),rnd(-42,42)};
        const float step=i%8==0?rnd(1,20):rnd(.02F,.4F);const float yaw=rnd(0,6.283F),pitch=rnd(-.8F,.8F);
        const std::array<float,3> b{a[0]+std::cos(yaw)*std::cos(pitch)*step,a[1]+std::sin(pitch)*step,a[2]+std::sin(yaw)*std::cos(pitch)*step};
        float best=2;std::array<float,3> normal{};
        for(const auto& t:tris)if(t.normal[1]<kWalkableNormalY)(void)EndingWallCross(t,a,SubtractVector(b,a),best,normal);
        const auto ua=EndingToUnreal(e,a),ub=EndingToUnreal(e,b);
        const auto got=probe({ua[0],ua[1],ua[2]},{ub[0],ub[1],ub[2]});
        Check(got.has_value()==(best<=1),"grid and full scan agree on a hit");
        if(got){++hits;Check(std::abs(got->fraction-best)<1e-4F,"grid and full scan agree on the fraction");}
    }
    Check(hits>40,"the random steps meet walls ("+std::to_string(hits)+")");
    // The floor probe's grid gives the full scan's floor (same memo in front of both); add some ledges.
    for(unsigned i=0;i<300;++i){
        const std::array<float,3> a{rnd(-40,40),rnd(.2F,3),rnd(-40,40)};const float w=rnd(.3F,4);
        tris.push_back(WallTriangle(a,{a[0],a[1],a[2]+w},{a[0]+w,a[1],a[2]}));
    }
    const auto floor=EndingFloorProbe(e,&tris);
    const auto full=ending::CachedFloorProbe([&](const spawn_visuals::Vec3& u)->std::optional<float>{
        const auto scene=EndingToScene(e,u);float best=-std::numeric_limits<float>::infinity();
        for(const auto& t:tris){
            if(std::abs(t.normal[1])<kWalkableNormalY)continue;
            float height=0;
            if(CollisionTriangleHeightAtXZ(t,scene[0],scene[2],&height)&&height<=scene[1]+1e-3F)best=std::max(best,height);
        }
        if(!std::isfinite(best))return std::nullopt;
        auto probe=scene;probe[1]=best;return EndingToUnreal(e,probe)[2];
    });
    unsigned ledges=0;
    for(unsigned i=0;i<3000;++i){
        const auto u=EndingToUnreal(e,{rnd(-60,60),rnd(-2,5),rnd(-60,60)});
        const auto got=floor({u[0],u[1],u[2]}),want=full({u[0],u[1],u[2]});
        Check(got.has_value()==want.has_value()&&(!got||std::abs(*got-*want)<.05F),"floor grid and full scan agree");
        if(got&&*got>EndingToUnreal(e,{0,.1F,0})[2])++ledges;
    }
    Check(ledges>10,"the random floor probes meet ledges ("+std::to_string(ledges)+")");
}

void TestOwned(const std::filesystem::path& root){
    const auto census=wand::inspect_hp1_actor_visuals(root/"Maps/Snapes_Office.unr");
    Check(census.status==wand::Hp1ProfileStatus::ok,"owned Snapes_Office census");
    ending::EndingLevel level;std::string error;
    Check(ending::LoadEndingLevel(census,level,&error),"owned ending level: "+error);
    Check(level.beans.size()==40&&level.dispatchers==13&&level.cabinet_doors==6&&level.music_events==3&&level.cutscenes==2&&
          level.delay_level_fade_in&&level.bean_pile&&level.snape&&level.fred&&level.george,"retail Snapes_Office layout");
    // The graph with interludes on holds the book-16 relay and never travels.
    MapEventGraph graph;graph.SetStoryBookInterludes(true);
    Check(graph.Load(census,true),"owned event graph");
    (void)graph.DrainEffects();
    Check(graph.Dispatch(level.plan.credits_tag),"credits relay tag dispatches");
    (void)graph.Advance(1);
    auto effects=graph.DrainEffects();
    const auto book=std::ranges::find_if(effects,[](const auto& e){return e.kind==MapEventKind::story_book;});
    Check(book!=effects.end()&&book->asset_path=="16"&&book->actor_reference==level.plan.credits_relay,"TriggerGotoStoryBook0 emits story_book 16");
    Check(std::ranges::none_of(effects,[](const auto& e){return e.kind==MapEventKind::level_travel;}),"no ChangeLevel while the book is open");
    (void)graph.CompleteStoryBook(level.plan.credits_relay);(void)graph.Advance(1);
    effects=graph.DrainEffects();
    Check(std::ranges::none_of(effects,[](const auto& e){return e.kind==MapEventKind::level_travel;}),"book 16 drops ChangeLevel -> startup.unr");
    // Replay after the credits. CutScene2 (Tag SnapesOfficeScene) does not serialize
    // bPlayOnce, so the played graph keeps it consumed and CutScene1's `Trigger SnapesOfficeScene`
    // would start nothing (CutScene1 then waits for CutEnd forever). The in-place restore of an
    // ending row parses the fresh-map snapshot instead; Continue reloads the level outright.
    {const auto cut2=std::ranges::find_if(census.actors,[](const auto& a){
         return AsciiFold(a.qualified_class_name)=="hpbase.cutscene"&&AsciiFold(a.tag)=="snapesofficescene";});
     Check(cut2!=census.actors.end(),"owned CutScene2 (Tag SnapesOfficeScene)");
     const auto scene_ref=cut2->actor_reference;
     MapEventGraph played;played.SetStoryBookInterludes(true);
     Check(played.Load(census,true),"owned replay graph");(void)played.DrainEffects();
     ProgressSave initial;initial.map_id=kSnapesOfficeMapId;initial.graph_state=played.Serialize();  // challenge_initial_checkpoint
     Check(!initial.graph_state.empty(),"the fresh-map graph serializes");
     const auto starts_scene2=[&](MapEventGraph& g){
         if(!g.Dispatch("SnapesOfficeScene"))return false;(void)g.Advance(0);
         const auto out=g.DrainEffects();
         return std::ranges::any_of(out,[&](const auto& e){return e.kind==MapEventKind::cutscene_start&&e.actor_reference==scene_ref;});};
     const auto opens_book16=[&](MapEventGraph& g){
         if(!g.Dispatch(level.plan.credits_tag))return false;(void)g.Advance(1);
         const auto out=g.DrainEffects();
         const bool book=std::ranges::any_of(out,[&](const auto& e){return e.kind==MapEventKind::story_book&&e.asset_path=="16"&&
             e.actor_reference==level.plan.credits_relay;});
         (void)g.CompleteStoryBook(level.plan.credits_relay);(void)g.Advance(1);(void)g.DrainEffects();
         return book;};
     Check(scene_ref==1388&&starts_scene2(played),"first viewing: CutScene1's Trigger SnapesOfficeScene starts CutScene2 #1388");
     Check(opens_book16(played),"first viewing: CutScene2's GotoCreditsStoryBook opens book 16");
     {auto stale=played;Check(!starts_scene2(stale),"the played graph keeps CutScene2 consumed (bPlayOnce default)");}
     // The arrival autosave is the only save on the row: empty banks.
     ProgressSave arrival;arrival.map_id=kSnapesOfficeMapId;
     Check(EndingReplayUsesInitialBanks(kSnapesOfficeMapId,arrival,true),"an ending row's empty banks replay from the fresh-map snapshot");
     Check(!EndingReplayUsesInitialBanks(kSnapesOfficeMapId,arrival,false)&&!EndingReplayUsesInitialBanks(kSnapesOfficeMapId,initial,true)&&
           !EndingReplayUsesInitialBanks(28,arrival,true),"only an ending row with empty banks and a snapshot");
     ProgressSave loaded28;loaded28.map_id=28;
     Check(ContinueReloadsLevel(kSnapesOfficeMapId,arrival)&&!ContinueReloadsLevel(28,loaded28)&&
           ContinueReloadsLevel(28,arrival),"Continue reloads an ending row; other loaded rows restore in place");
     // RestoreTransferredProgress: auto graph=s.challenge.graph; graph.Restore(<chosen bank>).
     auto replay=played;
     Check(replay.Restore(initial.graph_state),"the played graph restores the fresh-map snapshot");
     Check(starts_scene2(replay),"replay: SnapesOfficeScene starts CutScene2 #1388 again");
     Check(opens_book16(replay),"replay: book 16 opens a second time (end game reachable)");}
    // Every bean spawner tag the cutscenes and dispatchers fire is a SpawnThingy receiver.
    unsigned fired=0;
    for(const auto& b:level.beans){
        MapEventGraph g;Check(g.Load(census,true),"probe graph");(void)g.DrainEffects();
        if(b.tag.empty()||!g.Dispatch(b.tag))continue;
        (void)g.Advance(0);
        const auto out=g.DrainEffects();
        fired+=std::ranges::any_of(out,[&](const auto& e){return e.kind==MapEventKind::actor_trigger&&e.actor_reference==b.actor;})?1U:0U;
    }
    Check(fired==40,"each bean spawner reacts to its tag ("+std::to_string(fired)+"/40)");
    // The playthrough plug-in: both cutscenes, the bean waves and the end game.
    auto plugins=playthrough::DefaultPlugins();
    plugins.Register(playthrough::SnapesOfficePlugin(root));
    playthrough::RunOptions options;options.game_root=root;options.necessity=false;
    const auto result=playthrough::RunMap(kSnapesOfficeMapId,census,plugins,options);
    for(const auto& w:result.warnings)std::cout<<"  WARNING "<<w<<'\n';
    std::cout<<"OWNED_SNAPES_OFFICE exit="<<result.exit.stem<<" via="<<result.exit.source<<" scenes="<<result.cutscenes_run<<'\n';
    for(const auto& l:result.assumptions)if(l.find("endgame")!=std::string::npos)std::cout<<"  "<<l<<'\n';
    Check(result.passed&&result.exit.reached&&result.exit.stem=="startup"&&result.exit.source.find("end game")!=std::string::npos,
          "Snapes_Office plays to the end game and returns to the front end");
    Check(result.cutscenes_run>=2,"both cutscenes play");
    // Scene: the owned cook's bean meshes bind (synthetic BeanDraws named like the castle-rewards cook).
    std::vector<BeanDraw> beans;for(const auto& b:level.beans){BeanDraw d;d.actor_reference=0x30000000+b.actor;d.count=3;beans.push_back(d);}
    hpvr_hp1_player_start_report start{};EndingScene scene;
    Check(LoadEndingScene(census,start,0,beans,nullptr,scene,&error),"ending scene glue binds every spawner: "+error);
    Check(scene.bean_mesh.size()==40,"40 bean meshes");
    // Continue after the credits restores the map in place (RestoreTransferredProgress,
    // empty world bank): no beans from the first viewing, the level-load fade, flow idle, unmarked.
    {const auto a=level.beans.front().actor,b=level.beans.back().actor;
     Check(EndingActorTrigger(scene,a)&&EndingActorTrigger(scene,b)&&EndingActorTrigger(scene,a),"first viewing spawns beans");
     scene.barrage.Advance(.25F);const auto first=scene.barrage.flights().front().Position();
     (void)scene.flow.OnStoryBook(level.plan.credits_relay,16,{},{},ProgressSave{});scene.campaign_marked=true;scene.listener_valid=true;
     Check(scene.flow.mode()==flow::FrontendFlow::Mode::end_game&&scene.barrage.spawned()==3,"book 16 opened the end game");
     ResetEndingReplay(scene);
     Check(scene.active&&scene.barrage.flights().empty()&&scene.barrage.spawned()==0&&scene.barrage.spawned_by(a)==0&&scene.bean_mesh.size()==40,
           "the replay starts with zero flights");
     Check(scene.flow.mode()==flow::FrontendFlow::Mode::idle&&!scene.campaign_marked&&!scene.listener_valid,"flow idle, campaign unmarked");
     Check(EndingActorTrigger(scene,a),"the replay spawns again");scene.barrage.Advance(.25F);
     const auto again=scene.barrage.flights().front().Position();
     Check(std::abs(again[0]-first[0])<1e-4F&&std::abs(again[1]-first[1])<1e-4F&&std::abs(again[2]-first[2])<1e-4F,"the replay re-rolls the same first bean");}
    beans.pop_back();EndingScene missing;
    Check(!LoadEndingScene(census,start,0,beans,nullptr,missing,&error),"a missing bean mesh rejects the scene");
    // Front-end assets of the row: every Say line, the authored mover cues, bean_bounce and the credits.
    FrontAssets assets;
    Check(LoadFrontAssets(root,&assets,kSnapesOfficeMapId),"row 29 front-end assets load: "+assets.error);
    const auto has_audio=[&](std::string_view name){return std::ranges::any_of(assets.gameplay_audio,[&](const auto& v){return AsciiFold(v.object_name)==AsciiFold(std::string(name));});};
    std::string missing_audio;
    for(const auto* name:{"EmotiveSnape33","EmotiveSnape31","EmotiveQuirrel1","EmotiveQuirrel4","EmotiveQuirrel11","EmotiveRon21","EmotiveRon22",
        "bean_bounce","troll_landing","wood_door_open1","wood_door_close1"})if(!has_audio(name))missing_audio+=std::string(" ")+name;
    std::string music;for(const auto& m:assets.music)music+=" "+m.object_name;
    std::cout<<"OWNED_SNAPES_OFFICE_AUDIO missing="<<(missing_audio.empty()?" -":missing_audio)<<" music="<<music<<" cues="<<assets.music_cues.size()
             <<" credits="<<assets.credits.size()<<'\n';
    Check(missing_audio.empty(),"every Snapes_Office voice line and authored cue is loaded:"+missing_audio);
    Check(assets.credits.size()==269&&assets.credits.front().bold,"hpcredits.int: 269 lines for the credits roll");
    std::cout<<"OWNED_SNAPES_OFFICE=PASS beans=40 dispatchers=13 cabinet_doors=6 music=3\n";
}
}  // namespace

int main(int argc,char** argv){
    try{
        TestBarrage();TestFrontEnd();TestSceneGlue();TestEndingWallProbe();TestArrivalReplay();TestSavedSceneOffset();
        std::filesystem::path root;
        if(argc>=2)root=argv[1];else if(const char* env=std::getenv("HPVR_TEST_HP1_DATA_ROOT"))root=env;
        if(!root.empty())TestOwned(root);
        std::cout<<"SNAPES_OFFICE_TESTS=PASS checks="<<checks<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<"SNAPES_OFFICE_TESTS=FAIL "<<e.what()<<'\n';return 1;}
}
