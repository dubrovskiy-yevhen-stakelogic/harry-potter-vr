// baseChar cutscene authoring for the cast of every campaign row:
// CutWalkAnim / CutIdleAnim / CutTalk*Anim, Moveto at GroundSpeed, the 0.5 s
// speech tail, and one-shot Animate. Rows 8, 10 and 25 bound the same fields
// first and keep what they set; map 0 stages its own
// remapped scenes. Harry and the camera keep the port's comfort pace.
// Included by quest_scene.cpp after the per-row binders.

// The cooked name of an authored clip on this draw ("" when it was not cooked).
std::string CookedCutsceneClip(const CharacterDraw& draw,std::string name){
    name=AsciiFold(name);
    if(name.empty()||name=="none")return {};
    if(name=="breath")name="breathe";
    if(name=="trot")name="run";
    // The cook stores Talk as talk1 when the mesh also has Talk2.
    if(name=="talk")name=draw.clips.contains("talk2")&&draw.clips.contains("talk1")?"talk1":"talk2";
    return draw.clips.contains(name)?name:std::string{};
}
struct CutsceneCastBinding {unsigned tracks=0,speeds=0,walks=0,talks=0,starts=0,ends=0;};
CutsceneCastBinding BindCutsceneCast(ChallengeRuntime& challenge,const wand::Hp1ActorVisualCensus& census,
    const std::vector<CharacterDraw>& cast,std::int32_t harry){
    CutsceneCastBinding bound;
    for(auto& [ref,scene]:challenge.scenes)for(auto& track:scene.tracks){
        (void)ref;
        if(track.camera||!track.actor_reference||track.retail_pacing||!track.cut_talk_start_clip.empty()||!track.cut_talk_end_clip.empty())continue;
        if(track.actor_reference==harry){track.retail_pacing=true;continue;}  // speech tail and one-shot Animate only
        const auto a=std::ranges::find(census.actors,track.actor_reference,&wand::Hp1ActorVisual::actor_reference);
        const auto draw=std::ranges::find(cast,track.actor_reference,&CharacterDraw::actor_reference);
        if(a==census.actors.end()||draw==cast.end())continue;
        track.retail_pacing=true;++bound.tracks;
        const auto cls=AsciiFold(a->qualified_class_name);
        const bool nick=cls=="harrypotter.nhnick";  // the only cast class with Cut*Anim class defaults
        const auto clip=[&](const char* key,const char* fallback){
            auto name=SerializedName(*a,key);if(name.empty()&&nick)name=fallback;
            return CookedCutsceneClip(*draw,name);
        };
        if(track.walk_clip.empty()&&!(track.walk_clip=clip("cutwalkanim","walk")).empty())++bound.walks;
        if(track.idle_clip.empty()||track.idle_clip=="breathe")if(const auto idle=clip("cutidleanim","breathe");!idle.empty())track.idle_clip=idle;
        if(track.talk_clip.empty()||!draw->clips.contains(track.talk_clip))
            if(const auto talk=clip("cuttalkanim","talk");!talk.empty()){track.talk_clip=talk;++bound.talks;}
        track.talk_start_clip=clip("cuttalkstartanim","trans2talk");track.talk_end_clip=clip("cuttalkendanim","transfromtalk");
        // Talk/Talk/Talk authoring (H2Crabbe) is no transition.
        if(track.talk_start_clip==track.talk_clip)track.talk_start_clip.clear();
        if(track.talk_end_clip==track.talk_clip)track.talk_end_clip.clear();
        bound.starts+=!track.talk_start_clip.empty();bound.ends+=!track.talk_end_clip.empty();
        if(track.walk_speed>0||track.move_speed_mps>0||track.cut_speed>0)continue;
        const float placed=SerializedFloat(*a,"groundspeed",0,0);
        const float speed=std::isfinite(placed)&&placed>0&&placed<2000?placed:cutscene_cast::GroundSpeedFor(cls);
        track.cut_speed=speed*kMetersPerUnrealUnit;++bound.speeds;
    }
    return bound;
}
