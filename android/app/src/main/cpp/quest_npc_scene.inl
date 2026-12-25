// Scene glue for hpvr/quest_npc_controllers.h: ambient animals and
// idle baseChars (Lev2_Fire2 / Lev2_fire1 pigs, goat and H2Hagrid), lesson
// teacher poses and the mover-carried cutscene nav points. Included by
// quest_scene.cpp after quest_challenge_scene.inl (MoverPoint, ActorLocalPosition).
// Maps 0-5 load an empty runtime, so their behaviour is unchanged.
struct MoverNavPoint {std::int32_t mover=0,actor=0;std::array<float,3> authored{};};
struct NpcRuntime {
    std::vector<npcs::AmbientActor> ambient;
    std::vector<std::int32_t> captured;          // ambient actors a playing cutscene casts
    std::vector<MoverNavPoint> riders;           // nav points on movers (rest-pose scene position)
    std::map<std::int32_t,npcs::TeacherPose> teachers;  // lesson teacher -> pose
    std::vector<std::pair<npcs::AmbientSound,std::array<float,3>>> sounds;  // this tick's script sounds
};
// Retail sequence name -> cooked clip. The cook renames an actor's idle to
// breathe (goat 'idle', pig 'breath') and talk to talk1/talk2.
std::optional<std::string> NpcClip(const CharacterDraw& a,std::string_view retail){
    const auto name=AsciiFold(retail);
    if(name=="talk")for(const auto* c:{"talk2","talk1"})if(a.clips.contains(c))return std::string(c);
    if(a.clips.contains(name))return name;
    if((name=="breath"||name=="idle"||name=="breathe")&&a.clips.contains("breathe"))return std::string("breathe");
    return std::nullopt;
}
bool ApplyNpcPose(CharacterDraw& a,std::string_view retail,bool loop){
    const auto clip=NpcClip(a,retail);if(!clip)return false;
    a.active_clip=*clip;a.animation_time=0;a.animation_loop=loop;return true;
}
// Classes whose only behaviour on the chapter-2/3 maps is baseChar's idleLoop
// (no other controller owns them there). Hub2.H2Hagrid: Lev2_Fire2 / Lev2_fire1.
inline constexpr std::array<std::string_view,1> kIdleLoopClasses{"hub2.h2hagrid"};
// baseChar state patrol: `if(!bFollowPatrolPoints && firstPath=='') goto 'idleloop'`.
bool IsIdleLoopNpc(const wand::Hp1ActorVisual& a){
    if(std::ranges::find(kIdleLoopClasses,AsciiFold(a.qualified_class_name))==kIdleLoopClasses.end())return false;
    for(const auto& p:a.serialized_properties){
        const auto key=AsciiFold(p.name);
        if(key=="bfollowpatrolpoints"&&p.boolean_value_serialized&&p.boolean_value)return false;
        if(key=="firstpath"&&p.text_value_serialized&&!p.text_value.empty()&&AsciiFold(p.text_value)!="none")return false;
        if(key=="busebumpline"&&p.boolean_value_serialized&&p.boolean_value)return false;  // bump lines belong to the bump layer
    }
    return true;
}
// The classes LoadFire2Metadata drives itself on row 11.
constexpr bool IsFire2OwnedPresentationNpc(std::string_view folded_class){return folded_class=="harrypotter.pig"||folded_class=="hub2.h2hagrid";}
bool LoadNpcRuntime(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    const std::vector<CharacterDraw>& cast,unsigned map_id,NpcRuntime& output){
    NpcRuntime next;
    if(UsesChapterOneRules(map_id)||census.status!=wand::Hp1ProfileStatus::ok){output=std::move(next);return census.status==wand::Hp1ProfileStatus::ok;}
    for(const auto& a:census.actors){
        if(std::ranges::find(cast,a.actor_reference,&CharacterDraw::actor_reference)==cast.end())continue;
        // Lev2_Fire2 (row 11): Fire2Runtime owns the pigs (Fire2Pig: breath, lookup, pig_squeal1) and
        // H2Hagrid's lookaround loop. One owner per actor, so the map's own controller keeps them; the
        // mover-carried nav points below still bind on row 11.
        if(map_id==kLev2Fire2MapId&&IsFire2OwnedPresentationNpc(AsciiFold(a.qualified_class_name)))continue;
        if(const auto script=npcs::AnimalScriptForClass(AsciiFold(a.qualified_class_name)))
            next.ambient.push_back(npcs::MakeAmbientActor(*script,a.actor_reference));
        else if(IsIdleLoopNpc(a)){
            auto idle=AsciiFold(SerializedName(a,"idleanimname"));if(idle.empty()||idle=="none")idle="breathe";
            next.ambient.push_back(npcs::MakeAmbientActor(npcs::AmbientScript::idle_loop,a.actor_reference,idle));
        }
    }
    // Lev3_Quid2 (row 21): the quid2 riders (CollectMoverRiders, quest_quidditch_runtime.inl) own the same four
    // AttachTag nav points, so this controller binds none there (one writer per location).
    if(!quidditch::quid2::HasRetailPresentation(map_id))for(const auto& r:npcs::BindMoverNavRiders(census)){
        const auto a=std::ranges::find(census.actors,r.actor,&wand::Hp1ActorVisual::actor_reference);
        // A nav point with no authored location has nothing to carry; it never fails the map load.
        if(a==census.actors.end()||!a->location_serialized){HPVR_LOGI("[hpvr.quest.npcs] status=NAV_RIDER_SKIPPED actor=%d",int(r.actor));continue;}
        next.riders.push_back({r.mover,r.actor,ActorLocalPosition(*a,start,yaw)});
    }
    if(!next.ambient.empty()||!next.riders.empty())
        HPVR_LOGI("[hpvr.quest.npcs] status=LOADED map=%u ambient=%zu nav_riders=%zu",map_id,next.ambient.size(),next.riders.size());
    output=std::move(next);return true;
}
// One tick of the ambient scripts. They keep running under a cutscene that
// does not cast them (retail state code is not captured); a cast one is left
// to the cutscene and re-enters its state at Begin on release (CutRelease).
unsigned AdvanceNpcRuntime(NpcRuntime& rt,std::vector<CharacterDraw>& cast,const IntroCutscene& scene,bool scene_playing,float step){
    rt.sounds.clear();unsigned posed=0;
    for(auto& n:rt.ambient){
        const auto a=std::ranges::find(cast,n.actor,&CharacterDraw::actor_reference);
        if(a==cast.end()||!a->enabled)continue;
        const bool cast_now=scene_playing&&std::ranges::any_of(scene.tracks,[&](const auto& t){return !t.camera&&t.actor_reference==n.actor;});
        const bool was=std::ranges::find(rt.captured,n.actor)!=rt.captured.end();
        if(cast_now){if(!was)rt.captured.push_back(n.actor);continue;}
        if(was){std::erase(rt.captured,n.actor);npcs::RestartAmbient(n);}
        const auto command=npcs::AdvanceAmbient(n,step,[&](std::string_view clip)->std::optional<float>{
            const auto cooked=NpcClip(*a,clip);if(!cooked)return std::nullopt;return a->clips.at(*cooked).duration;});
        if(command.pose&&ApplyNpcPose(*a,command.clip,command.loop))++posed;
        if(command.sound)rt.sounds.emplace_back(*command.sound,AddVector(a->base_origin,a->cutscene_offset));
    }
    return posed;
}
// Mover.PostBeginPlay SetBase: a nav point whose Tag is a mover's AttachTag
// moves with that mover. Rewrites the playing scene's location and any track
// that last went to it (a camera parked there follows, a walk retargets).
// With `cast`, an actor that already arrived rides too: in retail it stands
// on the mover that carries its mark (Lev4_Sneak2 CutDest89-91 on Plat2, 96-98 on Plat3).
unsigned FollowMoverNavRiders(const NpcRuntime& rt,const std::vector<DoorDraw>& doors,IntroCutscene& scene,
    std::vector<CharacterDraw>* cast=nullptr){
    if(rt.riders.empty()||!scene.playing)return 0;
    unsigned moved=0;
    for(const auto& r:rt.riders){
        const auto door=std::ranges::find(doors,r.mover,&DoorDraw::actor_reference);if(door==doors.end())continue;
        const auto position=MoverPoint(*door,r.authored);
        for(auto& location:scene.locations){
            if(location.actor_reference!=r.actor)continue;
            const auto carried=SubtractVector(position,location.position);
            location.position=position;++moved;
            const auto alias=AsciiFold(location.alias);
            for(auto& track:scene.tracks){
                std::string target;
                for(std::size_t i=0;i<std::min(track.next_command,track.commands.size());++i){
                    const auto split=track.commands[i].find(' ');const auto op=AsciiFold(track.commands[i].substr(0,split));
                    if(split!=std::string::npos&&(op=="moveto"||op=="teleport"||op=="goto"))target=AsciiFold(track.commands[i].substr(split+1));
                }
                while(!target.empty()&&(target.back()==' '||target.back()=='\t'))target.pop_back();
                if(target!=alias)continue;
                if(track.moving)track.move_target=position;
                else if(track.camera){scene.camera_position=position;scene.camera_position_valid=true;track.position=position;}
                else if(cast&&!track.finished&&DotVector(carried,carried)>0&&DotVector(carried,carried)<1){
                    track.position=AddVector(track.position,carried);
                    for(auto& a:*cast)if(a.actor_reference==track.actor_reference)a.cutscene_offset=AddVector(a.cutscene_offset,carried);
                }
            }
        }
    }
    return moved;
}
// SpellLearnTrigger teacher: pose command -> draw. The teacher faces Harry
// while demonstrating (the template is drawn toward the player).
template<class SceneState>
void ApplyTeacherCommand(SceneState& s,std::int32_t teacher,const npcs::TeacherCommand& command,bool face_player){
    if(!command.pose)return;
    for(auto& a:s.character_draws)if(a.actor_reference==teacher){
        if(face_player){const auto to=SubtractVector(s.last_player,AddVector(a.base_origin,a.cutscene_offset));
            if(std::hypot(to[0],to[2])>.01F)a.desired_yaw=std::atan2(to[0],to[2]);}
        if(ApplyNpcPose(a,command.clip,command.loop))
            HPVR_LOGI("[hpvr.quest.npcs.teacher] teacher=%d anim=%s",teacher,a.active_clip.c_str());
        break;
    }
}
template<class SceneState>
bool TeacherHasClip(const SceneState& s,std::int32_t teacher,std::string_view clip){
    if(clip.empty())return false;
    for(const auto& a:s.character_draws)if(a.actor_reference==teacher)return NpcClip(a,clip).has_value();
    return false;
}
