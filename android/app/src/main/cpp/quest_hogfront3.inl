// Lev2_HogFront_3 runtime glue. Included by quest_scene.cpp
// after quest_grounds_scene.inl; the portable profile lives in
// src/quest/{include/hpvr,src}/quest_hogfront3.*.

// EMOTE "(Name)" is an Emotes[] key, not a clip. Rewrite each cutscene emote
// to the resolved loop clip so the interpreter's existing "(clip)" path plays
// Emotes[Name].LoopAnim (McGonagall TALKNEG -> talk_neg). Lines whose name has
// no table entry, or whose clip the actor's mesh lacks, are left untouched.
unsigned BindHogFront3Emotes(ChallengeRuntime& challenge,const wand::Hp1ActorVisualCensus& census,
    const std::vector<CharacterDraw>& cast){
    unsigned rewritten=0;
    for(auto& [ref,scene]:challenge.scenes)for(auto& track:scene.tracks){
        const auto actor=std::ranges::find(census.actors,track.actor_reference,&wand::Hp1ActorVisual::actor_reference);
        if(actor==census.actors.end())continue;
        const auto table=emotes::CollectEmotes(*actor);
        if(table.empty())continue;
        const auto draw=std::ranges::find(cast,track.actor_reference,&CharacterDraw::actor_reference);
        for(auto& line:track.commands){
            const auto folded=AsciiFold(line);
            if(!folded.starts_with("emote ")&&!folded.starts_with("("))continue;
            const auto left=line.find('('),right=line.find(')');
            if(left==std::string::npos||right==std::string::npos||right<=left+1)continue;
            if(!emotes::FindEmote(table,line.substr(left+1,right-left-1)))continue;
            const auto clip=emotes::TalkClip(table,line.substr(left+1,right-left-1));
            if(draw!=cast.end()&&!draw->clips.contains(clip))continue;
            line=line.substr(0,left+1)+clip+line.substr(right);++rewritten;
        }
    }
    return rewritten;
}

// CutScene2 (Crabbe) has unbound Harry/PotCam1 slots, so it has no Harry track
// and nothing would ever RELEASE control: starting it freezes the player and
// blocks the pending pump (CutScene3 -> lev2_fire2). Retail never captures the
// player with it, so remove it from the runtime and from any queued starts.
// StartChallengeScene ignores references that are not in challenge.scenes.
bool DropHogFront3DeadScene(ChallengeRuntime& challenge,const hogfront3::Profile& profile){
    const auto ref=profile.dead_guard.actor;
    if(!ref||ref==profile.opening.actor||ref==profile.exit.actor)return false;
    std::erase(challenge.pending_scenes,ref);
    return challenge.scenes.erase(ref)>0;
}

// Flags the player triggers retail's captured Harry touches during the opening
// walk (hogfront3::OpeningWalkTouches), so AdvanceChallenge fires them from the
// cutscene body while CutScene1 holds control. Returns how many were flagged.
// Both HF3 walk triggers are thin CollideType-2 tripwires (10 x 150/200 uu).
// LoadChallengeMetadata keeps the authored box only on map 4 and grounds maps
// and otherwise falls back to a 10 uu cylinder, which the HPpath1 -> HPLOC walk
// passes ~27 uu wide of (Trigger0 never fired); a flagged zone therefore always
// takes its authored box (start_yaw: the PlayerStart yaw the zones are relative to).
unsigned MarkHogFront3WalkTouches(ChallengeRuntime& challenge,const wand::Hp1ActorVisualCensus& census,
    const hogfront3::Profile& profile,float start_yaw){
    unsigned marked=0;
    for(const auto& touch:hogfront3::OpeningWalkTouches(census,profile))
        for(auto& zone:challenge.spatial)if(zone.reference==touch.trigger&&!zone.spell&&!zone.checkpoint&&
            (zone.proximity_class.empty()||zone.proximity_class=="harry")&&!zone.captured_walk){
            zone.captured_walk=true;++marked;
            const auto actor=std::ranges::find(census.actors,touch.trigger,&wand::Hp1ActorVisual::actor_reference);
            bool box=false;float width=0;
            if(actor!=census.actors.end())for(const auto& property:actor->serialized_properties){
                const auto name=AsciiFold(property.name);
                if(name=="collidetype"&&property.value.size()==1)box=property.value[0]==2;
                if(name=="collisionwidth"&&property.value.size()==4){
                    float value=0;std::memcpy(&value,property.value.data(),4);
                    if(std::isfinite(value)&&value>0&&value<10000)width=value*kMetersPerUnrealUnit;
                }
            }
            if(!zone.box&&box&&width>0&&actor!=census.actors.end()){
                zone.box=true;zone.width=width;zone.yaw=actor->rotation_units[1]*kTau/65536-start_yaw;
            }
            HPVR_LOGI("[hpvr.quest.hogfront3] status=WALK_TOUCH ref=%d name=%s event=%s spawn=%d",
                touch.trigger,touch.name.c_str(),touch.event.c_str(),touch.at_spawn?1:0);
        }
    return marked;
}

// Resolves a map's opening profile; logs once so device traces show why HF3
// was rejected without stepping through the loader.
bool InspectHogFront3(const wand::Hp1ActorVisualCensus& census,hogfront3::Profile& output){
    output=hogfront3::Inspect(census);
    if(!output.valid){
        HPVR_LOGE("[hpvr.quest.hogfront3] status=PROFILE_REJECTED reason=%s",output.error.c_str());
        return false;
    }
    HPVR_LOGI("[hpvr.quest.hogfront3] status=READY opening=%s exit=%s next=%s dead_scene=%s patrol=%zu gates=%zu spawn=%s",
        output.opening.name.c_str(),output.exit.name.c_str(),output.exit_stem.c_str(),
        output.dead_guard.name.empty()?"none":output.dead_guard.name.c_str(),
        output.prefect_loop.size(),output.chasegate.size(),output.spawn_from_placed_harry?"PLACED_HARRY":"PLAYER_START");
    return true;
}

// Loaded-scene layout for campaign row 10 (IsLoaded and
// the --verify cook). After DropHogFront3DeadScene only CutScene1 (level load)
// and CutScene3 (exit) remain. HF3 places no beans, chests, snails, plants or
// merchant; the prefect CutSlytherin2 walks the 3-point loop PP4 -> PP6 -> PP7.
// Movers: chasegate Mover13/14, hub doors Mover16/38 and the fountain AttachMover.
inline constexpr unsigned kHogFront3Scenes=2,kHogFront3PatrolPoints=3,kHogFront3Movers=5;
inline constexpr unsigned kHogFront3BlockAll=58,kHogFront3Foliage=31; // 15 BushSprite01 + 11 TreeSprite01 + 5 FirTree
inline constexpr unsigned kHogFront3Props=44; // foliage + 12 Flower2 + DragonBush0
inline constexpr unsigned kHogFront3PropBlockers=19; // bBlockPlayers: 11 TreeSprite01, 7 BushSprite01, DragonBush0
bool ValidateHogFront3Layout(const ChallengeRuntime& challenge,const GroundsRuntime& grounds,std::size_t doors,std::int32_t harry){
    if(!challenge.graph.healthy()||challenge.scenes.size()!=kHogFront3Scenes)return false;
    if(!grounds.plants.empty()||grounds.sale.merchant||doors!=kHogFront3Movers)return false;
    if(harry!=244||grounds.sale.harry_actor!=harry||grounds.points.size()!=kHogFront3PatrolPoints)return false;
    return std::ranges::any_of(grounds.walkers,[](const auto& w){return w.actor==1210&&!w.snail;});
}

// HF3's PlayerStart1 is stale (~2264 uu from harry0): retail
// possesses the placed HarryPotter.Harry, so a new game / arrival starts at harry0's
// grounded feet facing its Rotation.Yaw. Player yaw convention (LocomotionState):
// forward = (-sin yaw, 0, -cos yaw); an actor with Rotation.Yaw R faces
// (sin(R-Y), 0, -cos(R-Y)) in the local frame, so yaw = Y - R.
struct HogFront3Spawn {bool valid=false;std::array<float,3> feet{};float yaw=0;};
HogFront3Spawn PlacedHarrySpawn(const hogfront3::Profile& profile,const std::vector<CharacterDraw>& cast,float player_start_yaw){
    HogFront3Spawn spawn;
    if(!profile.spawn_from_placed_harry)return spawn;
    const auto harry=std::ranges::find(cast,profile.harry,&CharacterDraw::actor_reference);
    if(harry==cast.end())return spawn;
    spawn.valid=true;spawn.feet=harry->base_origin;
    spawn.yaw=std::remainder(player_start_yaw-static_cast<float>(profile.harry_yaw_units)*kTau/65536.0F,kTau);
    return spawn;
}

// Retail CutScene1 physically walks the captured harry0 from its
// spawn through Trigger29 (MU1) and Trigger0 (chasegate) to HPLOC. Touch the
// player-class, non-checkpoint, non-spell triggers with the captured Harry's body
// while the cutscene plays (the scene and the --verify cook share this).
[[maybe_unused]] unsigned TouchCapturedHarryTriggers(ChallengeRuntime& c,const std::array<float,3>& body,std::vector<std::int32_t>* touched=nullptr){
    unsigned count=0;
    for(auto& zone:c.spatial){
        if(zone.checkpoint||zone.spell||(!zone.proximity_class.empty()&&zone.proximity_class!="harry"))continue;
        const auto d=SubtractVector(body,zone.position);
        const bool inside=SpatialContainsXZ(zone,d,kPlayerCapsuleRadiusMeters)&&std::abs(d[1])<=zone.height+kPlayerCapsuleHalfHeightMeters;  // cylinder overlap
        if(inside&&!zone.inside){(void)c.graph.Touch(zone.reference);++count;if(touched)touched->push_back(zone.reference);}
        zone.inside=inside;
    }
    return count;
}

// baseChar cutscene fidelity for row 10's cast (Neville, McGonagall).
// CutMoveTo walks at the pawn's GroundSpeed (Neville and McGonagall serialize 80 uu/s,
// 1.6 m/s; the interpreter default is 1.46 m/s). Harry keeps the interpreter pace: retail
// harry0 runs CutScene1 at the HarryPotter.Harry default of 200 uu/s (4 m/s), which in VR
// is a forced first-person dolly (uncomfortable). CutDoTalk plays CutTalkStartAnim once, loops
// CutTalkAnim while the line lasts, plays CutTalkEndAnim once and returns to CutIdleAnim (Neville
// trans2talk / talknegative / transfromtalk / look). A clip the mesh lacks is not bound.
unsigned BindHogFront3CutsceneCast(ChallengeRuntime& challenge,const wand::Hp1ActorVisualCensus& census,
    const std::vector<CharacterDraw>& cast,std::int32_t harry){
    unsigned bound=0;
    for(auto& [ref,scene]:challenge.scenes)for(auto& track:scene.tracks){
        if(track.camera||!track.actor_reference||track.actor_reference==harry)continue;
        const auto actor=std::ranges::find(census.actors,track.actor_reference,&wand::Hp1ActorVisual::actor_reference);
        const auto draw=std::ranges::find(cast,track.actor_reference,&CharacterDraw::actor_reference);
        if(actor==census.actors.end()||draw==cast.end())continue;
        const float speed=SerializedFloat(*actor,"groundspeed",0,0);
        if(std::isfinite(speed)&&speed>0&&speed<2000){track.walk_speed=speed*kMetersPerUnrealUnit;++bound;}
        const auto start=GroundsClip(SerializedName(*actor,"cuttalkstartanim")),end=GroundsClip(SerializedName(*actor,"cuttalkendanim"));
        // H2Crabbe authors Talk for all three: no transition to play.
        if(!start.empty()&&start!=track.talk_clip&&draw->clips.contains(start))track.cut_talk_start_clip=start;
        if(!end.empty()&&end!=track.talk_clip&&draw->clips.contains(end))track.cut_talk_end_clip=end;
    }
    return bound;
}
// Speech began on the track's own actor with its CutTalkAnim: lead in with the start clip.
void BeginCutsceneTalk(CutsceneTrack& track,CharacterDraw& actor){
    track.cut_talk_phase=0;
    if(track.cut_talk_start_clip.empty()||actor.active_clip!=track.talk_clip||actor.actor_reference!=track.actor_reference)return;
    actor.active_clip=track.cut_talk_start_clip;actor.animation_time=0;actor.animation_loop=false;track.cut_talk_phase=1;
}
// The line finished: play the end clip if the talk loop ran, else go straight to idle.
bool EndCutsceneTalk(CutsceneTrack& track,CharacterDraw& actor){
    const bool talking=track.cut_talk_phase==1||track.cut_talk_phase==2;track.cut_talk_phase=0;
    if(!talking||track.cut_talk_end_clip.empty()||actor.actor_reference!=track.actor_reference)return false;
    actor.active_clip=track.cut_talk_end_clip;actor.animation_time=0;actor.animation_loop=false;track.cut_talk_phase=3;
    return true;
}
// Per frame, before the track's commands: advance start -> loop and end -> idle once
// the one-shot clip has played. Any other command that took the actor's animation
// (Moveto, Animate) cancels the transition.
void AdvanceCutsceneTalk(CutsceneTrack& track,CharacterDraw* actor){
    if(!track.cut_talk_phase)return;
    if(!actor){track.cut_talk_phase=0;return;}
    const auto clip=actor->clips.find(actor->active_clip);
    const bool done=clip!=actor->clips.end()&&actor->animation_time>=clip->second.duration;
    if(track.cut_talk_phase==1&&actor->active_clip==track.cut_talk_start_clip){
        if(done){actor->active_clip=track.talk_clip;actor->animation_time=0;actor->animation_loop=true;track.cut_talk_phase=2;}
    }else if(track.cut_talk_phase==3&&actor->active_clip==track.cut_talk_end_clip){
        if(done){actor->active_clip=actor->clips.contains(track.idle_clip)?track.idle_clip:"breathe";actor->animation_time=0;actor->animation_loop=true;track.cut_talk_phase=0;}
    }else if(track.cut_talk_phase!=2||actor->active_clip!=track.talk_clip)track.cut_talk_phase=0;
}
