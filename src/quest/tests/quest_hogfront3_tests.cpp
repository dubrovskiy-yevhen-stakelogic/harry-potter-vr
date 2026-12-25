// Lev2_HogFront_3 story-walk profile, dead-cutscene analysis,
// Emotes[] resolution and patrol pause behaviour. With an owned install root as
// argv[1], the same checks run against the player's Maps/Lev2_HogFront_3.unr.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include "hpvr/quest_dialogue.h"
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace wand=hpvr::wand;
namespace {
unsigned checks=0;
void check(bool value,const std::string& why){++checks;if(!value)throw std::runtime_error(why);}

wand::Hp1ClassDefaultProperty Text(std::string name,std::string text,std::int64_t index=-1){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(name);p.text_value=std::move(text);p.text_value_serialized=true;p.array_index=index;return p;
}
wand::Hp1ClassDefaultProperty Cast(std::int64_t index,std::int32_t object,std::string alias){
    auto p=Text("cast",std::move(alias),index);p.object_reference=object;p.object_reference_serialized=true;return p;
}
wand::Hp1ClassDefaultProperty Flag(std::string name,bool value){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(name);p.boolean_value=value;p.boolean_value_serialized=true;return p;
}
wand::Hp1ClassDefaultProperty Real(std::string name,float value){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(name);p.value.resize(4);std::memcpy(p.value.data(),&value,4);return p;
}
wand::Hp1ClassDefaultProperty Object(std::string name,std::int32_t object){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(name);p.object_reference=object;p.object_reference_serialized=true;return p;
}
wand::Hp1ClassDefaultProperty KeyRotYaw(std::int32_t yaw){
    wand::Hp1ClassDefaultProperty p;p.name="KeyRot";p.array_index=1;p.value.resize(12);std::memcpy(p.value.data()+4,&yaw,4);return p;
}
wand::Hp1ClassDefaultProperty EmoteEntry(std::int64_t index,std::string name,std::string start,std::string loop,std::string stop){
    auto p=Text("Emotes",std::move(name),index);p.structure_name="Emote";p.emote=wand::Hp1EmoteEntry{std::move(start),std::move(loop),std::move(stop)};return p;
}
wand::Hp1ActorVisual Actor(std::int32_t ref,std::string cls,std::string name,std::array<float,3> at={}){
    wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=std::move(cls);a.object_name=std::move(name);
    a.location_unreal={at[0],at[1],at[2]};a.location_serialized=true;return a;
}
void Script(wand::Hp1ActorVisual& a,int track,std::vector<std::pair<std::int64_t,std::string>> lines){
    for(auto& [index,line]:lines)a.serialized_properties.push_back(Text("Cast"+std::to_string(track)+"Script",line,index));
}

// A compact census with the same shape as the retail map.
wand::Hp1ActorVisualCensus Census(){
    wand::Hp1ActorVisualCensus c;c.status=wand::Hp1ProfileStatus::ok;
    c.actors.push_back(Actor(244,"HarryPotter.Harry","harry0",{1199,-126,-91}));
    c.actors.push_back(Actor(257,"HarryPotter.PotCam","potcam1"));
    c.actors.push_back(Actor(717,"Engine.PlayerStart","PlayerStart1",{-488,1384,36}));
    c.actors.push_back(Actor(348,"Hub2.H2Neville","H2Neville0"));
    auto mcg=Actor(391,"Tut1.Tut1McGonagall","Tut1McGonagall0");mcg.serialized_properties.push_back(EmoteEntry(0,"TALKNEG","None","talk_neg","None"));
    for(auto& p:mcg.serialized_properties)if(p.emote){p.emote->start_anim.clear();p.emote->stop_anim.clear();}
    c.actors.push_back(mcg);
    c.actors.push_back(Actor(426,"Hub2.H2Crabbe","H2Crabbe1"));
    auto prefect=Actor(1210,"Hub2.CutSlytherin","CutSlytherin2");
    prefect.serialized_properties.push_back(Flag("bFollowPatrolPoints",true));
    prefect.serialized_properties.push_back(Text("firstPatrolPointObjectName","PatrolPoint4"));
    prefect.serialized_properties.push_back(EmoteEntry(0,"standard","trans2talk1","talk1","transfromtalk1"));
    prefect.serialized_properties.push_back(EmoteEntry(1,"Talk2","trans2talk2","talk2","transfromtalk2"));
    c.actors.push_back(prefect);
    const auto point=[&](std::int32_t ref,std::string name,std::string next,float pause,std::int32_t yaw){
        auto p=Actor(ref,"Engine.PatrolPoint",std::move(name));p.rotation_units={0,yaw,0};
        p.serialized_properties.push_back(Text("NextPatrol_ObjectName",std::move(next)));
        p.serialized_properties.push_back(Real("pausetime",pause));
        p.serialized_properties.push_back(Flag("bUseLookDir",true));
        p.serialized_properties.push_back(Text("PauseAnim","lookaround"));
        c.actors.push_back(p);
    };
    point(183,"PatrolPoint4","PatrolPoint6",3,0);point(252,"PatrolPoint6","PatrolPoint7",7,33928);point(254,"PatrolPoint7","PatrolPoint4",7,32096);
    for(auto [ref,yaw]:{std::pair{1273,16384},std::pair{1274,-16384}}){
        auto m=Actor(ref,"Engine.Mover","Mover"+std::to_string(ref));m.tag="chasegate";
        m.serialized_properties.push_back(Real("MoveTime",2));m.serialized_properties.push_back(KeyRotYaw(yaw));
        m.serialized_properties.push_back(Object("ClosingSound",-126));m.serialized_properties.push_back(Object("ClosedSound",-117));
        c.actors.push_back(m);
    }
    auto mu=Actor(1266,"Engine.Trigger","Trigger29");mu.event="MU1";c.actors.push_back(mu);
    auto cs1=Actor(635,"HPBase.CutScene","CutScene1");
    cs1.serialized_properties.push_back(Flag("bLevelLoadStarts",true));cs1.serialized_properties.push_back(Flag("bTouchStarts",false));
    for(auto [i,ref,alias]:{std::tuple{0,244,"Harry"},std::tuple{1,257,"Cam"},std::tuple{2,348,"Neville"},std::tuple{3,391,"McGonagall"}})
        cs1.serialized_properties.push_back(Cast(i,ref,alias));
    Script(cs1,0,{{0,"Capture"},{1,"Moveto HPpath1"},{2,"Moveto HPLOC"},{4,"Cue NevTalk"},{5,"Waitfor GIVEREM"},{6,"Animate pourpotion"},
        {8,"Waitfor HarryFaceMe"},{9,"NONE Turnto x"},{10,"Waitfor NevDone"},{12,"Waitfor McGonTalk"},{13,"Say 121McGonogal1"},
        {14,"Cue DoneTalkWalk"},{15,"Waitfor CutEnd"},{16,"Release"}});
    Script(cs1,1,{{0,"FadeIn 1.0"},{1,"Capture"},{3,"Waitfor NevDone"},{4,"Teleport McGonCam"},{6,"Waitfor CutEnd"},{7,"Release"}});
    Script(cs1,2,{{0,"Moveto NevLoc"},{1,"Waitfor NevTalk"},{2,"Talk 121NevilleB1"},{3,"Cue GiveRem"},{4,"Animate takefrom"},
        {5,"Talk 121NevilleB4"},{6,"Cue HarryFaceMe"},{7,"Talk 121NevilleB3"},{8,"Cue NevDone"}});
    Script(cs1,3,{{0,"Waitfor HarryFaceMe"},{1,"Teleport McGonTelIn"},{2,"Waitfor NevDone"},{3,"Cue McGonTalk"},{4,"Waitfor DoneTalkWalk"},
        {5,"Emote (TalkNEG)<121McGonogal2>"},{6,"Talk 121McGonogal3"},{7,"Talk mcgonagall_new_1"},{8,"Talk mcgonagall_new_2"},{10,"Cue CutEnd"}});
    c.actors.push_back(cs1);
    auto cs2=Actor(1265,"HPBase.CutScene","CutScene2");cs2.collision_radius=125;
    cs2.serialized_properties.push_back(Cast(0,0,"Harry"));cs2.serialized_properties.push_back(Cast(1,0,"PotCam1"));
    cs2.serialized_properties.push_back(Cast(2,426,"Actor0"));cs2.serialized_properties.push_back(Cast(3,0,"Actor1"));
    Script(cs2,0,{{0,"capture"},{1,"moveto HarryPos0"},{2,"cue Actor0Start"},{9,"waitfor Actor0Done"},{11,"release"}});
    Script(cs2,1,{{10,"capture"},{15,"Waitfor Actor0Done"},{19,"Release"}});
    Script(cs2,2,{{1,"Waitfor Actor0Start"},{3,"Face Harry"},{7,"Talk Where do you think you\xe2\x80\x99re going?  First-years aren\xe2\x80\x99t allowed."},
        {15,"Talk Malfoy said you made the team."},{22,"Cue Actor0Done"}});
    c.actors.push_back(cs2);
    auto cs3=Actor(707,"HPBase.CutScene","CutScene3");cs3.collision_radius=250;
    cs3.serialized_properties.push_back(Cast(0,244,"Harry"));cs3.serialized_properties.push_back(Cast(1,257,"Cam"));
    Script(cs3,0,{{0,"Capture"},{1,"Moveto HpLOC"},{2,"Waitfor CutEnd"},{3,"Release"}});
    Script(cs3,1,{{0,"Capture"},{1,"Preface Target"},{2,"Sleep 0.8"},{7,"Changelevel lev2_fire2.unr"},{8,"Release"}});
    c.actors.push_back(cs3);
    return c;
}

void ReachabilityTests(){
    using cutscene::TrackScript;
    std::vector<TrackScript> dead(3);
    dead[2].bound=true;dead[2].commands={"","Waitfor Actor0Start","","Face Harry","Talk literal","Cue Actor0Done"};
    dead[0].commands={"capture","cue Actor0Start"};
    auto r=cutscene::Analyze(dead);
    check(r.live_until[0]==0&&r.live_until[1]==0,"unbound cast slots run nothing (handleCast actorName==None)");
    check(r.live_until[2]==1&&!r.Live(2,4)&&r.Live(2,0),"bound track blocks at a WAITFOR only dead tracks would cue");
    check(!r.cues.contains("actor0start")&&!r.AllLive(dead),"dead track cues are not reachable");
    dead[0].bound=true;r=cutscene::Analyze(dead);
    check(r.AllLive(dead)&&r.Live(2,4),"binding Harry revives the guard lines (HF2 behaviour)");

    std::vector<TrackScript> chain(2);
    chain[0].bound=chain[1].bound=true;
    chain[0].commands={"Waitfor B","Cue C","Waitfor D"};
    chain[1].commands={"Cue b","Waitfor c","Cue D","Talk x"};
    r=cutscene::Analyze(chain);
    check(r.AllLive(chain),"cue names fold case and resolve across passes");

    std::vector<TrackScript> trailing(1);trailing[0].bound=true;trailing[0].commands={"Talk 1","Waitfor never",""};
    r=cutscene::Analyze(trailing);
    check(r.AllLive(trailing),"a final WAITFOR with nothing after it hides no lines");

    std::vector<TrackScript> exit(2);exit[0].bound=exit[1].bound=true;
    exit[0].commands={"Waitfor CutEnd","Talk after"};exit[1].commands={"Sleep 0.8","Changelevel lev2_fire2.unr"};
    r=cutscene::Analyze(exit);
    check(r.Live(0,1),"CHANGELEVEL counts as CutEnd, matching the port's interpreter");

    check(cutscene::ScriptTrackIndex("Cast2Script")==2&&cutscene::ScriptTrackIndex("cast9script")==9&&
          cutscene::ScriptTrackIndex("CastScript")==-1&&cutscene::ScriptTrackIndex("cast")==-1,"script property names");
    check(cutscene::TracksFromActor(Actor(1,"Engine.Trigger","t")).empty(),"non-cutscene actors have no tracks");
}

void EmoteTests(){
    const auto line=emotes::ParseEmoteLine("Emote (TalkNEG)<121McGonogal2>");
    check(line.name=="talkneg"&&line.line=="121mcgonogal2","EMOTE argument splits name and dialogue id");
    const auto bump=emotes::ParseEmoteLine("(standard) <prefect_new_22>");
    check(bump.name=="standard"&&bump.line=="prefect_new_22","bump line emote");
    check(emotes::ParseEmoteLine("Talk 121NevilleB1").name.empty(),"plain talk has no emote");
    auto census=Census();
    const auto& mcg=*std::ranges::find(census.actors,391,&wand::Hp1ActorVisual::actor_reference);
    const auto table=emotes::CollectEmotes(mcg);
    check(table.size()==1&&emotes::TalkClip(table,"TalkNEG")=="talk_neg","TALKNEG resolves through Emotes[] to talk_neg");
    check(emotes::TalkClip(table,"talk2")=="talk2","unknown emote names fall back to the literal clip");
    const emotes::Emote start_only{"wave","wave_in","",""};
    check(emotes::TalkClip({start_only},"Wave")=="wave_in","no LoopAnim uses StartAnim");
}

void ProfileTests(){
    check(hogfront3::NormalizeTravelStem("lev2_fire2.unr")=="lev2_fire2","changelevel .unr suffix");
    check(hogfront3::NormalizeTravelStem("  Maps/Lev2_Fire2.unr?Game=x")=="lev2_fire2","path, case and options");
    check(hogfront3::NormalizeTravelStem("lev3_intro")=="lev3_intro"&&hogfront3::NormalizeTravelStem("").empty(),"bare stems");
    check(hogfront3::UsePlacedHarrySpawn({1199,-126,-91},{-488,1384,36}),"HF3 PlayerStart is stale (2264 uu)");
    check(!hogfront3::UsePlacedHarrySpawn({-420,1408,23},{-488,1384,36}),"HF2 PlayerStart stays authoritative (74 uu)");

    const auto p=hogfront3::Inspect(Census());
    check(p.valid,"synthetic profile: "+p.error);
    check(p.harry==244&&p.spawn_from_placed_harry,"Harry is census-derived and spawn uses the placed pawn");
    check(p.opening.name=="cutscene1"&&p.opening.play_on_load&&!p.opening.touch,"CutScene1 plays on load, not on touch");
    check(p.exit.name=="cutscene3"&&p.exit.touch&&p.exit_stem==hogfront3::kNextStem,"CutScene3 exits to lev2_fire2");
    check(p.dead_guard.name=="cutscene2"&&!p.dead_guard.reachability.Live(2,7)&&!p.dead_guard.reachability.Live(2,15),
        "CutScene2 Crabbe literals are unreachable");
    check(p.prefect_loop.size()==3&&p.prefect_loop[0].name=="patrolpoint4"&&p.prefect_loop[1].name=="patrolpoint6"&&
          p.prefect_loop[2].name=="patrolpoint7"&&p.prefect_loop[2].next=="patrolpoint4","prefect loop order PP4 PP6 PP7");
    check(p.prefect_loop[0].pause_seconds==3&&p.prefect_loop[1].pause_seconds==7&&p.prefect_loop[1].pause_anim=="lookaround"&&
          p.prefect_loop[1].use_look_dir&&p.prefect_loop[1].look_yaw_units==33928,"PauseAnim, pausetime and bUseLookDir");
    check(emotes::TalkClip(p.prefect_emotes,"standard")=="talk1"&&emotes::TalkClip(p.prefect_emotes,"talk2")=="talk2","prefect bump emotes");
    check(p.chasegate.size()==2&&std::ranges::all_of(p.chasegate,[](const auto& g){return g.SilentFirstOpen()&&g.closing_sound&&g.move_seconds==2;}),
        "chasegate's single open is silent; only closing sounds are authored");
    check(p.chasegate[0].open_yaw_units==16384&&p.chasegate[1].open_yaw_units==-16384,"Mover14 +16384, Mover13 -16384");
    check(p.music_event_tag=="mu1","Fireseeds music trigger");

    auto broken=Census();
    for(auto& a:broken.actors)if(a.object_name=="CutScene3")for(auto& prop:a.serialized_properties)
        if(prop.text_value.starts_with("Changelevel"))prop.text_value="Changelevel lev2_hogfront.unr";
    const auto wrong=hogfront3::Inspect(broken);
    check(!wrong.valid&&wrong.exit_stem=="lev2_hogfront","an exit to another map is rejected");
    auto no_emote=Census();
    for(auto& a:no_emote.actors)if(a.actor_reference==391)a.serialized_properties.clear();
    check(!hogfront3::Inspect(no_emote).valid,"McGonagall without TALKNEG is rejected");
}

std::vector<CollisionTriangle> Floor(){
    std::vector<CollisionTriangle> floor;
    CollisionTriangle t1,t2;t1.vertices={{{-10,0,-10},{10,0,10},{10,0,-10}}};t2.vertices={{{-10,0,-10},{-10,0,10},{10,0,10}}};
    for(auto* t:{&t1,&t2}){t->minimum=t->maximum=t->vertices[0];
        for(auto v:t->vertices)for(unsigned i=0;i<3;++i){t->minimum[i]=std::min(t->minimum[i],v[i]);t->maximum[i]=std::max(t->maximum[i],v[i]);}
        NormalizeVector(CrossVector(SubtractVector(t->vertices[1],t->vertices[0]),SubtractVector(t->vertices[2],t->vertices[0])),&t->normal);
        floor.push_back(*t);}
    return floor;
}
// A floor plus a narrow wall across z=1 that clips the direct line
// x=0 (a gate leaf / fence end, like BlockAll37 beside HF3's PP4).
std::vector<CollisionTriangle> FloorWithPost(){
    auto world=Floor();
    const std::array<std::array<float,3>,4> q{{{-.5F,0,1},{.1F,0,1},{.1F,2,1},{-.5F,2,1}}};
    for(const auto& tri:std::array<std::array<int,3>,4>{{{0,1,2},{0,2,3},{2,1,0},{3,2,0}}}){
        CollisionTriangle t;t.vertices={q[tri[0]],q[tri[1]],q[tri[2]]};t.minimum=t.maximum=t.vertices[0];
        for(auto v:t.vertices)for(unsigned i=0;i<3;++i){t.minimum[i]=std::min(t.minimum[i],v[i]);t.maximum[i]=std::max(t.maximum[i],v[i]);}
        NormalizeVector(CrossVector(SubtractVector(t.vertices[1],t.vertices[0]),SubtractVector(t.vertices[2],t.vertices[0])),&t.normal);
        world.push_back(t);
    }
    return world;
}
// New-game spawn at the placed harry0: player forward (-sin yaw, -cos yaw)
// equals the actor's local facing; captured-Harry triggers fire once on entry.
void SpawnAndTriggerTests(){
    for(float start_yaw:{0.F,.7F,-2.4F})for(std::int32_t units:{0,16384,23044,-16384}){
        hogfront3::Profile p;p.harry=244;p.spawn_from_placed_harry=true;p.harry_yaw_units=units;
        CharacterDraw harry;harry.actor_reference=244;harry.base_origin={3,1,-4};
        const auto spawn=PlacedHarrySpawn(p,{harry},start_yaw);
        const float r=static_cast<float>(units)*kTau/65536.0F;
        check(spawn.valid&&spawn.feet==harry.base_origin&&std::abs(-std::sin(spawn.yaw)-std::sin(r-start_yaw))<1e-4F&&
            std::abs(-std::cos(spawn.yaw)+std::cos(r-start_yaw))<1e-4F,"spawn faces harry0's Rotation.Yaw");
        p.spawn_from_placed_harry=false;check(!PlacedHarrySpawn(p,{harry},start_yaw).valid,"PlayerStart maps keep the origin spawn");
    }
    ChallengeRuntime c;ChallengeSpatial gate;gate.reference=7;gate.position={0,0,2};gate.radius=1;gate.height=1;c.spatial.push_back(gate);
    ChallengeSpatial book=gate;book.reference=8;book.checkpoint=true;c.spatial.push_back(book);
    ChallengeSpatial gnome=gate;gnome.reference=9;gnome.proximity_class="hub2.gnome";c.spatial.push_back(gnome);
    std::vector<std::int32_t> touched;
    for(float z=0;z<=2;z+=.1F)(void)TouchCapturedHarryTriggers(c,{0,kPlayerCapsuleHalfHeightMeters,z},&touched);
    check(touched==std::vector<std::int32_t>{7},"captured Harry touches a player trigger once, never a book or a class trigger");
}
// The walker slide and the bUseLookDir snap are row-10 only: a shipped-map-5 walker
// (slide_blocked=false) still freezes in breathe at a blocker and turns to lookdir.
void SlideGateTests(){
    const auto world=FloorWithPost();
    for(const bool slide:{false,true}){
        GroundsRuntime s;s.slide_blocked=slide;GroundsWalker w;w.actor=1210;w.first=w.target=1;w.active=true;w.speed=1;w.walk="walk";
        // A pause point 15 cm in front of the wall (HF3 PP7): blocked within the walker radius.
        s.walkers.push_back(w);s.points[1]={1,0,{0,0,.85F},5,"","lookaround"};s.points[1].use_look=true;s.points[1].look_yaw=1.25F;
        CharacterDraw walker;walker.actor_reference=1210;walker.enabled=true;
        for(const auto* clip:{"breathe","walk","lookaround"})walker.clips[clip].duration=1;
        std::vector<CharacterDraw> actors{walker};MapEventGraph graph;
        for(unsigned f=0;f<90*8;++f)(void)AdvanceGrounds(s,actors,graph,world,{8,2,8},1/90.F,false,0);
        const auto at=AddVector(actors[0].base_origin,actors[0].cutscene_offset);
        if(slide)check(actors[0].active_clip=="lookaround"&&std::abs(actors[0].yaw-1.25F)<1e-5F,"HF3 walker steps in beside a wall and snaps to lookdir");
        else check(at[2]<.8F&&actors[0].active_clip=="breathe"&&s.walkers[0].target==1,"map-5 walker still freezes in breathe at a blocker");
    }
    GroundsRuntime s;GroundsWalker w;w.actor=1210;w.first=w.target=1;w.active=true;w.speed=1;w.walk="walk";
    s.walkers.push_back(w);s.points[1]={1,0,{0,0,.5F},5,"","lookaround"};s.points[1].use_look=true;s.points[1].look_yaw=1.25F;
    CharacterDraw walker;walker.actor_reference=1210;walker.enabled=true;
    for(const auto* clip:{"breathe","walk","lookaround"})walker.clips[clip].duration=1;
    std::vector<CharacterDraw> actors{walker};MapEventGraph graph;
    for(unsigned f=0;f<90;++f)(void)AdvanceGrounds(s,actors,graph,Floor(),{8,2,8},1/90.F,false,0);
    check(actors[0].active_clip=="lookaround"&&actors[0].desired_yaw==1.25F&&std::abs(actors[0].yaw-1.25F)>1e-3F,
        "map-5 bUseLookDir pause turns (desired_yaw) instead of snapping");
}

// A pause point whose Rotation.Yaw equals the Unreal heading the walker just
// walked along must leave the walker facing the same way (walker convention).
void LookDirectionTests(){
    const auto floor=Floor();
    for(float start_yaw:{0.F,.7F,-2.4F})for(std::int32_t units:{0,16384,-16384,32096,33928,8000}){
        hpvr_hp1_player_start_report start{};
        const float t=static_cast<float>(units)*kTau/65536.0F;
        auto from=Actor(1,"Engine.PatrolPoint","a",{0,0,0});
        auto to=Actor(2,"Engine.PatrolPoint","b",{200*std::cos(t),200*std::sin(t),0});
        GroundsRuntime s;s.slide_blocked=true;GroundsWalker w;w.actor=1210;w.first=w.target=2;w.active=true;w.speed=1;w.walk="walk";s.walkers.push_back(w);
        GroundsPatrolPoint b{2,0,ActorLocalPosition(to,start,start_yaw),5,"","lookaround"};b.use_look=true;b.look_yaw=GroundsLookYaw(units,start_yaw);
        s.points[2]=b;
        CharacterDraw prefect;prefect.actor_reference=1210;prefect.enabled=true;prefect.base_origin=ActorLocalPosition(from,start,start_yaw);
        for(const auto* clip:{"breathe","walk","lookaround"})prefect.clips[clip].duration=1;
        std::vector<CharacterDraw> actors{prefect};MapEventGraph graph;
        float walking=0;bool arrived=false;
        for(unsigned f=0;f<1200&&!arrived;++f){
            (void)AdvanceGrounds(s,actors,graph,floor,{8,2,8},1/90.F,false,0);
            if(actors[0].active_clip=="walk")walking=actors[0].yaw;
            arrived=actors[0].active_clip=="lookaround";
        }
        check(arrived,"walker reaches the look point");
        check(std::abs(std::remainder(actors[0].yaw-walking,kTau))<1e-3F,
            "bUseLookDir heading matches the walker heading for Rotation.Yaw="+std::to_string(units));
    }
    // PP6/PP7 face roughly back along -X (Unreal), i.e. opposite to Rotation.Yaw=0.
    check(std::abs(std::remainder(GroundsLookYaw(32768,0)-GroundsLookYaw(0,0)-kTau/2,kTau))<1e-4F,"yaw 32768 is a half turn");
}

void DeadSceneTests(){
    const auto census=Census();
    const auto profile=hogfront3::Inspect(census);
    check(profile.valid&&profile.dead_guard.actor==1265,"dead CutScene2 identified");
    ChallengeRuntime challenge;
    IntroCutscene opening,dead,exit;
    dead.tracks.resize(1);dead.tracks[0].actor_reference=426; // only Crabbe is bound: no Harry track
    challenge.scenes[635]=opening;challenge.scenes[1265]=dead;challenge.scenes[707]=exit;
    challenge.pending_scenes={1265,707};
    check(DropHogFront3DeadScene(challenge,profile),"dead scene dropped");
    check(!challenge.scenes.contains(1265)&&challenge.scenes.contains(635)&&challenge.scenes.contains(707),
        "CutScene2 cannot start; CutScene1 and CutScene3 stay");
    check(challenge.pending_scenes==std::vector<std::int32_t>{707},"queued CutScene2 start removed, CutScene3 still queued");
    check(!DropHogFront3DeadScene(challenge,profile),"second drop is a no-op");
    hogfront3::Profile none;
    check(!DropHogFront3DeadScene(challenge,none),"no dead scene, nothing dropped");
}

void RuntimeTests(){
    auto census=Census();
    ChallengeRuntime challenge;IntroCutscene scene;CutsceneTrack track;
    track.actor_reference=391;track.commands[0]="Emote (TalkNEG)<121McGonogal2>";track.commands[1]="Talk 121McGonogal3";
    track.commands[2]="Emote (Unknown)<x>";scene.tracks.push_back(track);challenge.scenes[635]=scene;
    CharacterDraw mcg;mcg.actor_reference=391;mcg.clips["talk_neg"].duration=1;mcg.clips["breathe"].duration=1;
    check(BindHogFront3Emotes(challenge,census,{mcg})==1,"one emote rewritten");
    const auto& commands=challenge.scenes[635].tracks[0].commands;
    check(commands[0]=="Emote (talk_neg)<121McGonogal2>"&&commands[1]=="Talk 121McGonogal3"&&commands[2]=="Emote (Unknown)<x>",
        "EMOTE (TalkNEG) plays Emotes[TALKNEG].LoopAnim; other lines untouched");
    check(GroundsClip("talk_neg")=="talk_neg","grounds clip mapping keeps the resolved loop clip");
    CharacterDraw bare;bare.actor_reference=391;
    challenge.scenes[635].tracks[0].commands[0]="Emote (TalkNEG)<121McGonogal2>";
    check(BindHogFront3Emotes(challenge,census,{bare})==0,"missing mesh clip keeps the authored line");
    hogfront3::Profile profile;
    check(InspectHogFront3(census,profile)&&profile.valid,"runtime profile accepts the census");

    // Patrol pause: turn to the point's Rotation and play PauseAnim.
    for(float hz:{72.F,90.F,120.F}){
        GroundsRuntime s;s.slide_blocked=true;GroundsWalker w;w.actor=1210;w.first=w.target=1;w.active=w.initial_active=true;w.speed=1;w.walk="walk";
        s.walkers.push_back(w);
        GroundsPatrolPoint a{1,2,{0,0,.5F},7,"","lookaround"};a.use_look=true;a.look_yaw=1.25F;
        GroundsPatrolPoint b{2,1,{0,0,0},3,"","missingclip"};
        s.points[1]=a;s.points[2]=b;
        CharacterDraw prefect;prefect.actor_reference=1210;prefect.enabled=true;
        for(const auto* clip:{"breathe","walk","lookaround"})prefect.clips[clip].duration=1;
        std::vector<CharacterDraw> actors{prefect};MapEventGraph graph;
        const auto floor=Floor();
        for(unsigned f=0;f<unsigned(hz);++f)(void)AdvanceGrounds(s,actors,graph,floor,{8,2,8},1/hz,false,0);
        check(actors[0].active_clip=="lookaround"&&std::abs(actors[0].desired_yaw-1.25F)<1e-5F&&s.walkers[0].target==2,"arrival plays PauseAnim facing look dir");
        s.walkers[0].wait=0;
        for(unsigned f=0;f<unsigned(hz);++f)(void)AdvanceGrounds(s,actors,graph,floor,{8,2,8},1/hz,false,0);
        check(actors[0].active_clip=="breathe","a pause clip the mesh lacks falls back to breathe");
    }
}

// baseChar CutMoveTo speed and CutDoTalk transitions for the row-10 cast.
void CutsceneCastTests(){
    auto census=Census();
    for(auto& a:census.actors)if(a.actor_reference==348){
        a.serialized_properties.push_back(Real("GroundSpeed",80));
        a.serialized_properties.push_back(Text("CutTalkAnim","talknegative"));a.serialized_properties.push_back(Text("CutIdleAnim","look"));
        a.serialized_properties.push_back(Text("CutTalkStartAnim","trans2talk"));a.serialized_properties.push_back(Text("CutTalkEndAnim","transfromtalk"));
    }else if(a.actor_reference==426){
        for(const auto* key:{"CutTalkAnim","CutTalkStartAnim","CutTalkEndAnim"})a.serialized_properties.push_back(Text(key,"Talk"));
    }else if(a.actor_reference==244)a.serialized_properties.push_back(Real("GroundSpeed",200));
    ChallengeRuntime challenge;IntroCutscene scene;
    for(const std::int32_t ref:{244,348,426,391}){CutsceneTrack t;t.actor_reference=ref;scene.tracks.push_back(t);}
    CutsceneTrack cam;cam.camera=true;cam.actor_reference=257;scene.tracks.push_back(cam);
    challenge.scenes[635]=scene;BindGroundsScripts(challenge,census);
    CharacterDraw neville;neville.actor_reference=348;
    for(const auto* clip:{"breathe","look","walk","talknegative","trans2talk","transfromtalk"})neville.clips[clip].duration=.5F;
    CharacterDraw crabbe;crabbe.actor_reference=426;crabbe.clips["talk2"].duration=1;crabbe.clips["breathe"].duration=1;
    CharacterDraw harry;harry.actor_reference=244;harry.player=true;
    CharacterDraw mcg;mcg.actor_reference=391;mcg.clips["breathe"].duration=1;
    check(BindHogFront3CutsceneCast(challenge,census,{harry,neville,crabbe,mcg},244)==1,"only Neville serializes GroundSpeed here");
    auto& tracks=challenge.scenes[635].tracks;
    check(tracks[0].walk_speed==0&&std::abs(tracks[1].walk_speed-80*kMetersPerUnrealUnit)<1e-6F&&tracks[2].walk_speed==0&&tracks[4].walk_speed==0,
        "Neville walks at GroundSpeed 80 uu/s; Harry, Crabbe and the camera keep the interpreter pace");
    check(tracks[1].cut_talk_start_clip=="trans2talk"&&tracks[1].cut_talk_end_clip=="transfromtalk"&&tracks[1].talk_clip=="talknegative"&&tracks[1].idle_clip=="look",
        "Neville CutDoTalk clips bound");
    check(tracks[2].cut_talk_start_clip.empty()&&tracks[2].cut_talk_end_clip.empty(),"Crabbe's Talk/Talk/Talk has no transition");
    CharacterDraw bare=neville;bare.clips.erase("trans2talk");
    {auto copy=challenge;for(auto& t:copy.scenes[635].tracks)t.cut_talk_start_clip.clear();
     (void)BindHogFront3CutsceneCast(copy,census,{harry,bare,crabbe,mcg},244);
     check(copy.scenes[635].tracks[1].cut_talk_start_clip.empty(),"a start clip the mesh lacks is not bound");}
    // Drive one line: start once, loop while talking, end once, then CutIdleAnim.
    auto& track=tracks[1];auto actor=neville;actor.active_clip=track.talk_clip;
    BeginCutsceneTalk(track,actor);
    check(track.cut_talk_phase==1&&actor.active_clip=="trans2talk"&&!actor.animation_loop,"line starts with trans2talk once");
    for(int f=0;f<20;++f){actor.animation_time+=.05F;AdvanceCutsceneTalk(track,&actor);}
    check(track.cut_talk_phase==2&&actor.active_clip=="talknegative"&&actor.animation_loop,"then loops talknegative");
    check(EndCutsceneTalk(track,actor)&&actor.active_clip=="transfromtalk"&&!actor.animation_loop,"line ends with transfromtalk once");
    for(int f=0;f<20;++f){actor.animation_time+=.05F;AdvanceCutsceneTalk(track,&actor);}
    check(track.cut_talk_phase==0&&actor.active_clip=="look"&&actor.animation_loop,"then CutIdleAnim look");
    // A Moveto or Animate during a transition cancels it; a track with nothing bound is untouched.
    actor.active_clip=track.talk_clip;BeginCutsceneTalk(track,actor);actor.active_clip="walk";AdvanceCutsceneTalk(track,&actor);
    check(track.cut_talk_phase==0&&actor.active_clip=="walk"&&!EndCutsceneTalk(track,actor),"another clip cancels the transition");
    CutsceneTrack plain;plain.actor_reference=348;plain.talk_clip="talknegative";actor.active_clip="talknegative";
    BeginCutsceneTalk(plain,actor);check(plain.cut_talk_phase==0&&actor.active_clip=="talknegative"&&!EndCutsceneTalk(plain,actor),"unbound track keeps the single loop");
}

// HProps collide as retail Actors on row 10: a bBlockPlayers cylinder or nothing.
void PropBlockingTests(){
    check(UsesAuthoredPropBlocking(10)&&!UsesAuthoredPropBlocking(5)&&!UsesAuthoredPropBlocking(8),"only row 10 opts into authored prop blocking");
    for(unsigned id=0;id<=5;++id)check(!UsesAuthoredPropBlocking(id),"shipped rows keep mesh prop collision");
    auto bush=Actor(789,"HProps.BushSprite01","BushSprite3");
    check(!AuthoredPropBlocker(bush),"class default bBlockPlayers=False: walk-through");
    bush.serialized_properties.push_back(Flag("bBlockPlayers",true));
    auto b=AuthoredPropBlocker(bush);check(b&&b->radius==30&&b->height==30,"bBlockPlayers with the baseProps 30/30 cylinder");
    bush.collision_radius=48;bush.collision_radius_serialized=true;bush.collision_height=60;bush.collision_height_serialized=true;
    b=AuthoredPropBlocker(bush);check(b&&b->radius==48&&b->height==60,"authored CollisionRadius/Height");
    bush.serialized_properties.push_back(Flag("bCollideActors",false));check(!AuthoredPropBlocker(bush),"bCollideActors=False never blocks");
    std::vector<CollisionTriangle> walls;
    check(AppendBlockAllCylinder({1,0,2},48*kMetersPerUnrealUnit,60*kMetersPerUnrealUnit,walls)==24&&
          std::ranges::all_of(walls,[](const auto& t){return std::abs(t.normal[1])<1e-4F;}),"a prop blocker is 12 side walls and no floor");
}

// Retail moves the captured pawn along CutScene1's Harry track, so player
// triggers on that walk fire mid-scene; the port flags them for the cutscene body.
wand::Hp1ClassDefaultProperty Loc(std::int64_t index,std::int32_t object,std::string alias){
    auto p=Text("Locs",std::move(alias),index);p.object_reference=object;p.object_reference_serialized=true;return p;
}
wand::Hp1ClassDefaultProperty ByteProp(std::string name,std::uint8_t value){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(name);p.value={value};return p;
}
wand::Hp1ActorVisual BoxTrigger(std::int32_t ref,std::string name,std::string event,std::array<float,3> at,float radius,float width){
    auto t=Actor(ref,"Engine.Trigger",std::move(name),at);t.event=std::move(event);t.collision_radius=radius;t.collision_radius_serialized=true; // CollisionHeight stays the class default, as in retail
    t.serialized_properties.push_back(ByteProp("CollideType",2));t.serialized_properties.push_back(Real("CollisionWidth",width));
    return t;
}
void WalkTouchTests(){
    auto census=Census();
    std::erase_if(census.actors,[](const auto& a){return a.actor_reference==1266;});
    for(auto& a:census.actors)if(a.actor_reference==635){
        a.serialized_properties.push_back(Loc(0,900,"HPpath1"));a.serialized_properties.push_back(Loc(1,901,"HPLOC"));
        a.serialized_properties.push_back(Loc(2,902,"McGonTelIn"));
    }
    census.actors.push_back(Actor(900,"HPBase.CutMark","CutMark3",{960,128,-75}));
    census.actors.push_back(Actor(901,"HPBase.CutMark","CutMark4",{-125,198,53}));
    census.actors.push_back(Actor(902,"HPBase.CutMark","CutMark5",{-432,-32,80}));
    auto mu=BoxTrigger(1266,"Trigger29","MU1",{1179,-42,-88},10,200);mu.rotation_units={0,-8576,0};
    census.actors.push_back(mu); // yawed tripwire across the arena, crossed by harry0 -> HPpath1
    auto spawn=BoxTrigger(1303,"Trigger8","spawnbox",{1199,-126,-91},40,40);
    census.actors.push_back(spawn); // the placed Harry stands inside it
    census.actors.push_back(BoxTrigger(1260,"Trigger0","chasegate",{539,128,-88},10,150)); // crossed by HPpath1 -> HPLOC
    census.actors.push_back(BoxTrigger(1300,"Trigger5","offpath",{539,900,-88},10,150));    // beside the walk
    auto plate=BoxTrigger(1301,"Trigger6","plate",{700,140,-80},10,150);
    plate.serialized_properties.push_back(ByteProp("TriggerType",2));census.actors.push_back(plate); // TT_ClassProximity
    auto cylinder=Actor(1302,"Engine.Trigger","Trigger7",{300,170,-20});cylinder.event="late";cylinder.collision_radius=40;cylinder.collision_radius_serialized=true;
    census.actors.push_back(cylinder); // cylinder on the same leg, after Trigger0
    const auto profile=hogfront3::Inspect(census);
    check(profile.valid,"walk census profile: "+profile.error);
    const auto touches=hogfront3::OpeningWalkTouches(census,profile);
    check(touches.size()==4,"spawn box, MU1 tripwire, chasegate box and the cylinder are on the walk ("+std::to_string(touches.size())+")");
    check(touches[0].trigger==1303&&touches[0].at_spawn,"a trigger around the placed Harry is touched at the spawn");
    check(touches[1].trigger==1266&&!touches[1].at_spawn&&touches[1].event=="mu1"&&touches[1].command==1,
        "the yawed MU1 tripwire is crossed on the Moveto HPpath1 leg");
    check(touches[2].trigger==1260&&!touches[2].at_spawn&&touches[2].event=="chasegate"&&touches[2].command==2,
        "Trigger0 entered on the Moveto HPLOC leg");
    check(touches[3].trigger==1302&&touches[3].command==2,"path order: the cylinder after Trigger0");
    check(hogfront3::OpeningWalkTouches(census,hogfront3::Profile{}).empty(),"no profile, no walk touches");

    ChallengeRuntime challenge;
    for(const auto ref:{1266,1260,1300,1301,1302,1303,787}){ChallengeSpatial z;z.reference=ref;z.spell=ref==787;if(ref==1301)z.proximity_class="hprops.wingardiumblock";challenge.spatial.push_back(z);}
    check(MarkHogFront3WalkTouches(challenge,census,profile,0)==4,"four zones flagged");
    const auto flagged=[&](std::int32_t ref){return std::ranges::find(challenge.spatial,ref,&ChallengeSpatial::reference)->captured_walk;};
    check(flagged(1266)&&flagged(1260)&&flagged(1302)&&flagged(1303)&&!flagged(1300)&&!flagged(1301)&&!flagged(787),"only walk triggers fire from the cutscene body");
    check(MarkHogFront3WalkTouches(challenge,census,profile,0)==0,"marking is idempotent");
    const auto zone=[&](std::int32_t ref)->const ChallengeSpatial&{return *std::ranges::find(challenge.spatial,ref,&ChallengeSpatial::reference);};
    check(zone(1260).box&&std::abs(zone(1260).width-150*kMetersPerUnrealUnit)<1e-5F&&zone(1260).yaw==0&&
          zone(1266).box&&std::abs(zone(1266).yaw-(-8576*kTau/65536))<1e-5F&&!zone(1302).box&&!zone(1300).box,
          "flagged tripwires take their authored box even off the grounds/return box path");
}

void OwnedTests(const std::filesystem::path& root){
    const auto census=wand::inspect_hp1_actor_visuals(root/std::string(hogfront3::kPackagePath));
    check(census.status==wand::Hp1ProfileStatus::ok,"owned census: "+census.error);
    const auto p=hogfront3::Inspect(census);
    check(p.valid,"owned profile: "+p.error);
    check(p.harry==244&&p.player_start==717&&p.spawn_from_placed_harry,"owned Harry #244 vs stale PlayerStart1 #717");
    check(p.neville==348&&p.mcgonagall==391&&p.prefect==1210&&p.guard==426,"owned cast exports");
    check(p.opening.actor==635&&p.exit.actor==707&&p.dead_guard.actor==1265,"owned CutScene1/2/3 exports");
    check(p.exit_stem=="lev2_fire2","owned exit Changelevel lev2_fire2.unr");
    check(p.dead_guard.tracks[0].commands.size()>0&&!p.dead_guard.tracks[0].bound&&!p.dead_guard.tracks[1].bound&&p.dead_guard.tracks[2].bound,
        "owned CutScene2 has unbound Harry and PotCam1");
    check(!p.dead_guard.reachability.Live(2,7)&&!p.dead_guard.reachability.Live(2,15),"owned Crabbe literal TALK lines are dead");
    check(p.prefect_loop.size()==3&&p.prefect_loop[0].point==183&&p.prefect_loop[1].point==252&&p.prefect_loop[2].point==254,"owned PP4 PP6 PP7");
    check(p.prefect_loop[0].pause_seconds==3&&p.prefect_loop[1].pause_seconds==7&&p.prefect_loop[2].pause_seconds==7,"owned pause times");
    check(std::ranges::all_of(p.prefect_loop,[](const auto& s){return s.pause_anim=="lookaround"&&s.use_look_dir;}),"owned PauseAnim and bUseLookDir");
    check(p.prefect_loop[1].look_yaw_units==33928&&p.prefect_loop[2].look_yaw_units==32096,"owned look rotations");
    check(emotes::TalkClip(p.mcgonagall_emotes,"TalkNEG")=="talk_neg","owned McGonagall Emotes[TALKNEG].LoopAnim");
    check(emotes::TalkClip(p.prefect_emotes,"standard")=="talk1"&&emotes::TalkClip(p.prefect_emotes,"talk2")=="talk2",
        "owned prefect emotes");
    const auto mover=[&](std::int32_t ref){return std::ranges::find(p.chasegate,ref,&hogfront3::GateMover::actor);};
    check(p.chasegate.size()==2&&mover(1273)->open_yaw_units==16384&&mover(1274)->open_yaw_units==-16384,"owned chasegate yaws");
    check(std::ranges::all_of(p.chasegate,[](const auto& g){return g.SilentFirstOpen()&&g.closing_sound&&g.closed_sound;}),"owned chasegate silent open");
    check(p.music_event_tag=="mu1","owned MU1 trigger");
    // Dialogue preparation: every speech line that is not a dialogue id must be
    // unreachable, so the "Unresolved owned dialogue" check cannot fire on HF3.
    unsigned literal=0;
    for(const auto& actor:census.actors){
        const auto tracks=cutscene::TracksFromActor(actor);if(tracks.empty())continue;
        const auto reach=cutscene::Analyze(tracks);
        for(const auto& prop:actor.serialized_properties){
            if(cutscene::ScriptTrackIndex(prop.name)<0||!prop.text_value_serialized)continue;
            const auto& text=prop.text_value;const auto space=text.find(' ');
            const auto op=AsciiFold(text.substr(0,space));
            if(!dialogue::SpeechCommand(op)||space==std::string::npos)continue;
            if(dialogue::Identifier(dialogue::Argument(text.substr(space+1))))continue;
            ++literal;
            check(cutscene::IsDeadScriptLine(tracks,reach,prop),"live literal speech in "+actor.object_name+": "+text);
        }
    }
    check(literal==2,"owned map has exactly the two Crabbe literals");
    // The captured opening walk: harry0 -> HPpath1 crosses the yawed Trigger29
    // tripwire (MU1), then Moveto HPLOC crosses Trigger0 (chasegate).
    const auto walk=hogfront3::OpeningWalkTouches(census,p);
    check(walk.size()==2&&walk[0].trigger==1266&&!walk[0].at_spawn&&walk[0].command==5&&walk[0].event=="mu1"&&
          walk[1].trigger==1260&&!walk[1].at_spawn&&walk[1].command==6&&walk[1].event=="chasegate",
          "owned opening walk crosses Trigger29 on Moveto HPpath1, then Trigger0 on Moveto HPLOC ("+std::to_string(walk.size())+")");
    const auto package=root/std::string(hogfront3::kPackagePath);
    hpvr_hp1_player_start_report start{};
    check(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)==0,"owned HF3 player start");
    ChallengeRuntime challenge;
    // Map 10 is neither map 4 nor (yet) a grounds map, so the loader keeps no
    // authored boxes: Trigger0/Trigger29 load as 10 uu cylinders.
    const float start_yaw=start.rotation_units[1]*kTau/65536;
    check(LoadChallengeMetadata(census,start,start_yaw,challenge,3,false,true),"owned HF3 scenes and events");
    const auto by=[&](std::int32_t ref)->ChallengeSpatial&{return *std::ranges::find(challenge.spatial,ref,&ChallengeSpatial::reference);};
    const auto local=[&](std::int32_t ref){
        return ActorLocalPosition(*std::ranges::find(census.actors,ref,&wand::Hp1ActorVisual::actor_reference),start,start_yaw);
    };
    // Sweep the captured body in XZ (the AdvanceChallenge footprint test) along
    // harry0 -> HPpath1 (CutMark3 #126) -> HPLOC (CutMark4 #75). Height is left
    // out: GroundCutsceneCast puts the walker's feet on the BSP floor, which this
    // test does not load, and HPLOC sits ~130 uu up the terrace.
    const auto sweep=[&](std::int32_t ref){
        const std::array<std::array<float,3>,3> path{local(244),local(126),local(75)};
        const auto& z=by(ref);
        for(std::size_t leg=0;leg+1<path.size();++leg)for(int k=0;k<=400;++k){
            const float f=static_cast<float>(k)/400;
            std::array<float,3> body{};
            for(int i=0;i<3;++i)body[i]=path[leg][i]+(path[leg+1][i]-path[leg][i])*f;
            if(SpatialContainsXZ(z,SubtractVector(body,z.position)))return true;
        }
        return false;
    };
    check(!by(1260).box&&!sweep(1260),"unflagged, the 10 uu Trigger0 cylinder is never touched by the captured walk");
    check(MarkHogFront3WalkTouches(challenge,census,p,start_yaw)==2,"owned Trigger29 and Trigger0 zones flagged for the captured walk");
    check(by(1260).box&&by(1266).box,"the flagged owned tripwires take their authored boxes");
    check(sweep(1266)&&sweep(1260),"the captured walk's footprint crosses both owned tripwires");
    // Touching them drives the authored reactions: MU1 music, then both chasegate movers.
    (void)challenge.graph.DrainEffects();
    check(challenge.graph.Touch(1266)&&challenge.graph.Touch(1260),"owned walk triggers accept the touch");
    unsigned music=0,gates=0;
    for(const auto& e:challenge.graph.DrainEffects()){
        if(e.kind==MapEventKind::music&&e.actor_reference==1276)++music;
        if(e.kind==MapEventKind::mover_trigger&&(e.actor_reference==1273||e.actor_reference==1274))++gates;
    }
    check(music==1&&gates==2,"owned MU1 plays JS_Fireseeds and the chasegate pair swings");
}
// Row 10 against the owned level: every voiced line and bump line, the MU1 cue, the authored
// loops (AMB_outside1 on AmbientSound0, AMB_fountain on the fountain spray), the fountain mover
// sound, the silent chasegate open and the fountain particle emitter.
void RetailAuditOwned(const std::filesystem::path& root){
    const auto package=root/std::string(hogfront3::kPackagePath);
    const auto census=wand::inspect_hp1_actor_visuals(package);
    check(census.status==wand::Hp1ProfileStatus::ok,"audit census");
    FrontAssets assets;
    check(LoadFrontAssets(root,&assets,hogfront3::kMapId),"audit row 10 frontend assets: "+assets.error);
    for(const auto* line:{"121nevilleb1","121nevilleb4","121nevilleb3","121mcgonogal1","121mcgonogal2","121mcgonogal3","mcgonagall_new_1","mcgonagall_new_2"})
        check(assets.dialogue_aliases.contains(line),std::string("audit CutScene1 voice preloaded: ")+line);
    const auto bump=std::ranges::find(assets.bump_speech,1210,&FrontAssets::BumpSpeech::actor_reference);
    check(bump!=assets.bump_speech.end()&&bump->lines.size()==3,"audit prefect bump speech (3 lines)");
    for(std::size_t i=0;i<3;++i)check(AsciiFold(bump->lines[i])==std::array{"prefect_new_22","prefect_new_12","prefect_new_13"}[i]&&
        GameplayDialogueIndex(assets,bump->lines[i]).has_value(),"audit prefect bump line order and voice");
    check(std::ranges::none_of(assets.bump_speech,[](const auto& b){return b.actor_reference!=1210;}),"audit only the prefect has bump lines");
    const auto cue=std::ranges::find(assets.music_cues,1276,&FrontAssets::MusicCue::actor_reference);
    check(cue!=assets.music_cues.end()&&cue->music_index>=0&&AsciiFold(assets.music[cue->music_index].object_name)=="js_fireseeds_no_loop_v2_mx",
        "audit MusicEvent14 MU1 resolves JS_Fireseeds_no_loop_v2_mx");
    hpvr_hp1_player_start_report start{};
    check(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)==0,"audit player start");
    const float yaw=start.rotation_units[1]*kTau/65536;
    WorldAudioRuntime w;check(LoadWorldAudio(root,package,census,start,yaw,w),"audit world audio");
    check(std::ranges::any_of(w.static_emitters,[](const auto& e){return e.actor_reference==712;})&&
          std::ranges::any_of(w.static_emitters,[](const auto& e){return e.actor_reference==797;}),"audit AMB_outside1 and AMB_fountain emitters");
    check(w.attachments.contains(797)&&w.attachments.at(797)==704,"audit fountain spray rides AttachMover0");
    check(w.event_clips.contains("stone_pillar_grows"),"audit fountain stone_pillar_grows loaded");
    const auto specs=world_audio::LoadMoverAudio(census);
    for(const std::int32_t gate:{1273,1274}){
        const auto spec=std::ranges::find(specs,gate,&world_audio::MoverAudioSpec::actor_reference);
        check(spec!=specs.end()&&spec->opening.empty()&&spec->opened.empty()&&!spec->closing.empty()&&!spec->closed.empty(),"audit chasegate opens silently");
    }
    check(w.music.Find(1276)&&w.music.Find(1276)->once_only&&w.music.Find(1276)->play_once_only,"audit MU1 once-only sting");
    world_fx::World fx;LoadSceneWorldFx(fx,root,census,start,yaw);
    check(fx.emitter_by_reference.contains(797),"audit fountain ParticleFX0 emitter");
    check(world_fx::DrawEnabledForMap(hogfront3::kMapId),"audit row 10 draws world fx");
    std::cout<<"HOGFRONT3_RETAIL_AUDIT=PASS voices="<<assets.dialogue_aliases.size()<<" emitters="<<w.static_emitters.size()<<'\n';
}
} // namespace

// campaign row 10: developer preview on HF2's grounds-lite runtime.
void CampaignRowTests(){
    const auto* row=FindQuestMap(kHogwartsFront3MapId);
    check(row&&row->package_path==hogfront3::kPackagePath&&hogfront3::kMapId==10,"row 10 is Lev2_HogFront_3");
    check(row->shipped==kShipFullCampaign&&IsDeveloperPreviewMap(10)==!kShipFullCampaign&&HasDeveloperPreviewRules(10)&&row->harry_actor==244&&row->counts.challenge_scenes==3,"row 10 developer preview, Harry 244, 3 scenes");
    check(IsWalkingSpellMap(10)&&HasGroundsRuntime(10)&&!HasCharmsScene(10)&&UsesSharedLevelExit(10)&&UsesGenericCast(10)&&!HasCreatureRuntime(10),
        "row 10 flags: walking spell, grounds-lite, shared exit, generic cast");
    check(row->next_stem==hogfront3::kNextStem&&FindQuestMapByStem("Lev2_HogFront_3.unr")==row&&FindQuestMapByStem(hogfront3::kNextStem)->id==11,
        "row 10 enters from lev2_hogfront_3 and exits to row 11");
    check(UsesBlockAllFences(10)&&ChallengeWorldVersion(10)==6&&cache::CookRevision(10)!=cache::CookRevision(8),"HF3 fences, grounds bank, own cook revision");
    const bool before=DeveloperQuestMapsEnabled();
    SetDeveloperQuestMaps(false);check(IsReachableQuestMap(10)==kShipFullCampaign,"row 10 unreachable without the developer switch (until the campaign ships)");
    SetDeveloperQuestMaps(true);check(IsReachableQuestMap(10),"row 10 reachable with the developer switch");
    bool listed=false;for(unsigned i=0;i<ReachableQuestMapCount();++i)listed=listed||ReachableQuestMapAt(i)->id==10;
    check(listed,"developer level select lists row 10");
    SetDeveloperQuestMaps(before);
    // Layout gate used by IsLoaded and the --verify cook.
    ChallengeRuntime challenge;GroundsRuntime grounds;
    challenge.scenes[635]={};challenge.scenes[707]={};
    grounds.sale.harry_actor=244;for(std::int32_t p:{183,252,254})grounds.points[p]={};
    GroundsWalker prefect;prefect.actor=1210;grounds.walkers.push_back(prefect);
    check(ValidateHogFront3Layout(challenge,grounds,5,244),"HF3 layout accepted");
    check(!ValidateHogFront3Layout(challenge,grounds,4,244)&&!ValidateHogFront3Layout(challenge,grounds,5,210),"HF3 layout rejects other movers or Harry");
    challenge.scenes[1265]={};check(!ValidateHogFront3Layout(challenge,grounds,5,244),"HF3 layout rejects a kept dead CutScene2");
}

int main(int argc,char** argv){try{
    CampaignRowTests();ReachabilityTests();EmoteTests();ProfileTests();RuntimeTests();LookDirectionTests();SlideGateTests();SpawnAndTriggerTests();DeadSceneTests();WalkTouchTests();CutsceneCastTests();PropBlockingTests();
    if(argc==2){OwnedTests(argv[1]);RetailAuditOwned(argv[1]);}
    std::cout<<"hogfront3 tests passed checks="<<checks<<(argc==2?" owned=1":"")<<'\n';
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
