// Lev2_HogFront_2 on the grounds-lite profile. Synthetic
// checks always run; pass the owned US PC root to add the owned-data checks.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace wand=hpvr::wand;
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
wand::Hp1ClassDefaultProperty Flag(const char* name,bool value){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.boolean_value=value;p.boolean_value_serialized=true;return p;
}
wand::Hp1ClassDefaultProperty Name(const char* name,const char* value){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.text_value=value;p.text_value_serialized=true;return p;
}
wand::Hp1ActorVisual Actor(std::int32_t ref,const char* cls,const char* name,const char* tag){
    wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=cls;a.object_name=name;a.tag=tag;return a;
}
void Profile(){
    using grounds_profile::GroundsCensusSummary;using grounds_profile::AcceptGroundsCensus;
    const auto map5=QuestMapCounts(kHogwartsGroundsMapId),hf2=QuestMapCounts(kHogwartsFront2MapId);
    GroundsCensusSummary grounds{6,28,25,true,true,true,true};
    Check(AcceptGroundsCensus(grounds,map5),"map 5 census keeps its exact asserts");
    auto snail=grounds;snail.snails=5;Check(!AcceptGroundsCensus(snail,map5),"map 5 still rejects a missing snail");
    auto price=grounds;price.merchant_price=20;Check(!AcceptGroundsCensus(price,map5),"map 5 still rejects another card price");
    auto unsold=grounds;unsold.merchant=false;Check(!AcceptGroundsCensus(unsold,map5),"map 5 still needs Fred");
    GroundsCensusSummary front{};front.opening_scene=front.harry=true;
    Check(AcceptGroundsCensus(front,hf2),"HF2 loads without merchant, snails or plants");
    Check(!AcceptGroundsCensus(GroundsCensusSummary{},hf2),"every grounds map needs Harry and a load scene");
    auto incoherent=front;incoherent.merchant=true;Check(!AcceptGroundsCensus(incoherent,hf2),"an unpriced merchant is rejected");
    Check(grounds_profile::ExpectedCharmsBlocks(kHogwartsGroundsMapId,false)==1&&grounds_profile::ExpectedCharmsBlocks(kHogwartsFront2MapId,false)==0&&
          grounds_profile::ExpectedCharmsBlocks(3,true)==7,"charms block counts per map");
    Check(QuestMapCounts(kHogwartsFront2MapId).challenge_scenes==4&&QuestMapCounts(kHogwartsGroundsMapId).challenge_scenes==6,"scene counts per map");
    Check(QuestHarryActor(kHogwartsFront2MapId)==210&&QuestHarryActor(kHogwartsGroundsMapId)==277,"Harry exports per map");
    Check(HasGroundsRuntime(5)&&HasGroundsRuntime(8)&&!HasGroundsRuntime(4)&&!HasGroundsRuntime(6),"grounds runtime maps");
    Check(IsWalkingSpellMap(8)&&HasCharmsSpellProfiles(8),"HF2 walks and casts the learned charms");
    Check(IsSupportedQuestMap(8)&&IsShippedQuestMap(8)==kShipFullCampaign&&IsShippedQuestMap(5),"HF2 is declared, shipped only with the campaign");
    // Developer preview wiring (same as map 6): the switch adds row 8 to menus,
    // travel and saves; with it off nothing changes.
    const auto* row=FindQuestMap(8);
    Check(row&&IsDeveloperPreviewMap(8)==!kShipFullCampaign&&HasDeveloperPreviewRules(8)&&row->next_stem=="lev2_remchase"&&row->harry_actor==210&&UsesSharedLevelExit(8)&&
          HasCharmsScene(8)&&row->counts.charms_blocks==0&&UsesGenericCast(8)&&!HasCreatureRuntime(8)&&!HasGnomes(8)&&
          ChallengeWorldVersion(8)==6&&AutosavesOnArrival(8),"row 8 flags");
    const bool was=DeveloperQuestMapsEnabled();
    SetDeveloperQuestMaps(false);Check(IsReachableQuestMap(8)==kShipFullCampaign&&kShippedQuestMapCount==(kShipFullCampaign?30U:6U),"switch off: HF2 unreachable unless the campaign ships");
    SetDeveloperQuestMaps(true);
    bool listed=false;for(unsigned i=0;i<ReachableQuestMapCount();++i)listed=listed||ReachableQuestMapAt(i)->id==8;
    Check(IsReachableQuestMap(8)&&listed,"switch on: HF2 listed and reachable");
    {
        // Saves (checkpoint bank): a map-8 run saves only while the switch is on.
        const auto dir=std::filesystem::temp_directory_path()/"hpvr-hogfront2-tests-saves";
        std::filesystem::remove_all(dir);std::filesystem::create_directories(dir);
        ProgressSave save;save.map_id=8;save.phase=2;save.page=14;save.banked_beans=40;save.completed_maps=0x7F;
        Check(WriteProgress(dir,0,&save),"a developer map-8 run saves");
        ProgressSave read;Check(ReadProgress(dir,0,&read)&&read.map_id==8,"and reads back");
        SetDeveloperQuestMaps(false);
        Check(WriteProgress(dir,1,&save)==kShipFullCampaign&&ReadProgress(dir,0,&read)==kShipFullCampaign,"without the switch map-8 saves are rejected (accepted once the campaign ships)");
        std::filesystem::remove_all(dir);
    }
    SetDeveloperQuestMaps(was);
}
void Dialogue(){
    const std::map<std::string,std::string> subtitles{{"prefect_new_10","Go away."},{"121nevillea3","Please help me."}};
    Check(dialogue::LiteralLine("Stop right there, first-year.  You may not pass. ",subtitles)==std::optional<std::string>{"stop right there, first-year. you may not pass."},
          "literal sentence is normalized for the subtitle path");
    Check(dialogue::LiteralLine("You\xE2\x80\x99re not allowed here",subtitles)==std::optional<std::string>{"you're not allowed here"},"UTF-8 quote folds");
    Check(!dialogue::LiteralLine("121NevilleA3",subtitles)&&!dialogue::LiteralLine("<HAG_012>",subtitles)&&
          !dialogue::LiteralLine("(offyego) <HAG_012>",subtitles)&&!dialogue::LiteralLine("Please help me.",subtitles)&&
          !dialogue::LiteralLine("",subtitles)&&!dialogue::LiteralLine("   ",subtitles),"ids, emotes and subtitle matches are not literal");
    Check(dialogue::CueKey("RonVoice ")==dialogue::CueKey("ronvoice")&&dialogue::CueKey("Badguys")==dialogue::CueKey(" BadGuys\t"),"cue names trim and fold");
    Check(dialogue::kLiteralLineSeconds==3.0F,"retail DeliverDialog default");
    // CutScene5's Tut1Ron/Tut3Malfoy come in through the row's generic cast.
    Check(UsesGenericCast(8)&&!UsesGenericCast(5),"cast admission");
}
void Exit(){
    Check(QuestLevelStem(" Lev2_RemChase.unr ")=="lev2_remchase"&&QuestLevelStem("Maps\\Lev2_HogFront_2.unr")=="lev2_hogfront_2","level stems");
    const auto remchase=hogfront2::ResolveLevelExit("Lev2_RemChase.unr");
    Check(remchase.stem==hogfront2::kExitStem&&remchase.action==(kShipFullCampaign?hogfront2::ExitAction::travel:hogfront2::ExitAction::end_notice),"RemChase ends at the end notice until the campaign ships");
    const auto grounds=hogfront2::ResolveLevelExit("lev2_hogfront");
    Check(grounds.action==hogfront2::ExitAction::travel&&grounds.map_id==kHogwartsGroundsMapId,"a shipped stem travels");
    Check(FindQuestMapByStem("LEV2_HOGFRONT_2.UNR")&&FindQuestMapByStem("LEV2_HOGFRONT_2.UNR")->id==kHogwartsFront2MapId&&FindQuestMapByStem("lev2_hogfront_3")->id==kHogwartsFront3MapId&&!FindQuestMapByStem("lev2_nowhere"),"stem lookup"); // row 10 is declared
}
IntroCutscene Scene(){
    IntroCutscene scene;scene.object_name="cutscene5";
    const auto track=[&](std::int32_t ref,unsigned slot,const char* alias,bool camera){CutsceneTrack t;t.actor_reference=ref;t.cast_slot=slot;t.alias=alias;t.camera=camera;scene.tracks.push_back(t);};
    track(210,0,"harry",false);track(209,1,"Cam",true);track(282,2,"Ron",false);track(295,4,"Crabbe",false);
    return scene;
}
void Runtime(){
    auto scene=Scene();
    auto& crabbe=scene.tracks[3];crabbe.speaking_actor=295;
    // Literal TALK: 3 s, talk animation, no voice.
    CharacterDraw guard;guard.actor_reference=295;guard.enabled=true;guard.clips["talk2"].duration=1;guard.clips["breathe"].duration=1;
    std::vector<CharacterDraw> actors{guard};
    Check(BeginLiteralCutsceneLine(scene,crabbe,"talk","Go back to the castle, first-year.",actors)&&crabbe.delay_seconds==3.0F&&
          crabbe.speaking&&actors[0].active_clip=="talk2"&&scene.spoken_lines==1,"literal line keeps pacing and animation");
    CutsceneTrack other=scene.tracks[2];
    Check(!BeginLiteralCutsceneLine(scene,other,"say","Go back to the castle, first-year.",actors)&&
          !BeginLiteralCutsceneLine(scene,other,"talk","121NevilleA3",actors)&&!BeginLiteralCutsceneLine(scene,other,"cue","a b",actors),
          "only TALK sentences take the literal path");
    // bPlayOnce=False replays; the class default plays once.
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    auto guard_scene=Actor(734,"HPBase.CutScene","CutScene1","CutScene");guard_scene.serialized_properties.push_back(Flag("bPlayOnce",false));
    census.actors.push_back(guard_scene);census.actors.push_back(Actor(895,"HPBase.CutScene","CutScene5","CutScene"));
    MapEventGraph graph;Check(graph.Load(census),"synthetic scene graph loads");
    Check(ReplayableChallengeScene(8,graph,734)&&!ReplayableChallengeScene(8,graph,895)&&!ReplayableChallengeScene(8,graph,1),"replay follows bPlayOnce");
    for(unsigned map:{3U,4U,5U})Check(!ReplayableChallengeScene(map,graph,734),"maps 3, 4 and 5 keep non-once scenes play-once");
    Check(graph.Touch(734)&&graph.Touch(734),"touch accepted twice");
    unsigned starts=0;for(const auto& e:graph.DrainEffects())starts+=e.kind==MapEventKind::cutscene_start&&e.actor_reference==734;
    Check(starts==2,"a non-once scene starts on every touch");
    Check(graph.Touch(895)&&graph.Touch(895),"play-once scene touch");
    starts=0;for(const auto& e:graph.DrainEffects())starts+=e.kind==MapEventKind::cutscene_start&&e.actor_reference==895;
    Check(starts==1,"a play-once scene starts once");
}
CollisionTriangle Tri(std::array<float,3> a,std::array<float,3> b,std::array<float,3> c){
    CollisionTriangle t;t.vertices={a,b,c};t.minimum=t.maximum=a;
    for(auto p:t.vertices)for(unsigned i=0;i<3;++i){t.minimum[i]=std::min(t.minimum[i],p[i]);t.maximum[i]=std::max(t.maximum[i],p[i]);}
    NormalizeVector(CrossVector(SubtractVector(b,a),SubtractVector(c,a)),&t.normal);return t;
}
void Fences(){
    std::vector<CollisionTriangle> wall;
    Check(AppendBlockAllCylinder({0,1,0},.8F,1.2F,wall)==kBlockAllSides*2,"cylinder side walls");
    Check(!AppendBlockAllCylinder({0,1,0},0,1,wall)&&!AppendBlockAllCylinder({0,1,0},1,-1,wall),"degenerate fences rejected");
    for(float a=0;a<kTau;a+=kTau/7){
        const std::array<float,3> from{3*std::cos(a),1,3*std::sin(a)},to{-std::cos(a),0,-std::sin(a)};
        const float hit=BasicRayDistance(wall,from,to);
        Check(hit>2.1F&&hit<2.25F,"fence stops a walk from every side");
    }
    Check(BasicRayDistance(wall,{3,2.5F,0},{-1,0,0})>10,"nothing above the fence");
    for(const auto& t:wall){
        const auto mid=ScaleVector(AddVector(AddVector(t.vertices[0],t.vertices[1]),t.vertices[2]),1.F/3);
        Check(t.normal[0]*mid[0]+t.normal[2]*mid[2]>0&&std::abs(t.normal[1])<.01F,"walls face outward and are vertical");
    }
    std::vector<CollisionTriangle> floor{Tri({-10,0,-10},{10,0,10},{10,0,-10}),Tri({-10,0,-10},{-10,0,10},{10,0,10})};
    floor.insert(floor.end(),wall.begin(),wall.end());float ground=-1;
    Check(FindPropGroundBelow(floor,{0,3,0},&ground)&&std::abs(ground)<.01F,"fences never become a floor");
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    auto fence=Actor(447,"Engine.BlockAll","BlockAll110","BlockAll");fence.collision_radius=80;fence.collision_height=128;
    fence.collision_radius_serialized=fence.collision_height_serialized=true;census.actors.push_back(fence);
    auto open=Actor(448,"Engine.BlockAll","BlockAll111","BlockAll");open.serialized_properties.push_back(Flag("bBlockPlayers",false));census.actors.push_back(open);
    census.actors.push_back(Actor(449,"Engine.Trigger","Trigger0","Silence"));
    std::vector<CollisionTriangle> out;unsigned count=0;
    Check(AppendBlockAllFences(census,{},0,out,&count)&&count==1&&out.size()==kBlockAllSides*2,"only blocking BlockAlls become fences");
    Check(UsesBlockAllFences(8)&&!UsesBlockAllFences(5),"triangle fences stay on HF2 and HF3");
    // Lev2_HogFront's 51 BlockAlls stop Harry too, as analytic volumes (no size caps).
    Check(UsesBlockVolumes(5)&&!UsesBlockVolumes(8),"map 5 closes its gates with block volumes, HF2 keeps its fences");
    // CT_Box BlockAll (HF2 BlockAll143): 12 x 128 half extents, yaw -8208.
    std::vector<CollisionTriangle> box;
    Check(AppendBlockAllBox({0,1,0},0,.5F,2,1,box)==kBlockAllBoxSides*2,"box side walls");
    Check(!AppendBlockAllBox({0,1,0},0,0,2,1,box),"degenerate box rejected");
    // Yaw 0: local X = (0,0,-1) half .5, local Y = (1,0,0) half 2.
    Check(std::abs(BasicRayDistance(box,{0,1,5},{0,0,-1})-4.5F)<.01F,"box thin side along X");
    Check(std::abs(BasicRayDistance(box,{5,1,0},{-1,0,0})-3.F)<.01F,"box long side along Y");
    Check(BasicRayDistance(box,{5,1,1},{-1,0,0})>10,"nothing beyond the thin extent");
    for(const auto& t:box)Check(t.normal[0]*(t.vertices[0][0]+t.vertices[1][0]+t.vertices[2][0])+t.normal[2]*(t.vertices[0][2]+t.vertices[1][2]+t.vertices[2][2])>0,"box walls face outward");
    auto wall_actor=Actor(450,"Engine.BlockAll","BlockAll143","BlockAll");wall_actor.collision_radius=12;wall_actor.collision_height=64;
    wall_actor.collision_radius_serialized=wall_actor.collision_height_serialized=true;
    {wand::Hp1ClassDefaultProperty t;t.name="CollideType";t.value={2};wall_actor.serialized_properties.push_back(t);}
    {wand::Hp1ClassDefaultProperty w;w.name="CollisionWidth";const float v=128;w.value.resize(4);std::memcpy(w.value.data(),&v,4);wall_actor.serialized_properties.push_back(w);}
    const auto shape=ReadBlockAllShape(wall_actor);
    Check(shape.box&&shape.radius==12&&shape.width==128&&shape.height==64,"CollideType/CollisionWidth read");
    census.actors.push_back(wall_actor);out.clear();unsigned boxes=0;
    Check(AppendBlockAllFences(census,{},0,out,&count,&boxes)&&count==2&&boxes==1&&out.size()==(kBlockAllSides+kBlockAllBoxSides)*2,"box BlockAll emits 4 walls");
}
void Patrol(){
    // main's grounds patrol reads PauseAnim/EventToSend on every grounds map.
    Check(grounds_profile::ReadsPatrolPauseFields(8)&&grounds_profile::ReadsPatrolPauseFields(5)&&!grounds_profile::ReadsPatrolPauseFields(3),"pause fields on every grounds map");
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    census.actors.push_back(Actor(10,"HarryPotter.Harry","Harry0",""));
    auto opening=Actor(11,"HPBase.CutScene","CutScene0","CutScene");opening.serialized_properties.push_back(Flag("bLevelLoadStarts",true));census.actors.push_back(opening);
    auto point=Actor(12,"Engine.PatrolPoint","PatrolPoint0","");
    point.serialized_properties.push_back(Name("PauseAnim","Clip"));point.serialized_properties.push_back(Name("EventToSend","Rustle"));
    census.actors.push_back(point);
    const std::vector<CollisionTriangle> floor{Tri({-10,-.5F,-10},{10,-.5F,10},{10,-.5F,-10}),Tri({-10,-.5F,-10},{-10,-.5F,10},{10,-.5F,10})};
    GroundsRuntime map5,hf2;
    Check(LoadGroundsMetadata(census,{},0,{},floor,map5,QuestMapCounts(8))&&map5.points.at(12).animation=="clip"&&map5.points.at(12).event=="rustle",
          "census Harry: PauseAnim and EventToSend");
    Check(LoadGroundsMetadata(census,{},0,{},floor,hf2,QuestMapCounts(8),10)&&hf2.points.at(12).animation=="clip"&&hf2.points.at(12).event=="rustle",
          "pause fields on: PauseAnim and EventToSend");
    // A pause clip the walker's mesh lacks: the cook check names it and the
    // runtime falls back to breathe instead of an out-of-range clip.
    CharacterDraw walker;walker.actor_reference=20;walker.enabled=true;walker.clips["breathe"].duration=1;walker.clips["walk"].duration=1;
    std::vector<CharacterDraw> cast{walker};
    GroundsWalker w;w.actor=20;w.first=w.target=12;w.active=true;w.walk="walk";hf2.walkers.push_back(w);
    Check(!CheckGroundsPauseClips(hf2,cast).empty(),"missing pause clip reported");
    MapEventGraph graph;
    hf2.points.at(12).position=cast[0].base_origin;hf2.points.at(12).event.clear();
    // statePatrolPointPause (and its PauseAnim) only runs for a point that pauses.
    hf2.points.at(12).wait=1.F;
    (void)AdvanceGrounds(hf2,cast,graph,floor,{100,100,100},1.F/90,false,0);
    Check(cast[0].active_clip=="breathe","missing pause clip falls back to breathe");
    cast[0].clips["clip"].duration=1;Check(CheckGroundsPauseClips(hf2,cast).empty(),"present pause clip accepted");
    // Main's grounds patrol loops PauseAnim only at a point that pauses (statePatrolPointPause).
    hf2.points.at(12).wait=1;hf2.walkers[0].target=12;hf2.walkers[0].active=true;hf2.walkers[0].wait=0;
    (void)AdvanceGrounds(hf2,cast,graph,floor,{100,100,100},1.F/90,false,0);
    Check(cast[0].active_clip=="clip","present pause clip plays");
}
// AttachTag riders that are not props (ParticleFX emitters, ambient loops) follow their mover.
void Riders(){
    WorldAudioRuntime w;w.enabled=true;w.attachments={{30,40}};
    w.static_emitters.push_back({30,0,{1,2,3},10,1,true});
    w.static_emitters.push_back({31,0,{5,5,5},10,1,true});
    world_fx::World fx;particle_fx::Emitter e;e.actor_reference=30;e.position={1,2,3};
    fx.emitters.push_back(e);fx.emitter_by_reference[30]=0;
    DoorDraw d;d.challenge=true;d.actor_reference=40;d.pivot={0,0,0};
    d.placement.pivot_scene=d.pivot;d.placement.meters_per_unit=.02F;
    d.motion.count=2;d.motion.keys[1].offset_unreal={0,-128,0};d.motion.seconds=4;(void)movers::Settle(d.motion,0);
    std::vector<DoorDraw> doors{d};
    FollowWorldRiders(fx,w,doors);
    Check(fx.emitters[0].position==std::array<float,3>{1,2,3},"rider rests with a closed mover");
    Check(movers::Start(doors[0].motion,true),"fountain mover starts");
    for(unsigned f=0;f<4*90+2;++f)(void)movers::Advance(doors[0].motion,1.F/90);
    FollowWorldRiders(fx,w,doors);
    const auto expected=MoverPoint(doors[0],{1,2,3});
    const auto moved=SubtractVector(fx.emitters[0].position,{1,2,3});
    Check(fx.emitters[0].position==expected&&std::abs(std::sqrt(DotVector(moved,moved))-2.56F)<.01F,"emitter follows the 128 uu mover offset");
    Check(w.static_emitters[0].position==expected,"attached ambient loop follows the mover");
    Check(w.static_emitters[1].position==std::array<float,3>{5,5,5},"unattached loop stays");
    WorldAudioRuntime off;off.attachments=w.attachments;FollowWorldRiders(fx,off,doors);
    Check(!off.riders_captured,"disabled world audio (shipped maps) leaves riders alone");
}
// Retail CutScene pacing: DeliverDialog/DoEmoteLine tails, CutTalking
// start/end clips, CutAnimating one-shots, HF2-only gates.
void Pacing(){
    using namespace cutscene_pacing;
    Check(grounds_profile::UsesRetailCutscenePacing(8)&&grounds_profile::UsesPropBlockers(8),"HF2 opts in");
    for(unsigned map:{0U,1U,2U,3U,4U,5U,10U})Check(!grounds_profile::UsesRetailCutscenePacing(map)&&!grounds_profile::UsesPropBlockers(map),"shipped maps and HF3 keep the port pacing");
    Check(LineTailSeconds("talk")==.5F&&LineTailSeconds("say")==.5F&&LineTailSeconds("emote")==1.25F,"DeliverDialog +0.5 s, DoEmoteLine +0.75 s more");
    CutsceneTrack track;track.actor_reference=305;track.retail_pacing=true;track.cut_speed=240*kMetersPerUnrealUnit;
    Check(std::abs(RetailMoveSeconds(track,4.8F)-1.F)<1e-4F,"Malfoy covers 240 uu per second");
    CutsceneTrack harry;Check(RetailMoveSeconds(harry,4.8F)==0,"unbound tracks keep the port speed");
    track.camera=true;Check(RetailMoveSeconds(track,4.8F)==0,"the camera keeps its speed");track.camera=false;
    CharacterDraw malfoy;malfoy.actor_reference=305;
    for(const auto* name:{"trans2talk","talk2","transfromtalk","breathe","snicker"})malfoy.clips[name].duration=.5F;
    std::vector<CharacterDraw> cast{malfoy};
    track.talk_clip="talk2";track.talk_start_clip="trans2talk";track.talk_end_clip="transfromtalk";track.speaking_actor=305;
    BeginRetailTalk(track,cast[0]);
    Check(cast[0].active_clip=="trans2talk"&&!cast[0].animation_loop&&track.talk_phase==TalkPhase::start,"TALK opens with CutTalkStartAnim");
    cast[0].animation_time=.2F;AdvanceRetailTalk(track,cast);Check(cast[0].active_clip=="trans2talk","start clip plays out");
    cast[0].animation_time=.5F;AdvanceRetailTalk(track,cast);
    Check(cast[0].active_clip=="talk2"&&cast[0].animation_loop&&track.talk_phase==TalkPhase::loop,"then loops CutTalkAnim");
    Check(EndRetailTalk(track,cast[0])&&cast[0].active_clip=="transfromtalk"&&track.talk_phase==TalkPhase::end,"line end plays CutTalkEndAnim");
    cast[0].animation_time=.5F;track.finished=true;AdvanceRetailTalk(track,cast);
    Check(cast[0].active_clip=="breathe"&&track.talk_phase==TalkPhase::none,"then the idle, even after the track finished");
    cast[0].active_clip="snicker";BeginRetailAnimate(track,cast[0]);cast[0].animation_time=.3F;AdvanceRetailTalk(track,cast);
    Check(cast[0].active_clip=="snicker"&&!cast[0].animation_loop,"ANIMATE plays once");
    cast[0].animation_time=.5F;AdvanceRetailTalk(track,cast);Check(cast[0].active_clip=="breathe","then CutIdle");
    cast[0].active_clip="snicker";BeginRetailAnimate(track,cast[0]);cast[0].active_clip="run";AdvanceRetailTalk(track,cast);
    Check(cast[0].active_clip=="run"&&track.talk_phase==TalkPhase::none,"a MoveTo replaces a one-shot");
    CutsceneTrack plain;CharacterDraw ron=malfoy;ron.active_clip="talk2";BeginRetailTalk(plain,ron);
    Check(ron.active_clip=="talk2"&&!EndRetailTalk(plain,ron),"unbound tracks keep the plain talk loop");
}
void Blockers(){
    std::vector<PropBlocker> bush{{1121,{0,1,0},1.F,2.2F}};
    LocomotionMove move;move.displacement={.2F,0,0};
    const std::array<float,3> outside{-1.4F,1,0};
    ResolvePropBlockers(bush,outside,&move);
    Check(move.displacement[0]==0&&move.blocked_substeps==1,"a bBlockPlayers prop stops a walk into it");
    move={};move.displacement={.1F,0,.3F};ResolvePropBlockers(bush,{-1.31F,1,0},&move);
    Check(move.displacement[2]==.3F&&move.displacement[0]==0,"and lets the player slide along it");
    move={};move.displacement={-.2F,0,0};ResolvePropBlockers(bush,outside,&move);Check(move.displacement[0]==-.2F&&!move.blocked_substeps,"walking away is free");
    move={};move.displacement={.2F,0,0};ResolvePropBlockers(bush,{-1.4F,5.F,0},&move);Check(move.displacement[0]==.2F,"nothing above the prop's height");
    move={};move.displacement={.2F,0,0};ResolvePropBlockers({},outside,&move);Check(move.displacement[0]==.2F,"no blockers, no change (other maps)");
    // Census: only HProps that serialize bBlockPlayers=True; bCollideActors=False wins.
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    auto dragon=Actor(1121,"HProps.DragonBushHalfway","DragonBushHalfway0","DragonBushHalfway");dragon.location_serialized=true;
    dragon.collision_radius=50;dragon.collision_height=110;dragon.collision_radius_serialized=dragon.collision_height_serialized=true;
    dragon.serialized_properties.push_back(Flag("bBlockPlayers",true));census.actors.push_back(dragon);
    auto ghost=dragon;ghost.actor_reference=1122;ghost.serialized_properties.push_back(Flag("bCollideActors",false));census.actors.push_back(ghost);
    auto flower=dragon;flower.actor_reference=1123;flower.serialized_properties.clear();census.actors.push_back(flower);
    auto crabbe=dragon;crabbe.actor_reference=304;crabbe.qualified_class_name="Hub2.H2Crabbe";census.actors.push_back(crabbe);
    const auto loaded=LoadPropBlockers(census,{},0,"no-such-root");
    Check(loaded.size()==1&&loaded[0].actor==1121&&std::abs(loaded[0].radius-1.F)<1e-4F&&std::abs(loaded[0].half_height-2.2F)<1e-4F,"DragonBushHalfway0 r50 h110 is the only blocker");
}
void OwnedPacing(const std::filesystem::path& root,const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,ChallengeRuntime challenge){
    const auto actor=[&](const char* name){return *std::ranges::find_if(census.actors,[&](const auto& a){return AsciiFold(a.object_name)==name;});};
    // Serialized GroundSpeeds and the class chain (Tut1Ron serializes none).
    Check(ActorGroundSpeed(root,actor("tut3malfoy0"))==240&&ActorGroundSpeed(root,actor("h2neville0"))==170&&ActorGroundSpeed(root,actor("h2crabbe0"))==200,"owned serialized GroundSpeeds");
    const float ron=ActorGroundSpeed(root,actor("tut1ron0"));
    Check(ron>0&&ron<2000,"owned Tut1Ron class-default GroundSpeed");
    // Cast draws carrying the owned Cut* clip names, as the cook bakes them.
    std::vector<CharacterDraw> cast;
    for(const auto* name:{"tut1ron0","tut3malfoy0","h2crabbe0","h2goyle0","h2neville0","h2crabbe1","cuthagridclippers0"}){
        const auto& a=actor(name);CharacterDraw d;d.actor_reference=a.actor_reference;d.clips["breathe"].duration=1;
        for(const auto* key:{"cutwalkanim","cuttalkanim","cuttalkstartanim","cuttalkendanim","cutidleanim"})
            if(const auto clip=GroundsClip(SerializedName(a,key));!clip.empty())d.clips[clip].duration=.5F;
        cast.push_back(d);
    }
    BindGroundsScripts(challenge,census);
    const auto bound=BindHogFront2CutscenePacing(challenge,census,root,hogfront2::kHarryActor,cast);
    // CutScene0 Hagrid, CutScene1 Crabbe guard, CutScene5 Ron/Malfoy/Crabbe/Goyle/Neville.
    Check(bound.speeds==7&&bound.talk_starts==5&&bound.talk_ends==5,"owned pacing binds every non-Harry cast track");
    const auto& cs5=challenge.scenes.at(895);
    const auto track=[&](std::int32_t ref)->const CutsceneTrack&{return *std::ranges::find(cs5.tracks,ref,&CutsceneTrack::actor_reference);};
    Check(std::abs(track(305).cut_speed-4.8F)<1e-4F&&track(305).talk_start_clip=="trans2talk"&&track(305).talk_end_clip=="transfromtalk","owned Malfoy pacing");
    Check(track(hogfront2::kHarryActor).retail_pacing&&track(hogfront2::kHarryActor).cut_speed==0,"Harry keeps the comfort speed");
    const auto& guard=*std::ranges::find(challenge.scenes.at(734).tracks,hogfront2::kCrabbeGuardActor,&CutsceneTrack::actor_reference);
    Check(guard.talk_start_clip.empty()&&guard.talk_end_clip.empty(),"H2Crabbe1's Talk/Talk/Talk has no transition");
    // Bean reachability and the start are not inside a blocker.
    const float yaw=start.rotation_units[1]*kTau/65536;
    const auto blockers=LoadPropBlockers(census,start,yaw,root);
    const auto dragon=std::ranges::find(blockers,actor("dragonbushhalfway0").actor_reference,&PropBlocker::actor);
    Check(dragon!=blockers.end()&&std::abs(dragon->radius-1.F)<1e-4F,"owned dragon bush blocks the player");
    Check(PropBlockerPenalty(blockers,{0,kPlayerCapsuleHalfHeightMeters,0})==0,"PlayerStart is clear");
    unsigned beans=0,inside=0;
    for(const auto& a:census.actors)if(AsciiFold(a.qualified_class_name).ends_with("bean")){++beans;
        auto p=ActorLocalPosition(a,start,yaw);if(PropBlockerPenalty(blockers,p)>0)++inside;}
    Check(beans==hogfront2::kPlacedBeans&&inside==0,"no placed bean sits inside a blocking prop");
    std::cout<<"HOGFRONT2_PACING=PASS tracks="<<bound.tracks<<" speeds="<<bound.speeds<<" ron_ground_speed="<<ron
        <<" talk_start="<<bound.talk_starts<<" blockers="<<blockers.size()<<'\n';
}
void Owned(const std::filesystem::path& root){
    const auto package=root/"Maps/Lev2_HogFront_2.unr";
    const auto census=wand::inspect_hp1_actor_visuals(package);
    const auto error=CheckHogFront2Census(census);
    if(!error.empty())throw std::runtime_error("owned HF2 census: "+error);
    hpvr_hp1_player_start_report start{};
    Check(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)==0,"owned HF2 player start");
    std::vector<CollisionTriangle> fences;unsigned count=0;
    unsigned boxes=0;
    Check(AppendBlockAllFences(census,start,start.rotation_units[1]*kTau/65536,fences,&count,&boxes)&&count==hogfront2::kBlockAllFences&&boxes==hogfront2::kBlockAllBoxFences,"owned HF2 fences");
    ChallengeRuntime challenge;
    Check(LoadChallengeMetadata(census,start,start.rotation_units[1]*kTau/65536,challenge,QuestMapCounts(8).challenge_scenes,true),"owned HF2 scenes");
    Check(ReplayableChallengeScene(8,challenge.graph,734)&&!ReplayableChallengeScene(8,challenge.graph,895),"owned replay flags");
    FrontAssets assets;
    Check(LoadFrontAssets(root,&assets,kHogwartsFront2MapId),"owned HF2 frontend assets load (literal TALK no longer throws)");
    Check(GameplayDialogueIndex(assets,"bushes_rustle").has_value(),"owned rustle preloaded");
    // Every GameplayDialogueIndex lookup LoadFromOwnedData rejects on for a grounds-runtime map.
    for(const auto* sound:{"pickup_wizardcard2","wizardcard_rotate","pickup_star","pickup11"})
        if(!GameplayDialogueIndex(assets,sound))throw std::runtime_error(std::string("owned HF2 required load sound missing: ")+sound);
    for(const auto* line:{"121hagridb1","121nevillea3","121rona5","125dracomalfoy_intro4","116crabbe1","116goyle1"})
        Check(assets.dialogue_aliases.contains(line),"owned HF2 cutscene voice preloaded");
    {   // ParticleFX0 'Fountainwater' (and its AMB_fountain loop) ride AttachMover0 when Alohomora opens the fountain.
        const float yaw=start.rotation_units[1]*kTau/65536;
        WorldAudioRuntime w;Check(LoadWorldAudio(root,package,census,start,yaw,w),"owned HF2 world audio");
        world_fx::World fx;LoadSceneWorldFx(fx,root,census,start,yaw);
        const auto* mover=&*std::ranges::find_if(census.actors,[](const auto& a){return AsciiFold(a.object_name)=="attachmover0";});
        const auto* water=&*std::ranges::find_if(census.actors,[](const auto& a){return AsciiFold(a.object_name)=="particlefx0";});
        Check(AsciiFold(mover->tag)=="fountain1"&&AsciiFold(water->tag)=="fountainwater","owned fountain actors");
        Check(w.attachments.contains(water->actor_reference)&&w.attachments.at(water->actor_reference)==mover->actor_reference,"owned water attached to AttachMover0");
        Check(fx.emitter_by_reference.contains(water->actor_reference),"owned fountain emitter loaded");
        Check(std::ranges::any_of(w.static_emitters,[&](const auto& e){return e.actor_reference==water->actor_reference;}),"owned AMB_fountain emitter");
        auto graph=challenge.graph;Check(graph.Dispatch("fountain1"),"owned fountain1 dispatch");
        const auto effects=graph.DrainEffects();
        Check(std::ranges::any_of(effects,[&](const auto& e){return e.actor_reference==mover->actor_reference&&e.kind==MapEventKind::mover_trigger;}),"owned fountain1 triggers AttachMover0");
        DoorDraw d;d.challenge=true;d.actor_reference=mover->actor_reference;d.pivot=ActorLocalPosition(*mover,start,yaw);
        d.placement.pivot_scene=d.pivot;d.placement.player_yaw=yaw;d.placement.meters_per_unit=kMetersPerUnrealUnit;
        for(unsigned i=0;i<3;++i)d.placement.base_rotation_units[i]=float(mover->rotation_units[i]);
        d.motion.count=2;float move_time=1;
        for(const auto& prop:mover->serialized_properties){
            const auto name=AsciiFold(prop.name);const auto k=static_cast<std::size_t>(std::max<std::int64_t>(0,prop.array_index));
            if(name=="keypos"&&k<16&&prop.value.size()==12)std::memcpy(d.motion.keys[k].offset_unreal.data(),prop.value.data(),12);
            if(name=="movetime"&&prop.value.size()==4)std::memcpy(&move_time,prop.value.data(),4);
        }
        Check(d.motion.keys[1].offset_unreal==std::array<float,3>{0,-128,0}&&std::abs(move_time-4)<.01F,"owned AttachMover0 KeyPos[1] and MoveTime");
        d.motion.seconds=move_time;(void)movers::Settle(d.motion,0);
        std::vector<DoorDraw> doors{d};
        const auto rest=fx.emitters[fx.emitter_by_reference.at(water->actor_reference)].position;
        const auto audio_before=w.static_emitters;
        FollowWorldRiders(fx,w,doors);(void)movers::Start(doors[0].motion,true);
        for(unsigned f=0;f<4*90+2;++f)(void)movers::Advance(doors[0].motion,1.F/90);
        FollowWorldRiders(fx,w,doors);
        const auto now=fx.emitters[fx.emitter_by_reference.at(water->actor_reference)].position;
        const auto delta=SubtractVector(now,rest);
        Check(now==MoverPoint(doors[0],rest)&&std::abs(std::sqrt(DotVector(delta,delta))-128*kMetersPerUnrealUnit)<.01F,"owned fountain spray follows AttachMover0");
        for(std::size_t i=0;i<w.static_emitters.size();++i)if(w.static_emitters[i].actor_reference==water->actor_reference){
            const auto a=SubtractVector(SubtractVector(w.static_emitters[i].position,audio_before[i].position),delta);
            Check(DotVector(a,a)<1e-4F,"owned AMB_fountain follows the spray");
        }
        std::cout<<"HOGFRONT2_FOUNTAIN=PASS moved_m="<<std::sqrt(DotVector(delta,delta))<<'\n';
    }
    std::cout<<"HOGFRONT2_OWNED=PASS fences="<<count<<" boxes="<<boxes<<" scenes="<<challenge.scenes.size()<<" voices="<<assets.dialogue_aliases.size()<<'\n';
    OwnedPacing(root,census,start,challenge);
}
}
int main(int argc,char** argv){try{
    Profile();Dialogue();Exit();Runtime();Fences();Patrol();Riders();Pacing();Blockers();
    if(argc==2)Owned(argv[1]);else Check(argc==1,"usage: test [owned-data-root]");
    std::cout<<"HOGFRONT2_TESTS=PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
