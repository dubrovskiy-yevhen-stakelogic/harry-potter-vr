// Map 6 (Lev2_Inc_A): developer map switch, campaign flags, TriggerPound
// movers, the scene glue of the creature director and,
// with owned data (argv[1] = game root), the creature census, the creature
// encounters played through the director, and a start-to-exit walk of the
// owned event graph (classroom lesson -> greenhouses -> snare room -> doxy
// corridor -> tree elevator -> final room rain/carousels -> ChangeLevel).
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include "hpvr/quest_creature_sounds.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace wand=hpvr::wand;
namespace {
unsigned checks=0;
void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}

void TestTable(){
    // The developer switch only ever adds kMapDeveloperPreview rows.
    Check(!DeveloperQuestMapsEnabled()&&IsReachableQuestMap(6)==kShipFullCampaign&&ReachableQuestMapCount()==kShippedQuestMapCount,
          "release flows reach map 6 with the campaign");
    // Rows 6-29 are developer previews
    constexpr unsigned kPreviews[]={6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29};
    constexpr unsigned kPreviewCount=static_cast<unsigned>(sizeof(kPreviews)/sizeof(kPreviews[0]));
    auto is_preview=[&](unsigned id){for(const auto p:kPreviews)if(p==id)return true;return false;};
    for(unsigned id=0;id<kQuestMaps.size();++id)Check(HasDeveloperPreviewRules(id)==is_preview(id)&&IsDeveloperPreviewMap(id)==(is_preview(id)&&!IsShippedQuestMap(id)),"rows 6-29 carry the preview rules and ship with the campaign");
    SetDeveloperQuestMaps(true);
    bool listed=ReachableQuestMapCount()==6U+kPreviewCount&&ReachableQuestMapAt(5)->id==5&&!ReachableQuestMapAt(6U+kPreviewCount);
    for(unsigned i=0;i<kPreviewCount;++i)
        listed=listed&&IsReachableQuestMap(kPreviews[i])&&IsShippedQuestMap(kPreviews[i])==kShipFullCampaign&&ReachableQuestMapAt(6U+i)&&ReachableQuestMapAt(6U+i)->id==kPreviews[i];
    for(unsigned id=0;id<kQuestMaps.size();++id)if(id>5&&!is_preview(id))listed=listed&&!IsReachableQuestMap(id);
    Check(listed,"developer level select lists the previews in id order after map 5");
    for(unsigned id=0;id<6;++id)Check(IsReachableQuestMap(id),"shipped maps stay reachable");
    {
        // Saves: a map-6 run saves only while the developer switch is on.
        // Per-run directory: ctest -j runs the portable and owned map-6 tests at once.
        const auto dir=std::filesystem::temp_directory_path()/("hpvr-map6-tests-saves-"+
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::remove_all(dir);std::filesystem::create_directories(dir);
        ProgressSave save;save.map_id=6;save.phase=2;save.page=14;save.banked_beans=163;save.completed_maps=63;
        Check(WriteProgress(dir,0,&save),"a developer map-6 run saves");
        ProgressSave read;Check(ReadProgress(dir,0,&read)&&read.map_id==6,"and reads back");
        SetDeveloperQuestMaps(false);
        Check(WriteProgress(dir,1,&save)==kShipFullCampaign&&ReadProgress(dir,0,&read)==kShipFullCampaign,"without the switch map-6 saves are accepted exactly when the campaign ships");
        save.map_id=5;Check(WriteProgress(dir,1,&save),"shipped maps save either way");
        std::filesystem::remove_all(dir);
    }
    Check(IsReachableQuestMap(6)==kShipFullCampaign&&(ReachableQuestMapAt(6)==nullptr)==!kShipFullCampaign,"the switch turns back off");
    // New flags keep maps 0-5 on their former literal sets.
    for(unsigned id=0;id<6;++id){
        Check(HasGnomes(id)==(id==1||id==3||id==5),"gnome maps 1/3/5");
        Check(HasPlacedStars(id)==(id==1||id==3)&&(id!=1||PlacedStarCount(1)==8)&&(id!=3||PlacedStarCount(3)==6),"stars 1 (8) and 3 (6)");
        Check(HasWalkingSpellLesson(id)==(id==3),"Lev_Tut3 is the only shipped walking lesson map");
        Check(!HasCreatureRuntime(id)&&!IsDeveloperPreviewMap(id),"no shipped map runs the creature runtime");
        Check(world_fx::DrawEnabledForMap(id)&&!world_fx::LightGlowsForMap(id),"shipped maps draw their placed ParticleFX, light glows stay on rows 6+");
    }
    const auto* inc_a=FindQuestMap(6);
    Check(inc_a&&HasGnomes(6)&&HasPlacedStars(6)&&PlacedStarCount(6)==5&&HasWalkingSpellLesson(6)&&HasCreatureRuntime(6)&&
          HasCharmsScene(6)&&!HasGroundsRuntime(6)&&HasIncendioSpellProfile(6)&&UsesSharedLevelExit(6)&&ChallengeWorldVersion(6)==3&&
          inc_a->counts.challenge_scenes==9&&inc_a->counts.charms_blocks==3&&inc_a->next_stem=="lev2_inc_b"&&cache::CookRevision(6)==57/*foliage*/,
          "Lev2_Inc_A row: lesson, creatures, charms blocks, 9 scenes, exit to Inc_B, cook 47");
    Check(world_fx::DrawEnabledForMap(6),"map 6 draws world fx (rain, fountain spouts)");
    Check(cache::CookRevision(5)==98/*foliage*//* bMasked, map-5 lights, LightRadiusInner + statue yaw + contrast */&&cache::CookRevision(4)==82&&cache::CookRevision(3)==74/* teacher clips; light defaults */,"shipped cook revisions pinned");
}

void TestPoundingMover(){
    DoorDraw d;d.initial_state="triggerpound";
    Check(IsPoundingMover(d),"TriggerPound movers pound");
    d.looping=true;Check(!IsPoundingMover(d),"a LoopMover keeps its loop");
    d.looping=false;d.initial_state="triggertoggle";Check(!IsPoundingMover(d),"toggles do not pound");
}

void TestGlue(){
    Check(CreatureSpellOf(GestureSpell::Incendio)==creature_sys::Spell::Incendio&&CreatureSpellOf(GestureSpell::Flipendo)==creature_sys::Spell::Flipendo&&
          CreatureSpellOf(GestureSpell::Alohomora)==creature_sys::Spell::Alohomora&&CreatureSpellOf(GestureSpell::Wingardium)==creature_sys::Spell::WingardiumLeviosa,
          "GestureSpell maps to ESpellType");
    Check(IsCreatureDirectorClass("hog2.doxie1")&&IsCreatureDirectorClass("hub2.spikybush")&&!IsCreatureDirectorClass("tut1.tut1gnome"),
          "gnomes stay on the castle gnome controller");
    Check(CreatureSaveKind("hub2.spikybush")=='B'&&CreatureSaveKind("hog2.doxie1")=='D'&&CreatureSaveKind("hog2.devilssnare")==0,"save kinds");
    for(const auto* name:creature_sys::kCreatureSounds)Check(name&&*name&&std::string_view(name).find('.')==std::string_view::npos,"cue names are object names");
}

// Hook wiring in the Android sources: the director owns spells, triggers,
// SpecialEvent damage and restores; nothing of the stage-4 runtime remains.
void TestWiring(){
    const auto directory=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp";
    const auto read=[](const auto& path){std::ifstream input(path);Check(input.good(),"Android source available");
        return std::string{std::istreambuf_iterator<char>(input),{}};};
    const auto runtime=read(directory/"quest_creature_runtime.inl");
    const auto challenge=read(directory/"quest_challenge_runtime.inl");
    const auto incendio=read(directory/"quest_incendio_runtime.inl");
    const auto scene=read(directory/"quest_scene.cpp");
    const auto spell=challenge.find("if(ApplyCreatureSpell(c.impact_actor,s.projectile.spell,body))");
    Check(spell!=std::string::npos&&challenge.find("HandleIncendioSpell(s,c.impact_actor)",spell)!=std::string::npos,
          "projectile hits reach the director before the Incendio handler");
    Check(challenge.find("special_damage().Owns(ref)){(void)TriggerCreatureActor(ref,body);damage_event=true;}")!=std::string::npos,
          "SpecialEvent DamageInstigator goes to the director");
    Check(challenge.find("if(TriggerCreatureActor(ref,body))break;")!=std::string::npos,"actor triggers reach the director");
    Check(challenge.find("RestoreCreatures(s.creatures,p.activated_events)")!=std::string::npos,"restores replay remembered defeats");
    // CutScene6's Teleport and a later restore move the director's doxie, not only its draw.
    Check(scene.find("if(creature_cast::TeleportCreature(state.creatures,state.character_draws,track,target->position))continue;")!=std::string::npos&&
          runtime.find("!creature_cast::CastRunsItself(k,track))scripted.insert(")!=std::string::npos&&
          challenge.find("creature_cast::PlaceCreaturesAfterScenes(s.creatures,s.challenge.scenes,p.activated_events,resume_scene);")!=std::string::npos,
          "a cutscene Teleport reaches the director");
    const auto death=challenge.find("void QuestScene::BeginChallengeDeath(");
    Check(death!=std::string::npos&&challenge.find("s.creatures_pending_damage=0;",death)<challenge.find("void QuestScene::AdvanceChallengeDeath(",death),
          "deferred event damage is cleared at death");
    Check(runtime.find("if(cutscene){s.creatures_pending_damage=damage;damage=0;}")!=std::string::npos&&
          runtime.find("special_damage().Owns(e.actor)?event_damage:contact_damage")!=std::string::npos,
          "event damage bypasses the hurt window and a cutscene defers it");
    Check(runtime.find("s.platform_transport=AddVector(s.platform_transport,push);")!=std::string::npos,
          "BlockPlayer pushes the capsule instead of adding ray-blocking triangles");
    Check(challenge.find("AppendCreatureBlockers")==std::string::npos&&incendio.find("s.creatures.")==std::string::npos&&
          scene.find("initial_creatures")==std::string::npos,"no stage-4 creature runtime remains");
    Check(scene.find("cls==\"harrypotter.ronclass\"")!=std::string::npos,"the classmates pass the cast gate");
    // Mover audio has one owner on maps 5 and 6: the stage-1 mover_cue path,
    // not gated on world_audio.enabled, while the scene empties the tracker.
    Check(challenge.find("if(!PlaysAuthoredMoverSounds(s.map_id)||s.restoring||d.grid)return;")!=std::string::npos&&
          challenge.find("s.world_audio.enabled||!PlaysAuthoredMoverSounds")==std::string::npos&&
          scene.find("if(PlaysAuthoredMoverSounds(map_id)){state.world_audio.movers=world_audio::MoverAudioTracker{};")!=std::string::npos,
          "maps 5 and 6 keep their authored mover cues");
    // World audio runs on every row, map 0 and the broom rows included.
    Check(scene.find("        if(SetupWorldAudio(data_root,")!=std::string::npos&&
          scene.find("IsShippedQuestMap(map_id)&&!SetupWorldAudio(")==std::string::npos,
          "SetupWorldAudio runs on every map");
    // The idle bake rate follows the preview flag, not the shipped bit, so flipping
    // HPVR_SHIP_CAMPAIGN does not change the R6 bake of maps 6-29 under one CookRevision.
    Check(scene.find("const bool preview_cook=package_map&&HasDeveloperPreviewRules(package_map->id);")!=std::string::npos&&
          scene.find("preview_cook=package_map&&IsDeveloperPreviewMap(")==std::string::npos,
          "R6 preview cook rule is independent of the ship switch");
}

hpvr_hp1_player_start_report Start(const std::filesystem::path& map){
    hpvr_hp1_player_start_report start{};
    if(hpvr_hp1_load_player_start_utf8(map.string().c_str(),kMetersPerUnrealUnit,0,&start)!=HPVR_HP1_PROFILE_OK)throw std::runtime_error("player start");
    return start;
}
std::int32_t Named(const wand::Hp1ActorVisualCensus& census,std::string_view name){
    for(const auto& a:census.actors)if(AsciiFold(a.object_name)==AsciiFold(std::string(name)))return a.actor_reference;
    throw std::runtime_error("named actor missing: "+std::string(name));
}
const wand::Hp1ActorVisual& Actor(const wand::Hp1ActorVisualCensus& census,std::int32_t ref){
    for(const auto& a:census.actors)if(a.actor_reference==ref)return a;
    throw std::runtime_error("actor missing");
}

// Minimal cast: every director class with the clip names its controllers use.
std::vector<CharacterDraw> CreatureCast(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw){
    std::vector<CharacterDraw> cast;
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if(!IsCreatureDirectorClass(cls)||cls=="hog2.devilssnareencounter")continue;
        CharacterDraw draw;draw.actor_reference=a.actor_reference;draw.class_name=a.qualified_class_name;draw.object_name=a.object_name;
        draw.base_origin=ActorLocalPosition(a,start,yaw);
        for(const auto* clip:{"attack","extend","retract","idle","hold","hover","fly","spin","hover_to_fly","hover_to_spin","stun","wakeup","wilt"})
            draw.clips.emplace(clip,CharacterClip{0,1.0F,2});
        cast.push_back(std::move(draw));
    }
    return cast;
}

std::size_t CountEffects(const std::vector<creature_sys::Effect>& effects,creature_sys::EffectKind kind){
    return static_cast<std::size_t>(std::ranges::count_if(effects,[&](const auto& e){return e.kind==kind;}));
}

// Trigger3 (RepeatTriggerTime 5, ReTriggerDelay 5): Harry standing inside for
// 10.5 s at 72 Hz takes DamageEvent at t=0, 5 and 10. Leaving after 2 s and
// coming back at 3 s still repeats at 5 s (the pending Trigger.Timer).
void TestRepeatTrigger(const wand::Hp1ActorVisualCensus& census,CreatureRuntime& k){
    const auto trigger=k.repeat_triggers.begin()->first;
    const auto damage=std::ranges::find_if(k.census.special_damage,[](const auto& e){return e.damage==2;});
    Check(damage!=k.census.special_damage.end(),"the 2-point DamageEvent");
    const auto run=[&](float seconds,const std::function<bool(float)>& inside_at){
        MapEventGraph graph;Check(graph.Load(census,true),"graph loads");(void)graph.DrainEffects();
        k.repeat_timers.clear();
        std::vector<float> fired;bool was_inside=false;double t=0;
        const float step=1.F/72;
        for(unsigned tick=0;t<seconds;++tick,t+=step){
            const bool inside=inside_at(static_cast<float>(t));
            if(inside&&!was_inside)(void)graph.Touch(trigger);
            was_inside=inside;
            AdvanceCreatureRepeatTriggers(k,graph,step,false,[&](std::int32_t){return inside;});
            Check(graph.Advance(step),"graph advances");
            for(const auto& e:graph.DrainEffects())if(e.actor_reference==damage->actor)fired.push_back(static_cast<float>(t));
        }
        return fired;
    };
    const auto stay=run(10.5F,[](float){return true;});
    Check(stay.size()==3&&stay[0]<.05F&&std::abs(stay[1]-5)<.05F&&std::abs(stay[2]-10)<.05F,"Trigger3 repeats DamageEvent every 5 s");
    const auto back=run(5.5F,[](float t){return t<2||t>=3;});
    Check(back.size()==2&&std::abs(back[1]-5)<.05F,"re-entering keeps the pending 5 s repeat");
    const auto away=run(7.F,[](float t){return t<2||t>=6;});
    Check(away.size()==2&&std::abs(away[1]-6)<.05F,"the timer stops while Harry is away; re-entry touches at once");
}

void TestOwnedCreatures(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw){
    auto cast=CreatureCast(census,start,yaw);
    CreatureRuntime k;
    Check(LoadCreatureMetadata(census,start,yaw,cast,LoadMoverAttachments(census),k),"owned creature runtime loads");
    const auto& cc=k.census;
    Check(cc.snares.size()==5&&cc.encounters.size()==1&&cc.bushes.size()==30&&cc.doxies.size()==3&&k.tentacula()==8&&cc.gnomes.empty(),
          "5 snares + encounter, 30 bushes, 3 doxies, 8 tentacula; gnomes stay on the castle controller");
    Check(cc.special_damage.size()==2&&cc.blockers.size()==10&&k.repeat_triggers.size()==1&&k.repeat_triggers.begin()->second==5,
          "2 damaging SpecialEvents, 10 BlockPlayer, Trigger3 repeats every 5 s");
    const auto tree=Named(census,"BlockPlayer1");
    Check(k.blocker_movers.size()==1&&k.blocker_movers.contains(tree)&&k.blocker_movers.at(tree)==Named(census,"Mover51"),
          "TreeBlocker rides MoveTheBlockPlayer (Mover51)");
    // Frame: the director's Unreal positions land on the authored draws.
    for(const auto& d:cast){
        const auto back=k.frame.ToUnreal(d.base_origin);const auto& a=Actor(census,d.actor_reference);
        Check(std::abs(back[0]-a.location_unreal.x)<.1F&&std::abs(back[1]-a.location_unreal.y)<.1F,"scene <-> Unreal frame");
    }
    creature_sys::Context ctx;
    {const auto& ps=Actor(census,Named(census,"PlayerStart0")).location_unreal;ctx.harry={ps.x,ps.y,ps.z};}
    // SpecialEvent damage: DamageEvent 2 (snare room) and DeathEvent 500 (fall pit).
    std::set<float> amounts;
    for(const auto& e:cc.special_damage){
        Check(k.director.special_damage().Owns(e.actor)&&k.director.Owns(e.actor)&&k.director.TriggerActor(e.actor,ctx),"damage event fires");
        for(const auto& effect:k.director.DrainEffects())if(effect.kind==creature_sys::EffectKind::DamageHarry||effect.kind==creature_sys::EffectKind::PitDeath)
            amounts.insert(effect.kind==creature_sys::EffectKind::PitDeath?-1.F:effect.amount);
    }
    Check(amounts.contains(2.F)&&(amounts.contains(500.F)||amounts.contains(-1.F)),"DamageEvent 2 and the fall-pit DeathEvent");
    // During a cutscene the director drops SpecialEvent damage, so the scene
    // triggers it with cutscene=false and defers the damage itself.
    for(const auto& e:cc.special_damage){
        auto cut=ctx;cut.cutscene=CreatureTriggerCutscene(k,e.actor,true);
        Check(!cut.cutscene&&k.director.TriggerActor(e.actor,cut),"a SpecialEvent fires through a cutscene");
        Check(std::ranges::any_of(k.director.DrainEffects(),[](const auto& f){
            return f.kind==creature_sys::EffectKind::DamageHarry||f.kind==creature_sys::EffectKind::PitDeath;}),"its damage is emitted, not dropped");
    }
    Check(CreatureTriggerCutscene(k,cc.doxies.front().actor,true)&&!CreatureTriggerCutscene(k,cc.special_damage.front().actor,false),
          "other creatures keep the cutscene flag");
    TestRepeatTrigger(census,k);
    // Devil's Snare: grown plants (bTargetOnlyWhenFullyGrown) recede under
    // Incendio, wilt for good, and the encounter relays VinesDown once.
    {
        auto snare_ctx=ctx;snare_ctx.harry=cc.snares.front().position;snare_ctx.harry[0]+=300;
        unsigned vines=0,burnt=0;
        for(unsigned tick=0;tick<1200&&burnt<5;++tick){
            k.director.Advance(.05F,snare_ctx);
            PoseCreatures(k,cast,{});
            for(const auto& s:cc.snares)if(CreatureSpellTarget(k,s.actor)&&k.director.ApplySpell(s.actor,creature_sys::Spell::Incendio,snare_ctx)){
                for(const auto& e:k.director.DrainEffects())vines+=e.kind==creature_sys::EffectKind::TriggerEvent&&e.name=="vinesdown";
            }
            for(const auto& e:k.director.DrainEffects())vines+=e.kind==creature_sys::EffectKind::TriggerEvent&&AsciiFold(e.name)=="vinesdown";
            burnt=k.director.snares().defeated()?5:0;
        }
        for(unsigned tick=0;tick<200;++tick){k.director.Advance(.05F,snare_ctx);
            for(const auto& e:k.director.DrainEffects())vines+=e.kind==creature_sys::EffectKind::TriggerEvent&&AsciiFold(e.name)=="vinesdown";}
        Check(k.director.snares().defeated()&&vines==1,"burning the 5 owned snares relays VinesDown exactly once");
    }
    // Spiky bush: a spell hit shoots a last volley, then the bush withers,
    // stops colliding and hides (its 'wither' lives on the uncooked NoThorns mesh).
    {
        const auto& bush=cc.bushes.front();
        auto bush_ctx=ctx;bush_ctx.harry=bush.position;bush_ctx.harry[0]+=150;
        Check(k.director.ApplySpell(bush.actor,creature_sys::Spell::Incendio,bush_ctx)&&!k.director.bushes().spikes().empty(),"a hit bush shoots its spikes");
        for(unsigned tick=0;tick<80;++tick)k.director.Advance(.05F,bush_ctx);
        (void)k.director.DrainEffects();
        PoseCreatures(k,cast,{});
        auto draw=std::ranges::find(cast,bush.actor,&CharacterDraw::actor_reference);
        draw->clips.erase("wither");PoseCreatures(k,cast,{});
        Check(!CreatureSpellTarget(k,bush.actor)&&draw->collision_disabled&&!draw->enabled,"a withered bush hides, stops colliding and is no target");
        (void)k.director.ApplySpell(cc.bushes[1].actor,creature_sys::Spell::Flipendo,bush_ctx);
        Check(!k.director.bushes().spikes().empty()&&k.director.bushes().spikes().size()<=256,"spikes in flight (drawn as thorn meshes by TickFxProps)");
    }
    // Doxies: CutScene6's patrol trigger sends Doxie0 down PatrolPoint0-4;
    // Flipendo knocks every doxie out.
    {
        const auto& patrol=cc.patrol_triggers;
        Check(patrol.size()==1&&AsciiFold(patrol.front().event)=="doxie1","TriggerSetBaseCharOnPatrolPath targets Tag Doxie1");
        Check(k.director.TriggerActor(patrol.front().actor,ctx),"the patrol trigger reaches the director");
        for(const auto& d:cc.doxies)(void)k.director.TriggerActor(d.actor,ctx);
        std::set<std::int32_t> defeated;float damage=0;
        for(unsigned tick=0;tick<6000&&defeated.size()<3;++tick){
            auto doxie_ctx=ctx;
            for(const auto& pose:k.director.Poses())if(pose.actor==cc.doxies[tick/40%3].actor){doxie_ctx.harry=pose.position;doxie_ctx.harry[2]-=60;}
            k.director.Advance(.05F,doxie_ctx);PoseCreatures(k,cast,{});
            // The first 60 s let the doxies attack; then Harry fights back.
            if(tick>=1200&&tick%10==0)for(const auto& d:cc.doxies)if(CreatureSpellTarget(k,d.actor))(void)k.director.ApplySpell(d.actor,creature_sys::Spell::Flipendo,doxie_ctx);
            for(const auto& e:k.director.DrainEffects()){
                if(e.kind==creature_sys::EffectKind::Defeated)defeated.insert(e.actor);
                if(e.kind==creature_sys::EffectKind::DamageHarry)damage+=e.amount;
            }
        }
        Check(defeated.size()==3,"Flipendo defeats the three doxies");
        Check(damage>0,"doxies swoop and hurt Harry before they are beaten");
    }
    // Checkpoint: remembered defeats replay through activated_events.
    {
        const auto saved=k.director.Serialize();
        auto remembered=CreatureSavedActors(k,saved);std::ranges::sort(remembered);
        Check(std::ranges::binary_search(remembered,cc.encounters.front().actor)&&std::ranges::binary_search(remembered,cc.bushes.front().actor)&&
              std::ranges::all_of(cc.doxies,[&](const auto& d){return std::ranges::binary_search(remembered,d.actor);}),"defeats are remembered");
        Check(RestoreCreatures(k,remembered)&&k.director.Serialize()==saved,"a restore rebuilds the same defeats");
        Check(RestoreCreatures(k,{})&&!k.director.snares().defeated(),"a fresh restore regrows the snares");
    }
    // CutScene6 teleports Doxie0 out of its sealed cell to DoxTel; the director takes the move and keeps posing it.
    {
        const auto actor=std::ranges::find_if(census.actors,[](const auto& a){return AsciiFold(a.object_name)=="cutscene6";});
        IntroCutscene scene;
        Check(actor!=census.actors.end()&&LoadIntroCutscene(census,k.frame.start,k.frame.yaw,&scene,"cutscene6",false),"owned CutScene6 loads");
        const auto dox=std::ranges::find_if(scene.tracks,[&](const auto& t){return creature_cast::CastRunsItself(k,t);});
        Check(dox!=scene.tracks.end()&&std::ranges::count_if(scene.tracks,[&](const auto& t){return creature_cast::CastRunsItself(k,t);})==1,"only Dox runs itself");
        const auto mark=std::ranges::find_if(scene.locations,[](const auto& l){return AsciiFold(l.alias)=="doxtel";});
        Check(mark!=scene.locations.end(),"DoxTel is a mark");
        const auto at=[&]{for(const auto& d:k.director.doxies().doxies())if(d.config.actor==dox->actor_reference)return d.position;return creature_sys::Vec3{};};
        const auto near_mark=[&]{return creature_sys::Distance(at(),{-2373,-1459,129})<1;};
        Check(!near_mark(),"placed in the cell");
        Check(creature_cast::TeleportCreature(k,cast,*dox,mark->position)&&near_mark(),"Teleport DoxTel moves the director's doxie");
        const auto draw=std::ranges::find(cast,dox->actor_reference,&CharacterDraw::actor_reference);
        Check(draw!=cast.end()&&std::abs(draw->base_origin[0]+draw->cutscene_offset[0]-mark->position[0])<.01F&&
              std::abs(draw->base_origin[2]+draw->cutscene_offset[2]-mark->position[2])<.01F,"its draw is there the same tick");
        const std::map<std::int32_t,IntroCutscene> scenes{{actor->actor_reference,scene}};
        Check(RestoreCreatures(k,{actor->actor_reference})&&!near_mark(),"a rebuilt director starts at the placement");
        creature_cast::PlaceCreaturesAfterScenes(k,scenes,{},0);Check(!near_mark(),"scene not played: still in the cell");
        creature_cast::PlaceCreaturesAfterScenes(k,scenes,{actor->actor_reference},actor->actor_reference);Check(!near_mark(),"scene about to replay: still in the cell");
        creature_cast::PlaceCreaturesAfterScenes(k,scenes,{actor->actor_reference},0);Check(near_mark(),"scene played: back at DoxTel");
        Check(RestoreCreatures(k,{}),"clean again");
    }
    // BlockPlayer: a capsule inside a volume is pushed out; spells pass.
    {
        const auto& b=cc.blockers.front();
        const auto inside=k.frame.ToScene(b.position);
        const auto push=ResolveCreatureBlockers(k,inside);
        Check(DotVector(push,push)>0,"BlockPlayer pushes Harry out");
    }
}

// Walks the owned event graph the way the scene reducer does: movers arrive
// (Signal), cutscenes run their "Trigger X" lines, gnomes are stunned.
struct Walk {
    MapEventGraph& graph;const wand::Hp1ActorVisualCensus& census;const ChallengeRuntime& challenge;
    std::map<std::int32_t,unsigned> moved,actors,particles;std::set<std::int32_t> scenes;std::string travel;
    std::map<std::int32_t,unsigned> signals;
    void Effects(){
        for(unsigned pass=0;pass<64;++pass){
            const auto effects=graph.DrainEffects();if(effects.empty())break;
            std::vector<std::int32_t> arrive;
            for(const auto& e:effects){
                switch(e.kind){
                case MapEventKind::mover_trigger:++moved[e.actor_reference];arrive.push_back(e.actor_reference);break;
                case MapEventKind::cutscene_start:
                    if(scenes.insert(e.actor_reference).second)if(const auto scene=challenge.scenes.find(e.actor_reference);scene!=challenge.scenes.end())
                        for(const auto& track:scene->second.tracks)for(const auto& line:track.commands){
                            const auto folded=AsciiFold(line);
                            if(folded.starts_with("trigger "))(void)graph.Dispatch(folded.substr(8));
                            if(folded.starts_with("changelevel "))travel=QuestLevelStem(line.substr(12));
                        }
                    break;
                case MapEventKind::actor_trigger:
                    if(Find(e.actor_reference)&&particle_fx::IsParticleFxClass(Find(e.actor_reference)->class_name))++particles[e.actor_reference];
                    else ++actors[e.actor_reference];
                    break;
                case MapEventKind::level_travel:travel=e.asset_path;break;
                default:break;
                }
            }
            for(const auto ref:arrive)if(signals[ref]++<4)(void)graph.Signal(ref);
        }
    }
    const MapEventNode* Find(std::int32_t ref)const{return graph.Find(ref);}
    void Run(float seconds){for(float t=0;t<seconds;t+=.25F){(void)graph.Advance(.25F);Effects();}Effects();}
    std::int32_t Ref(std::string_view name)const{return Named(census,name);}
    bool Moved(std::string_view name)const{return moved.contains(Ref(name));}
    bool Touch(std::string_view name){const bool ok=graph.Touch(Ref(name));Run(3);return ok;}
    bool Spell(std::string_view name){const bool ok=graph.Spell(Ref(name));Run(3);return ok;}
    void Stun(std::string_view name){(void)graph.Signal(Ref(name));Run(.5F);}
};

void TestOwnedWalk(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw){
    MapEventGraph graph;Check(graph.Load(census,true),"owned graph loads with retail dispatcher delays");
    ChallengeRuntime challenge;
    Check(LoadChallengeMetadata(census,start,yaw,challenge,FindQuestMap(6)->counts.challenge_scenes,false,true,true),"9 cutscenes load");
    Walk w{graph,census,challenge};
    // 1. Classroom: CutScene0 -> SpellLearnTrigger lesson -> EndCut -> CutScene1.
    Check(graph.Dispatch("spelllearntrigger"),"CutScene0 triggers SpellLearnTrigger");w.Run(.5F);
    const auto lesson=w.Ref("SpellLearnTrigger1");
    Check(w.actors.contains(lesson),"the lesson trigger reaches the runtime (StartCharmsLesson)");
    Check(graph.Signal(lesson),"a learned lesson signals its Event");w.Run(1);
    Check(w.scenes.contains(w.Ref("CutScene1"))&&(w.Moved("Mover44")||w.Moved("Mover0")),"EndCut plays CutScene1, which opens ClassDoor");
    // 2. Greenhouse 1: Flipendo switch -> glass doors -> three gnomes -> R2 door.
    Check(w.Spell("spellTrigger11")&&w.Moved("Mover29")&&w.Moved("Mover30")&&w.Moved("Mover32"),"GreenHouseFlip1 opens greenhouse 1");
    for(const auto* g:{"Tut1Gnome0","Tut1Gnome1","Tut1Gnome2"}){Check(w.actors.contains(w.Ref(g)),"GnomeAA wakes the gnomes");w.Stun(g);}
    Check(w.Moved("Mover36")&&w.Moved("Mover17"),"Counter3 opens GreenhouseR2Door");
    // 3. Greenhouse 2: tentacula intro, Incendio spellTrigger0 -> doors + CutScene7.
    Check(w.Touch("CutScene4")&&w.scenes.contains(w.Ref("CutScene4")),"CutScene4 introduces the tentacula");
    Check(w.Spell("spellTrigger0")&&w.Moved("Mover31")&&w.scenes.contains(w.Ref("CutScene7")),"GreenhouseVT1hit opens the doors");
    Check(w.actors.contains(w.Ref("VenomousTent28")),"GreenhouseVT1hit reaches the VT2 head");
    // 4. Fountain room: four shelf switches -> SecretCounter -> tree, stairs, blocker.
    for(const auto* s:{"spellTrigger1","spellTrigger10","spellTrigger8","spellTrigger9"})Check(w.Spell(s),"shelf switch");
    w.Run(20);
    Check(w.Moved("Mover38")&&w.Moved("Mover51"),"SecretCounter sinks the tree and lifts TreeBlocker");
    Check(w.Touch("Trigger7"),"basement trigger");
    for(const auto* g:{"Tut1Gnome3","Tut1Gnome4"}){Check(w.actors.contains(w.Ref(g)),"GnomeBB wakes the basement gnomes");w.Stun(g);}
    Check(w.actors.contains(w.Ref("SpawnThingy20")),"GnomeDead -> Counter4 -> SpawnWizardCard spawns the Scamander card");
    // 5. Alohomora double doors.
    Check(w.Spell("spellTrigger12")&&w.Moved("Mover3")&&w.Moved("Mover4"),"DoubleDoors open");
    // 6. Doxy cutscene + Devil's Snare room: VinesDown swings the branches.
    Check(w.Touch("CutScene6")&&w.scenes.contains(w.Ref("CutScene6")),"CutScene6 introduces the doxy");
    Check(w.actors.contains(w.Ref("TriggerSetBaseCharOnPatrolPath0"))&&w.actors.contains(w.Ref("Doxie0")),
          "CutScene6 sends Doxie0 on patrol and releases it");
    Check(graph.Dispatch("vinesdown"),"VinesDown");w.Run(1);
    Check(w.Moved("Mover58")&&w.Moved("Mover59")&&w.Moved("Mover28")&&w.Moved("Mover55"),"VinesDown swings the four branches");
    // 7. Doxy corridor: Alohomora -> Mover73/74 -> doxieCV releases Doxie1/2.
    Check(w.Spell("spellTrigger6"),"cvdis");w.Run(1);
    Check(w.Moved("Mover73")&&w.Moved("Mover74")&&w.actors.contains(w.Ref("Doxie1"))&&w.actors.contains(w.Ref("Doxie2")),"doxieCV releases the corridor doxies");
    // 8. Tentacula tree elevator.
    Check(w.Touch("Trigger9")&&w.Moved("Mover23"),"GreenhouseR5Door");
    Check(w.Spell("spellTrigger17"),"TreeElevatorFlip");Check(w.Moved("Mover72"),"the elevator flip switch turns");
    // 9. Upper level: GnomeCC -> four gnomes -> CVdoor2.
    Check(w.Touch("Trigger10")&&w.Moved("Mover25"),"GreenhouseR6Door");
    Check(w.Touch("Trigger22"),"GnomeCC");
    for(const auto* g:{"Tut1Gnome5","Tut1Gnome6","Tut1Gnome7","Tut1Gnome8"}){Check(w.actors.contains(w.Ref(g)),"GnomeCC wakes four gnomes");w.Stun(g);}
    Check(w.Moved("Mover60"),"CVcounter opens CVdoor2");
    // 10. Final room: padlock, Wingardium puzzle -> BringTheRain, carousels, final doors.
    Check(w.Spell("spellTrigger19")&&w.Moved("Mover41"),"ALD2 opens");
    for(const auto* t:{"Trigger5","Trigger0","Trigger16"})Check(w.Touch(t),"a block lands on a piston plate");
    w.Run(2);
    Check(w.Moved("Mover52"),"GHWingCounter raises WingPuzzleComplete");
    w.Run(3);
    unsigned rain=0;
    for(const auto& [ref,count]:w.particles)if(AsciiFold(Actor(census,ref).tag)=="jordantherainmaker")++rain;
    Check(rain==2,"BringTheRain toggles both JordanTheRainmaker emitters");
    Check(w.Spell("spellTrigger3"),"StartRound");w.Run(10);
    for(const auto* m:{"Mover2","Mover40","Mover39"})Check(w.Moved(m),"the three TriggerPound carousels start");
    Check(w.Moved("Mover53")&&w.Moved("Mover54"),"OpenFinalDoors after 8 s");
    // 11. Exit: CutScene2 walks Harry out through ChangeLevel Lev2_Inc_B.
    Check(w.Touch("CutScene2")||w.scenes.contains(w.Ref("CutScene2")),"CutScene2 touch");
    Check(w.scenes.contains(w.Ref("CutScene2"))&&w.travel=="lev2_inc_b","the level exits to Lev2_Inc_B");
    Check(graph.healthy(),"the graph stays healthy start to exit");
    std::cout<<"OWNED_INC_A_WALK=PASS movers="<<w.moved.size()<<" scenes="<<w.scenes.size()<<" actors="<<w.actors.size()
        <<" rain="<<rain<<" exit="<<w.travel<<'\n';
}

// Row 12 (kMapCreatures + kMapFire1Runtime): every FireCrab and pain zone has
// one controller. fire1::Level owns them; the director keeps the rest.
void TestOwnedFire1Ownership(const std::filesystem::path& root){
    const auto map=root/"Maps/Lev2_fire1.unr";
    Check(HasCreatureRuntime(12)&&HasFire1Runtime(12),"row 12 runs the director and fire1::Level");
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(map);
    Check(census.status==hpvr::wand::Hp1ProfileStatus::ok,"owned Lev2_fire1 census");
    const auto topology=hpvr::wand::load_hp1_bsp_topology(map);
    const auto start=Start(map);const float yaw=start.rotation_units[1]*kTau/65536;
    const auto cast=CreatureCast(census,start,yaw);
    CreatureRuntime shared,owned;
    Check(LoadCreatureMetadata(census,start,yaw,cast,LoadMoverAttachments(census),shared,&topology),"director loads Lev2_fire1 unfiltered");
    Check(shared.census.crabs.size()==2&&!shared.census.pain_zones.empty(),"the unfiltered census claims 2 FireCrabs and the pain zones");
    Check(LoadCreatureMetadata(census,start,yaw,cast,LoadMoverAttachments(census),owned,&topology,creature_sys::CreatureOwnerRow{12}),"director loads Lev2_fire1 for row 12 (fire1 owns crabs)");
    fire1::Level level;Check(level.Load(census,topology.zone_actor_references),"fire1::Level loads");
    Check(level.crabs.crabs().size()==2&&level.pain_zones.pain_count()>0,"fire1 owns 2 FireCrabs and the pain zones");
    Check(owned.census.crabs.empty()&&owned.census.pain_zones.empty()&&owned.tentacula()>0&&!owned.census.doxies.empty(),
          "the director keeps tentacula and doxies, not crabs or pain zones");
    for(const auto& a:census.actors){
        const auto ref=a.actor_reference;
        Check(!(CreatureOwned(owned,ref)&&(level.Targetable(ref)||level.crabs.IsCrab(ref))),"no actor is director-owned and fire1-targetable");
    }
    for(const auto& c:level.crabs.crabs())Check(!owned.census.class_of.contains(c.actor),"fire1 crabs are not in the director census");
    std::cout<<"OWNED_FIRE1_OWNERSHIP=PASS crabs="<<level.crabs.crabs().size()<<" director_pain_zones="<<owned.census.pain_zones.size()<<'\n';
}

// Lev2_Inc_A meshes with gaps in their data: GreenhouseHPlant1 (x6) and GryfCoatRack (None
// Textures[] slots), hermioneclass (None slot 4) and nevilleclass (mesh bone Line02 the Animation
// never names). All load with their animation.
void TestOwnedSkippedMeshes(const std::filesystem::path& root){
    const auto hp=(root/"System/HarryPotter.u").string(),props=(root/"System/HProps.u").string();
    for(const auto& [package,mesh]:{std::pair{hp,1758},std::pair{hp,1783}}){
        LoadedCharacterMesh loaded;Check(LoadCharacterMesh(package,mesh,0,&loaded)&&!loaded.vertices.empty()&&!loaded.frames.empty(),
            "hermioneclass / nevilleclass meshes load with their idle animation");
        Check(std::ranges::all_of(loaded.frames,[](const auto& f){return std::isfinite(f.position_m[0])&&std::isfinite(f.position_m[1])&&std::isfinite(f.position_m[2]);}),
            "classmate frames are finite");
    }
    for(const auto mesh:{1107,1167}){
        hpvr_hp1_skeletal_mesh_report query{};
        Check(hpvr_hp1_load_skeletal_mesh_utf8(props.c_str(),mesh,kMetersPerUnrealUnit,nullptr,0,nullptr,0,&query)==HPVR_HP1_PROFILE_BUFFER_TOO_SMALL&&
              query.required_vertex_count>0&&query.decoded_texture_count==query.material_count,"GreenhouseHPlant1 / GryfCoatRack meshes decode every material");
    }
    // Neville's Animation names 77 of the mesh's 78 bones; the extra bone keeps its reference pose.
    const auto skin=wand::load_hp1_skeletal_skin(hp,1783);const auto anim=wand::load_hp1_animation(hp,skin.census.animation_reference);
    Check(skin.bones.size()==anim.bones.size()+1,"sknevilleclassMesh carries one bone more than its Animation");
    const auto pose=wand::sample_hp1_skeletal_animation(skin,anim,0,.5F,true,false);
    Check(pose.status==wand::Hp1ProfileStatus::ok&&pose.points.size()==skin.points.size(),"Neville samples by bone name");
    // A mismatched skeleton whose Animation names a bone the mesh lacks is still rejected.
    auto broken=anim;broken.bones.back().name="NoSuchBone";
    Check(wand::sample_hp1_skeletal_animation(skin,broken,0,.5F,true,false).status!=wand::Hp1ProfileStatus::ok,"unknown animation bones stay rejected");
    std::cout<<"OWNED_INC_A_SKIPPED_MESHES=PASS classmates=3 greenhouse_hplant=1107 gryf_coat_rack=1167"<<std::endl;
}

// World audio: Spinner2's MoveAmbientSound (lantern_creak) and the doxies'
// wing loop play through the mixer; map 6's one-shot mover cues stay on mover_cue.
// Row 6 (the scene sets fail_and_ambient_only on every authored-mover row after chapter one): the full
// tracker stays loaded, ObserveWorldMover queues only its FailSound, and the tracker's AmbientActive
// drives the creak. Map 5 keeps the emptied tracker.
void TestOwnedWorldAudio(const std::filesystem::path& root,const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw){
    Check(PlaysAuthoredMoverSounds(6)&&!UsesChapterOneRules(6)&&PlaysAuthoredMoverSounds(5)&&UsesChapterOneRules(5),
          "row 6 takes the fail_and_ambient_only tracker, map 5 the emptied one");
    {const auto read=[](const std::filesystem::path& path){std::ifstream input(path);Check(input.good(),"Android source available");
         return std::string{std::istreambuf_iterator<char>(input),{}};};
     const auto directory=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp";
     const auto scene=read(directory/"quest_scene.cpp"),audio=read(directory/"quest_world_audio.inl");
     Check(scene.find("if(PlaysAuthoredMoverSounds(map_id)&&!UsesChapterOneRules(map_id))state.world_audio.fail_and_ambient_only=true;")!=std::string::npos&&
           scene.find("=AmbientOnlyMoverTracker(")==std::string::npos&&
           audio.find("if(w.fail_and_ambient_only&&!d.grid&&cue.cue!=world_audio::MoverCue::fail)continue;")!=std::string::npos,
           "row 6 mover audio: one owner, the filtered tracker");}
    WorldAudioRuntime w;
    Check(LoadWorldAudio(root,root/"Maps/Lev2_Inc_A.unr",census,start,yaw,w),"map-6 world audio loads");
    const auto mover40=Named(census,"Mover40"),loop1=Named(census,"LoopMover1");
    Check(w.mover_loops.contains(mover40)&&w.mover_loops.contains(loop1),"Mover40 lantern_creak and LoopMover1 fountain loops are banked");
    Check(std::ranges::count_if(w.movers.specs(),[](const auto& spec){return !spec.move_ambient.empty();})==2,
        "the full tracker carries the two MoveAmbientSound movers");
    auto observed=w.movers;
    (void)observed.Observe(mover40,{});
    const auto cues=observed.Observe(mover40,{true,1,false,1,0,0});
    Check(std::ranges::none_of(cues,[](const auto& cue){return cue.cue==world_audio::MoverCue::fail;})&&observed.AmbientActive(mover40),
          "a moving Spinner2 queues no FailSound and its creak loop is active");
    (void)observed.Observe(mover40,{false,1,true,1,1,0});
    Check(!observed.AmbientActive(mover40),"the creak stops when it stops");
    // Doxies: PostBeginPlay PlaySound(doxy_wing_loop, 3.2, radius 2000).
    Check(w.actor_loops.size()==3&&std::ranges::all_of(w.actor_loops,[&](const auto& entry){
        return entry.second.sound<w.loop_bank.size()&&AsciiFold(w.loop_bank[entry.second.sound].key)=="doxy_wing_loop"&&
            std::abs(entry.second.radius_m-2000*kMetersPerUnrealUnit)<1e-4F;}),"three doxies carry the wing loop");
    auto cast=CreatureCast(census,start,yaw);
    CreatureRuntime k;Check(LoadCreatureMetadata(census,start,yaw,cast,LoadMoverAttachments(census),k),"creatures load");
    UpdateCreatureLoopEmitters(k,w);
    Check(w.actor_emitters.size()==3,"every live doxie emits its wing loop");
    const auto& first=w.actor_emitters.front();
    w.static_emitters.clear();w.mover_loops.clear();
    UpdateWorldAmbient(w,{},first.position);
    Check(std::ranges::any_of(w.voices,[&](const auto& v){return v.sound==first.sound&&v.gain>0;}),"the nearest doxie's wing loop takes a mixer voice");
    // A defeated doxie flies off (KillDoxie) and goes silent.
    creature_sys::Context ctx;{const auto& ps=Actor(census,Named(census,"PlayerStart0")).location_unreal;ctx.harry={ps.x,ps.y,ps.z};}
    for(const auto& d:k.census.doxies)(void)k.director.TriggerActor(d.actor,ctx);
    std::set<std::int32_t> defeated;
    for(unsigned tick=0;tick<6000&&defeated.size()<3;++tick){
        auto doxie_ctx=ctx;
        for(const auto& pose:k.director.Poses())if(pose.actor==k.census.doxies[tick/40%3].actor){doxie_ctx.harry=pose.position;doxie_ctx.harry[2]-=60;}
        k.director.Advance(.05F,doxie_ctx);PoseCreatures(k,cast,{});
        if(tick%10==0)for(const auto& d:k.census.doxies)if(CreatureSpellTarget(k,d.actor))(void)k.director.ApplySpell(d.actor,creature_sys::Spell::Flipendo,doxie_ctx);
        for(const auto& e:k.director.DrainEffects())if(e.kind==creature_sys::EffectKind::Defeated)defeated.insert(e.actor);
    }
    Check(defeated.size()==3,"Flipendo defeats the doxies");
    for(unsigned tick=0;tick<200;++tick){k.director.Advance(.05F,ctx);(void)k.director.DrainEffects();}
    UpdateCreatureLoopEmitters(k,w);
    Check(w.actor_emitters.empty(),"defeated doxies drop their wing loop");
    std::cout<<"OWNED_INC_A_WORLD_AUDIO=PASS move_ambient=2 wing_loops=3 after_fight="<<w.actor_emitters.size()<<std::endl;
}

void TestOwned(const std::filesystem::path& root){
    const auto map=root/"Maps/Lev2_Inc_A.unr";
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(map);
    Check(census.status==hpvr::wand::Hp1ProfileStatus::ok,"owned Lev2_Inc_A census");
    const auto start=Start(map);
    Check(UprightPlayerStart(start)&&start.rotation_units[2]==416,"PlayerStart0's stray 416-unit roll is accepted, the yaw kept");
    const float yaw=start.rotation_units[1]*kTau/65536;
    TestOwnedCreatures(census,start,yaw);
    TestOwnedWalk(census,start,yaw);
    TestOwnedSkippedMeshes(root);TestOwnedWorldAudio(root,census,start,yaw);
    // Classmates are in the census the cast gate admits.
    unsigned classmates=0;
    for(const auto& a:census.actors){const auto cls=AsciiFold(a.qualified_class_name);
        classmates+=cls=="harrypotter.ronclass"||cls=="harrypotter.hermioneclass"||cls=="harrypotter.nevilleclass";}
    Check(classmates==3,"ronclass0, hermioneclass0 and nevilleclass0");
    Check(chest::RewardCardId("hprops.wcscamander")==19&&campaign::CardMask(19)!=0,"WCScamander is folio card 19");
    // Shipped maps place no doxie, so their graph fingerprints are unchanged.
    for(unsigned id=0;id<6;++id){
        const auto shipped=hpvr::wand::inspect_hp1_actor_visuals(root/std::string(FindQuestMap(id)->package_path));
        Check(std::ranges::none_of(shipped.actors,[](const auto& a){return AsciiFold(a.qualified_class_name)=="hog2.doxie1";}),
              "maps 0-5 place no doxie (graph unchanged)");
        Check(std::ranges::none_of(shipped.actors,[](const auto& a){return AsciiFold(a.qualified_class_name)=="engine.mover"&&AsciiFold(a.initial_state)=="triggerpound";}),
              "maps 0-5 place no TriggerPound mover");
        Check(std::ranges::none_of(shipped.actors,[](const auto& a){return std::ranges::any_of(a.serialized_properties,[](const auto& p){
            return AsciiFold(p.name)=="spawnclass"&&!p.object_path.empty()&&AsciiFold(p.object_path.back())=="wcscamander";});}),
              "maps 0-5 spawn no Scamander card (their card masks are unchanged)");
        const auto ps=Start(root/std::string(FindQuestMap(id)->package_path));
        Check(ps.rotation_units[0]==0&&ps.rotation_units[2]==0,"shipped player starts stay level");
    }
    std::cout<<"OWNED_INC_A_CREATURES=PASS snares=5 bushes=30 doxies=3 tentacula=8 blockers=10 classmates=3\n";
}
}  // namespace

int main(int argc,char** argv){
    try{
        TestTable();TestPoundingMover();TestGlue();TestWiring();
        if(argc==2){TestOwned(argv[1]);TestOwnedFire1Ownership(argv[1]);}
        std::cout<<"MAP6_TESTS=PASS checks="<<checks<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<"MAP6_TESTS=FAIL "<<e.what()<<" after "<<checks<<" checks\n";return 1;}
}
