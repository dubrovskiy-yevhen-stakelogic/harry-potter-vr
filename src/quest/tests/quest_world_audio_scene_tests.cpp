#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <cstdlib>
#include <iostream>
#include <stdexcept>

// scene-side glue in A/quest_world_audio.inl.
using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const std::string& why){++checks;if(!value)throw std::runtime_error(why);}
DoorDraw Door(std::int32_t ref,std::array<float,3> pivot,float yaw_units,std::string state="triggertoggle",std::array<float,3> slide={0,0,16}){
    DoorDraw d;d.challenge=true;d.actor_reference=ref;d.initial_state=std::move(state);d.pivot=pivot;
    d.placement.pivot_scene=pivot;d.placement.player_yaw=0;d.placement.meters_per_unit=.02F;
    d.motion.count=2;d.motion.keys[1].rotation_units={0,yaw_units,0};d.motion.keys[1].offset_unreal=slide;d.motion.seconds=1;
    d.open_seconds=d.close_seconds=1;(void)movers::Settle(d.motion,0);return d;
}
world_audio::MoverAudioSpec Spec(std::int32_t ref,float delay=0){
    world_audio::MoverAudioSpec s;s.actor_reference=ref;s.delay_seconds=delay;
    s.opening.path={"HPSounds","g","open_snd"};s.opened.path={"HPSounds","g","opened_snd"};
    s.closing.path={"HPSounds","g","close_snd"};s.closed.path={"HPSounds","g","closed_snd"};
    s.move_ambient.path={"HPSounds","g","grind_loop"};
    s.transient_radius_m=20;s.transient_volume=1;s.ambient_radius_m=10;s.ambient_volume=1;return s;
}
WorldAudioRuntime Runtime(std::vector<world_audio::MoverAudioSpec> specs){
    WorldAudioRuntime w;w.enabled=true;
    w.event_clips={{"open_snd",0},{"opened_snd",1},{"close_snd",2},{"closed_snd",3},{"spawn_flash",4},{"fail_snd",5}};
    w.delays.Load(specs);w.movers.Load(std::move(specs));return w;
}
void Run(WorldAudioRuntime& w,DoorDraw& d,float seconds,float hz,const std::array<float,3>& listener){
    for(unsigned f=0;f<unsigned(seconds*hz);++f){
        const auto arrival=movers::Advance(d.motion,1/hz);
        ObserveWorldMover(w,d,arrival,listener);ObserveWorldMover(w,d,{},listener);
    }
}
std::vector<std::uint32_t> Clips(WorldAudioRuntime& w){
    std::vector<std::uint32_t> r;for(const auto& q:w.requests)r.push_back(q.clip);w.requests.clear();return r;
}
}
int main(int argc,char** argv){try{
    for(float hz:{72.F,90.F,120.F}){
        auto w=Runtime({Spec(5)});auto d=Door(5,{0,0,0},16384);
        Run(w,d,.1F,hz,{1,0,0});
        Check(Clips(w).empty(),"idle mover is silent and primes the tracker");
        Check(movers::Start(d.motion,true),"start");Run(w,d,.5F,hz,{1,0,0});
        Check(Clips(w)==std::vector<std::uint32_t>{0}&&w.movers.AmbientActive(5),"OpeningSound once, MoveAmbient on");
        Run(w,d,.7F,hz,{1,0,0});
        Check(Clips(w)==std::vector<std::uint32_t>{1}&&!w.movers.AmbientActive(5),"OpenedSound at the end of the chain");
        Check(movers::Start(d.motion,false),"close");Run(w,d,1.2F,hz,{1,0,0});
        Check((Clips(w)==std::vector<std::uint32_t>{2,3}),"ClosingSound then ClosedSound");
        // Attenuation: same cue, far listener.
        Check(movers::Start(d.motion,true),"reopen");Run(w,d,.1F,hz,{15,0,0});
        Check(w.requests.size()==1&&w.requests[0].gain<.85F*.3F&&w.requests[0].gain>0,"distance attenuates the cue");
        w.requests.clear();Run(w,d,1,hz,{100,0,0});
        Check(w.requests.empty(),"out of radius is not queued");
        // OpenTimed with StayOpenTime 0: auto-close inside the arrival frame.
        auto timed=Door(6,{0,0,0},8192,"triggeropentimed");auto wt=Runtime({Spec(6)});
        Run(wt,timed,.05F,hz,{0,0,0});(void)movers::Start(timed.motion,true);
        for(unsigned f=0;f<unsigned(1.5F*hz);++f){
            const auto arrival=movers::Advance(timed.motion,1/hz);ObserveWorldMover(wt,timed,arrival,{0,0,0});
            if(arrival.finished&&timed.motion.direction>0){timed.motion.seconds=1;(void)movers::Start(timed.motion,false);}
            ObserveWorldMover(wt,timed,{},{0,0,0});
        }
        Check((Clips(wt)==std::vector<std::uint32_t>{0,1,2}),"opened then the auto-close is heard");
    }
    // DelayTime through the effect path.
    {
        auto w=Runtime({Spec(7,1.5F)});auto d=Door(7,{0,0,0},16384);
        MapEventEffect e;e.kind=MapEventKind::mover_trigger;e.actor_reference=7;
        Check(DeferWorldMoverTrigger(w,d,e),"toggle open sleeps DelayTime");
        std::vector<MapEventEffect> effects;
        for(unsigned f=0;f<100;++f){AdvanceWorldMoverDelays(w,1/72.F);PrependDueWorldMoverTriggers(w,effects);}
        Check(effects.empty(),"still sleeping at 1.39 s");
        for(unsigned f=0;f<10;++f){AdvanceWorldMoverDelays(w,1/72.F);PrependDueWorldMoverTriggers(w,effects);}
        Check(effects.size()==1&&effects[0].actor_reference==7&&effects[0].kind==MapEventKind::mover_trigger,"released after 1.5 s");
        Check(!DeferWorldMoverTrigger(w,d,effects[0]),"released trigger runs");
        d.opening=true;Check(!DeferWorldMoverTrigger(w,d,e),"a toggle close is never delayed");
        auto grid=d;grid.grid=true;d.opening=false;Check(!DeferWorldMoverTrigger(w,grid,e),"grid movers are not delayed");
        WorldAudioRuntime off;Check(!DeferWorldMoverTrigger(off,d,e),"disabled runtime is inert");
    }
    // SpecialEvent.
    {
        auto w=Runtime({});
        world_audio::SpecialEventSpec flash;flash.actor_reference=9;flash.state="playsoundeffect";
        flash.sound.path={"HPSounds","magic_sfx","spawn_flash"};flash.volume=2;flash.radius_m=32;
        auto quiet=flash;quiet.actor_reference=10;quiet.state="";
        auto all=flash;all.actor_reference=11;all.state="playersplaysoundeffect";all.volume=.5F;
        w.special_events[9]={flash,{0,0,0}};w.special_events[10]={quiet,{0,0,0}};w.special_events[11]={all,{500,0,0}};
        Check(TriggerWorldSpecialEvent(w,9,{8,0,0})&&w.requests.size()==1&&w.requests[0].clip==4&&std::abs(w.requests[0].gain-.75F)<1e-5F,
            "PlaySoundEffect: volume 2 saturates inside half the radius");
        w.requests.clear();
        Check(TriggerWorldSpecialEvent(w,10,{0,0,0})&&w.requests.empty(),"no PlaySound state: silent, handled");
        Check(TriggerWorldSpecialEvent(w,11,{0,0,0})&&w.requests.size()==1&&std::abs(w.requests[0].gain-.375F)<1e-5F,
            "PlayersPlaySoundEffect ignores distance");
        Check(!TriggerWorldSpecialEvent(w,12,{0,0,0}),"unknown actor falls back to the legacy path");
    }
    // AttachTag: the statue rotates with its pedestal.
    {
        auto w=Runtime({Spec(5)});w.attachments[42]=5;
        std::vector<DoorDraw> doors{Door(5,{1,0,0},16384,"triggertoggle",{0,0,0})};
        (void)movers::Start(doors[0].motion,true);(void)movers::Advance(doors[0].motion,2);
        Matrix4 m{};Check(AttachedPropTransform(w,doors,42,{0,0,0},&m),"attached prop gets a transform");
        const std::array<float,3> local{2,0,0};
        const std::array<float,3> drawn{m[0]*local[0]+m[4]*local[1]+m[8]*local[2]+m[12],
            m[1]*local[0]+m[5]*local[1]+m[9]*local[2]+m[13],m[2]*local[0]+m[6]*local[1]+m[10]*local[2]+m[14]};
        const auto expected=MoverPoint(doors[0],local);
        Check(std::abs(drawn[0]-expected[0])<1e-4F&&std::abs(drawn[1]-expected[1])<1e-4F&&std::abs(drawn[2]-expected[2])<1e-4F,
            "prop vertex follows the mover's rotation, not only its pivot");
        Check(std::abs(drawn[0]-1)<1e-4F&&std::abs(std::abs(drawn[2])-1)<1e-4F,"quarter turn about the pivot");
        Check(!AttachedPropTransform(w,doors,43,{0,0,0},&m),"unattached prop untouched");
    }
    // Ambient: a moving mover's MoveAmbientSound joins the static loops.
    {
        auto w=Runtime({Spec(5)});w.mover_loops[5]=1;
        w.static_emitters.push_back({100,0,{0,0,0},10,1,true});
        std::vector<DoorDraw> doors{Door(5,{2,0,0},16384)};
        Run(w,doors[0],.05F,72,{0,0,0});(void)movers::Start(doors[0].motion,true);Run(w,doors[0],.1F,72,{0,0,0});
        UpdateWorldAmbient(w,doors,{0,0,0});
        Check(std::ranges::count_if(w.voices,[](const auto& v){return v.gain>0;})==2,"static loop plus moving mover loop");
        Run(w,doors[0],2,72,{0,0,0});UpdateWorldAmbient(w,doors,{0,0,0});UpdateWorldAmbient(w,doors,{0,0,0});
        Check(std::ranges::count_if(w.voices,[](const auto& v){return v.gain>0;})==1,"mover loop stops with the mover");
    }
    // Restore: no replay, bOnceOnly music stays spent.
    {
        auto w=Runtime({Spec(5)});
        world_audio::MusicEventSpec sting;sting.actor_reference=77;sting.once_only=true;w.music.Load({sting});
        ProgressSave p;p.activated_events={77};ResetWorldAudio(w,p);
        Check(w.music.Spent(77)&&!w.music.Trigger(77),"bOnceOnly survives a checkpoint");
        // A save from before the event fired: the restored graph may fire it again.
        ProgressSave earlier;ResetWorldAudio(w,earlier);
        Check(!w.music.Spent(77)&&w.music.Trigger(77).has_value(),"spent set matches the restored save");
        auto d=Door(5,{0,0,0},16384);(void)movers::Start(d.motion,true);(void)movers::Advance(d.motion,.2F);
        ObserveWorldMover(w,d,{},{0,0,0});Check(w.requests.empty(),"restored mid-move pose does not replay Opening");
    }
    // FailSound: a rotation-only opening (map-5 shutter shape) does not play OpenedSound.
    for(float hz:{72.F,90.F}){
        auto spec=Spec(15);spec.fail.path={"HPSounds","g","fail_snd"};
        auto w=Runtime({spec});auto shutter=Door(15,{0,0,0},16384,"triggertoggle",{0,0,0});
        Run(w,shutter,.05F,hz,{0,0,0});(void)movers::Start(shutter.motion,true);Run(w,shutter,1.5F,hz,{0,0,0});
        Check((Clips(w)==std::vector<std::uint32_t>{0,5}),"rotation-only open: OpeningSound then FailSound");
        (void)movers::Start(shutter.motion,false);Run(w,shutter,1.5F,hz,{0,0,0});
        Check((Clips(w)==std::vector<std::uint32_t>{2,3}),"close still plays Closing/Closed");
        // A reversal mid-rotation keeps "did not translate".
        auto slide=Door(16,{0,0,0},0);auto ws=Runtime({[]{auto s=Spec(16);s.fail.path={"HPSounds","g","fail_snd"};return s;}()});
        Run(ws,slide,.05F,hz,{0,0,0});(void)movers::Start(slide.motion,true);Run(ws,slide,1.5F,hz,{0,0,0});
        Check((Clips(ws)==std::vector<std::uint32_t>{0,1}),"translating open plays OpenedSound");
    }
    // Loop mover: rotation-only key segments skip OpenedSound per arrival.
    {
        auto spec=Spec(17);spec.looping=true;spec.fail.path={"HPSounds","g","fail_snd"};
        auto w=Runtime({spec});auto d=Door(17,{0,0,0},16384,"loopmove",{0,0,0});d.looping=true;
        d.motion.count=3;d.motion.keys[2].rotation_units={0,16384,0};d.motion.keys[2].offset_unreal={0,0,32};
        Run(w,d,.05F,72,{0,0,0});(void)movers::Start(d.motion,true,true);
        for(unsigned f=0;f<unsigned(2.5F*72);++f){const auto a=movers::Advance(d.motion,1/72.F);ObserveWorldMover(w,d,a,{0,0,0});}
        // Keys 0->1 rotation only (fail), 1->2 translates (opened).
        Check((Clips(w)==std::vector<std::uint32_t>{0,5,0,1,0}),"loop arrivals: FailSound then OpenedSound");
    }
    // GridMover: OpeningSound when the push starts, then OpenedSound or (blocked) FailSound.
    {
        auto spec=Spec(18);spec.fail.path={"HPSounds","g","fail_snd"};
        auto w=Runtime({spec});DoorDraw g=Door(18,{0,0,0},0);g.grid=true;g.motion.count=1;
        ObserveWorldMover(w,g,{},{0,0,0});
        g.grid_physics.finish_pending=true;g.grid_target={1.28F,0,0};
        ObserveWorldMover(w,g,{},{0,0,0});
        Check((Clips(w)==std::vector<std::uint32_t>{0}),"grid push starts with OpeningSound");
        g.grid_offset={.6F,0,0};ObserveWorldMover(w,g,{},{0,0,0});ObserveWorldMover(w,g,{},{0,0,0});
        Check(Clips(w).empty(),"no repeat during the push");
        g.grid_offset=g.grid_target;g.grid_physics.finish_pending=false;ObserveWorldMover(w,g,{},{0,0,0});
        Check((Clips(w)==std::vector<std::uint32_t>{1}),"grid arrival plays OpenedSound");
        g.grid_physics.finish_pending=true;ObserveWorldMover(w,g,{},{0,0,0});
        g.grid_physics.finish_pending=false;ObserveWorldMover(w,g,{},{0,0,0});
        Check((Clips(w)==std::vector<std::uint32_t>{0,5}),"blocked push: OpeningSound then FailSound");
        ResetWorldAudio(w,ProgressSave{});
        g.grid_physics.finish_pending=true;ObserveWorldMover(w,g,{},{0,0,0});
        Check(Clips(w).empty(),"restore does not replay a grid push");
    }
    // TriggerControl DelayTime through the effect path: UnTrigger during the sleep closes now.
    {
        auto w=Runtime({Spec(53,1.0F)});auto d=Door(53,{0,0,0},0,"triggercontrol");
        MapEventEffect on;on.kind=MapEventKind::mover_trigger;on.actor_reference=53;on.enabled=true;
        auto off=on;off.enabled=false;
        Check(DeferWorldMoverTrigger(w,d,on),"control Trigger sleeps DelayTime");
        AdvanceWorldMoverDelays(w,.5F);
        Check(!DeferWorldMoverTrigger(w,d,off),"UnTrigger during the sleep runs now");
        std::vector<MapEventEffect> effects;
        for(unsigned f=0;f<200;++f){AdvanceWorldMoverDelays(w,1/72.F);PrependDueWorldMoverTriggers(w,effects);}
        Check(effects.empty(),"the cancelled open never arrives");
    }
    // MusicEvent song choice.
    {
        WorldAudioRuntime w;w.enabled=true;FrontAssets assets;
        assets.music.resize(2);assets.music[0].object_name="Hogwarts_mx";assets.music[1].object_name="Quidditch_mx";
        assets.level_music_index=3;
        FrontAssets::MusicCue cue;cue.actor_reference=5;cue.music_index=1;assets.music_cues.push_back(cue);
        world_audio::MusicEventSpec own;own.actor_reference=5;own.song="Quidditch_mx";
        world_audio::MusicEventSpec bare;bare.actor_reference=6;bare.play_once_only=true;bare.done_event="musicend";
        world_audio::MusicCommand play{};
        auto c=ResolveWorldMusic(w,own,play,assets);
        Check(c.select&&c.index==1&&!c.no_song,"authored Song plays");
        c=ResolveWorldMusic(w,bare,play,assets);
        Check(c.select&&c.index==~0U&&c.no_song,"no Song, no LevelInfo.Song: music stops (not the default index 3)");
        w.level_song="hogwarts_mx";c=ResolveWorldMusic(w,bare,play,assets);
        Check(c.select&&c.index==0&&!c.no_song,"no Song: the map's own LevelInfo.Song");
        w.level_song="missing_mx";c=ResolveWorldMusic(w,bare,play,assets);
        Check(!c.select&&!c.no_song,"unloaded level song keeps the current track");
        world_audio::MusicCommand quiet{};quiet.silence=true;
        c=ResolveWorldMusic(w,own,quiet,assets);Check(c.select&&c.index==~0U,"bSilence stops the music");
    }
    // A restore arms the popups on leaving and keeps the spent ones spent.
    {
        WorldAudioRuntime w;w.warnings.resize(2);w.held_warnings={9};
        w.warnings[0].spec.actor_reference=1912;w.warnings[1].spec.actor_reference=1918;w.warnings[1].spent=true;
        ProgressSave p;world_audio::RememberSpentWarning(p.activated_events,1912);
        ResetWorldAudio(w,p);
        Check(w.held_warnings.empty()&&w.warnings[0].spent&&!w.warnings[1].spent&&w.warnings[0].inside&&w.warnings[1].inside,"warning restore");
        Check(WorldReverbAt(w,{0,0,0})==-1,"no reverb zones: dry");
    }
    const char* env=std::getenv("HPVR_TEST_HP1_DATA_ROOT");
    const std::filesystem::path root=argc>1?std::filesystem::path(argv[1]):env?std::filesystem::path(env):std::filesystem::path{};
    if(!root.empty()){
        // bReverbZone: only maps 0, 13, 21 and 24 author one.
        for(const auto& [name,presets,zones]:{std::tuple{"Lev_Tut1",std::size_t{5},std::ptrdiff_t{6}},std::tuple{"Lev2_Quid1",std::size_t{1},std::ptrdiff_t{2}},
                std::tuple{"Lev3_Quid2",std::size_t{1},std::ptrdiff_t{1}},std::tuple{"Lev5_fluffy",std::size_t{1},std::ptrdiff_t{1}},std::tuple{"Lev_Tut1b",std::size_t{0},std::ptrdiff_t{0}}}){
            const auto package=root/"Maps"/(std::string(name)+".unr");const auto actors=hpvr::wand::inspect_hp1_actor_visuals(package);
            WorldAudioRuntime w;Check(LoadWorldAudio(root,package,actors,hpvr_hp1_player_start_report{},0,w),std::string(name)+" world audio loads");
            const auto wet=std::ranges::count_if(w.reverb_table.by_zone,[](int p){return p>=0;});
            std::cout<<"REVERB map="<<name<<" zones="<<wet<<" presets="<<w.reverb_table.presets.size()<<'\n';
            Check(w.reverb_table.presets.size()==presets&&wet==zones,std::string(name)+" reverb zones");
        }
        const auto map=root/"Maps/Lev2_HogFront.unr";
        const auto census=hpvr::wand::inspect_hp1_actor_visuals(map);
        hpvr_hp1_player_start_report start{};WorldAudioRuntime w;
        Check(LoadWorldAudio(root,map,census,start,0,w),"owned map 5 world audio loads");
        std::cout<<"MAP5_EVENT_CLIPS="<<w.event_bank.size()<<'\n';
        Check(w.event_bank.size()>=20&&w.event_clips.size()==w.event_bank.size(),"mover/SpecialEvent clips (20 + FailSounds)");
        Check(w.static_emitters.size()==11&&w.mover_loops.size()==8,"11 positional loops and 8 MoveAmbient movers");
        Check(w.attachments.size()==8&&w.music.size()==14&&w.special_events.size()==10,"attachments, music and SpecialEvents");
        Check(w.delays.Delay(w.movers.specs().front().actor_reference)>=0,"delays loaded");
        unsigned delayed=0;for(const auto& s:w.movers.specs())delayed+=w.delays.Delay(s.actor_reference)>0;
        Check(delayed==3,"SSD earth doors 0.5/1.5/2.5 s");
        // Map-5 shutters: every mover authoring OpenedSound is rotation-only, so
        // an opening plays FailSound (None) and never the latch.
        unsigned shutters=0,silent=0;
        for(const auto& actor:census.actors){
            const auto* spec=w.movers.Find(actor.actor_reference);
            if(!spec||spec->opened.empty()||spec->looping)continue;
            DoorDraw d=Door(actor.actor_reference,{0,0,0},0,AsciiFold(actor.initial_state),{0,0,0});
            d.motion.keys={};d.motion.count=2;
            for(const auto& prop:actor.serialized_properties){
                const auto name=AsciiFold(prop.name);const auto k=static_cast<std::size_t>(std::max<std::int64_t>(0,prop.array_index));
                if(name=="numkeys"&&prop.value.size()==1)d.motion.count=std::clamp(unsigned(prop.value[0]),1U,16U);
                if(name=="keypos"&&k<16&&prop.value.size()==12)std::memcpy(d.motion.keys[k].offset_unreal.data(),prop.value.data(),12);
                if(name=="keyrot"&&k<16&&prop.value.size()==12){std::array<std::int32_t,3> u{};std::memcpy(u.data(),prop.value.data(),12);
                    for(unsigned i=0;i<3;++i)d.motion.keys[k].rotation_units[i]=float(u[i]);}
            }
            (void)movers::Settle(d.motion,0);
            bool translates=false;for(unsigned k=1;k<d.motion.count;++k)translates|=WorldMoverKeysTranslate(d.motion.keys[k-1],d.motion.keys[k]);
            if(translates)continue;
            const auto opened=w.event_clips.find(spec->opened.key());if(opened==w.event_clips.end())continue;
            ++shutters;
            ObserveWorldMover(w,d,{},{0,0,0});(void)movers::Start(d.motion,true);
            for(unsigned f=0;f<72*20&&d.motion.moving;++f){const auto a=movers::Advance(d.motion,1/72.F);ObserveWorldMover(w,d,a,d.pivot);}
            bool heard=false;for(const auto& r:w.requests)heard|=r.clip==opened->second;
            silent+=!heard;w.requests.clear();
        }
        std::cout<<"MAP5_ROTATION_ONLY_OPENED movers="<<shutters<<" silent="<<silent<<'\n';
        Check(shutters==14&&silent==14,"14 rotation-only map-5 movers never play their OpenedSound");
        std::cout<<"OWNED=PASS loops="<<w.loop_bank.size()<<'\n';
    }else std::cout<<"OWNED=SKIPPED\n";
    std::cout<<"QUEST_WORLD_AUDIO_SCENE=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"QUEST_WORLD_AUDIO_SCENE=FAIL "<<e.what()<<" after "<<checks<<" checks\n";return 1;}}
