// map-generic authored world audio (Mover sounds and
// DelayTime, plain-Mover AttachTag, several positional AmbientSound loops,
// MusicEvent boost / play-once / TriggerToSendWhenDone, SpecialEvent sounds).
//
// Everything above the HPVR_QUEST_CPU_ONLY fence is scene-side logic that the
// host tests compile; the QuestAudio calls live in the Android-only block.
// The portable model is Q/quest_world_audio.{h,cpp}.

struct WorldAudioRequest {
    std::uint32_t clip{};
    float gain{};  // attenuated gain at trigger time
    // what the pooled mixer needs to keep attenuating it while
    // the listener moves. positional=false plays `gain` as is.
    effect_mix::Priority priority{effect_mix::Priority::mover};
    bool positional{false};
    std::array<float,3> position{};
    float radius_m{}, volume{1}, scale{1};
    // Who plays it. Mover.uc uses PlaySound(X, SLOT_None) (every
    // call its own channel); SpecialEvent PlaySound(Sound) is SLOT_Misc.
    effect_mix::EffectSource source{};
};
struct WorldAudioRuntime {
    bool enabled=false,ambient_active=false;
    // kMapAuthoredMoverSounds rows outside chapter one: the stage-1 mover_cue
    // owns Opening/Opened/Closing/Closed of keyed movers, this tracker adds what that path
    // lacks: FailSound, MoveAmbientSound loops and every GridMover cue (mover_cue skips grids).
    bool fail_and_ambient_only=false;
    world_audio::MoverAudioTracker movers;
    world_audio::MoverDelayQueue delays;
    world_audio::MusicDirector music;
    struct Special { world_audio::SpecialEventSpec spec; std::array<float,3> position{}; };
    std::map<std::int32_t,Special> special_events;
    std::map<std::string,std::uint32_t> event_clips;            // SoundRef::key -> event bank index
    std::map<std::string,std::uint32_t> named_clips;            // RuntimeEffectSounds: object name -> event bank index
    std::vector<world_audio::WorldSoundClip> event_bank,loop_bank; // handed to the mixer once, then cleared
    std::vector<world_audio::AmbientEmitter> static_emitters;
    std::map<std::int32_t,std::uint32_t> mover_loops;             // mover -> loop bank index
    world_audio::AmbientVoices voices{};
    std::map<std::int32_t,std::int32_t> attachments;             // child actor -> parent mover
    // authored (rest-pose) positions of AttachTag riders that
    // are not props: ParticleFX emitters and positional ambient loops.
    bool riders_captured=false;
    std::map<std::int32_t,std::array<float,3>> rider_fx_rest;
    std::map<std::size_t,std::array<float,3>> rider_audio_rest; // static_emitters index
    struct GridTrack { bool known=false,pending=false; std::array<float,3> start{}; };
    std::map<std::int32_t,GridTrack> grid_tracks;                // GridMover push in flight
    std::string level_song;                                      // folded LevelInfo.Song, empty when none
    std::vector<WorldAudioRequest> requests;                     // one-shots for this frame
    std::string pending_event;                                   // TriggerToSendWhenDone to dispatch
    // Looping sounds a creature class starts on itself in PostBeginPlay
    // (Doxie1: doxy_wing_loop). The creature runtime refreshes actor_emitters
    // from the live poses every tick; a defeated (hidden) actor goes silent.
    struct ActorLoop { std::uint32_t sound=world_audio::kNoAmbientSound; float radius_m=0,volume=1,pitch=1; };
    std::map<std::int32_t,ActorLoop> actor_loops;
    std::vector<world_audio::AmbientEmitter> actor_emitters;
    // Loops a runtime starts from code (broom flight, bludger pursuit): name ->
    // loop bank index, and this tick's emitters (AddLiveLoop; cleared by UpdateWorldAmbient).
    std::map<std::string,std::uint32_t> runtime_loops;
    std::vector<world_audio::AmbientEmitter> live_emitters;
    std::set<std::string> named_logged;  // PlayNamedSound names already logged
    struct Warning { world_audio::WarnTriggerSpec spec; std::array<float,3> position{}; float radius=0,half_height=0; bool inside=false,spent=false; };
    std::vector<Warning> warnings;  // HPBase.WarnTrigger popups
    // ZoneInfo bReverbZone of the level (maps 0, 13, 21, 24) and where the listener is.
    reverb::ZoneTable reverb_table;
    zones::Query reverb_zones;
    hpvr_hp1_player_start_report reverb_start{};float reverb_yaw=0;
    std::vector<std::int32_t> held_warnings;  // raised by a scene being skipped: shown after it
};
// Class -> PostBeginPlay loop table: world_audio::kActorLoopSounds (quest_world_audio.h).
using world_audio::ActorLoopSound;

std::vector<world_audio::SoundRef> UniqueWorldSounds(const std::vector<world_audio::SoundRef>& sounds){
    std::vector<world_audio::SoundRef> result;std::set<std::string> seen;
    for(const auto& sound:sounds)if(!sound.key().empty()&&seen.insert(sound.key()).second)result.push_back(sound);
    return result;
}

// Parses the map and loads the owned clips. Never touches the mixer; the
// caller hands event_bank / loop_bank to QuestAudio before its stream starts.
bool LoadWorldAudio(const std::filesystem::path& data_root,const std::filesystem::path& map_package,
    const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,WorldAudioRuntime& out,
    unsigned map_id=~0U){
    out=WorldAudioRuntime{};
    if(census.status!=wand::Hp1ProfileStatus::ok)return false;
    auto specs=world_audio::LoadMoverAudio(census);
    out.delays.Load(specs);
    out.attachments=world_audio::ResolveMoverAttachments(census);
    out.music.Load(world_audio::LoadMusicEvents(census));
    out.level_song=AsciiFold(world_audio::LevelSong(census));
    for(auto& event:world_audio::LoadSpecialEvents(census)){
        wand::Hp1ActorVisual at;at.location_unreal={event.location_unreal[0],event.location_unreal[1],event.location_unreal[2]};
        const auto position=ActorLocalPosition(at,start,yaw);
        out.special_events[event.actor_reference]={std::move(event),position};
    }
    for(auto& warning:world_audio::LoadWarnTriggers(census)){
        wand::Hp1ActorVisual at;at.location_unreal={warning.location_unreal[0],warning.location_unreal[1],warning.location_unreal[2]};
        const auto position=ActorLocalPosition(at,start,yaw);
        const float radius=warning.radius_unreal*kMetersPerUnrealUnit,half=warning.height_unreal*kMetersPerUnrealUnit;
        out.warnings.push_back({std::move(warning),position,radius,half});
    }
    if(std::ranges::any_of(census.actors,reverb::IsReverbZone)){
        const auto topology=wand::load_hp1_bsp_topology(map_package);
        if(out.reverb_zones.Load(topology,census))out.reverb_table=reverb::LoadZones(topology.zone_actor_references,census);
        out.reverb_start=start;out.reverb_yaw=yaw;
        HPVR_LOGI("[hpvr.quest.reverb] status=%s zones=%zu presets=%zu",out.reverb_table.presets.empty()?"NONE":"READY",
            static_cast<std::size_t>(std::ranges::count_if(out.reverb_table.by_zone,[](int preset){return preset>=0;})),out.reverb_table.presets.size());
    }
    std::vector<std::string> missing;
    auto events=world_audio::CollectWorldSounds(census);const auto named=world_audio::RuntimeEffectSounds(map_id);
    events.insert(events.end(),named.begin(),named.end());
    out.event_bank=world_audio::LoadWorldSoundClips(data_root,UniqueWorldSounds(events),&missing);
    for(std::uint32_t i=0;i<out.event_bank.size();++i)out.event_clips[out.event_bank[i].key]=i;
    for(const auto& sound:named)if(const auto found=out.event_clips.find(sound.key());found!=out.event_clips.end())
        out.named_clips[AsciiFold(sound.path.back())]=found->second;
    // Positional loops: one bank entry per distinct sound, one emitter per actor.
    const auto sources=world_audio::CollectAmbientSources(census,wand::inspect_hp1_package_link_table(map_package));
    std::vector<world_audio::SoundRef> loops;for(const auto& source:sources)loops.push_back(source.sound);
    for(const auto& spec:specs)if(!spec.move_ambient.empty())loops.push_back(spec.move_ambient);
    const auto actor_loop=[&](const wand::Hp1ActorVisual& a)->const ActorLoopSound*{return world_audio::FindActorLoopSound(a.qualified_class_name);};
    const auto loop_ref=[](const ActorLoopSound& entry){return world_audio::ActorLoopSoundRef(entry);};
    for(const auto& a:census.actors)if(const auto* entry=actor_loop(a))loops.push_back(loop_ref(*entry));
    const auto runtime_loops=world_audio::RuntimeLoopSounds(map_id);
    loops.insert(loops.end(),runtime_loops.begin(),runtime_loops.end());
    out.loop_bank=world_audio::LoadWorldSoundClips(data_root,UniqueWorldSounds(loops),&missing);
    std::map<std::string,std::uint32_t> loop_index;
    for(std::uint32_t i=0;i<out.loop_bank.size();++i)loop_index[out.loop_bank[i].key]=i;
    for(const auto& source:sources){
        const auto found=loop_index.find(source.sound.key());if(found==loop_index.end())continue;
        wand::Hp1ActorVisual at;at.location_unreal={source.location_unreal[0],source.location_unreal[1],source.location_unreal[2]};
        // QuidPlayer brooms fly: the match poses place them (FlushFlightAudio).
        if(source.moving){out.actor_loops[source.actor_reference]={found->second,source.radius_m,source.volume,source.pitch};continue;}
        out.static_emitters.push_back({source.actor_reference,found->second,ActorLocalPosition(at,start,yaw),source.radius_m,source.volume,true,source.pitch});
    }
    for(const auto& spec:specs)if(!spec.move_ambient.empty())
        if(const auto found=loop_index.find(spec.move_ambient.key());found!=loop_index.end())out.mover_loops[spec.actor_reference]=found->second;
    for(const auto& a:census.actors)if(const auto* entry=actor_loop(a))
        if(const auto found=loop_index.find(loop_ref(*entry).key());found!=loop_index.end())
            out.actor_loops[a.actor_reference]={found->second,entry->radius_unreal*kMetersPerUnrealUnit,entry->volume};
    for(const auto& sound:runtime_loops)
        if(const auto found=loop_index.find(sound.key());found!=loop_index.end())out.runtime_loops[sound.key()]=found->second;
    out.movers.Load(std::move(specs));
    out.ambient_active=!out.static_emitters.empty();
    out.enabled=true;
    HPVR_LOGI("[hpvr.quest.world_audio] status=READY map=%s event_clips=%zu loops=%zu emitters=%zu mover_loops=%zu "
              "attachments=%zu music_events=%zu special_events=%zu missing=%zu",
        map_package.stem().string().c_str(),out.event_bank.size(),out.loop_bank.size(),out.static_emitters.size(),
        out.mover_loops.size(),out.attachments.size(),out.music.size(),out.special_events.size(),missing.size());
    return true;
}

// Creature PostBeginPlay loops (WorldAudioRuntime::actor_loops) follow
// the director's live poses; a hidden (defeated, gone) creature drops out.
void UpdateCreatureLoopEmitters(const CreatureRuntime& k,WorldAudioRuntime& w){
    w.actor_emitters.clear();if(w.actor_loops.empty())return;
    for(const auto& pose:k.director.Poses())if(pose.visible)if(const auto loop=w.actor_loops.find(pose.actor);loop!=w.actor_loops.end())
        w.actor_emitters.push_back({pose.actor,loop->second.sound,k.frame.ToScene(pose.position),loop->second.radius_m,loop->second.volume,true});
}
// Hog2.Doxie1 AmbientSound (doxy_wing_loop) on Lev2_Fire2, whose doxies live outside the creature director.
void UpdateFire2LoopEmitters(const Fire2Runtime& fire2,const std::vector<CharacterDraw>& cast,WorldAudioRuntime& w){
    if(!w.enabled||w.actor_loops.empty())return;
    std::erase_if(w.actor_emitters,[&](const auto& e){return std::ranges::any_of(fire2.doxies,[&](const auto& d){return d.actor==e.actor_reference;});});
    for(const auto& d:fire2.doxies){
        const auto draw=std::ranges::find(cast,d.actor,&CharacterDraw::actor_reference);
        const auto loop=w.actor_loops.find(d.actor);
        if(draw!=cast.end()&&draw->enabled&&loop!=w.actor_loops.end())
            w.actor_emitters.push_back({d.actor,loop->second.sound,AddVector(draw->base_origin,draw->cutscene_offset),loop->second.radius_m,loop->second.volume,true});
    }
}

// One code-started loop for this tick, on a voice of its own (`owner` keeps it).
void AddLiveLoop(WorldAudioRuntime& w,const std::string& name,std::int32_t owner,const std::array<float,3>& position,
    float radius_m,float volume,float pitch=1){
    if(!w.enabled||volume<=0)return;
    const auto loop=w.runtime_loops.find(name);if(loop==w.runtime_loops.end())return;
    w.live_emitters.push_back({owner,loop->second,position,radius_m,volume,true,pitch,true});
}
// BroomHarry.UpdateBroomSound: Harry's own broom, always at the listener.
void AddBroomLoops(WorldAudioRuntime& w,const std::array<float,3>& listener,const std::array<float,3>& velocity_m,
    float normal_uu,float boost_uu){
    const float speed=std::sqrt(DotVector(velocity_m,velocity_m))/kMetersPerUnrealUnit;
    const float climb=std::atan2(std::abs(velocity_m[1]),std::hypot(velocity_m[0],velocity_m[2]))*32768.0F/3.14159265F;
    const auto sound=world_audio::UpdateBroomSound(speed,normal_uu,boost_uu,speed<50?0:climb);
    AddLiveLoop(w,"flying_broom_loop",-1,listener,1,sound.volume,sound.pitch);
    AddLiveLoop(w,"broomlp_nl3",-2,listener,1,sound.turn_volume);
}

// Checkpoint restore / map entry: never replay cues for restored poses, drop
// in-flight DelayTime sleeps, and make the bOnceOnly marks match the restored
// save exactly (a once-only event the save has not fired can fire again).
void ResetWorldAudio(WorldAudioRuntime& w,const ProgressSave& p){
    w.movers.Reset();w.grid_tracks.clear();w.delays.Clear();w.music.ResetTransient();w.requests.clear();w.pending_event.clear();
    w.music.ClearSpent();
    for(const auto ref:p.activated_events)if(const auto* spec=w.music.Find(ref);spec&&spec->once_only)w.music.MarkSpent(ref);
    // A restored pose is not a new contact: a popup arms again when Harry leaves it.
    w.held_warnings.clear();
    for(auto& warning:w.warnings){warning.inside=true;warning.spent=world_audio::WarningSpent(p.activated_events,warning.spec.actor_reference);}
}

// Host tests only: the scene keeps DelayTime in DoorDraw::delay_pending (saved in checkpoints).
// Mover DelayTime. Returns true when the trigger must wait; it comes back through
// PrependDueWorldMoverTriggers and then passes straight through.
[[maybe_unused]] bool DeferWorldMoverTrigger(WorldAudioRuntime& w,const DoorDraw& d,const MapEventEffect& effect){
    if(!w.enabled||d.grid||d.cutscene_hold)return false;
    const auto mode=world_audio::TriggerModeForState(AsciiFold(d.initial_state));
    const bool would_open=mode==world_audio::MoverTriggerMode::toggle?!d.opening:effect.enabled;
    return w.delays.Defer(d.actor_reference,effect.enabled,would_open,mode);
}
[[maybe_unused]] void AdvanceWorldMoverDelays(WorldAudioRuntime& w,float step){if(w.enabled)w.delays.Advance(step);}
[[maybe_unused]] void PrependDueWorldMoverTriggers(WorldAudioRuntime& w,std::vector<MapEventEffect>& effects){
    if(!w.enabled)return;
    const auto due=w.delays.TakeDue();if(due.empty())return;
    std::vector<MapEventEffect> merged;merged.reserve(due.size()+effects.size());
    for(const auto& trigger:due){MapEventEffect e;e.kind=MapEventKind::mover_trigger;e.actor_reference=trigger.mover;e.enabled=trigger.enabled;merged.push_back(std::move(e));}
    for(auto& e:effects)merged.push_back(std::move(e));
    effects=std::move(merged);
}

// Retail FinishedOpening: Location==OldPos (no translation over the segment
// that just ended) plays FailSound instead of OpenedSound.
bool WorldMoverKeysTranslate(const movers::Key& a,const movers::Key& b){
    for(unsigned axis=0;axis<3;++axis)if(std::abs(a.offset_unreal[axis]-b.offset_unreal[axis])>.001F)return true;
    return false;
}
world_audio::MoverSnapshot WorldMoverSnapshot(WorldAudioRuntime& w,const DoorDraw& d,const movers::StepResult& arrival){
    if(d.grid){
        // GridMover.BumpMove: DoOpen (OpeningSound) when the push starts,
        // FinishedOpening at DoneMoving; a blocked push did not move.
        auto& g=w.grid_tracks[d.actor_reference];
        const bool pending=d.grid_physics.finish_pending;
        bool arrived=false,still=false;
        if(g.known&&g.pending&&!pending){
            arrived=true;still=std::hypot(d.grid_offset[0]-g.start[0],d.grid_offset[2]-g.start[2])<.001F;
        }
        if(pending&&!(g.known&&g.pending))g.start=d.grid_offset;
        g.known=true;g.pending=pending;
        return {pending,1,arrived,1,arrived?1U:0U,still?1U:0U};
    }
    world_audio::MoverSnapshot snapshot{d.motion.moving,d.motion.direction,arrival.finished,d.motion.direction,arrival.arrivals};
    const auto& m=d.motion;
    if(arrival.finished&&!m.looping&&arrival.arrivals>0){
        // The final segment ran from motion.source (its start pose) to pose.
        if(!WorldMoverKeysTranslate(m.source,m.pose))snapshot.still_mask|=1U<<std::min<std::uint32_t>(arrival.arrivals-1,31);
    }else if(m.looping&&m.count>0&&m.count<=m.keys.size()){
        const auto n=std::min<std::uint32_t>(arrival.arrivals,31);
        for(std::uint32_t i=0;i<n;++i){
            const auto key=(m.current+m.count*32-(n-1-i))%m.count,from=(key+m.count-1)%m.count;
            if(!WorldMoverKeysTranslate(m.keys[from],m.keys[key]))snapshot.still_mask|=1U<<i;
        }
    }
    return snapshot;
}

// Mover Opening/Opened/Fail/Closing/Closed cues. Call right after the
// mover's motion advanced (finished=arrival.finished) and once more at the
// end of its update (finished=false) so an OpenTimed auto-close and a
// GridMover arrival are heard.
void ObserveWorldMover(WorldAudioRuntime& w,const DoorDraw& d,const movers::StepResult& arrival,const std::array<float,3>& listener){
    if(!w.enabled)return;
    const auto snapshot=WorldMoverSnapshot(w,d,arrival);
    for(const auto& cue:w.movers.Observe(d.actor_reference,snapshot)){
        if(w.fail_and_ambient_only&&!d.grid&&cue.cue!=world_audio::MoverCue::fail)continue;  // mover_cue plays it
        const auto clip=w.event_clips.find(AsciiFold(cue.sound));if(clip==w.event_clips.end())continue;
        const auto delta=SubtractVector(MoverPoint(d,d.pivot),listener);
        const float gain=world_audio::TransientGain(std::sqrt(DotVector(delta,delta)),cue.radius_m,cue.volume);
        if(gain>.001F)w.requests.push_back({clip->second,gain*.85F,effect_mix::Priority::mover,
            true,MoverPoint(d,d.pivot),cue.radius_m,cue.volume,.85F,{d.actor_reference,effect_mix::Slot::none}});
    }
}

// SpecialEvent PlaySoundEffect / PlayersPlaySoundEffect. Returns false for an
// actor this model does not know, so the caller can handle it itself.
bool TriggerWorldSpecialEvent(WorldAudioRuntime& w,std::int32_t ref,const std::array<float,3>& listener){
    if(!w.enabled)return false;
    const auto found=w.special_events.find(ref);if(found==w.special_events.end())return false;
    const auto& [spec,position]=found->second;
    if(!spec.PlaysSound())return true;  // Retail: other states never play Sound.
    const auto clip=w.event_clips.find(spec.sound.key());if(clip==w.event_clips.end())return false;
    float gain=std::min(1.0F,spec.volume);
    if(spec.Positional()){const auto delta=SubtractVector(position,listener);
        gain=world_audio::TransientGain(std::sqrt(DotVector(delta,delta)),spec.radius_m,spec.volume);}
    // SpecialEvent one-shots are the lowest priority in the pool.
    if(gain>.001F)w.requests.push_back({clip->second,gain*.75F,effect_mix::Priority::ambient,
        spec.Positional(),position,spec.radius_m,spec.volume,.75F,{ref,effect_mix::Slot::misc}});
    return true;
}

// Reverb preset of the zone that holds a scene point; -1 when it is dry.
int WorldReverbAt(const WorldAudioRuntime& w,const std::array<float,3>& scene){
    if(w.reverb_table.presets.empty())return -1;
    const auto p=AddVector(RotateYaw(scene,-w.reverb_yaw),{w.reverb_start.position_m[0],w.reverb_start.position_m[1],w.reverb_start.position_m[2]});
    const auto zone=w.reverb_zones.ZoneAt({-p[2]/kMetersPerUnrealUnit,p[0]/kMetersPerUnrealUnit,p[1]/kMetersPerUnrealUnit});
    return zone&&*zone<w.reverb_table.by_zone.size()?w.reverb_table.by_zone[*zone]:-1;
}

// Positional ambient loops (static emitters plus MoveAmbientSound on moving
// movers), mixed into the fixed voice budget.
void UpdateWorldAmbient(WorldAudioRuntime& w,const std::vector<DoorDraw>& doors,const std::array<float,3>& listener){
    if(!w.enabled)return;
    auto emitters=w.static_emitters;
    for(const auto& d:doors){
        const auto loop=w.mover_loops.find(d.actor_reference);
        if(loop==w.mover_loops.end()||!w.movers.AmbientActive(d.actor_reference))continue;
        const auto* spec=w.movers.Find(d.actor_reference);
        emitters.push_back({d.actor_reference,loop->second,MoverPoint(d,d.pivot),spec?spec->ambient_radius_m:0,spec?spec->ambient_volume:1,true});
    }
    emitters.insert(emitters.end(),w.actor_emitters.begin(),w.actor_emitters.end());  // creature loops
    emitters.insert(emitters.end(),w.live_emitters.begin(),w.live_emitters.end());w.live_emitters.clear();
    w.voices=world_audio::MixAmbientVoices(emitters,listener,w.voices);
}

// Generic AttachTag: a prop based on a mover follows its full rotation and
// translation. `offset` is the prop's own (bobbing) offset. Returns false
// when the prop is not attached or its mover is unknown.
bool AttachedPropTransform(const WorldAudioRuntime& w,const std::vector<DoorDraw>& doors,std::int32_t prop,
    const std::array<float,3>& offset,Matrix4* out){
    if(!w.enabled||!out)return false;
    const auto parent=w.attachments.find(prop);if(parent==w.attachments.end())return false;
    for(const auto& d:doors)if(d.actor_reference==parent->second){
        if(!d.challenge)return false;
        auto affine=movers::BuildTransform(d.placement,d.motion.pose);
        affine.translation=AddVector(affine.translation,d.grid_offset);
        const auto t=movers::TransformPoint(affine,offset);
        const auto& b=affine.basis;
        *out={b[0][0],b[0][1],b[0][2],0, b[1][0],b[1][1],b[1][2],0, b[2][0],b[2][1],b[2][2],0, t[0],t[1],t[2],1};
        return true;
    }
    return false;
}

// Engine.Mover attaches every actor whose Tag equals its
// AttachTag "so that they will move as the mover moves". Props follow through
// AttachedPropTransform; this moves the other riders: placed ParticleFX
// emitters (HF2 ParticleFX0 'Fountainwater' on AttachMover0) and the static
// ambient loop of the same actor (AMB_fountain). Rest positions are captured on
// the first call (both systems are loaded at scene load and nothing else moves
// them), then each rider is placed at MoverPoint(parent, rest). Translation only:
// the emitter axes keep their authored orientation. No-op while world audio is
// off (every shipped map), so shipped behaviour is unchanged.
void FollowWorldRiders(world_fx::World& fx,WorldAudioRuntime& w,const std::vector<DoorDraw>& doors){
    if(!w.enabled||w.attachments.empty())return;
    if(!w.riders_captured){
        w.riders_captured=true;
        for(const auto& [child,parent]:w.attachments){
            if(const auto found=fx.emitter_by_reference.find(child);found!=fx.emitter_by_reference.end())
                w.rider_fx_rest[child]=fx.emitters[found->second].position;
        }
        for(std::size_t i=0;i<w.static_emitters.size();++i)
            if(w.attachments.contains(w.static_emitters[i].actor_reference))w.rider_audio_rest[i]=w.static_emitters[i].position;
    }
    const auto parent_of=[&](std::int32_t child)->const DoorDraw*{
        const auto parent=w.attachments.find(child);if(parent==w.attachments.end())return nullptr;
        for(const auto& d:doors)if(d.actor_reference==parent->second)return &d;
        return nullptr;
    };
    for(const auto& [child,rest]:w.rider_fx_rest)
        if(const auto* d=parent_of(child))world_fx::SetEmitterPosition(fx,child,MoverPoint(*d,rest));
    for(const auto& [index,rest]:w.rider_audio_rest)
        if(index<w.static_emitters.size())if(const auto* d=parent_of(w.static_emitters[index].actor_reference))
            w.static_emitters[index].position=MoverPoint(*d,rest);
}

// MusicEvent song selection. MusicEvent.BeginPlay: no Song -> Level.Song
// (LevelInfo.Song of this map, unless bDisableDefaultSong). With neither,
// ClientSetMusic(None) stops the music, as the legacy cue path did.
struct WorldMusicChoice {
    bool select=false;          // call SelectMusic(index)
    unsigned index=~0U;         // ~0U: silence
    bool no_song=false;         // nothing to play: a play-once wait ends now
};
WorldMusicChoice ResolveWorldMusic(const WorldAudioRuntime& w,const world_audio::MusicEventSpec& spec,
    const world_audio::MusicCommand& command,const FrontAssets& assets){
    WorldMusicChoice choice;
    if(command.silence){choice.select=true;choice.no_song=true;return choice;}
    for(const auto& cue:assets.music_cues)if(cue.actor_reference==spec.actor_reference&&cue.music_index>=0){
        choice.select=true;choice.index=static_cast<unsigned>(cue.music_index);return choice;
    }
    if(spec.song.empty()&&!w.level_song.empty()){
        for(std::size_t i=0;i<assets.music.size();++i)if(AsciiFold(assets.music[i].object_name)==w.level_song){
            choice.select=true;choice.index=static_cast<unsigned>(i);return choice;
        }
        // Authored but not in the owned music bank: keep the playing track
        // rather than switch to an unrelated one.
        return choice;
    }
    if(spec.song.empty()){choice.select=true;choice.no_song=true;return choice;}
    return choice;  // Authored Song that failed to load: leave the track alone.
}

#ifndef HPVR_QUEST_CPU_ONLY
// ---- Android-only: QuestAudio side -----------------------------------------
bool SetupWorldAudio(const std::filesystem::path& data_root,const std::filesystem::path& map_package,
    const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    WorldAudioRuntime& w,QuestAudio& audio,unsigned map_id){
    if(!LoadWorldAudio(data_root,map_package,census,start,yaw,w,map_id))return false;
    if(!audio.ConfigureWorldAudio(w.event_bank,w.loop_bank)){w=WorldAudioRuntime{};return false;}
    audio.ConfigureReverb(w.reverb_table.presets);
    w.event_bank.clear();w.event_bank.shrink_to_fit();w.loop_bank.clear();w.loop_bank.shrink_to_fit();
    // The mixer owns every authored loop, also when the map authors none:
    // Lev4_Sneak and Snapes_Office are silent in retail, not s_fire_loop.
    audio.SetAmbientLoopGain(0);
    return true;
}
// MusicEvent trigger. Returns false for an unknown event (legacy path).
bool TriggerWorldMusic(WorldAudioRuntime& w,std::int32_t ref,const FrontAssets& assets,ProgressSave& p,QuestAudio& audio){
    if(!w.enabled||!w.music.Find(ref))return false;
    const auto command=w.music.Trigger(ref);
    if(!command)return true;  // bOnceOnly already fired.
    const auto* spec=w.music.Find(ref);
    if(spec->once_only)RememberChallengeEvent(p,ref);
    const auto choice=ResolveWorldMusic(w,*spec,*command,assets);
    if(choice.select){
        audio.SelectMusic(choice.index,command->loop,command->transition);
        world_audio::RememberLevelMusic(p.activated_events,choice.no_song?0:ref);  // a restored save resumes it
    }
    if(choice.no_song&&spec->play_once_only)w.music.SongFinished();  // TriggerToSendWhenDone is not held.
    audio.SetMusicGain(w.music.gain());
    return true;
}
// Per frame: MusicEvent boost envelope and play-once completion, positional
// loops and this frame's one-shots.
void FlushWorldAudio(WorldAudioRuntime& w,const std::vector<DoorDraw>& doors,const std::array<float,3>& listener,
    float step,QuestAudio& audio,MapEventGraph& graph){
    if(!w.enabled)return;
    const auto done=w.music.Advance(step,audio.MusicFinished());
    audio.SetMusicGain(w.music.gain());
    if(!done.empty())(void)graph.Dispatch(done);
    UpdateWorldAmbient(w,doors,listener);
    audio.SelectReverb(WorldReverbAt(w,listener));
    for(std::size_t i=0;i<w.voices.size();++i)audio.SetAmbientVoice(i,w.voices[i].sound,w.voices[i].gain,w.voices[i].pitch);
    // Positional requests keep attenuating in the pooled mixer.
    audio.SetEffectListener(listener);
    for(const auto& request:w.requests){
        if(request.positional&&request.radius_m>0)
            (void)audio.PlayWorldEventAt(request.clip,request.volume,request.position,request.radius_m,request.scale,request.priority,request.source);
        else (void)audio.PlayWorldEvent(request.clip,request.gain,request.priority,request.source);
    }
    w.requests.clear();
}
#endif
