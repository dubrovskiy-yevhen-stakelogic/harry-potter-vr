// hpvr/quest_npc_controllers.h and its scene glue (A/quest_npc_scene.inl):
// pig / goat / idle H2Hagrid state code, lesson teacher poses, mover-carried nav points.
// Optional argument: the owned install root (Lev2_Fire2, Lev2_fire1, Lev2_Quid1, Lev3_Quid2).
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>
using namespace hpvr;
using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
CharacterDraw Draw(std::int32_t ref,const char* cls,std::initializer_list<std::pair<const char*,float>> clips){
    CharacterDraw d;d.actor_reference=ref;d.class_name=cls;
    for(const auto& [name,duration]:clips)d.clips[name].duration=duration;
    return d;
}
wand::Hp1ClassDefaultProperty Text(const char* name,const char* value){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.text_value=value;p.text_value_serialized=true;return p;
}
wand::Hp1ClassDefaultProperty Bool(const char* name,bool value){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.boolean_value=value;p.boolean_value_serialized=true;return p;
}
npcs::ClipDuration Durations(std::initializer_list<std::pair<const char*,float>> clips){
    std::map<std::string,float> table;for(const auto& [n,d]:clips)table[n]=d;
    return [table](std::string_view clip)->std::optional<float>{const auto f=table.find(std::string(clip));if(f==table.end())return std::nullopt;return f->second;};
}

void TestPig(){
    // pig.uc auto state pause: loopanim breath; sleep(2+frand*3); playanim lookup; finishanim; 50% squeal.
    auto pig=npcs::MakeAmbientActor(npcs::AmbientScript::pig,1868);
    const auto durations=Durations({{"breath",1.2F},{"lookup",1.5F}});
    auto first=npcs::AdvanceAmbient(pig,0,durations);
    Check(first.pose&&first.clip=="breath"&&first.loop,"pig Begin loops breath");
    Check(pig.timer>=2&&pig.timer<5,"pig sleeps 2..5 s");
    unsigned lookups=0,squeals=0,breaths=0;float t=0;
    for(int i=0;i<20000;++i){
        const auto c=npcs::AdvanceAmbient(pig,.05F,durations);t+=.05F;
        if(c.pose&&c.clip=="lookup"){++lookups;Check(!c.loop,"lookup plays once");}
        if(c.pose&&c.clip=="breath")++breaths;
        if(c.sound){++squeals;Check(c.sound->name=="pig_squeal1"&&c.sound->radius_uu==1000&&c.sound->pitch==.5F,"retail squeal parameters");
            Check(pig.clip=="breath","the squeal comes after lookup, as breath restarts");}
    }
    // Mean cycle = 3.5 s sleep + 1.5 s lookup = 5 s over 1000 s -> ~200 cycles.
    Check(lookups>150&&lookups<260,"pig cycle period follows the script");
    Check(breaths+1>=lookups&&breaths<=lookups+1,"breath restarts after every lookup");
    Check(squeals>lookups/4&&squeals<lookups*3/4,"about half the lookups squeal");
    auto again=npcs::MakeAmbientActor(npcs::AmbientScript::pig,1868);(void)npcs::AdvanceAmbient(again,0,durations);
    auto copy=npcs::MakeAmbientActor(npcs::AmbientScript::pig,1868);(void)npcs::AdvanceAmbient(copy,0,durations);
    Check(again.timer==copy.timer,"frand streams are deterministic per actor");
    auto other=npcs::MakeAmbientActor(npcs::AmbientScript::pig,1871);(void)npcs::AdvanceAmbient(other,0,durations);
    Check(other.timer!=copy.timer,"two pigs do not move in lock step");
    // A missing lookup clip finishes at once (FinishAnim with nothing to wait for).
    auto bare=npcs::MakeAmbientActor(npcs::AmbientScript::pig,5);(void)npcs::AdvanceAmbient(bare,0,Durations({{"breath",1.0F}}));
    (void)npcs::AdvanceAmbient(bare,bare.timer+.01F,Durations({{"breath",1.0F}}));
    Check(bare.step==1&&bare.clip=="breath","a pig without lookup goes straight back to breath");
}
void TestGoat(){
    auto goat=npcs::MakeAmbientActor(npcs::AmbientScript::goat,3033);
    const auto durations=Durations({{"idle",2.0F},{"lookaround",1.6F},{"graze",1.1F},{"lookup",.9F}});
    Check(npcs::AdvanceAmbient(goat,0,durations).clip=="idle","goat Begin loops idle");
    Check(goat.timer>=1&&goat.timer<4,"goat sleeps 1..4 s");
    unsigned look=0,graze=0,lookup=0;
    for(int i=0;i<40000;++i){
        const auto c=npcs::AdvanceAmbient(goat,.025F,durations);
        if(!c.pose)continue;
        if(c.clip=="lookaround"){++look;Check(c.loop,"lookaround loops");}
        if(c.clip=="graze"){++graze;Check(c.loop,"graze loops");}
        if(c.clip=="lookup"){++lookup;Check(!c.loop&&goat.goatstuff<.5F,"lookup only after graze");}
    }
    Check(look>40&&graze>40&&lookup==graze,"both goat branches run; every graze ends in lookup");
    // FinishAnim on the looping lookaround: sleep(2) then the current 1.6 s loop runs out (3.2 s).
    npcs::AmbientActor g;
    for(std::int32_t seed=1;seed<200;++seed){
        g=npcs::MakeAmbientActor(npcs::AmbientScript::goat,seed);
        (void)npcs::AdvanceAmbient(g,0,durations);(void)npcs::AdvanceAmbient(g,g.timer,durations);
        if(g.step==2)break;
    }
    Check(g.step==2&&g.clip=="lookaround","found a lookaround branch");
    (void)npcs::AdvanceAmbient(g,2.0F,durations);
    Check(g.step==3&&std::abs(g.timer-1.2F)<1e-3F,"FinishAnim waits for the loop to end (2 s into a 1.6 s loop -> 1.2 s)");
}
void TestIdleAndRestart(){
    auto hagrid=npcs::MakeAmbientActor(npcs::AmbientScript::idle_loop,467,"LookAround");
    const auto c=npcs::AdvanceAmbient(hagrid,0,Durations({}));
    Check(c.pose&&c.clip=="lookaround"&&c.loop,"idleLoop: loopAnim(idleAnimName)");
    Check(!npcs::AdvanceAmbient(hagrid,100,Durations({})).pose,"idleLoop never re-poses on its own");
    npcs::RestartAmbient(hagrid);
    Check(npcs::AdvanceAmbient(hagrid,0,Durations({})).clip=="lookaround","CutRelease re-enters the state at Begin");
}
void TestTeacher(){
    Check(npcs::TeacherSpellClip("spelllumas")=="lumos"&&npcs::TeacherSpellClip("spellincendio")=="incendio"&&
          npcs::TeacherSpellClip("spellflip")=="flipendo"&&npcs::TeacherSpellClip("spelllev")=="wingardium"&&
          npcs::TeacherSpellClip("spellaloho")=="alolesson"&&npcs::TeacherSpellClip("spellcore").empty(),"TeacherDrawsSpell table");
    npcs::TeacherPose t;t.spell_clip="lumos";
    auto c=npcs::TeacherDemonstrate(t,true);
    Check(c.pose&&c.clip=="lumos"&&!c.loop,"Template plays the spell clip once");
    Check(!npcs::AdvanceTeacher(t,.5F,true,true).pose,"held while the line plays");
    c=npcs::AdvanceTeacher(t,.5F,false,true);
    Check(c.pose&&c.clip=="breathe","loopanim breathe after the line");
    c=npcs::TeacherDemonstrate(t,false);Check(c.clip=="talk"&&c.loop,"no spell clip: TeacherSpeaks keeps talking");
    Check(npcs::AdvanceTeacher(t,5.1F,false,false).clip=="breathe","no line at all: 5 s fallback");
    c=npcs::TeacherJudge(t,true,true);Check(c.clip=="talk_pos"&&c.loop,"pass: talk_pos");
    Check(!npcs::AdvanceTeacher(t,2.9F,true,true).pose,"talk_pos for 3 s");
    c=npcs::AdvanceTeacher(t,.2F,true,true);Check(c.clip=="lumos","then the next round's demonstration");
    c=npcs::TeacherJudge(t,false,true);Check(c.clip=="talk_neg","fail: talk_neg");
    c=npcs::TeacherJudge(t,true,false);(void)c;
    Check(npcs::AdvanceTeacher(t,3.01F,true,true).clip=="breathe","last round rests after the judge");
}
// Scene glue with a synthetic census.
void TestSceneGlue(){
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    const auto actor=[&](std::int32_t ref,const char* cls,const char* tag){
        wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=cls;a.object_name=std::string(cls)+std::to_string(ref);
        a.tag=tag;a.location_serialized=true;a.location_unreal={100.0F*ref,0,0};census.actors.push_back(a);return &census.actors.back();};
    actor(1,"HarryPotter.pig","pig");actor(2,"HarryPotter.Goat","Goat");
    actor(3,"Hub2.H2Hagrid","hagrid")->serialized_properties.push_back(Text("idleAnimName","lookaround"));
    actor(4,"Hub2.H2Hagrid","hagrid2")->serialized_properties.push_back(Bool("bFollowPatrolPoints",true));
    actor(5,"Hub2.H2Sprout","sprout");
    actor(6,"Engine.Mover","Mover")->serialized_properties.push_back(Text("AttachTag","spinMoverNav"));
    actor(7,"HPBase.CutCameraPos","spinMoverNav");actor(8,"HPBase.CutMark","spinmovernav");actor(9,"HarryPotter.pig","spinMoverNav");
    std::vector<CharacterDraw> cast{Draw(1,"HarryPotter.pig",{{"breathe",1.0F},{"lookup",1.0F}}),Draw(2,"HarryPotter.Goat",{{"breathe",2.0F},{"graze",1.0F}}),
        Draw(3,"Hub2.H2Hagrid",{{"breathe",1.0F},{"lookaround",3.0F}}),Draw(4,"Hub2.H2Hagrid",{{"breathe",1.0F}}),Draw(5,"Hub2.H2Sprout",{{"breathe",1.0F}})};
    hpvr_hp1_player_start_report start{};
    NpcRuntime rt;
    Check(LoadNpcRuntime(census,start,0,cast,kHogwartsGroundsMapId,rt)&&rt.ambient.empty()&&rt.riders.empty(),"maps 0-5 load no NPC controllers");
    Check(LoadNpcRuntime(census,start,0,cast,12,rt),"row 12 loads");
    Check(rt.ambient.size()==3,"pig, goat and the idle H2Hagrid (the patrolling one and Sprout stay out)");
    Check(rt.riders.size()==2&&rt.riders[0].mover==6&&rt.riders[0].actor==7&&rt.riders[1].actor==8,"CutCameraPos and CutMark ride the mover; the pig does not");
    Check(rt.riders[0].authored==ActorLocalPosition(census.actors[6],start,0),"rider rest position is the census location");
    // Clip mapping onto the cook's renames.
    Check(NpcClip(cast[0],"breath")=="breathe"&&NpcClip(cast[1],"idle")=="breathe"&&!NpcClip(cast[1],"lookaround"),"retail names map onto cooked clips");
    IntroCutscene scene;
    (void)AdvanceNpcRuntime(rt,cast,scene,false,0);
    Check(cast[0].active_clip=="breathe"&&cast[1].active_clip=="breathe"&&cast[2].active_clip=="lookaround","first tick poses all three");
    // A cutscene that casts Hagrid owns him; release re-poses the idle.
    CutsceneTrack track;track.actor_reference=3;scene.tracks.push_back(track);scene.playing=true;
    cast[2].active_clip="walk";
    (void)AdvanceNpcRuntime(rt,cast,scene,true,.1F);
    Check(cast[2].active_clip=="walk"&&rt.captured.size()==1,"a cast actor is left to the cutscene");
    scene.playing=false;(void)AdvanceNpcRuntime(rt,cast,scene,false,.1F);
    Check(cast[2].active_clip=="lookaround"&&rt.captured.empty(),"CutRelease returns to idleLoop");
    unsigned squeals=0;for(int i=0;i<4000;++i){(void)AdvanceNpcRuntime(rt,cast,scene,false,.05F);squeals+=static_cast<unsigned>(rt.sounds.size());}
    Check(squeals>5,"the pig squeals through the scene glue");
    // Mover riders: a camera parked on the nav point follows the mover.
    DoorDraw door;door.actor_reference=6;door.pivot={0,0,0};door.open_yaw=kTau/4;door.open_offset={1,0,0};door.phase=0;
    std::vector<DoorDraw> doors{door};
    IntroCutscene cut;cut.playing=true;cut.locations.push_back({7,"CamPos2",rt.riders[0].authored});
    CutsceneTrack camera;camera.camera=true;camera.commands[0]="Teleport CamPos2 ";camera.commands[1]="Trigger spinMover";camera.next_command=2;
    cut.tracks.push_back(camera);
    CutsceneTrack walker;walker.actor_reference=1;walker.commands[0]="Moveto campos2";walker.next_command=1;walker.moving=true;cut.tracks.push_back(walker);
    Check(FollowMoverNavRiders(rt,doors,cut)==1&&cut.locations[0].position==rt.riders[0].authored,"at rest the nav point stays put");
    doors[0].phase=1;
    Check(FollowMoverNavRiders(rt,doors,cut)==1,"moved mover updates its nav point");
    const auto expected=MoverPoint(doors[0],rt.riders[0].authored);
    Check(cut.locations[0].position==expected&&expected!=rt.riders[0].authored,"location follows MoverPoint");
    Check(cut.camera_position_valid&&cut.camera_position==expected&&cut.tracks[0].position==expected,"the parked camera rides along");
    Check(cut.tracks[1].move_target==expected,"a walk to the nav point is retargeted");
    cut.playing=false;Check(FollowMoverNavRiders(rt,doors,cut)==0,"no scene, no work");
}
void TestOwned(const std::filesystem::path& root){
    const auto census=[&](const char* map){auto c=wand::inspect_hp1_actor_visuals(root/"Maps"/map);
        if(c.status!=wand::Hp1ProfileStatus::ok)throw std::runtime_error(std::string("census ")+map);return c;};
    const auto count=[](const auto& c,std::string_view cls){return std::ranges::count_if(c.actors,[&](const auto& a){return npcs::Fold(a.qualified_class_name)==cls;});};
    const auto fire2=census("Lev2_Fire2.unr");
    Check(count(fire2,"harrypotter.pig")==2&&count(fire2,"hub2.h2hagrid")==1,"Lev2_Fire2: 2 pigs, 1 H2Hagrid");
    for(const auto& a:fire2.actors)if(npcs::Fold(a.qualified_class_name)=="hub2.h2hagrid")
        Check(IsIdleLoopNpc(a)&&SerializedName(a,"idleanimname")=="lookaround","Fire2 Hagrid idles on lookaround (no patrol, no bump lines)");
    const auto fire1=census("Lev2_fire1.unr");
    Check(count(fire1,"harrypotter.pig")==2&&count(fire1,"harrypotter.goat")==1&&count(fire1,"hub2.h2hagrid")==1,"Lev2_fire1: 2 pigs, the goat, H2Hagrid");
    for(const auto& a:fire1.actors)if(npcs::Fold(a.qualified_class_name)=="hub2.h2hagrid")
        Check(IsIdleLoopNpc(a)&&SerializedName(a,"idleanimname")=="breathe","fire1 Hagrid idles on Breathe between his cutscenes");
    for(const auto* other:{"Lev2_HogFront.unr","Lev2_Inc_A.unr","Lev2_Quid1.unr"}){const auto c=census(other);
        Check(count(c,"harrypotter.pig")==0&&count(c,"harrypotter.goat")==0,"no other map places the animals");}
    const auto quid1=census("Lev2_Quid1.unr");
    const auto riders=npcs::BindMoverNavRiders(quid1);
    std::map<std::string,unsigned> by_tag;
    for(const auto& r:riders){const auto a=std::ranges::find(quid1.actors,r.actor,&wand::Hp1ActorVisual::actor_reference);++by_tag[npcs::Fold(a->tag)];}
    Check(riders.size()==4&&by_tag["spinmovernav"]==1&&by_tag["dollymovernav"]==2&&by_tag["behindtowermovernav"]==1,
        "Lev2_Quid1: spinMoverNav, dollyMoverNav (CutCameraPos3 + CutMark0) and BehindTowerMoverNav ride their movers");
    std::set<std::int32_t> movers;for(const auto& r:riders)movers.insert(r.mover);
    Check(movers.size()==3,"three carrying movers (spinMover, dollyMover, BehindTowerMover)");
    const auto quid2=census("Lev3_Quid2.unr");
    std::set<std::string> tags;for(const auto& r:npcs::BindMoverNavRiders(quid2)){
        const auto a=std::ranges::find(quid2.actors,r.actor,&wand::Hp1ActorVisual::actor_reference);tags.insert(npcs::Fold(a->tag));}
    Check(tags.contains("hagridhutmovernav")&&tags.contains("posttrollcommonmover1nav")&&tags.contains("posttrollcommonmover2nav")&&tags.contains("commonmover1nav"),
        "Lev3_Quid2: the four story-camera nav tags are bound");
    // The lesson teachers whose clips the cook adds (rows 6 and 14).
    for(const auto& [map,spell]:{std::pair{"Lev2_Inc_A.unr","incendio"},std::pair{"Lev3_Intro.unr","lumos"}}){
        const auto c=census(map);bool found=false;
        for(const auto& a:c.actors)if(npcs::Fold(a.qualified_class_name)=="hpbase.spelllearntrigger")for(const auto& p:a.serialized_properties)
            if(npcs::Fold(p.name)=="spell"&&p.object_reference_serialized&&!p.object_path.empty())
                found=found||npcs::TeacherSpellClip(npcs::Fold(p.object_path.back()))==spell;
        Check(found,"the lesson's serialized Spell resolves to its TeacherDrawsSpell clip");
    }
    std::cout<<"OWNED_NPCS=PASS fire2_pigs=2 fire1_pigs=2 goat=1 hagrids=2 quid1_riders="<<riders.size()<<" quid2_tags="<<tags.size()<<'\n';
}
}  // namespace
int main(int argc,char** argv){try{
    TestPig();TestGoat();TestIdleAndRestart();TestTeacher();TestSceneGlue();
    if(argc>1)TestOwned(argv[1]);
    std::cout<<"NPC_SCENE_TESTS=PASS checks="<<checks<<(argc>1?" owned=YES":" owned=NO")<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"NPC_SCENE_TESTS=FAIL "<<e.what()<<" after "<<checks<<" checks\n";return 1;}}
