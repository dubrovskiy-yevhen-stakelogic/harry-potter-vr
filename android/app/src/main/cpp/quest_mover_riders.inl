// Harry and the cast on moving brushes, and saves made mid-walk. Included by quest_scene.cpp after quest_npc_scene.inl.
// Lev2_Inc_A tree-room lift. Retail CutScene10: Harry Capture / Moveto HPloc (CutMark27, the lift centre) / Sleep 1.5 /
// Moveto Target (CutMark26, the upper ledge) / Release. Trigger1 at the lift centre fires TreeElevatorActive: Mover45
// (TriggerOpenTimed, KeyPos[1] z +208 uu, MoveTime 1, MoverEncroachType 3) rises while Harry stands on its floor. UE1
// ULevel::MoveActor of a mover moves every actor based on it, so Harry rides 4.16 m up and the horizontal Moveto Target
// walks him over the shaft-wall top onto the ledge. The port carried only the free-roaming player (the `supported` test
// in AdvanceChallenge is off while a cutscene holds Harry): the mover passed through the captured Harry, the walk ran
// into the shaft wall at floor level and Release left him inside the wall. CarryCutscenePuppet moves the captured Harry
// (the player's character draw) with the mover he stands on, as the free-roaming carry does. Movers that carry AttachTag
// nav points are left to FollowMoverNavRiders (it moves the cast that arrived on them); grid blocks never carry
// (GridUnderside rule) and are skipped.
namespace mover_riders {
constexpr float kPuppetSupportMeters=.06F;  // the free-roaming `supported` tolerance (AdvanceChallenge)
inline std::int32_t puppet_ride_mover=-1;  // the mover of the last PUPPET_RIDE log line; -1 once no cutscene plays
// Returns the carry (scene metres) applied to the puppet, or nullopt when no captured Harry stands on the mover.
inline std::optional<std::array<float,3>> CarryCutscenePuppet(const movers::Affine& before,const movers::Affine& after,
    const std::vector<CollisionTriangle>& base,std::vector<CharacterDraw>& actors,IntroCutscene& scene,
    QuestSpellTargets& targets){
    for(auto& actor:actors){
        if(!actor.player||!actor.enabled)continue;
        CutsceneTrack* track=nullptr;
        for(auto& t:scene.tracks)if(!t.camera&&!t.finished&&t.actor_reference==actor.actor_reference){track=&t;break;}
        if(!track)return std::nullopt;
        const auto feet=AddVector(actor.base_origin,actor.cutscene_offset);bool supported=false;
        for(auto triangle:base){
            for(auto& p:triangle.vertices)p=movers::TransformPoint(before,p);
            if(!NormalizeVector(CrossVector(SubtractVector(triangle.vertices[1],triangle.vertices[0]),
                SubtractVector(triangle.vertices[2],triangle.vertices[0])),&triangle.normal))continue;
            float height=0;
            if(CollisionTriangleSupportHeightAtXZ(triangle,feet[0],feet[2],&height)&&std::abs(height-feet[1])<kPuppetSupportMeters){supported=true;break;}
        }
        if(!supported)return std::nullopt;
        const auto local=movers::InverseApply(before.basis,SubtractVector(feet,before.translation));
        const auto delta=SubtractVector(movers::TransformPoint(after,local),feet);
        if(DotVector(delta,delta)<=0)return std::nullopt;
        actor.cutscene_offset=AddVector(actor.cutscene_offset,delta);
        track->position=AddVector(track->position,delta);
        // A Moveto in progress keeps its world destination (UE1 MoveTo steers to Destination); only its start rides.
        if(track->moving)track->move_start=AddVector(track->move_start,delta);
        (void)targets.SetSceneOffset(static_cast<std::size_t>(&actor-actors.data()),actor.cutscene_offset);
        return delta;
    }
    return std::nullopt;
}
inline bool CarriesNavPoint(const NpcRuntime& rt,std::int32_t mover){
    return std::ranges::any_of(rt.riders,[mover](const auto& r){return r.mover==mover;});
}
// Retail Harry.DoJump: `if ((Base != Level) && (Base != None)) Velocity += Base.Velocity;`. Engine.dll
// AActor::performPhysics, PHYS_MovingBrush case: OldLocation = Location; physMovingBrush(dt); Velocity = (Location -
// OldLocation) / dt, so a mover's Velocity is the per-tick speed of its Location (the pivot): translation only, a
// brush that only turns (the Lev4_Sneak tilting floors) has none. Scene metres per second.
inline std::array<float,3> MoverLocationVelocity(const DoorDraw& d,const movers::Key& old_pose,
    const std::array<float,3>& old_grid,float step){
    if(!(step>0))return {};
    movers::Vector moved{};
    for(unsigned a=0;a<3;++a)moved[a]=(d.motion.pose.offset_unreal[a]-old_pose.offset_unreal[a])*d.placement.meters_per_unit;
    const auto v=AddVector(movers::Yaw(movers::FromUnreal(moved),d.placement.player_yaw),SubtractVector(d.grid_offset,old_grid));
    return ScaleVector(v,1.0F/step);
}
// An authored save can be written while a released scene still walks a cast member off (CheckpointGate:
// 10 s at most, or the next scene starts). Retail SaveGame writes the running CutScene with the level, so after a load the
// walk goes on. The bank stores no running scene (the scene is already used), so it stores that actor where its remaining
// Moveto / Teleport lines leave it. Lev5_Chess CutScene0 and Lev5_Final CutScene2 froze Hermione in the gangway.
// Lines behind a WaitFor cue nobody has sent yet stay unread; nullopt: the actor stays where it is.
inline std::optional<std::array<float,3>> SceneRestMark(const IntroCutscene& scene,std::int32_t actor){
    if(!scene.playing||!scene.control_released)return std::nullopt;
    for(const auto& track:scene.tracks){
        if(track.camera||track.finished||track.actor_reference!=actor)continue;
        std::optional<std::array<float,3>> rest;
        if(track.moving)rest=track.move_target;
        if(!track.waiting_for.empty()&&!scene.cues.contains(dialogue::CueKey(track.waiting_for)))return rest;
        for(std::size_t i=track.next_command;i<track.commands.size();++i){
            const auto& line=track.commands[i];const auto space=line.find(' ');
            const auto op=AsciiFold(line.substr(0,space));auto argument=space==std::string::npos?std::string{}:line.substr(space+1);
            while(!argument.empty()&&argument.back()==' ')argument.pop_back();
            if(op=="waitfor"&&!scene.cues.contains(dialogue::CueKey(argument)))break;
            if(op!="moveto"&&op!="teleport"&&op!="goto")continue;
            for(const auto& mark:scene.locations)if(AsciiFold(mark.alias)==AsciiFold(argument)){rest=mark.position;break;}
        }
        return rest;
    }
    return std::nullopt;
}
// The saved cutscene offset of one cast member: its rest mark on the floor below, else the place it has now.
inline std::array<float,3> SavedSceneOffset(const IntroCutscene& scene,const CharacterDraw& actor,const std::vector<CollisionTriangle>& triangles){
    if(actor.player||!actor.enabled||KeepsCutsceneHeight(actor.flying,AsciiFold(actor.class_name)))return actor.cutscene_offset;
    const auto mark=SceneRestMark(scene,actor.actor_reference);std::array<float,3> feet{};
    if(!mark||!GroundScriptActor(triangles,*mark,*mark,false,&feet))return actor.cutscene_offset;
    return SubtractVector(feet,actor.base_origin);
}
}  // namespace mover_riders
