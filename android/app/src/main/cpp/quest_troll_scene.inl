// Troll chapter scene glue: Lev3_PreTroll (IsPreTrollMap) and
// Lev3_Troll (HasTrollChase). CPU-shared: the cook verify builds and ticks the
// same runtime the Quest loader does. The portable chapter logic lives in
// Q/include/hpvr/quest_troll_{chase,boss,chapter,presentation}.h; this file
// only converts between Unreal units and the scene's player-start-local
// metres, poses the cast and turns chapter output into scene requests.

struct TrollChapterRuntime {
    bool pre=false,chase=false;
    // Lev3_PreTroll: Ron's touch scenes in authored order (VR soft gate) and
    // the BumpOpenTimed doors whose Trigger events stay no-ops.
    troll::PreTrollLayout pre_layout;
    troll::PreTrollGate gate;
    // Lev3_Troll.
    troll::TrollMapLayout layout;
    troll::TrollChapter chapter;
    troll::ChapterSnapshot savepoint;
    bool savepoint_valid=false;
    troll::ChapterPhase last_live_phase=troll::ChapterPhase::intro;
    troll::Vault vault;
    std::vector<std::string> pending_tags;  // cutscene `trigger` ops, fed to OnEvent on the next tick
    std::vector<std::int32_t> pending_spells;   // Flipendo impacts on reserved throwable/sink references
    std::vector<std::int32_t> deferred_scenes;  // PreTroll Ron steps touched before their turn
    bool resolving=false;                       // ResolvePlayerMovement re-entry guard
    std::array<float,3> start_position{};
    float start_yaw=0,pit_damage=0;
    pain_zone::Timer pain;
    bool freeze=false;
    std::int32_t chase_actor=0,boss_actor=0,club_actor=0,ron_actor=0,hermione_actor=0;
    troll::Vec chase_placed{},boss_placed{},club_placed{},ron_placed{};
    // BossConfig with the cooked BathroomTroll0/BathroomRon0 clip
    // lengths (throw, roar, knockout, breathe, cast, land1, release), the
    // BathroomHermione shiver loop, and where the throwable meshes were baked.
    troll::BossConfig boss_config;
    unsigned clip_lengths=0;
    troll::HermioneShiver shiver;
    bool shiver_started=false;
    troll::Vec throw_bake{};
    std::vector<troll::BossEvent> exploded;     // BaseToiletObject.explode() this tick, drained by TickPawnFx
};
// The five spawned BaseToiletObject meshes are challenge props with
// synthetic references (troll::kThrowMeshReference + ThrowKind).
constexpr std::int32_t kTrollThrowMeshReference=troll::kThrowMeshReference;
constexpr bool IsTrollThrowMeshReference(std::int32_t reference){return troll::IsThrowMeshReference(reference);}

std::array<float,3> TrollToLocal(const TrollChapterRuntime& t,const troll::Vec& u){
    return RotateYaw({u[1]*kMetersPerUnrealUnit-t.start_position[0],u[2]*kMetersPerUnrealUnit-t.start_position[1],
        -u[0]*kMetersPerUnrealUnit-t.start_position[2]},t.start_yaw);
}
troll::Vec LocalToTroll(const TrollChapterRuntime& t,const std::array<float,3>& local){
    const auto p=AddVector(RotateYaw(local,-t.start_yaw),t.start_position);
    return {-p[2]/kMetersPerUnrealUnit,p[0]/kMetersPerUnrealUnit,p[1]/kMetersPerUnrealUnit};
}
// Offset of an Unreal-space actor position from its placed spot, in scene metres.
std::array<float,3> TrollLocalOffset(const TrollChapterRuntime& t,const troll::Vec& now,const troll::Vec& placed){
    return SubtractVector(TrollToLocal(t,now),TrollToLocal(t,placed));
}

bool LoadTrollChapterRuntime(unsigned map_id,const wand::Hp1ActorVisualCensus& census,
    const hpvr_hp1_player_start_report& start,float yaw,TrollChapterRuntime& t,std::string* error=nullptr,
    const std::vector<CharacterDraw>* draws=nullptr){  // draws: the cooked cast, for clip lengths
    t=TrollChapterRuntime();
    t.start_position={start.position_m[0],start.position_m[1],start.position_m[2]};t.start_yaw=yaw;
    if(IsPreTrollMap(map_id)){
        if(!troll::LoadPreTrollLayout(census,t.pre_layout,error))return false;
        t.gate=troll::PreTrollGate(t.pre_layout.ron_steps);t.pre=true;
        return true;
    }
    if(!HasTrollChase(map_id))return false;
    // Clip lengths come from the cooked cast, so the throw release
    // (frame 0.6), the knockout broadcast (0.7) and Ron's cast/hurt/release
    // follow the retail animations instead of placeholders.
    if(draws&&troll::LoadTrollMapLayout(census,t.layout,nullptr)){
        const auto length=[draws](std::int32_t reference){return [draws,reference](std::string_view clip){
            for(const auto& a:*draws)if(a.actor_reference==reference){
                const auto found=a.clips.find(std::string(clip));return found==a.clips.end()?0.0F:found->second.duration;}
            return 0.0F;};};
        t.clip_lengths=troll::ApplyClipLengths(t.boss_config,length(t.layout.boss_reference),length(t.layout.ron_reference));
    }
    if(!troll::LoadTrollMapLayout(census,t.layout,error)||!t.chapter.Load(t.layout,t.boss_config,map_id)){
        if(error&&error->empty())*error="troll chapter driver rejected the layout";
        return false;
    }
    t.chase_actor=t.layout.chase_reference;t.boss_actor=t.layout.boss_reference;t.club_actor=t.layout.club_reference;
    t.ron_actor=t.layout.ron_reference;t.hermione_actor=t.layout.hermione_reference;
    for(const auto& a:census.actors){
        const troll::Vec at{a.location_unreal.x,a.location_unreal.y,a.location_unreal.z};
        if(a.actor_reference==t.chase_actor)t.chase_placed=at;
        if(a.actor_reference==t.boss_actor)t.boss_placed=at;
        if(a.actor_reference==t.club_actor)t.club_placed=at;
        if(a.actor_reference==t.ron_actor)t.ron_placed=at;
    }
    t.throw_bake=t.club_placed;  // LoadChallengeProps bakes the throwables at BathroomClub0
    t.chase=true;
    return true;
}

// Death retry: the chapter is not serialized; it restarts from its layout and
// is brought back to the phase Harry died in. A mid-chase savepoint1 snapshot
// (taken when the save book is touched) restores the troll exactly.
void RestoreTrollChapterRuntime(TrollChapterRuntime& t,unsigned map_id,bool from_checkpoint){
    if(!t.chase)return;
    const auto phase=t.last_live_phase;
    t.pending_tags.clear();t.vault={};t.freeze=false;t.pit_damage=0;t.pain={};
    if(!t.chapter.Load(t.layout,t.boss_config,map_id))return;  // keeps the cooked clip lengths
    t.shiver={};t.shiver_started=false;
    if(!from_checkpoint){t.savepoint_valid=false;t.last_live_phase=troll::ChapterPhase::intro;return;}
    if(phase==troll::ChapterPhase::chase){
        if(!(t.savepoint_valid&&t.chapter.Restore(t.savepoint)))(void)t.chapter.OnEvent("ericsezrun");
    }else if(phase==troll::ChapterPhase::washroom_cutscene||phase==troll::ChapterPhase::fight){
        // CutScene1 is play-once; a retry in the washroom restarts the fight.
        (void)t.chapter.OnEvent("bathroomron");
        t.pending_tags.push_back("btrollencountertrigger");
    }
    t.last_live_phase=t.chapter.phase();
}

// TROLL_WORLD bank in the Lev3_Troll CHALLENGE_WORLD record
// (version 8): the savepoint1 chase snapshot and the phase Harry left. Before,
// both lived only in memory, so a Continue after an app restart restarted the
// troll at PP65 while Harry stood at the save book.
// savepoint=nullptr: no snapshot (a fresh chapter banks "TROLL_WORLD 1 0 0 \"\"").
std::string SaveTrollCheckpoint(troll::ChapterPhase last_live_phase,const troll::ChapterSnapshot* savepoint){
    std::ostringstream o;o.imbue(std::locale::classic());
    o<<"TROLL_WORLD 1 "<<static_cast<unsigned>(last_live_phase)<<' '<<(savepoint!=nullptr)<<' '
        <<std::quoted(savepoint?troll::SaveChapterSnapshot(*savepoint):std::string{});
    return o.str();
}
std::string SaveTrollCheckpoint(const TrollChapterRuntime& t){
    return SaveTrollCheckpoint(t.last_live_phase,t.chase&&t.savepoint_valid?&t.savepoint:nullptr);
}
struct TrollCheckpoint{
    troll::ChapterSnapshot savepoint;
    bool savepoint_valid=false;
    troll::ChapterPhase last_live_phase=troll::ChapterPhase::intro;
};
bool RestoreTrollCheckpoint(std::string_view text,TrollCheckpoint& out){
    std::istringstream in{std::string(text)};in.imbue(std::locale::classic());
    std::string magic,snapshot;unsigned version=0,phase=0;bool valid=false;
    if(!(in>>magic>>version>>phase>>valid)||magic!="TROLL_WORLD"||version!=1||phase>static_cast<unsigned>(troll::ChapterPhase::failed))return false;
    in>>std::ws;if(in.peek()!='"'||!(in>>std::quoted(snapshot)))return false;
    in>>std::ws;if(!in.eof())return false;
    TrollCheckpoint c;c.savepoint_valid=valid;c.last_live_phase=static_cast<troll::ChapterPhase>(phase);
    if(valid&&!troll::RestoreChapterSnapshot(snapshot,c.savepoint))return false;
    if(!valid&&!snapshot.empty())return false;
    out=std::move(c);return true;
}
// A runtime that already knows the chapter (a death retry in this session)
// keeps its newer state; a fresh one (Continue after a restart) adopts the bank.
void AdoptTrollCheckpoint(TrollChapterRuntime& t,const TrollCheckpoint& c){
    if(!t.chase)return;
    if(!t.savepoint_valid&&c.savepoint_valid){t.savepoint=c.savepoint;t.savepoint_valid=true;}
    if(t.last_live_phase==troll::ChapterPhase::intro)t.last_live_phase=c.last_live_phase;
}
// After any checkpoint restore (death retry, slot load, fresh arrival).
// PreTroll: the gate resumes after the Ron steps already played. Troll: the
// chapter restarts from its layout in the phase Harry left; a played CutScene1
// (remembered by StartChallengeScene) always means the washroom fight, and a
// played CutScene0 at least the chase.
void RestoreTrollChapterAfterCheckpoint(TrollChapterRuntime& t,unsigned map_id,
    const std::map<std::int32_t,IntroCutscene>& scenes,const ProgressSave& p){
    if(t.pre){
        t.gate=troll::PreTrollGate(t.pre_layout.ron_steps);t.deferred_scenes.clear();
        for(const auto& step:t.pre_layout.ron_steps)for(const auto& [reference,scene]:scenes)
            if(AsciiFold(scene.object_name)==step&&ChallengeActivated(p,reference)){t.gate.Started(step);break;}
        return;
    }
    if(!t.chase)return;
    const auto played=[&](const std::string& name){
        if(name.empty())return false;
        for(const auto& [reference,scene]:scenes)if(AsciiFold(scene.object_name)==name&&ChallengeActivated(p,reference))return true;
        return false;
    };
    if(!p.world_state.empty()&&played(t.layout.fight_cutscene)&&t.last_live_phase!=troll::ChapterPhase::victory)
        t.last_live_phase=troll::ChapterPhase::fight;
    // A slot saved after CutScene0 (the scene that triggers `ericsezrun`) was
    // started: the play-once intro never sends EricSezRUN again, so a fresh
    // runtime (Continue after an app restart) resumes the chase from PP65.
    if(!p.world_state.empty()&&t.last_live_phase==troll::ChapterPhase::intro&&played(t.layout.chase_cutscene))
        t.last_live_phase=troll::ChapterPhase::chase;
    RestoreTrollChapterRuntime(t,map_id,!p.world_state.empty());
}
// Lev3_PreTroll Trigger22 -> MainDoor1: the mover is BumpOpenTimed, so the
// Trigger does nothing in retail.
bool IsTrollInertDoor(const TrollChapterRuntime& t,std::string_view tag){
    return t.pre&&std::ranges::find(t.pre_layout.inert_door_tags,AsciiFold(tag))!=t.pre_layout.inert_door_tags.end();
}

// Lev3_PreTroll retail-fidelity glue. Flags the triggers Harry fires
// (PreTrollLayout::harry_triggers): their authored CT_Box (Trigger2 is r10 x w125, a 10 uu
// cylinder otherwise), pawn_touch for PawnProximity/AnyProximity (Ron fires Trigger0), and
// captured_walk only on the ones a captured Harry walk crosses (swept from each scene's Harry
// moveto marks; the level-load scene walks from Harry1): CutScene0's Harry1 -> Loc0 across
// Trigger2 -> MU1, CutScene5's walk into Trigger1 -> stageright. The repeatable ambience
// Trigger7/8 stay with the player loop, so a cutscene never clears their edge. Returns the
// resolved count.
unsigned MarkPreTrollTriggers(ChallengeRuntime& c,const wand::Hp1ActorVisualCensus& census,const TrollChapterRuntime& t,float start_yaw,
    const std::array<float,3>& harry_start){
    if(!t.pre)return 0;
    unsigned marked=0;std::vector<ChallengeSpatial*> zones;
    for(const auto& trigger:t.pre_layout.harry_triggers)for(auto& zone:c.spatial){
        if(zone.reference!=trigger.reference||zone.spell||zone.checkpoint)continue;
        zone.pawn_touch=trigger.pawns;zones.push_back(&zone);++marked;
        const auto actor=std::ranges::find(census.actors,trigger.reference,&wand::Hp1ActorVisual::actor_reference);
        if(actor==census.actors.end()||zone.box)continue;
        bool box=false;float width=0;
        for(const auto& property:actor->serialized_properties){
            const auto name=AsciiFold(property.name);
            if(name=="collidetype"&&property.value.size()==1)box=property.value[0]==2;
            if(name=="collisionwidth"&&property.value.size()==4){
                float value=0;std::memcpy(&value,property.value.data(),4);
                if(std::isfinite(value)&&value>0&&value<10000)width=value*kMetersPerUnrealUnit;
            }
        }
        if(box&&width>0){zone.box=true;zone.width=width;zone.yaw=actor->rotation_units[1]*kTau/65536-start_yaw;}
    }
    const auto touch=[&](const std::array<float,3>& body){
        for(auto* zone:zones){const auto d=SubtractVector(body,zone->position);
            if(SpatialContainsXZ(*zone,d,kPlayerCapsuleRadiusMeters)&&std::abs(d[1])<=zone->height+kPlayerCapsuleHalfHeightMeters)zone->captured_walk=true;}
    };
    for(const auto& [reference,scene]:c.scenes)for(const auto& track:scene.tracks){
        if(track.camera||track.actor_reference!=t.pre_layout.harry_reference)continue;
        std::optional<std::array<float,3>> at;
        if(AsciiFold(scene.object_name)==t.pre_layout.intro_scene){at=harry_start;at->at(1)+=kPlayerCapsuleHalfHeightMeters;touch(*at);}
        for(const auto& line:track.commands){
            const auto split=line.find(' ');if(split==std::string::npos)continue;
            const auto op=AsciiFold(line.substr(0,split));
            if(op!="moveto"&&op!="teleport"&&op!="goto")continue;
            auto alias=AsciiFold(line.substr(split+1));
            while(!alias.empty()&&(alias.back()==' '||alias.back()=='\r'))alias.pop_back();
            for(const auto& loc:scene.locations){
                auto name=AsciiFold(loc.alias);while(!name.empty()&&name.back()==' ')name.pop_back();
                if(name!=alias)continue;
                if(op=="moveto"&&at)for(unsigned k=1;k<=64;++k)touch(AddVector(*at,ScaleVector(SubtractVector(loc.position,*at),k/64.0F)));
                else touch(loc.position);
                at=loc.position;break;
            }
        }
    }
    return marked;
}
// CutScene2/4 script only Ron: neither Harry nor the camera is captured, so
// retail leaves the player in control while Ron runs ahead.
bool PreTrollUncapturedScene(const TrollChapterRuntime& t,const IntroCutscene& scene){
    if(!t.pre)return false;
    return std::ranges::none_of(scene.tracks,[&](const CutsceneTrack& track){
        if(std::ranges::all_of(track.commands,[](const std::string& line){return line.find_first_not_of(" \r\t")==std::string::npos;}))
            return false;  // CutScene2/4 keep blank Harry and camera scripts
        if(track.camera||track.actor_reference==t.pre_layout.harry_reference)return true;
        return std::ranges::any_of(track.commands,[](const std::string& line){return AsciiFold(line.substr(0,line.find(' ')))=="capture";});
    });
}
// Retail possesses the placed Harry1, not PlayerStart0: a new game or an
// arrival starts at Harry1's grounded feet facing its Rotation.Yaw (the
// HF3 convention, PlacedHarrySpawn).
HogFront3Spawn PreTrollPlacedSpawn(const TrollChapterRuntime& t,const std::vector<CharacterDraw>& cast,float player_start_yaw){
    HogFront3Spawn spawn;
    if(!t.pre||!t.pre_layout.harry_reference)return spawn;
    const auto harry=std::ranges::find(cast,t.pre_layout.harry_reference,&CharacterDraw::actor_reference);
    if(harry==cast.end())return spawn;
    spawn.valid=true;spawn.feet=harry->base_origin;
    spawn.yaw=std::remainder(player_start_yaw-static_cast<float>(t.pre_layout.harry_yaw_units)*kTau/65536.0F,kTau);
    return spawn;
}
// Ron's end mark in a Ron step: the last moveto/teleport/goto of his track.
// `previous` receives the mark before it (his facing), when there is one.
std::optional<std::array<float,3>> PreTrollRonStepEnd(const IntroCutscene& scene,std::int32_t ron,std::array<float,3>* previous=nullptr){
    std::optional<std::array<float,3>> end;
    for(const auto& track:scene.tracks){
        if(track.actor_reference!=ron||track.camera)continue;
        for(const auto& line:track.commands){
            const auto split=line.find(' ');if(split==std::string::npos)continue;
            const auto op=AsciiFold(line.substr(0,split));
            if(op!="moveto"&&op!="teleport"&&op!="goto")continue;
            auto alias=AsciiFold(line.substr(split+1));
            while(!alias.empty()&&(alias.back()==' '||alias.back()=='\r'))alias.pop_back();
            for(const auto& loc:scene.locations){
                auto name=AsciiFold(loc.alias);while(!name.empty()&&name.back()==' ')name.pop_back();  // CutScene5 'TurnAtDoor '
                if(name!=alias)continue;
                if(previous&&end)*previous=*end;
                end=loc.position;break;
            }
        }
    }
    return end;
}
// The VR soft gate lets a later Ron step start after a walked-around one
// (PreTrollGate::Skipped). Ron is put where the skipped steps would have
// left him, so the touched scene's walk starts from its authored corner
// instead of cutting through the stairwell walls. StartChallengeScene grounds
// him afterwards (GroundCutsceneCast). Returns true when Ron moved.
bool FastForwardPreTrollRon(const TrollChapterRuntime& t,const std::map<std::int32_t,IntroCutscene>& scenes,
    const std::vector<std::string>& skipped,std::vector<CharacterDraw>& cast){
    if(!t.pre||skipped.empty())return false;
    const auto ron=std::ranges::find(cast,t.pre_layout.ron_reference,&CharacterDraw::actor_reference);
    if(ron==cast.end())return false;
    bool moved=false;
    for(const auto& step:skipped)for(const auto& [reference,scene]:scenes){
        if(AsciiFold(scene.object_name)!=step)continue;
        auto before=AddVector(ron->base_origin,ron->cutscene_offset);
        if(const auto end=PreTrollRonStepEnd(scene,t.pre_layout.ron_reference,&before)){
            ron->cutscene_offset=SubtractVector(*end,ron->base_origin);moved=true;
            const auto d=SubtractVector(*end,before);
            if(std::hypot(d[0],d[2])>.01F)ron->yaw=ron->desired_yaw=std::atan2(d[0],d[2]);
            HPVR_LOGI("[hpvr.quest.troll] status=RON_FAST_FORWARD skipped=%s",step.c_str());
        }
        break;
    }
    if(moved){ron->active_clip=ron->clips.contains("breathe")?"breathe":ron->active_clip;ron->animation_time=0;ron->animation_loop=true;}
    return moved;
}

// Fold to the clip names the cook keeps (Harry and the trolls author 'breath').
std::string TrollClip(std::string_view name){
    auto clip=AsciiFold(name);
    return clip=="breath"?"breathe":clip;
}
void SetTrollClip(CharacterDraw& a,const std::string& clip){
    if(a.active_clip==clip||!a.clips.contains(clip))return;
    a.active_clip=clip;a.animation_time=0;a.animation_loop=true;
}

// Places the chase troll, the washroom troll, Ron and the club from the
// chapter state. Draw offsets are relative to each actor's placed spot.
void ApplyTrollChapterPoses(const TrollChapterRuntime& t,std::vector<CharacterDraw>& draws){
    if(!t.chase)return;
    const auto& chase=t.chapter.chase_troll();
    const auto& fight=t.chapter.fight();
    for(auto& a:draws){
        if(a.actor_reference==t.chase_actor&&chase.state!=troll::ChaseState::idle){
            a.enabled=chase.state!=troll::ChaseState::destroyed;
            a.cutscene_offset=TrollLocalOffset(t,chase.position,t.chase_placed);
            if(std::hypot(chase.velocity[0],chase.velocity[1])>1)a.desired_yaw=authored_pose::MeshYawRadians(t.start_yaw,std::atan2(chase.velocity[1],chase.velocity[0]));
            SetTrollClip(a,TrollClip(chase.animation));
        }
        if(!fight.started)continue;
        if(a.actor_reference==t.boss_actor){
            a.cutscene_offset=TrollLocalOffset(t,fight.layout.troll.center,t.boss_placed);
            a.desired_yaw=authored_pose::MeshYaw(t.start_yaw,fight.layout.troll_yaw_units);
            static constexpr std::array<const char*,5> clips{"breathe","throw","roar","knockout","knockedout"};
            SetTrollClip(a,clips[std::min<std::size_t>(static_cast<std::size_t>(fight.anim),clips.size()-1)]);
            // The drawn frame follows the simulated one, so 'throw' plays
            // at ThrowRate and 'roar' at 1.5 as PlayAnim's rate does in retail.
            if(const auto clip=a.clips.find(a.active_clip);clip!=a.clips.end()&&fight.anim_length>0&&
                fight.anim!=troll::TrollAnim::breathe&&fight.anim!=troll::TrollAnim::knocked_out){
                a.animation_loop=false;a.animation_time=std::min(1.0F,fight.anim_time/fight.anim_length)*clip->second.duration;
            }
        }
        if(a.actor_reference==t.ron_actor){
            a.cutscene_offset=TrollLocalOffset(t,fight.layout.ron.center,t.ron_placed);
            // Retail BathroomRon clips (cast -> levitate, land1, release -> breathe);
            // a cook without land1 keeps the earlier panic stand-in.
            auto clip=std::string(troll::RonClip(fight));
            if(clip=="land1"&&!a.clips.contains(clip))clip="panic";
            const bool once=clip=="cast"||clip=="land1"||clip=="release";
            if(a.active_clip!=clip&&a.clips.contains(clip)){a.active_clip=clip;a.animation_time=0;a.animation_loop=!once;}
        }
    }
}
// BossTrollChase walks on the floor (PHYS_Falling, MoveSmooth(vect(0,0,-20))),
// not at the height of its patrol points, which float up to 1 m above the washroom floor.
// Only its own arc (state jump) leaves the ground.
void GroundTrollChase(const TrollChapterRuntime& t,const std::vector<CollisionTriangle>& collision,std::vector<CharacterDraw>& draws){
    const auto state=t.chapter.chase_troll().state;
    if(!t.chase||state==troll::ChaseState::idle||state==troll::ChaseState::jump||state==troll::ChaseState::destroyed)return;
    for(auto& a:draws)if(a.actor_reference==t.chase_actor){
        const auto feet=AddVector(a.base_origin,a.cutscene_offset);float floor=0;
        if(FindPropGroundBelow(collision,AddVector(feet,{0,.5F,0}),&floor))a.cutscene_offset[1]=floor-a.base_origin[1];
    }
}
// BathroomHermione auto state idle (shiver1 -> trans2shiver2 ->
// shiver2, or shiver2 alone 10% of the time), from the fight start on
// (BathroomRon.Trigger sends her to idle). `owned` is false while a cutscene
// track drives her; the loop restarts after it.
void AdvanceTrollHermione(TrollChapterRuntime& t,std::vector<CharacterDraw>& draws,bool owned){
    if(!t.chase||!t.chapter.fight().started||!t.hermione_actor)return;
    for(auto& a:draws)if(a.actor_reference==t.hermione_actor){
        if(!owned){t.shiver_started=false;return;}
        if(t.shiver_started){
            const auto clip=a.clips.find(a.active_clip);
            if(clip!=a.clips.end()&&a.animation_time<clip->second.duration)return;  // FinishAnim
        }
        for(unsigned guard=0;guard<3;++guard){
            const auto next=std::string(troll::NextShiverClip(t.shiver,t.shiver_started));t.shiver_started=true;
            if(!a.clips.contains(next))continue;
            a.active_clip=next;a.animation_time=0;a.animation_loop=false;return;
        }
        return;
    }
}
// A broken TrollThrowSink is destroyed; the spawned throwable meshes
// are drawn only through TrollThrowableDraws.
bool TrollHidesProp(const TrollChapterRuntime& t,std::int32_t reference){
    return IsTrollThrowMeshReference(reference)||(t.chase&&t.chapter.SinkDestroyed(reference));
}
// Unreal rotator (pitch, yaw, roll units) as scene-axis basis
// columns (images of the scene X, Y, Z axes). Unreal applies roll, pitch, yaw.
std::array<std::array<float,3>,3> TrollRotationBasis(const TrollChapterRuntime& t,const troll::Vec& rotator){
    const auto r=[](float units){return units*kTau/65536.0F;};
    const float cp=std::cos(r(rotator[0])),sp=std::sin(r(rotator[0])),cy=std::cos(r(rotator[1])),sy=std::sin(r(rotator[1])),
        cr=std::cos(r(rotator[2])),sr=std::sin(r(rotator[2]));
    // Unreal-space images of X (forward), Y (right), Z (up).
    const std::array<troll::Vec,3> u{{{cp*cy,cp*sy,sp},{sr*sp*cy-cr*sy,sr*sp*sy+cr*cy,-sr*cp},{-(cr*sp*cy+sr*sy),cy*sr-cr*sp*sy,cr*cp}}};
    std::array<std::array<float,3>,3> basis{};
    for(unsigned axis=0;axis<3;++axis){
        std::array<float,3> e{};e[axis]=1;
        const auto p=RotateYaw(e,-t.start_yaw);const troll::Vec d{-p[2],p[0],p[1]};  // scene -> Unreal direction
        const auto w=troll::Add(troll::Add(troll::Scale(u[0],d[0]),troll::Scale(u[1],d[1])),troll::Scale(u[2],d[2]));
        basis[axis]=RotateYaw({w[1],w[2],-w[0]},t.start_yaw);  // Unreal -> scene direction
    }
    return basis;
}
// Column-major model matrix drawing vertices baked around `pivot`
// at `at` (scene metres), rotated by `basis` and uniformly scaled.
std::array<float,16> TrollPivotModel(const std::array<std::array<float,3>,3>& basis,const std::array<float,3>& pivot,
    const std::array<float,3>& at,float scale){
    std::array<float,16> m{};
    for(unsigned c=0;c<3;++c)for(unsigned r=0;r<3;++r)m[c*4+r]=basis[c][r]*scale;
    for(unsigned r=0;r<3;++r){
        float moved=at[r];for(unsigned c=0;c<3;++c)moved-=m[c*4+r]*pivot[c];
        m[12+r]=moved;
    }
    m[15]=1;
    return m;
}
// Held and flying BaseToiletObjects: the cooked mesh of their kind,
// spun by their RotationRate, at their simulated location.
struct TrollThrowDraw{std::uint32_t first=0,count=0;std::array<float,16> model{};std::uint32_t id=0;};
template<class Props>
std::vector<TrollThrowDraw> TrollThrowableDraws(const TrollChapterRuntime& t,const Props& props){
    std::vector<TrollThrowDraw> out;
    if(!t.chase||!t.chapter.fight().started)return out;
    const auto pivot=TrollToLocal(t,t.throw_bake);
    for(const auto& o:t.chapter.fight().objects){
        const auto reference=kTrollThrowMeshReference+static_cast<std::int32_t>(o.kind);
        const auto prop=std::ranges::find_if(props,[&](const auto& p){return p.reference==reference;});
        if(prop==props.end()||!prop->count)continue;
        out.push_back({prop->first,prop->count,TrollPivotModel(TrollRotationBasis(t,o.rotation),pivot,TrollToLocal(t,o.position),1),o.id});
    }
    return out;
}
// BathroomClub spins (yaw +0x1fff/s) while Ron levitates it; the
// prop's vertices are baked at its placed spot, which is the pivot.
std::array<float,16> TrollClubModel(const TrollChapterRuntime& t,const std::array<float,3>& offset){
    if(!t.chase||!t.chapter.fight().started)return {1,0,0,0,0,1,0,0,0,0,1,0,offset[0],offset[1],offset[2],1};
    const auto pivot=TrollToLocal(t,t.club_placed);
    return TrollPivotModel(TrollRotationBasis(t,t.chapter.fight().club_rotation),pivot,AddVector(pivot,offset),1);
}

// BathroomClub is a challenge prop: its draw offset while levitating/flying.
std::array<float,3> TrollPropOffset(const TrollChapterRuntime& t,std::int32_t reference){
    if(!t.chase||reference!=t.club_actor||!t.chapter.fight().started)return {};
    return TrollLocalOffset(t,t.chapter.fight().club_position,t.club_placed);
}

// Live throwables and intact sinks as scene-space boxes with their reserved
// references (kThrowableTargetBase / kSinkTargetBase ranges).
struct TrollSpellBox{std::int32_t reference=0;std::array<float,3> minimum{},maximum{};};
std::vector<TrollSpellBox> TrollSpellBoxes(const TrollChapterRuntime& t){
    std::vector<TrollSpellBox> boxes;
    if(!t.chase||!t.chapter.fight().started)return boxes;
    for(const auto& target:troll::SpellTargets(t.chapter.fight())){
        TrollSpellBox box{target.actor_reference,{1e9F,1e9F,1e9F},{-1e9F,-1e9F,-1e9F}};
        // SpellTargets reports package metres; rotate every corner into the scene.
        for(unsigned corner=0;corner<8;++corner){
            std::array<float,3> p{};
            for(unsigned axis=0;axis<3;++axis)p[axis]=(corner&(1U<<axis))?target.bounds_max[axis]:target.bounds_min[axis];
            p=RotateYaw(SubtractVector(p,t.start_position),t.start_yaw);
            for(unsigned axis=0;axis<3;++axis){box.minimum[axis]=std::min(box.minimum[axis],p[axis]);box.maximum[axis]=std::max(box.maximum[axis],p[axis]);}
        }
        boxes.push_back(box);
    }
    return boxes;
}
bool IsTrollSpellReference(std::int32_t reference){
    return reference>=troll::kThrowableTargetBase&&reference<troll::kSinkTargetBase+troll::kTargetRangeSize;
}

// What one chapter tick asks of the scene.
struct TrollTick {
    std::vector<std::string> dispatch;   // MapEventGraph tags (TrollDoors, CutScene1/3, the arena fence)
    std::vector<std::string> sounds;     // world cues (HPSounds leaf names)
    std::vector<std::string> dialogue;   // ron_new_21 / EmotiveRon3
    unsigned damage=0;                   // throwable hits and pit damage (health path)
    const char* damage_reason="TROLL_THROW";
    bool killed=false;                   // KillHarryWithClub / X-pass: death regardless of health
    bool checkpoint=false;
};
// "HPSounds.critters_sfx.troll_roar1" -> "troll_roar1" (FrontAssets object names).
std::string TrollSoundLeaf(std::string_view path){
    const auto dot=path.find_last_of('.');return std::string(path.substr(dot==std::string_view::npos?0:dot+1));
}
void AbsorbTrollOutput(TrollChapterRuntime& t,const troll::ChapterOutput& out,TrollTick& tick){
    for(const auto& tag:out.dispatch){tick.dispatch.push_back(tag);tick.checkpoint=true;}
    for(const auto& e:out.chase)for(const auto name:troll::SoundsFor(e))tick.sounds.push_back(TrollSoundLeaf(name));
    for(const auto& e:out.boss){
        for(const auto name:troll::SoundsFor(e))tick.sounds.push_back(TrollSoundLeaf(name));
        if(const auto line=troll::DialogueFor(e);!line.empty())tick.dialogue.emplace_back(line);
        if(e.kind==troll::BossEventKind::victim_hit&&e.victim==troll::Victim::harry)tick.damage+=e.damage;
        if(e.kind==troll::BossEventKind::victory||e.kind==troll::BossEventKind::sink_broken)tick.checkpoint=true;
        if((e.kind==troll::BossEventKind::object_exploded||e.kind==troll::BossEventKind::sink_broken)&&t.exploded.size()<16)t.exploded.push_back(e);
    }
    tick.killed=tick.killed||out.harry_killed;
    t.freeze=t.freeze||out.freeze_harry;  // CutIdleing until the kill; cleared by the retry
}
// `body` is Harry's collision centre in scene metres. `checkpoint_touched`
// is true on the tick a save book was touched (savepoint1 snapshot).
// `pits`: the map's BSP zones. Its 7 ZoneInfo (bPainZone, 200/s, no DamageType) hurt
// 'ZonePain', which Harry.TakeDamage turns into hit_InstantPitDeath on the first PainTimer tick.
// Without them (unit tests) the chapter's height rule stands in.
TrollTick AdvanceTrollChapterRuntime(TrollChapterRuntime& t,std::vector<CharacterDraw>& draws,
    const std::array<float,3>& body,float step,bool harry_dead,bool checkpoint_touched,const zones::Query* pits=nullptr){
    TrollTick tick;
    if(!t.chase)return tick;
    for(const auto& tag:std::exchange(t.pending_tags,{}))AbsorbTrollOutput(t,t.chapter.OnEvent(tag),tick);
    if(checkpoint_touched&&t.chapter.phase()==troll::ChapterPhase::chase){t.savepoint=t.chapter.Snapshot();t.savepoint_valid=true;}
    const auto out=t.chapter.Advance(step,LocalToTroll(t,body),harry_dead);
    AbsorbTrollOutput(t,out,tick);
    if(pits&&pits->pain_count()){
        const auto at=[&](float up){auto p=body;p[1]+=up;const auto u=LocalToTroll(t,p);return pits->PainAt({u[0],u[1],u[2]});};
        const pain_zone::Exposure exposure{at(-kPlayerCapsuleHalfHeightMeters),at(0),at(kPlayerCapsuleHalfHeightMeters*.9F)};
        if(pain_zone::Advance(t.pain,exposure,step,!harry_dead)){tick.damage+=100;tick.damage_reason="TROLL_PIT";}
    }else if(out.pit_damage_per_second>0&&!harry_dead){
        t.pit_damage+=out.pit_damage_per_second*step;
        const auto whole=static_cast<unsigned>(t.pit_damage);t.pit_damage-=static_cast<float>(whole);
        if(whole){tick.damage+=whole;tick.damage_reason="TROLL_PIT";}
    }else t.pit_damage=0;
    if(t.chapter.phase()!=troll::ChapterPhase::failed)t.last_live_phase=t.chapter.phase();
    ApplyTrollChapterPoses(t,draws);
    return tick;
}
// Flipendo on a reserved throwable/sink reference: the hit explodes the
// object (or breaks the sink) at its own position, as FlipendoAt does.
TrollTick ApplyTrollSpell(TrollChapterRuntime& t,std::int32_t reference){
    TrollTick tick;
    if(!t.chase||!IsTrollSpellReference(reference)||!t.chapter.fight().started)return tick;
    const auto& fight=t.chapter.fight();
    std::optional<troll::Vec> point;
    if(reference>=troll::kSinkTargetBase){
        const auto index=static_cast<std::size_t>(reference-troll::kSinkTargetBase);
        if(index<fight.layout.sinks.size())point=fight.layout.sinks[index];
    }else for(const auto& o:fight.objects)if(o.id==static_cast<std::uint32_t>(reference-troll::kThrowableTargetBase))point=o.position;
    if(point)AbsorbTrollOutput(t,t.chapter.Flipendo(*point,0),tick);
    return tick;
}

// Ticks the chapter for `seconds` with Harry standing at `body`, feeding `tags`
// first. Used by the cook verify to prove the loaded runtime runs.
[[maybe_unused]] TrollTick SimulateTrollChapter(TrollChapterRuntime& t,std::vector<CharacterDraw>& draws,const std::array<float,3>& body,
    std::initializer_list<const char*> tags,float seconds){
    TrollTick all;
    for(const auto* tag:tags)t.pending_tags.emplace_back(tag);
    for(float time=0;time<seconds;time+=1.0F/30){
        auto tick=AdvanceTrollChapterRuntime(t,draws,body,1.0F/30,false,false);
        for(auto& tag:tick.dispatch)all.dispatch.push_back(std::move(tag));
        all.damage+=tick.damage;all.killed=all.killed||tick.killed;
    }
    return all;
}
