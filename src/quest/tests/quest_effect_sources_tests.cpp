// Audio gaps: effect sources for the legacy one-shot callers, the
// restore pool clear, FailSound / MoveAmbientSound on authored-cue rows and the
// PCVR world-audio cache plan. CPU-only quest_scene.cpp, like the world-audio
// scene tests; argv[1] (owned HP root) adds the owned-data plan checks.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include "hpvr/quest_ambient_audio_plan.h"
#include "hpvr/quest_frontend.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const std::string& why){++checks;if(!value)throw std::runtime_error(why);}

void TestSlotTable(){
    using effect_mix::Slot;using effect_mix::RetailSoundSlot;
    // Read from the shipped UnrealScript (see quest_effect_sources.h).
    Check(RetailSoundSlot("HPSounds.critters2_sfx.doxy_attack3")==Slot::talk&&RetailSoundSlot("doxy_ouch2")==Slot::talk,"Doxie lines: SLOT_Talk");
    Check(RetailSoundSlot("HPSounds.gnome_sfx.laugh1")==Slot::talk&&RetailSoundSlot("HPSounds.gnome_sfx.fall3")==Slot::talk&&
          RetailSoundSlot("HPSounds.gnome_sfx.jump2")==Slot::talk&&RetailSoundSlot("HPSounds.gnome_sfx.dazed1")==Slot::talk,"gnome voice: SLOT_Talk");
    Check(RetailSoundSlot("HPSounds.gnome_sfx.spoth4")==Slot::talk&&RetailSoundSlot("taunt2")==Slot::talk,"gnome spot/taunt: SLOT_Talk");
    Check(RetailSoundSlot("HPSounds.gnome_sfx.hit2")==Slot::misc&&RetailSoundSlot("HPSounds.gnome_sfx.pant4")==Slot::misc,"gnome hit/pant: SLOT_Misc");
    Check(RetailSoundSlot("hit2")==Slot::none&&RetailSoundSlot("fall1")==Slot::none,"ambiguous bare names stay SLOT_None");
    Check(RetailSoundSlot("chest_landing")==Slot::misc&&RetailSoundSlot("HPSounds.Hub1_sfx.chest_landing")==Slot::misc,"chest: PlaySound default SLOT_Misc");
    Check(RetailSoundSlot("owl_hoot2")==Slot::misc&&RetailSoundSlot("armor_head_move1")==Slot::misc&&RetailSoundSlot("Armour_Clinks_03")==Slot::misc,
          "owl and knight: PlaySound default SLOT_Misc");
    // Bare PlaySound(snd): the native default SLOT_Misc (Hub2 spiky bush, RollLog, DevilsSnare hits).
    for(const auto* misc:{"spiky_bush_shootlots3","HPSounds.Hub2_sfx.big_boulder_roll","big_boulder_thump","HPSounds.critters_sfx.DS_Hit_01",
                          "HPSounds.Hub5_sfx.DS_Hit_05_Long","DS_grows1","DS_pod_hit2","doxy_wing_loop","wizardcard_rotate",
                          "HPSounds.critters2_sfx.gargoyle_eyes_growl"})
        Check(RetailSoundSlot(misc)==Slot::misc,std::string("bare PlaySound -> SLOT_Misc: ")+misc);
    Check(RetailSoundSlot("HPSounds.Critters_sfx.firecrab_attack")==Slot::interact,"fire crab bolt: SLOT_Interact");
    for(const auto* none:{"snail_slither1","snail_ouch2","vt_small_attack3","HPSounds.firecrab_sfx.Fire_Crab_SeeHarry",
                          "spiky_bush_wilt","s_dor_sque",""})
        Check(RetailSoundSlot(none)==Slot::none,std::string("SLOT_None: ")+none);
    // A slot recorded on the creature effect wins over the name; out-of-range values fall back.
    Check(effect_mix::EffectSlot(0,"HPSounds.Hub5_sfx.DS_Hit_01")==Slot::none&&effect_mix::EffectSlot(1,"HPSounds.gnome_sfx.spoth1")==Slot::misc&&
          effect_mix::EffectSlot(-1,"HPSounds.gnome_sfx.spoth1")==Slot::talk&&effect_mix::EffectSlot(9,"doxy_ouch1")==Slot::talk,
          "recorded slot first, the table otherwise");
}

void TestLegacySource(){
    using effect_mix::Slot;using effect_mix::LegacyEffectSource;
    for(unsigned map=0;map<=kLastChapterOneMapId;++map){
        const auto s=LegacyEffectSource(map,42,Slot::talk);
        Check(s.actor==-1&&s.slot==Slot::none,"chapter-one rows stay anonymous (shipped mix unchanged)");
    }
    for(const auto& row:kQuestMaps)if(!UsesChapterOneRules(row.id)){
        const auto s=LegacyEffectSource(row.id,42,"doxy_attack3");
        Check(s.actor==42&&s.slot==Slot::talk,"later rows carry actor and retail slot");
    }
    Check(LegacyEffectSource(6,-1,Slot::talk).actor==-1&&LegacyEffectSource(6,-1,Slot::talk).slot==Slot::none,"unknown actor is anonymous");
    const std::vector<std::int32_t> actors{7,8};
    Check(effect_mix::SoundActorAt(actors,2,1)==8&&effect_mix::SoundActorAt(actors,3,1)==-1&&effect_mix::SoundActorAt(actors,2,2)==-1,
          "index-aligned actors, anonymous on a mismatch");
}

// What the sources change in the pool, with the same requests QuestAudio::PlayWorldEffectFrom submits.
void TestMixerEffect(){
    using namespace effect_mix;
    std::vector<std::vector<std::int16_t>> gameplay,world;
    for(int i=0;i<4;++i)gameplay.emplace_back(48000,static_cast<std::int16_t>(1000));
    ClipBanks banks;banks.banks={&gameplay,&world};
    const auto request=[](std::uint32_t clip,EffectSource source){
        EffectRequest r;r.bank=kGameplayBank;r.clip=clip;r.gain=.5F;r.source=source.actor;r.slot=source.slot;return r;};
    const auto active=[](const EffectMixer& m){std::size_t n=0;for(std::size_t i=0;i<kVoiceCount;++i)n+=m.Inspect(i).active;return n;};
    const auto run=[&](EffectMixer& m,std::size_t samples){m.BeginBlock(banks);for(std::size_t i=0;i<samples;++i)(void)m.NextSample(banks);};
    {   // Map 0 knights (two actors, same armor clip, same frame): anonymous -> one voice.
        EffectMixer m;
        Check(m.Submit(request(1,LegacyEffectSource(0,10,Slot::misc)))&&m.Submit(request(1,LegacyEffectSource(0,11,Slot::misc))),"queued");
        run(m,64);Check(active(m)==1&&m.Stats().merged==1,"chapter one: same clip merges by clip (unchanged)");
    }
    {   // The same pair on a later row: two creatures, two channels.
        EffectMixer m;
        (void)m.Submit(request(1,LegacyEffectSource(6,10,"snail_slither1")));(void)m.Submit(request(1,LegacyEffectSource(6,11,"snail_slither1")));
        run(m,64);Check(active(m)==2&&m.Stats().merged==0,"later rows: SLOT_None gives each actor its own voice");
    }
    {   // Doxie SLOT_Talk: a new line from the same doxie cuts the playing one; another doxie's does not.
        EffectMixer m;
        (void)m.Submit(request(1,LegacyEffectSource(11,20,"doxy_attack3")));run(m,4800);
        (void)m.Submit(request(2,LegacyEffectSource(11,20,"doxy_ouch1")));(void)m.Submit(request(3,LegacyEffectSource(11,21,"doxy_ouch2")));
        run(m,kStealFadeSamples+64);run(m,64);
        bool old_line=false,new_line=false,other=false;
        for(std::size_t i=0;i<kVoiceCount;++i){const auto v=m.Inspect(i);
            old_line|=v.active&&v.clip==1;new_line|=v.active&&v.clip==2&&v.source==20&&v.slot==Slot::talk;other|=v.active&&v.clip==3&&v.source==21;}
        Check(!old_line&&new_line&&other&&active(m)==2,"doxie talk line replaced, the other doxie keeps its own");
    }
    {   // Restore: Clear() drops what was queued before it and keeps the restore's own cue.
        EffectMixer m;(void)m.Submit(request(1,{}));run(m,64);
        (void)m.Submit(request(2,{}));m.Clear();(void)m.Submit(request(3,{}));run(m,64);
        bool stale=false,kept=false;
        for(std::size_t i=0;i<kVoiceCount;++i){const auto v=m.Inspect(i);stale|=v.active&&(v.clip==1||v.clip==2);kept|=v.active&&v.clip==3;}
        Check(!stale&&kept,"pool clear: playing and queued cues gone, later cue plays");
    }
}

// Creature Director sounds carry their actor and the slot of the full package path.
void TestCreatureSources(){
    CreatureFrame frame{};
    std::vector<creature_sys::Effect> effects;
    creature_sys::PushSound(effects,31,"HPSounds.gnome_sfx.hit2",{0,0,0});
    creature_sys::PushSound(effects,32,"HPSounds.critters2_sfx.doxy_attack3",{0,0,0});
    creature_sys::PushSound(effects,33,"HPSounds.Critters_sfx.vt_small_wilt",{0,0,0},.5F,1);
    const auto actions=TranslateCreatureEffects(frame,effects);
    Check(actions.sounds.size()==3&&actions.sound_sources.size()==3,"one source per sound");
    Check(actions.sounds[0].first=="hit2"&&actions.sound_sources[0].actor==31&&actions.sound_sources[0].slot==effect_mix::Slot::misc,
          "gnome hit keeps SLOT_Misc although the played key is the bare name");
    Check(actions.sound_sources[1].actor==32&&actions.sound_sources[1].slot==effect_mix::Slot::talk,"doxie SLOT_Talk");
    Check(actions.sound_sources[2].actor==33&&actions.sound_sources[2].slot==effect_mix::Slot::none&&actions.sound_levels.size()==3,"tentacula SLOT_None");
    // DevilsSnareNew: the RandRange hit names SLOT_None, the bare playsound of the same clip is SLOT_Misc.
    std::vector<creature_sys::Effect> snare;
    creature_sys::PushSound(snare,40,"HPSounds.Hub5_sfx.DS_Hit_01",{0,0,0},.8F,.9F);
    creature_sys::PushSound(snare,40,"HPSounds.Hub5_sfx.DS_Hit_01",{0,0,0});
    creature_sys::PushSlotSound(snare,41,"HPSounds.gnome_sfx.spoth2",{0,0,0},1);
    creature_sys::PushSound(snare,41,"HPSounds.gnome_sfx.spoth2",{0,0,0});
    const auto snare_actions=TranslateCreatureEffects(frame,snare);
    Check(snare_actions.sound_sources.size()==4&&snare_actions.sound_sources[0].slot==effect_mix::Slot::none&&
          snare_actions.sound_sources[1].slot==effect_mix::Slot::misc,"snare hit: ranged SLOT_None, bare SLOT_Misc");
    Check(snare_actions.sound_sources[2].slot==effect_mix::Slot::misc&&snare_actions.sound_sources[3].slot==effect_mix::Slot::talk,
          "gnome spoth: SLOT_Misc while watching, SLOT_Talk while chasing");
}

// Authored-cue rows after chapter one: the tracker adds FailSound, MoveAmbient and grid cues only.
DoorDraw Door(std::int32_t ref,float yaw_units,std::array<float,3> slide){
    DoorDraw d;d.challenge=true;d.actor_reference=ref;d.initial_state="triggertoggle";
    d.placement.player_yaw=0;d.placement.meters_per_unit=.02F;
    d.motion.count=2;d.motion.keys[1].rotation_units={0,yaw_units,0};d.motion.keys[1].offset_unreal=slide;d.motion.seconds=1;
    d.open_seconds=d.close_seconds=1;(void)movers::Settle(d.motion,0);return d;
}
void TestFailAndAmbientOnly(){
    world_audio::MoverAudioSpec spec;spec.actor_reference=5;
    spec.opening.path={"HPSounds","g","open_snd"};spec.opened.path={"HPSounds","g","opened_snd"};
    spec.closing.path={"HPSounds","g","close_snd"};spec.closed.path={"HPSounds","g","closed_snd"};
    spec.fail.path={"HPSounds","g","fail_snd"};spec.move_ambient.path={"HPSounds","g","grind_loop"};
    spec.transient_radius_m=20;spec.transient_volume=1;spec.ambient_radius_m=10;spec.ambient_volume=1;
    const auto make=[&](bool filtered){WorldAudioRuntime w;w.enabled=true;w.fail_and_ambient_only=filtered;
        w.event_clips={{"open_snd",0},{"opened_snd",1},{"close_snd",2},{"closed_snd",3},{"fail_snd",5}};
        auto s=spec;w.movers.Load({s});w.mover_loops[5]=0;return w;};
    const auto run=[](WorldAudioRuntime& w,DoorDraw& d,float seconds){
        for(unsigned f=0;f<unsigned(seconds*72);++f){const auto a=movers::Advance(d.motion,1/72.F);
            ObserveWorldMover(w,d,a,{0,0,0});ObserveWorldMover(w,d,{},{0,0,0});}};
    const auto clips=[](WorldAudioRuntime& w){std::vector<std::uint32_t> r;for(const auto& q:w.requests)r.push_back(q.clip);w.requests.clear();return r;};
    {   // Rotation-only door: mover_cue skips OpenedSound, the tracker plays FailSound.
        auto w=make(true);auto d=Door(5,16384,{0,0,0});run(w,d,.05F);
        (void)movers::Start(d.motion,true);run(w,d,.3F);
        Check(clips(w).empty()&&w.movers.AmbientActive(5),"Opening left to mover_cue, MoveAmbient runs");
        std::vector<DoorDraw> doors{d};UpdateWorldAmbient(w,doors,{0,0,0});
        Check(std::ranges::count_if(w.voices,[](const auto& v){return v.gain>0;})==1,"MoveAmbientSound loop is mixed while moving");
        run(w,d,1.2F);Check((clips(w)==std::vector<std::uint32_t>{5}),"rotation-only finish: FailSound only");
        Check(!WorldMoverKeysTranslate(d.motion.source,d.motion.pose),"mover_cue's Opened skip sees the same rotation-only segment");
        (void)movers::Start(d.motion,false);run(w,d,1.5F);Check(clips(w).empty(),"Closing/Closed stay with mover_cue");
    }
    {   // Translating door: nothing from the tracker (mover_cue plays Opened).
        auto w=make(true);auto d=Door(5,0,{0,0,16});run(w,d,.05F);(void)movers::Start(d.motion,true);run(w,d,1.5F);
        Check(clips(w).empty()&&WorldMoverKeysTranslate(d.motion.source,d.motion.pose),"translating finish: OpenedSound left to mover_cue");
    }
    {   // Unfiltered (every other walking row) is unchanged: the tracker owns all cues.
        auto w=make(false);auto d=Door(5,16384,{0,0,0});run(w,d,.05F);(void)movers::Start(d.motion,true);run(w,d,1.5F);
        Check((clips(w)==std::vector<std::uint32_t>{0,5}),"generic owner: Opening then Fail");
    }
}

// Source text of the Android-only hooks (NDK code the host cannot run).
void TestWiring(){
    const auto directory=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp";
    const auto read=[](const auto& path){std::ifstream input(path);Check(input.good(),"Android source available");
        return std::string{std::istreambuf_iterator<char>(input),{}};};
    const auto challenge=read(directory/"quest_challenge_runtime.inl");
    const auto scene=read(directory/"quest_scene.cpp");
    const auto creature=read(directory/"quest_creature_runtime.inl");
    const auto restore=challenge.find("void QuestScene::RestoreTransferredProgress(");
    const auto clear=challenge.find("s.audio.ClearEffects();",restore);
    Check(restore!=std::string::npos&&clear!=std::string::npos&&clear<challenge.find("s.frontend.progress=progress;",restore)&&
          clear<challenge.find("void QuestScene::",restore+10),"death/checkpoint restore clears the pool first");
    const auto current=scene.find("void QuestScene::RestoreCurrentProgress(){");
    Check(current!=std::string::npos&&scene.find("state.audio.ClearEffects();",current)<scene.find("void QuestScene::",current+10),
          "map-0 restore clears the pool");
    Check(challenge.find("LegacyEffectSource(s.map_id,prop.reference,\"chest_landing\")")!=std::string::npos,"chest_landing source");
    Check(challenge.find("LegacyEffectSource(s.map_id,owl.actor,\"owl_hoot2\")")!=std::string::npos,"owl source");
    Check(challenge.find("SoundActorAt(s.grounds.sound_actors,")!=std::string::npos&&challenge.find("std::pair{&s.fire2.sounds,&s.fire2.sound_actors}")!=std::string::npos,
          "grounds and fire2 sources");
    Check(creature.find("LegacyEffectSource(s.map_id,from.actor,from.slot)")!=std::string::npos,"creature source");
    Check(scene.find("LegacyEffectSource(state.map_id,knight.actor,effect_mix::Slot::misc)")!=std::string::npos,"knight source");
    for(const auto* legacy:{"\"chest_landing\"))\n                (void)s.audio.PlayWorldEffect(","\"owl_hoot2\"))(void)s.audio.PlayWorldEffect("})
        Check(challenge.find(legacy)==std::string::npos,"no anonymous legacy call left");
    Check(scene.find("if(PlaysAuthoredMoverSounds(map_id)&&!UsesChapterOneRules(map_id))state.world_audio.fail_and_ambient_only=true;")!=std::string::npos,
          "authored-cue rows after chapter one keep the tracker for Fail/MoveAmbient");
    Check(challenge.find("if(cue==MoverCue::opened&&!UsesChapterOneRules(s.map_id)&&!WorldMoverKeysTranslate(d.motion.source,d.motion.pose))return;")!=std::string::npos,
          "mover_cue skips OpenedSound where retail plays FailSound");
}

void TestPlanRows(){
    for(unsigned map=0;map<=kLastChapterOneMapId;++map)Check(!PlansWorldAudioCache(map),"maps 0-5 keep their audio plan");
    Check(PlansWorldAudioCache(6)&&!PlansWorldAudioCache(999),"walking rows from map 6 on are planned");
    for(const auto& row:kQuestMaps)Check(PlansWorldAudioCache(row.id)==(row.id>kLastChapterOneMapId),"every later row runs world audio, the flight rows too");
}

void TestOwned(const std::filesystem::path& root){
    unsigned rows=0,clips=0;
    for(unsigned map=0;map<=kLastChapterOneMapId;++map){
        std::string error;Check(WorldAudioMpegSounds(root,map,&error).empty()&&error.empty(),"no world-audio plan for shipped maps 0-5");
    }
    for(const auto& row:kQuestMaps){
        if(!PlansWorldAudioCache(row.id))continue;
        std::string error;const auto sounds=WorldAudioMpegSounds(root,row.id,&error);
        Check(error.empty(),"map "+std::to_string(row.id)+" world audio: "+error);
        std::set<std::string> keys;
        for(const auto& s:sounds){Check(s.status==hpvr::wand::Hp1ProfileStatus::ok&&!s.encoded_bytes.empty(),"decodable MPEG");
            Check(keys.insert(AudioCacheName(s,false)).second,"unique cache keys");}
        // The same clips LoadWorldAudio hands to QuestAudio: every MPEG one is planned.
        const auto& map=*FindQuestMap(row.id);const auto package=root/std::filesystem::path(std::string(map.package_path));
        hpvr_hp1_player_start_report start{};WorldAudioRuntime w;
        Check(LoadWorldAudio(root,package,hpvr::wand::inspect_hp1_actor_visuals(package),start,0,w,row.id),"map "+std::to_string(row.id)+" world audio loads");
        {
            std::size_t mpeg=0;
            for(const auto* bank:{&w.event_bank,&w.loop_bank})for(const auto& clip:*bank)
                if(clip.pcm.status!=hpvr::wand::Hp1ProfileStatus::ok&&clip.mpeg.status==hpvr::wand::Hp1ProfileStatus::ok){
                    ++mpeg;Check(keys.contains(AudioCacheName(clip.mpeg,false)),"map "+std::to_string(row.id)+" clip planned: "+clip.key);}
            Check(mpeg>=keys.size()||sounds.empty(),"plan is no larger than the runtime banks need");
        }
        ++rows;clips+=static_cast<unsigned>(sounds.size());
        std::cout<<"WORLD_AUDIO_PLAN map="<<row.id<<" mpeg="<<sounds.size()<<'\n';
    }
    Check(rows>0&&clips>0,"some preview rows plan world audio");
    std::cout<<"WORLD_AUDIO_PLAN rows="<<rows<<" clips="<<clips<<'\n';
}
}
int main(int argc,char** argv){try{
    TestSlotTable();TestLegacySource();TestMixerEffect();TestCreatureSources();TestFailAndAmbientOnly();TestWiring();TestPlanRows();
    if(argc>1)TestOwned(argv[1]);
    std::cout<<"hpvr_quest_effect_sources_tests PASS checks="<<checks<<(argc>1?" owned":"")<<'\n';return EXIT_SUCCESS;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<" (after "<<checks<<" checks)\n";return EXIT_FAILURE;}}
