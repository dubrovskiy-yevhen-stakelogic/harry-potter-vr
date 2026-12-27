// Cutscene presentation shared by every campaign row: the single
// black-fade owner (hpvr/quest_cutscene_fade.h) and the choice between the
// pawn's eye and the authored camera (hpvr/quest_cutscene_camera.h).
// Included by quest_scene.cpp after QuestScene::State.

// Clear path from `eye` to a point. A mark often sits on the surface it names
// (a door, a shelf, the floor), so a hit in the last `slack` metres still counts.
bool CutscenePathClear(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& eye,const std::array<float,3>& focus,float slack){
    const auto to=SubtractVector(focus,eye);const float length=std::sqrt(DotVector(to,to));
    if(!std::isfinite(length))return false;
    if(length<=slack||length<1e-3F)return true;
    const auto direction=ScaleVector(to,1.0F/length);const float reach=length-slack;
    bool clear=true;
    collision::AlongRay(triangles,eye,direction,reach,[&](std::size_t,const CollisionTriangle& t){
        const auto e1=SubtractVector(t.vertices[1],t.vertices[0]),e2=SubtractVector(t.vertices[2],t.vertices[0]);
        const auto p=CrossVector(direction,e2);const float det=DotVector(e1,p);
        if(std::abs(det)<1e-7F)return reach;
        const auto s=SubtractVector(eye,t.vertices[0]);const float u=DotVector(s,p)/det;if(u<0||u>1)return reach;
        const auto q=CrossVector(s,e1);const float v=DotVector(direction,q)/det;if(v<0||u+v>1)return reach;
        const float distance=DotVector(e2,q)/det;
        clear=!(distance>.05F&&distance<reach);
        return clear?reach:-1.F;
    });
    return clear;
}
// Retail keeps the camera in its cut state until a Release line: a scene that
// follows one without a Release starts on the authored camera already.
void CarryCutsceneCamera(const CutsceneViewRuntime& view,IntroCutscene& scene){
    if(!view.held||std::ranges::none_of(scene.tracks,[](const auto& t){return t.camera;}))return;
    scene.camera_active=true;
    if(!scene.camera_position_valid){scene.camera_position=view.held_position;scene.camera_position_valid=true;}
}

// The pawn's eye of the first-person setting (yaw only).
bool QuestScene::FirstPersonCutsceneEye(ViewPose* output) const {
    const auto& scene=state_->intro_cutscene;
    const auto camera_actor=state_->map_id==2?BroomCameraActor(scene,state_->harry_actor):state_->harry_actor;
    for(const auto& actor:state_->character_draws)if(actor.actor_reference==camera_actor&&actor.enabled){
        auto position=AddVector(actor.base_origin,actor.cutscene_offset);
        if(state_->map_id==2)position=BroomCameraPosition(scene,camera_actor,position);
        if(BuildActorEye(position,actor.yaw,kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters,output))return true;
    }
    return false;
}

// Runs once per rendered frame after Advance: every row's world tick is done,
// so actors, movers and the camera track are at this frame's place.
void QuestScene::AdvanceCutscenePresentation(float seconds){
    auto& s=*state_;auto& v=s.cutscene_view;const auto& scene=s.intro_cutscene;
    if(!std::isfinite(seconds)||seconds<=0||!s.frontend.WorldVisible())return;
    const float step=std::min(seconds,.05F);
    if(CooksActorMeshSwaps(s.map_id))SyncMeshVariants(s);
    const bool controlled=IsCutscenePlaying();
    // Maps 22, 24 and 28: fades run on the wall clock; menus and the between-level summary over the
    // world keep whatever the script left.
    s.cutscene_fade.Advance(step,controlled||s.frontend.PausesWorld()||s.travel_pending||!s.challenge.pending_scenes.empty()||
        s.challenge.complete||s.death_time>=0||(HasEndingScene(s.map_id)&&s.ending.flow.mode()==flow::FrontendFlow::Mode::end_game));
    if(s.frontend.PausesWorld())return;
    // Lev5_FlyKeys gives control back about 1.4 s before the broom takes off,
    // while the rig still stands at the off-stage PlayerStart.
    v.cover=IsFlyKeysMap(s.map_id)&&!controlled&&!s.flykeys.flight_started&&s.intro_cutscene.executed_commands?1.0F:std::max(0.0F,v.cover-step/cutscene_view::kVeilSeconds);
    v.inside={};
    // Also while it plays: Snapes_Office's second scene replaces the first before it finishes.
    if(controlled){v.held=scene.camera_active&&scene.camera_position_valid;if(v.held)v.held_position=scene.camera_position;}
    v.idle=controlled?0:v.idle+step;
    if(v.held&&v.idle>.5F)v.held=false;
    if(!s.frontend.vr.first_person_cutscenes){v.director.Reset();v.scene.clear();return;}
    cutscene_view::Shot shot;
    ViewPose eye;Matrix4 basis{};
    if(controlled&&FirstPersonCutsceneEye(&eye)&&BuildRigidTransform(eye,&basis)){
        shot.pawn_present=true;shot.pawn_eye=eye.position;shot.pawn_yaw=std::atan2(-basis[8],-basis[10]);
    }
    shot.camera_ready=controlled&&scene.camera_active&&scene.camera_position_valid;
    shot.camera=scene.camera_position;
    if(controlled)if(auto focus=CinematicTarget(scene,s.character_draws)){
        if(s.sneak.loaded)*focus=AttachedCutsceneTarget(s.world_audio,s.doors,scene,*focus);  // CutMark on a Mover
        shot.focus=*focus;shot.focus_known=true;
    }
    // Lev_Tut1b lands the lesson with its own camera actor (BroomCameraActor).
    if(controlled&&s.map_id!=2)for(const auto& t:scene.tracks)if(!t.finished&&!t.camera&&t.actor_reference!=s.harry_actor)
        for(const auto& a:s.character_draws)if(a.actor_reference==t.actor_reference&&cutscene_view::PlaysHarry(a.class_name,t.alias)){shot.double_on_stage=true;break;}
    const float pawn_step=shot.pawn_present&&v.pawn_valid?cutscene_view::Distance(shot.pawn_eye,v.pawn):0.0F;
    const float camera_step=v.camera_valid?cutscene_view::Distance(shot.camera,v.camera):0.0F;
    shot.pawn_moving=pawn_step>.4F*step&&pawn_step<=cutscene_view::kCutMeters;
    const bool cut=shot.camera_ready&&(!v.camera_valid||v.scene!=scene.object_name||v.target!=scene.camera_target||
        (shot.focus_known&&v.focus_valid&&cutscene_view::Distance(shot.focus,v.focus)>cutscene_view::kCutMeters)||  // the subject was teleported
        camera_step>cutscene_view::kCutMeters||pawn_step>cutscene_view::kCutMeters||shot.pawn_present!=v.pawn_valid||shot.double_on_stage!=v.double_on_stage);
    // The actor speaking now (kept through the pauses between lines), else the focus.
    v.subject_age+=step;
    if(controlled){
        if(v.scene!=scene.object_name)v.subject_actor=0;
        for(const auto& t:scene.tracks)if(t.speaking&&t.speaking_actor&&t.speaking_actor!=s.harry_actor){v.subject_actor=t.speaking_actor;v.subject_age=0;break;}
        if(v.subject_actor&&v.subject_age<3.0F)
            for(const auto& a:s.character_draws)if(a.actor_reference==v.subject_actor&&a.enabled){
                shot.subject=AddVector(a.base_origin,a.cutscene_offset);shot.subject[1]+=.9F;shot.subject_known=true;break;
            }
        if(!shot.subject_known&&shot.focus_known){shot.subject=shot.focus;shot.subject_known=true;}
    }
    // These rows turn the pawn's view to the shot's subject themselves
    // (FaceCharms/Return/GroundsCinematicTarget).
    if(shot.focus_known&&cutscene_view::Distance(shot.pawn_eye,shot.focus)>cutscene_view::kSelfMeters&&(s.map_id==3||s.map_id==kHogwartsReturnMapId||HasGroundsRuntime(s.map_id)))
        shot.pawn_yaw=cutscene_view::Heading(shot.pawn_eye,shot.focus);
    const auto decision=v.director.Update(shot,cut,step,[&](const auto& from,const auto& to,float slack){
        return CutscenePathClear(s.collision_triangles,from,to,slack);});
    if(decision.cut)HPVR_LOGI("[hpvr.quest.cutscene.view] scene=%s eye=%s switched=%d focus=%s pawn_focus_m=%.1f speaker=%d subject_m=%.1f subject_deg=%.0f camera=(%.2f,%.2f,%.2f) lift=%.2f",
        scene.object_name.c_str(),v.director.authored()?"AUTHORED":"PAWN",decision.switched?1:0,scene.camera_target.c_str(),
        shot.pawn_present&&shot.focus_known?cutscene_view::Distance(shot.pawn_eye,shot.focus):-1.0F,v.subject_age<3.0F?v.subject_actor:0,
        shot.pawn_present&&shot.subject_known?cutscene_view::Distance(shot.pawn_eye,shot.subject):-1.0F,
        shot.pawn_present&&shot.subject_known?cutscene_view::AngleBetween(cutscene_view::Heading(shot.pawn_eye,shot.subject),shot.pawn_yaw)*57.29578F:-1.0F,
        shot.camera[0],shot.camera[1],shot.camera[2],v.director.lift());
    // The camera of the third-person original never stands inside the cast; the
    // pawn's eye does when Hagrid hugs past him, so that body is not drawn.
    if(shot.pawn_present&&!v.director.authored()){
        std::size_t next=0;
        for(const auto& a:s.character_draws)if(a.enabled&&!a.child_template&&!a.player&&next<v.inside.size()){
            const auto at=AddVector(a.base_origin,a.cutscene_offset);
            if(std::hypot(at[0]-shot.pawn_eye[0],at[2]-shot.pawn_eye[2])<cutscene_view::kInsideMeters&&
               shot.pawn_eye[1]>=a.collision_min_y+a.cutscene_offset[1]&&shot.pawn_eye[1]<=a.collision_max_y+a.cutscene_offset[1])v.inside[next++]=a.actor_reference;
        }
    }
    v.pawn=shot.pawn_eye;v.pawn_valid=shot.pawn_present;v.camera=shot.camera;v.camera_valid=shot.camera_ready;v.double_on_stage=shot.double_on_stage;
    v.focus=shot.focus;v.focus_valid=shot.focus_known;
    v.scene=controlled?scene.object_name:std::string{};v.target=scene.camera_target;
}

// The rest of a track the next scene interrupts: its first remaining MoveTo.
SceneTail RemainingWalk(const IntroCutscene& scene,const CutsceneTrack& track){
    SceneTail tail;tail.speed=track.cut_speed>0?track.cut_speed:3.0F;tail.delay=std::max(0.0F,track.delay_seconds);
    if(track.moving){tail.actor=track.actor_reference;tail.target=track.move_target;return tail;}
    for(std::size_t i=track.next_command;i<track.commands.size();++i){
        const auto line=AsciiFold(track.commands[i]);const auto space=line.find(' ');
        const auto op=line.substr(0,space);auto argument=space==std::string::npos?std::string{}:line.substr(space+1);
        while(!argument.empty()&&argument.back()==' ')argument.pop_back();
        if(op=="sleep")tail.delay+=std::clamp(static_cast<float>(std::atof(argument.c_str())),0.0F,60.0F);
        else if(op=="moveto"){
            for(const auto& mark:scene.locations)if(AsciiFold(mark.alias)==argument){tail.actor=track.actor_reference;tail.target=mark.position;}
            break;
        }
    }
    return tail;
}
void AdvanceSceneTail(SceneTail& tail,const IntroCutscene& scene,std::vector<CharacterDraw>& actors,
                      const std::vector<CollisionTriangle>& triangles,float seconds){
    if(!tail.actor)return;
    const auto actor=std::ranges::find(actors,tail.actor,&CharacterDraw::actor_reference);
    if(actor==actors.end()||!actor->enabled||(scene.playing&&std::ranges::any_of(scene.tracks,[&](const auto& t){return t.actor_reference==tail.actor&&!t.camera;}))){
        tail={};return;}
    if((tail.delay-=seconds)>0)return;
    auto at=AddVector(actor->base_origin,actor->cutscene_offset);
    const float x=tail.target[0]-at[0],z=tail.target[2]-at[2],far=std::hypot(x,z),step=std::min(far,tail.speed*seconds);
    const char* walk=actor->clips.contains("run")?"run":"walk";
    if(far<.02F){tail={};if(actor->active_clip==walk){actor->active_clip="breathe";actor->animation_time=0;}return;}
    if(actor->clips.contains(walk)&&actor->active_clip!=walk){actor->active_clip=walk;actor->animation_time=0;actor->animation_loop=true;}
    actor->desired_yaw=std::atan2(x,z);
    const std::array<float,3> next{at[0]+x*step/far,at[1]+(tail.target[1]-at[1])*step/far,at[2]+z*step/far};
    if(!GroundScriptActor(triangles,at,next,true,&at))at=next;
    actor->cutscene_offset=SubtractVector(at,actor->base_origin);
}

// Opacity of the one cutscene black layer this frame.
float QuestScene::CutsceneBlackAlpha() const {
    const auto& s=*state_;
    if(!s.frontend.WorldVisible())return 0;
    float alpha=std::max(s.cutscene_fade.alpha(),std::max(s.cutscene_view.director.veil(),s.cutscene_view.cover));
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    alpha=std::max(alpha,QuidditchFadeAlpha());  // scripted-flight comfort fade
#endif
    return std::clamp(alpha,0.0F,1.0F);
}
