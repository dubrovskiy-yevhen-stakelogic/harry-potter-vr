#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <cstdlib>
#include <iostream>
#include <stdexcept>

// Scene glue in A/quest_effect_mix.inl and the positional
// request fields A/quest_world_audio.inl hands to the pooled mixer.
using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const std::string& why){++checks;if(!value)throw std::runtime_error(why);}
DoorDraw Door(std::int32_t ref){
    DoorDraw d;d.challenge=true;d.actor_reference=ref;d.initial_state="triggertoggle";d.pivot={0,0,0};
    d.placement.pivot_scene={0,0,0};d.placement.player_yaw=0;d.placement.meters_per_unit=.02F;
    d.motion.count=2;d.motion.keys[1].offset_unreal={0,0,16};d.motion.seconds=1;
    d.open_seconds=d.close_seconds=1;(void)movers::Settle(d.motion,0);return d;
}
}
int main(int argc,char** argv){try{
    // Gameplay clip priorities follow the GameplayDialogueIndex numbering
    // (19 fixed clips, entry 1 skipped).
    FrontAssets assets;
    for(const char* name:{"owl_hoot2","unused_slot","save_game","snail_ouch1","Earth_Door_01","flipendo_switch","spawn_flash","s_dor_sque"}){
        hpvr::wand::Hp1MpegSound sound;sound.object_name=name;assets.gameplay_audio.push_back(sound);
    }
    assets.story.resize(14);  // the opening book: gameplay sounds follow 5 intro lines and the pages
    const auto priorities=GameplayEffectPriorities(assets);
    const auto find=[&](const char* name)->std::optional<effect_mix::Priority>{
        const auto index=GameplayDialogueIndex(assets,name);if(!index)return std::nullopt;
        for(const auto& [i,p]:priorities)if(i==*index)return p;
        return effect_mix::Priority::gameplay;
    };
    Check(find("save_game")==effect_mix::Priority::interface,"save_game interface");
    Check(find("snail_ouch1")==effect_mix::Priority::creature,"snail creature");
    Check(find("Earth_Door_01")==effect_mix::Priority::mover,"earth door mover");
    Check(find("s_dor_sque")==effect_mix::Priority::mover,"s_dor_sque mover");
    Check(find("spawn_flash")==effect_mix::Priority::ambient,"spawn_flash ambient");
    Check(find("owl_hoot2")==effect_mix::Priority::ambient,"owl ambient");
    Check(find("flipendo_switch")==effect_mix::Priority::gameplay,"gameplay stays default");
    Check(priorities.size()==6,"only non-default priorities are listed");
    Check(GameplayDialogueIndex(assets,"owl_hoot2")==19U&&GameplayDialogueIndex(assets,"save_game")==20U,"index space unchanged");

    // Mover cues carry the mixer's positional fields, and the request gain at
    // trigger time equals the mixer's own law (clamp(volume*(1-d/r))*scale).
    WorldAudioRuntime w;w.enabled=true;w.event_clips={{"open_snd",0}};
    world_audio::MoverAudioSpec spec;spec.actor_reference=5;spec.opening.path={"HPSounds","g","open_snd"};
    spec.transient_radius_m=20;spec.transient_volume=1;w.movers.Load({spec});
    auto d=Door(5);
    ObserveWorldMover(w,d,{},{3,0,0});
    Check(movers::Start(d.motion,true),"start");
    ObserveWorldMover(w,d,movers::Advance(d.motion,.05F),{3,0,0});
    Check(w.requests.size()==1,"opening cue queued");
    const auto r=w.requests[0];
    Check(r.source.actor==5&&r.source.slot==effect_mix::Slot::none,"mover cue is SLOT_None from its actor");
    Check(r.positional&&r.priority==effect_mix::Priority::mover&&r.radius_m==20&&std::abs(r.scale-.85F)<1e-6F,"mover request is positional");
    const auto delta=SubtractVector(r.position,std::array<float,3>{3,0,0});
    Check(std::abs(effect_mix::RadiusGain(std::sqrt(DotVector(delta,delta)),r.radius_m,r.volume)*r.scale-r.gain)<1e-5F,
        "mixer law matches the trigger-time gain");

    // SpecialEvent: ambient priority; PlayersPlaySoundEffect is not positional.
    WorldAudioRuntime s;s.enabled=true;s.event_clips={{"spawn_flash",4}};
    WorldAudioRuntime::Special positional;positional.spec.sound.path={"HPSounds","g","spawn_flash"};
    positional.spec.state="playsoundeffect";positional.spec.volume=2;positional.spec.radius_m=16;positional.position={0,0,0};
    s.special_events[9]=positional;
    auto players=positional;players.spec.state="playersplaysoundeffect";players.spec.volume=.5F;s.special_events[11]=players;
    Check(TriggerWorldSpecialEvent(s,9,{8,0,0})&&s.requests.back().positional&&s.requests.back().priority==effect_mix::Priority::ambient,
        "PlaySoundEffect is a positional ambient request");
    Check(s.requests.back().source.actor==9&&s.requests.back().source.slot==effect_mix::Slot::misc,
        "SpecialEvent PlaySound(Sound) is SLOT_Misc from its actor");
    Check(TriggerWorldSpecialEvent(s,11,{8,0,0})&&!s.requests.back().positional&&std::abs(s.requests.back().gain-.375F)<1e-5F,
        "PlayersPlaySoundEffect plays at its fixed gain");

    // End to end through the mixer.
    std::vector<std::vector<std::int16_t>> gameplay{std::vector<std::int16_t>(48000,100)};
    std::vector<std::vector<std::int16_t>> world(6,std::vector<std::int16_t>(48000,100));
    effect_mix::ClipBanks banks;banks.banks={&gameplay,&world};
    const auto submit=[](effect_mix::EffectMixer& m,const WorldAudioRequest& q){
        effect_mix::EffectRequest e;e.bank=effect_mix::kWorldBank;e.clip=q.clip;e.gain=q.volume;e.priority=q.priority;
        e.positional=q.positional;e.position=q.position;e.radius_m=q.radius_m;e.scale=q.scale;
        e.source=q.source.actor;e.slot=q.source.slot;if(!q.positional)e.gain=q.gain;return m.Submit(e);};
    // The map-5 burst of nine spawn_flash SpecialEvents (nine actors): the
    // instance cap holds three voices, the rest fold in; a door still plays.
    {
        WorldAudioRuntime b;b.enabled=true;b.event_clips={{"spawn_flash",4}};
        for(std::int32_t i=0;i<9;++i)b.special_events[200+i]=positional;
        for(std::int32_t i=0;i<9;++i)Check(TriggerWorldSpecialEvent(b,200+i,{8,0,0}),"spawn_flash fires");
        effect_mix::EffectMixer mixer;mixer.SetListener({8,0,0});
        for(const auto& q:b.requests)(void)submit(mixer,q);
        effect_mix::EffectRequest door;door.bank=effect_mix::kWorldBank;door.clip=0;door.gain=1;door.priority=effect_mix::Priority::mover;
        (void)mixer.Submit(door);
        mixer.BeginBlock(banks);
        Check(mixer.ActiveVoices()==4&&mixer.Stats().merged==6,"burst folds into three voices, door plays");
    }
    // The map-5 Shutters6 pair (Mover63 / Mover64, one Tag, the same
    // s_dor_sque Opening cue, 80 uu apart): two actors, two voices.
    {
        WorldAudioRuntime pair;pair.enabled=true;pair.event_clips={{"s_dor_sque",1}};
        world_audio::MoverAudioSpec left;left.actor_reference=63;left.tag="Shutters6";left.opening.path={"HPSounds","g","s_dor_sque"};
        left.transient_radius_m=20;left.transient_volume=1;auto right=left;right.actor_reference=64;
        pair.movers.Load({left,right});
        auto d63=Door(63),d64=Door(64);d64.pivot={1.6F,0,0};d64.placement.pivot_scene={1.6F,0,0};
        for(auto* door:{&d63,&d64}){ObserveWorldMover(pair,*door,{},{0,0,2});Check(movers::Start(door->motion,true),"shutter opens");}
        for(auto* door:{&d63,&d64})ObserveWorldMover(pair,*door,movers::Advance(door->motion,.05F),{0,0,2});
        Check(pair.requests.size()==2&&pair.requests[0].source.actor!=pair.requests[1].source.actor,"two Opening cues, two actors");
        effect_mix::EffectMixer mixer;mixer.SetListener({0,0,2});
        for(const auto& q:pair.requests)Check(submit(mixer,q),"shutter cue queued");
        mixer.BeginBlock(banks);
        Check(mixer.ActiveVoices()==2&&mixer.Stats().merged==0,"Shutters6 pair plays as two voices");
    }
    // Owned data: the five map-5 mover cues that the MPEG-only gameplay bank
    // left silent load as PCM world clips, and each one is audible through the
    // pooled mixer.
    const char* env=std::getenv("HPVR_TEST_HP1_DATA_ROOT");
    const std::filesystem::path root=argc>1?std::filesystem::path(argv[1]):env?std::filesystem::path(env):std::filesystem::path{};
    if(!root.empty()){
        const auto map=root/"Maps/Lev2_HogFront.unr";
        const auto census=hpvr::wand::inspect_hp1_actor_visuals(map);
        hpvr_hp1_player_start_report start{};WorldAudioRuntime owned;
        Check(LoadWorldAudio(root,map,census,start,0,owned),"owned map 5 world audio loads");
        std::vector<std::vector<std::int16_t>> clips;
        for(const auto& clip:owned.event_bank){
            std::vector<std::int16_t> mono;
            if(clip.pcm.status==hpvr::wand::Hp1ProfileStatus::ok&&clip.pcm.channel_count>0)
                for(std::size_t i=0;i<clip.pcm.samples.size();i+=clip.pcm.channel_count)mono.push_back(clip.pcm.samples[i]);
            clips.push_back(std::move(mono));
        }
        std::vector<std::vector<std::int16_t>> none;
        effect_mix::ClipBanks owned_banks;owned_banks.banks={&none,&clips};
        unsigned pcm_audible=0;
        for(const char* name:{"s_dor_sque","s_gen_dooropen_latch","s_dor_slid","s_door_unlock","bookcase_open1"}){
            const auto found=owned.event_clips.find(name);
            Check(found!=owned.event_clips.end(),std::string("authored cue present: ")+name);
            const auto& clip=owned.event_bank[found->second];
            Check(clip.pcm.status==hpvr::wand::Hp1ProfileStatus::ok&&!clip.pcm.samples.empty(),std::string("cue loads as PCM: ")+name);
            effect_mix::EffectMixer m;m.SetListener({0,0,0});
            effect_mix::EffectRequest r;r.bank=effect_mix::kWorldBank;r.clip=found->second;r.gain=1;r.priority=effect_mix::Priority::mover;
            r.positional=true;r.position={2,0,0};r.radius_m=32;r.scale=.85F;
            Check(m.Submit(r),"queued");m.BeginBlock(owned_banks);
            float peak=0;for(std::size_t i=0;i<clips[found->second].size();++i)peak=std::max(peak,std::abs(m.NextSample(owned_banks)));
            if(peak>100)++pcm_audible;
            std::cout<<"MAP5_PCM_CUE "<<name<<" rate="<<clip.pcm.sample_rate<<" channels="<<clip.pcm.channel_count
                     <<" samples="<<clip.pcm.samples.size()<<" peak="<<peak<<"\n";
        }
        Check(pcm_audible==5,"all five PCM mover cues are audible through the mixer");
        std::size_t pcm=0;for(const auto& clip:owned.event_bank)pcm+=clip.pcm.status==hpvr::wand::Hp1ProfileStatus::ok;
        std::cout<<"MAP5_WORLD_CLIPS total="<<owned.event_bank.size()<<" pcm="<<pcm<<"\n";
        // FailSound / MoveAmbientSound authored on map 5 resolve to clips.
        std::size_t fail=0,ambient=0;
        for(const auto& spec:world_audio::LoadMoverAudio(census)){
            if(!spec.fail.key().empty()){++fail;Check(owned.event_clips.contains(spec.fail.key()),"FailSound clip loaded");}
            if(!spec.move_ambient.key().empty())++ambient;
        }
        Check(ambient>=owned.mover_loops.size()&&!owned.mover_loops.empty(),"MoveAmbientSound movers have loops");
        // Shutters6: two movers share the Tag and the Opening cue, so they
        // reach the mixer as two SLOT_None sources.
        std::vector<world_audio::MoverAudioSpec> shutters6;
        for(const auto& spec:world_audio::LoadMoverAudio(census))if(AsciiFold(spec.tag)=="shutters6")shutters6.push_back(spec);
        Check(shutters6.size()==2&&shutters6[0].opening.key()==shutters6[1].opening.key()&&!shutters6[0].opening.key().empty()&&
            shutters6[0].actor_reference!=shutters6[1].actor_reference,"owned Shutters6 is a pair with one Opening cue");
        std::cout<<"MAP5_SHUTTERS6 movers="<<shutters6.size()<<" opening="<<shutters6[0].opening.key()<<"\n";
        std::cout<<"MAP5_MOVER_EXTRAS fail_sounds="<<fail<<" move_ambient_movers="<<ambient<<" loops="<<owned.mover_loops.size()<<"\n";
        std::cout<<"OWNED=PASS\n";
    }
    std::cout<<"EFFECT_MIX_SCENE_TESTS=PASS checks="<<checks<<"\n";
    return EXIT_SUCCESS;
}catch(const std::exception& e){std::cerr<<"EFFECT_MIX_SCENE_TESTS=FAIL "<<e.what()<<"\n";return EXIT_FAILURE;}}
