#define HPVR_QUEST_CPU_ONLY
#include "hpvr/quest_sneak_tower.h"
// quest_scene.cpp includes quest_sneak_runtime.inl itself.
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

// Lev4_Sneak against retail: the tower finale cast and the QuidPlayer ring flight, the vase that
// breaks on a Trigger (CutScene16), the whispered incantations and the translucent cloaked pawn.
// Portable checks always run; owned checks run with the HP install path (argv[1] or
// HPVR_TEST_HP1_DATA_ROOT), read only.
using namespace hpvr;
using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const std::string& why){++checks;if(!value)throw std::runtime_error(why);}
wand::Hp1ClassDefaultProperty NameP(std::string n,std::string v){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);p.text_value=std::move(v);p.text_value_serialized=true;return p;
}
wand::Hp1ClassDefaultProperty FloatP(std::string n,float v){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);p.kind=4;p.value.resize(4);std::memcpy(p.value.data(),&v,4);return p;
}
wand::Hp1ClassDefaultProperty RefP(std::string n,std::int32_t r){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);p.object_reference=r;p.object_reference_serialized=true;return p;
}
wand::Hp1ActorVisual Actor(std::int32_t ref,std::string cls,std::string object,std::array<float,3> at,std::string tag={}){
    wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=std::move(cls);a.object_name=std::move(object);
    a.location_unreal={at[0],at[1],at[2]};a.location_serialized=true;a.tag=std::move(tag);a.tag_serialized=!a.tag.empty();return a;
}
std::string Read(const std::filesystem::path& path){
    std::ifstream input(path);if(!input.good())throw std::runtime_error("source available: "+path.string());
    return std::string{std::istreambuf_iterator<char>(input),{}};
}

void TestRules(){
    using namespace sneak_tower;
    Check(IsTowerCastClass("hub5.mirroroutercylobj")&&IsTowerCastClass("harrypotter.quidplayer")&&!IsTowerCastClass("hub4.sneakfilch"),
          "tower cast classes");
    Check(KeepsAuthoredHeight("harrypotter.quidplayer")&&!KeepsAuthoredHeight("hub5.mirroroutercylobj"),"only the PHYS_Flying QuidPlayer hovers");
    Check(BreaksOnTrigger("hprops.flipendovaseming")&&BreaksOnTrigger("hprops.flipendovasebronze")&&!BreaksOnTrigger("hprops.goldchest"),
          "FlipendoVase* break on Trigger");
    Check(SneakVaseBreaksOnTrigger(true,true)&&!SneakVaseBreaksOnTrigger(false,true)&&!SneakVaseBreaksOnTrigger(true,false),
          "vase Trigger break only on sneak rows and breakable props");
    // PlayIncantateSound(bSneaking=true): spellFlip Rand(3), spellAloho one cue, spellIncendio Rand(3),
    // SPELLLEV Rand(2), spelllumas one cue.
    Check(Whispers(GestureSpell::Flipendo).size()==3&&Whispers(GestureSpell::Alohomora).size()==1&&Whispers(GestureSpell::Incendio).size()==3&&
          Whispers(GestureSpell::Wingardium).size()==2&&Whispers(GestureSpell::Lumos).size()==1,"whisper counts per spell");
    Check(WhisperedIncantation(GestureSpell::Alohomora,7)=="QSpells4_q"&&WhisperedIncantation(GestureSpell::Lumos,3)=="QSpells13_q"&&
          WhisperedIncantation(GestureSpell::Flipendo,0)=="QSpells10_b_q"&&WhisperedIncantation(GestureSpell::Flipendo,5)=="QSpells10_q",
          "whispered incantation picks");
    for(const auto spell:{GestureSpell::Flipendo,GestureSpell::Alohomora,GestureSpell::Wingardium,GestureSpell::Incendio,GestureSpell::Lumos})
        for(const auto name:Whispers(spell))Check(std::ranges::find(kWhisperSounds,name)!=kWhisperSounds.end(),"whisper is in the audio list: "+std::string(name));
}

void TestFlyer(){
    // A three-point ring whose points all keep Position 0 (RoundTheTower): the
    // order comes from Next links, and the point without DesiredSpeed takes the fallback.
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    auto a=Actor(11,"Engine.InterpolationPoint","IP0",{0,0,0},"Ring"),b=Actor(12,"Engine.InterpolationPoint","IP1",{1000,0,0},"Ring"),
         c=Actor(13,"Engine.InterpolationPoint","IP2",{500,800,0},"Ring");
    a.serialized_properties={FloatP("DesiredSpeed",500),RefP("Next",12)};
    b.serialized_properties={RefP("Next",13)};
    c.serialized_properties={FloatP("DesiredSpeed",300),RefP("Next",11)};
    auto flyer=Actor(20,"HarryPotter.QuidPlayer","quidPlayer1",{40,30,0});flyer.serialized_properties={NameP("Path","Ring")};
    auto roled=Actor(21,"HarryPotter.QuidPlayer","quidPlayer2",{0,0,0});roled.serialized_properties={NameP("Path","Ring"),NameP("InitialState","Keeper")};
    census.actors={a,b,c,flyer,roled};
    std::string error;auto flyers=sneak_tower::LoadFlyers(census,{},&error);
    Check(flyers.size()==1&&flyers[0].actor_reference==20&&error.empty(),"only the Fly-state QuidPlayer flies its ring: "+error);
    auto& f=flyers[0];
    Check(f.path.valid&&f.path.loop&&f.path.points.size()==3&&f.path.points[1].desired_speed==400,"ring follows Next, fallback speed");
    Check(std::abs(f.location[0])<1&&std::abs(f.location[1])<1,"FlyOnPath starts on the first Position-0 point");
    const auto start=f.location;sneak_tower::Advance(f,.5F);
    const float moved=std::hypot(f.location[0]-start[0],f.location[1]-start[1]);
    Check(moved>150&&moved<300,"flyer moves at about DesiredSpeed");
    for(unsigned i=0;i<600;++i)sneak_tower::Advance(f,1.F/30);
    Check(f.follower.laps>=1&&std::isfinite(f.yaw),"flyer keeps looping the ring");
    // Scene glue: the flyer's draw follows it and plays 'fly'.
    std::vector<CharacterDraw> draws(1);draws[0].actor_reference=20;draws[0].clips["fly"].duration=1;draws[0].clips["breathe"].duration=1;
    SneakRuntime runtime;runtime.flyers=sneak_tower::LoadFlyers(census);runtime.draw_of_flyer={0};
    AdvanceSneakFlyers(runtime,.25F,draws);
    const auto& g=runtime.flyers[0];
    const auto now=runtime.ToScene(g.location),spawn=runtime.ToScene(g.spawn);
    Check(draws[0].active_clip=="fly"&&std::abs(draws[0].cutscene_offset[0]-(now[0]-spawn[0]))<1e-4F&&
          std::abs(draws[0].cutscene_offset[2]-(now[2]-spawn[2]))<1e-4F,"flyer draw follows the ring and loops fly");
}

void TestGuardClip(){
    // A wall 2 m (100 uu) ahead in scene space: a 120 uu step stops 5 uu short of it,
    // a step that does not reach it is untouched.
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    auto harry=Actor(1,"Hub4.InvisibleHarry","InvisibleHarry0",{-500,0,0});
    auto filch=Actor(10,"Hub4.SneakFilch","SneakFilch0",{0,0,0},"room1_filch");
    census.actors={harry,filch};
    SneakRuntime runtime;std::vector<CharacterDraw> draws;
    Check(LoadSneakRuntime(runtime,census,draws)&&SneakClipsGuardMoves(runtime),"guard chases are clipped");
    const sneak::Vec3 from{0,0,0};
    const auto wall_at=[&](float metres){return [metres](const std::array<float,3>&,const std::array<float,3>&){return metres;};};
    const auto stopped=ClipSneakGuardMove(runtime,from,{120,0,0},wall_at(2));
    Check(std::abs(stopped[0]-95)<.5F&&std::abs(stopped[1])<1e-3F,"step through a wall stops 5 uu short");
    const auto free=ClipSneakGuardMove(runtime,from,{60,0,0},wall_at(2));
    Check(free[0]==60,"step short of the wall is unchanged");
    const auto open=ClipSneakGuardMove(runtime,from,{120,0,0},wall_at(std::numeric_limits<float>::max()));
    Check(open[0]==120,"no hit, no clip");
    auto norris=Actor(11,"Hub4.SneakNorris","SneakNorris0",{50,0,0});census.actors.push_back(norris);
    SneakRuntime cat;Check(LoadSneakRuntime(cat,census,draws)&&SneakClipsGuardMoves(cat),"Mrs Norris is clipped as well");
}

void TestVaseGraph(){
    // A vase Tag dispatched by a cutscene reaches the vase as an actor_trigger,
    // and the vase's own Event is never forwarded.
    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    auto vase=Actor(30,"HProps.FlipendoVaseMing","FlipendoVaseMing0",{0,0,0},"tower_rightvase");vase.event="tower_rightvase_base";
    auto station=Actor(31,"Hub4.SneakBaseStation","SneakBaseStation10",{100,0,0},"tower_rightvase_base");
    census.actors={vase,station};
    MapEventGraph graph;Check(graph.Load(census),"graph loads vase and station");
    Check(graph.Dispatch("tower_rightvase"),"vase Tag has a receiver");
    bool vase_hit=false,station_hit=false;
    for(const auto& e:graph.DrainEffects()){vase_hit=vase_hit||(e.kind==MapEventKind::actor_trigger&&e.actor_reference==30);
        station_hit=station_hit||e.actor_reference==31;}
    (void)graph.Advance(1);for(const auto& e:graph.DrainEffects())station_hit=station_hit||e.actor_reference==31;
    Check(vase_hit&&!station_hit,"Trigger tower_rightvase reaches the vase and lures nobody");
}

void TestWiring(){
    const auto dir=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp";
    const auto scene=Read(dir/"quest_scene.cpp"),runtime=Read(dir/"quest_challenge_runtime.inl");
    Check(scene.find("sneak_tower::IsTowerCastClass(cls)")!=std::string::npos,"sneak cast admits the tower puppets and flyer");
    Check(scene.find("if(sneak_map&&sneak_tower::KeepsAuthoredHeight(cls))hovering=true;")!=std::string::npos,"flyer keeps its authored height");
    const auto audiohud=Read(dir/"quest_audiohud_runtime.inl");  // QuestScene::SpeakSpellCast
    Check(scene.find("SpeakSpellCast(state.projectile.spell,serial);")!=std::string::npos&&audiohud.find("s.sneak.loaded?sneak_tower::WhisperedIncantation(spell,random)")!=std::string::npos,
          "sneak casts whisper their incantation");
    // SpeechBusy covers the incantation channel only: a word played as a world effect could be heard
    // by the microphone and cast again.
    Check(audiohud.find("lumos::Incantation(false,")!=std::string::npos&&audiohud.find("PlaySpellCastWithIncantation(*spoken)")!=std::string::npos&&
          scene.find("lumos::Incantation(")==std::string::npos,"Lumos is spoken on the channel that closes voice casting");
    const auto pass=scene.find("const auto cloaked=[&state](std::size_t i)");
    Check(pass!=std::string::npos&&scene.find("!cloaked(i)&&(state.map_id",pass)!=std::string::npos&&scene.find("opacity<1||cloaked(i);",pass)!=std::string::npos,  // the Actor.Opacity route
          "cloaked pawn moves from the opaque pass to the translucent pass");
    const auto sneak_trigger=runtime.find("TriggerSneakActor(s.sneak,ref)");
    const auto vase_break=runtime.find("SneakVaseBreaksOnTrigger(IsSneakQuestMap(s.map_id),prop.breakable)");
    Check(sneak_trigger!=std::string::npos&&vase_break>sneak_trigger&&runtime.find("c.graph.Signal(ref)",vase_break)>runtime.find("if(broke)break;}",vase_break),
          "vase Trigger break follows the sneak receivers and signals nothing");
    Check(scene.find("if(state_->sneak.loaded)*target=AttachedCutsceneTarget(state_->world_audio,state_->doors,scene,*target);")!=std::string::npos,
          "sneak cutscene camera follows a CutMark on a Mover");
    Check(Read(dir/"quest_sneak_scene.inl").find("if(SneakClipsGuardMoves(runtime))move=")!=std::string::npos,"scene passes the guard wall clip");
    Check(cache::CookRevision(22)==55&&cache::CookRevision(23)==53/*story cast*/&&cache::CookRevision(5)==98/*foliage*/,"row 22 cook revision bumped alone");
}

void TestOwned(const std::filesystem::path& root){
    const auto census=wand::inspect_hp1_actor_visuals(root/"Maps/Lev4_Sneak.unr");
    Check(census.status==wand::Hp1ProfileStatus::ok,"Lev4_Sneak census: "+census.error);
    unsigned puppets=0,flyers_in_census=0;
    for(const auto& a:census.actors){const auto cls=AsciiFold(a.qualified_class_name);
        puppets+=cls==sneak_tower::kPuppetClass;flyers_in_census+=cls==sneak_tower::kFlyerClass;}
    Check(puppets==4&&flyers_in_census==1,"Lev4_Sneak places 4 MirrorOuterCylObj puppets and 1 QuidPlayer");
    // CutScene17 (freeNorbert) casts the four puppets.
    const auto cut17=std::ranges::find_if(census.actors,[](const auto& a){return AsciiFold(a.object_name)=="cutscene17";});
    Check(cut17!=census.actors.end(),"CutScene17 present");
    unsigned cast_puppets=0;
    for(const auto& p:cut17->serialized_properties)if(AsciiFold(p.name)=="cast"&&p.object_reference_serialized)
        for(const auto& a:census.actors)if(a.actor_reference==p.object_reference&&AsciiFold(a.qualified_class_name)==sneak_tower::kPuppetClass)++cast_puppets;
    Check(cast_puppets==4,"CutScene17 casts all four puppets");
    std::string error;const auto flyers=sneak_tower::LoadFlyers(census,{},&error);
    Check(flyers.size()==1&&error.empty()&&flyers[0].path_tag=="roundthetower"&&flyers[0].path.valid&&flyers[0].path.loop&&
          flyers[0].path.points.size()==7,"quidPlayer1 flies the 7-point RoundTheTower ring: "+error);
    auto f=flyers[0];
    for(unsigned i=0;i<30*30;++i)sneak_tower::Advance(f,1.F/30);
    Check(f.follower.laps>=1&&f.location[0]>4300&&f.location[0]<5800&&f.location[1]>3500&&f.location[1]<4700,"ring stays round the tower");
    // CutScene16 'Trigger tower_rightvase' reaches FlipendoVaseMing0 only.
    MapEventGraph graph;Check(graph.Load(census),"Lev4_Sneak event graph");
    const auto ming0=std::ranges::find_if(census.actors,[](const auto& a){return AsciiFold(a.object_name)=="flipendovaseming0";});
    Check(ming0!=census.actors.end()&&graph.Dispatch("tower_rightvase"),"tower_rightvase has a receiver");
    unsigned vases=0;bool ming0_hit=false;
    for(const auto& e:graph.DrainEffects())if(e.kind==MapEventKind::actor_trigger)
        for(const auto& a:census.actors)if(a.actor_reference==e.actor_reference&&sneak_tower::BreaksOnTrigger(AsciiFold(a.qualified_class_name))){
            ++vases;ming0_hit=ming0_hit||a.actor_reference==ming0->actor_reference;}
    Check(vases==1&&ming0_hit,"CutScene16 breaks FlipendoVaseMing0 alone");
    // CutScene17 'Preface CamMark0' aims at CutMark23, which Mover28 (AttachTag outsidetowerMark) carries.
    const auto mark=std::ranges::find_if(census.actors,[](const auto& a){return AsciiFold(a.object_name)=="cutmark23";});
    const auto mover=std::ranges::find_if(census.actors,[](const auto& a){return AsciiFold(a.object_name)=="mover28";});
    const auto attachments=world_audio::ResolveMoverAttachments(census);
    Check(mark!=census.actors.end()&&mover!=census.actors.end()&&attachments.contains(mark->actor_reference)&&
          attachments.at(mark->actor_reference)==mover->actor_reference,"CutMark23 rides outsidetowerMarkMover");
    // Lev4_Sneak2 places no tower cast class, so its cast and cook stay as they were.
    const auto sneak2=wand::inspect_hp1_actor_visuals(root/"Maps/Lev4_Sneak2.unr");
    Check(sneak2.status==wand::Hp1ProfileStatus::ok&&std::ranges::none_of(sneak2.actors,[](const auto& a){
        return sneak_tower::IsTowerCastClass(AsciiFold(a.qualified_class_name));}),"Lev4_Sneak2 has no tower cast class");
    // Every whispered cue exists in the owned HPSounds.u and lands in row 22's gameplay audio.
    FrontAssets assets;Check(LoadFrontAssets(root,&assets,kLev4SneakMapId),"row 22 front assets");
    for(const auto name:sneak_tower::kWhisperSounds)
        Check(GameplayDialogueIndex(assets,std::string(name)).has_value(),"whisper loaded: "+std::string(name));
    std::cout<<"OWNED_SNEAK_TOWER=PASS puppets="<<cast_puppets<<" flyer_points="<<flyers[0].path.points.size()
             <<" vase_trigger=flipendovaseming0 whispers="<<sneak_tower::kWhisperSounds.size()<<'\n';
}
// Retail HitWall is defined only in BaseSneakActor state RunLocation; patrol and
// RuningToStation walk (PHYS_Walking slides along walls). With a clip that blocks
// every step, row 22's guards still walk every patrol and nav segment and fire
// their PatrolPoint events, while a heard-Harry chase ends in LookAround at once.
void TestOwnedGuardWalks(const std::filesystem::path& root){
    const auto census=wand::inspect_hp1_actor_visuals(root/"Maps/Lev4_Sneak.unr");
    sneak::World base;std::string error;
    Check(census.status==wand::Hp1ProfileStatus::ok&&base.Load(census,&error),"Lev4_Sneak sneak world: "+error);
    const sneak::MoveFn wall=[](const sneak::Vec3& from,const sneak::Vec3&){return from;};
    const auto zero=[](unsigned){return 0U;};  // never the Rand(20)==1 LookAround detour
    sneak::PlayerView far;far.position={-1e6F,-1e6F,-1e6F};far.opacity=.5F;
    const auto walks=[&](sneak::World& w,float seconds,std::vector<sneak::Event>* events){
        std::vector<float> still(w.guards().size(),0);
        for(float t=0;t<seconds;t+=1.F/30){
            std::vector<sneak::Vec3> before;for(const auto& g:w.guards())before.push_back(g.location);
            std::vector<sneak::Mode> modes;for(const auto& g:w.guards())modes.push_back(g.mode);
            w.Advance(1.F/30,far,events,{},wall,zero);
            for(std::size_t i=0;i<w.guards().size();++i){
                const auto& g=w.guards()[i];
                const bool walking=(modes[i]==sneak::Mode::Patrol||modes[i]==sneak::Mode::RunToStation)&&g.mode==modes[i];
                still[i]=walking&&g.location==before[i]?still[i]+1.F/30:0;
                Check(still[i]<1,"row 22 guard stalls against the clip while walking: "+g.name);
            }
        }
    };
    sneak::World w=base;std::vector<sneak::Event> events;
    unsigned filch=0,dormant=0,authored_events=0;
    for(const auto& g:base.guards()){filch+=g.kind==sneak::Kind::Filch;if(!g.spawn_active){++dormant;(void)w.Trigger(g.actor_reference);}}
    for(const auto& p:base.points())authored_events+=!p.event_to_send.empty();
    Check(filch>0&&std::ranges::none_of(base.guards(),[](const auto& g){return g.kind==sneak::Kind::Norris;}),"row 22 guards are Filch only");
    walks(w,240,&events);
    unsigned moved=0,patrol_events=0;
    for(const auto& g:w.guards())moved+=std::hypot(g.location[0]-g.spawn[0],g.location[1]-g.spawn[1])>32;
    for(const auto& e:events)patrol_events+=e.kind==sneak::EventKind::PatrolEvent;
    Check(moved>0&&(authored_events==0||patrol_events>0),"row 22 guards walk their patrols through the clip");
    unsigned lured=0;
    for(std::size_t si=0;si<base.stations().size();++si){
        const auto& st=base.stations()[si];if(st.guard<0)continue;
        sneak::World l=base;auto& g=base.guards()[static_cast<std::size_t>(st.guard)];
        if(!g.spawn_active)(void)l.Trigger(g.actor_reference);
        (void)l.Trigger(st.actor_reference);
        walks(l,90,nullptr);
        Check(l.guards()[static_cast<std::size_t>(st.guard)].mode!=sneak::Mode::RunToStation,"lure run reaches its station: "+st.name);
        ++lured;
    }
    // A chase is the one move that clips: heard on stone, blocked at once, LookAround in place.
    sneak::World c=base;const auto& g0=c.guards()[0];
    if(!g0.spawn_active)(void)c.Trigger(g0.actor_reference);
    c.Advance(1.F/30,far,nullptr,{},wall,zero);
    const auto at=c.guards()[0].location;
    sneak::PlayerView heard;heard.position={at[0]+120,at[1],at[2]};heard.opacity=.5F;heard.moving=true;heard.surface=sneak::Surface::Stone;
    c.Advance(1.F/30,heard,nullptr,{},wall,zero);
    Check(c.guards()[0].mode==sneak::Mode::LookAround&&c.guards()[0].location==at,"blocked RunLocation chase ends in LookAround");
    std::cout<<"OWNED_SNEAK_GUARD_WALKS=PASS guards="<<base.guards().size()<<" dormant="<<dormant<<" moved="<<moved
             <<" patrol_events="<<patrol_events<<" lured_stations="<<lured<<'\n';
}
}  // namespace

int main(int argc,char** argv){try{
    TestRules();TestFlyer();TestGuardClip();TestVaseGraph();TestWiring();
    std::filesystem::path root;
    if(argc>1)root=argv[1];else if(const char* env=std::getenv("HPVR_TEST_HP1_DATA_ROOT"))root=env;
    if(!root.empty()&&std::filesystem::exists(root/"Maps/Lev4_Sneak.unr")){TestOwned(root);TestOwnedGuardWalks(root);}
    std::cout<<"SNEAK_TOWER_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"SNEAK_TOWER_TESTS=FAIL "<<e.what()<<'\n';return 1;}}
