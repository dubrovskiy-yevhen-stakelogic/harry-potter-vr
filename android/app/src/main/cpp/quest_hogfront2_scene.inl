// Lev2_HogFront_2 (campaign id 8) on the shared grounds runtime. Included by
// quest_scene.cpp after quest_grounds_scene.inl. Every value comes from the
// owned level; the export references below are load-time checks only.

// Cutscene focus: the generic BindGroundsSpeakers/FaceGroundsCinematicTarget
// (first speaking non-Harry track) serves HF2 too (Hagrid, Crabbe, Ron).

// UE1 CutScene.FinishPlaying calls Reset when bPlayOnce is false, so the next
// Touch replays the scene. The class default is true. Gated per map: maps 3
// and 4 keep their validated play-once behaviour (ReplaysNonOnceScenes).
bool ReplayableChallengeScene(unsigned map_id,const MapEventGraph& graph,std::int32_t reference){
    if(!grounds_profile::ReplaysNonOnceScenes(map_id))return false;
    const auto* node=graph.Find(reference);
    return node&&node->kind==MapEventNodeKind::cutscene&&!node->once;
}

// Patrol pause clips: every point a walker can reach (from its first point,
// from a TriggerSetBaseCharOnPatrolPath destination for its tag, and through
// reroutes) names no clip or one the walker's mesh has. Returns the first
// failure, or an empty string. AdvanceGrounds falls back to breathe anyway;
// the cook uses this to catch a fallback that would hide authored motion.
[[maybe_unused]] std::string CheckGroundsPauseClips(const GroundsRuntime& grounds,const std::vector<CharacterDraw>& cast){
    for(const auto& w:grounds.walkers){
        const auto actor=std::ranges::find(cast,w.actor,&CharacterDraw::actor_reference);
        if(actor==cast.end())continue;
        std::vector<std::int32_t> open;if(w.first)open.push_back(w.first);
        for(const auto& [ref,trigger]:grounds.patrol_triggers)if(trigger.first==w.tag)open.push_back(trigger.second);
        std::set<std::int32_t> seen;
        while(!open.empty()){
            const auto id=open.back();open.pop_back();
            if(!id||!seen.insert(id).second)continue;
            const auto point=grounds.points.find(id);
            if(point==grounds.points.end())return "walker "+std::to_string(w.actor)+" reaches missing point "+std::to_string(id);
            if(!point->second.animation.empty()&&!actor->clips.contains(point->second.animation))
                return "walker "+std::to_string(w.actor)+" point "+std::to_string(id)+" pause clip "+point->second.animation+" missing";
            open.push_back(point->second.next);
            for(const auto& [ref,route]:grounds.reroutes)if(route.first==id)open.push_back(route.second);
        }
    }
    return {};
}

// TALK with literal sentence text: retail DeliverDialog finds no AllDialog
// sound, shows a localize-miss subtitle for 3 s and the speaker plays its talk
// animation (CutDoTalk). The line keeps its pacing and animation without a
// voice; the caller shows its text on the subtitle overlay.
bool BeginLiteralCutsceneLine(IntroCutscene& scene,CutsceneTrack& track,const std::string& op,
    const std::string& argument,std::vector<CharacterDraw>& actors){
    if(op=="say"||op=="emote"||!dialogue::SpeechCommand(op))return false;
    if(!dialogue::LiteralLine(argument,{}))return false;
    track.delay_seconds=dialogue::kLiteralLineSeconds;
    track.speaking_actor=CutsceneSpeaker(scene,track,op);
    for(auto& actor:actors)if(actor.actor_reference==track.speaking_actor){
        auto clip=track.talk_clip;
        if(clip.empty()||!actor.clips.contains(clip))clip=actor.clips.contains("talk2")?"talk2":actor.clips.contains("talk1")?"talk1":"breathe";
        actor.active_clip=clip;actor.animation_time=0;actor.animation_loop=true;track.speaking=true;
    }
    ++scene.spoken_lines;
    return true;
}

// Engine.BlockAll: invisible cylinders (or CT_Box boxes) that block every
// actor. HF2 adds 87 of them around the cut-down hub (west, north and east
// fences and the ring round the Neville/Malfoy arena). Only the side walls are
// emitted so the fences never become a floor for pickups, patrol points or
// the player.
inline constexpr unsigned kBlockAllSides=12;
inline constexpr unsigned kBlockAllBoxSides=4;
bool UsesBlockAllFences(unsigned map_id){return map_id==kHogwartsFront2MapId||map_id==kHogwartsFront3MapId;} // HF3: 58 BlockAll
// Side walls of a convex prism whose footprint is `outline` (scene XZ).
std::size_t AppendBlockAllWalls(const std::array<float,3>& center,const std::array<float,3>* outline,unsigned sides,
    float half_height,std::vector<CollisionTriangle>& output){
    const auto add=[&](std::array<float,3> a,std::array<float,3> b,std::array<float,3> c){
        CollisionTriangle t{};t.vertices={a,b,c};t.minimum=t.maximum=a;
        for(const auto& p:t.vertices)for(unsigned k=0;k<3;++k){t.minimum[k]=std::min(t.minimum[k],p[k]);t.maximum[k]=std::max(t.maximum[k],p[k]);}
        if(!NormalizeVector(CrossVector(SubtractVector(b,a),SubtractVector(c,a)),&t.normal))return;
        // Face away from the axis so the wall pushes outward from every side.
        const auto mid=ScaleVector(AddVector(AddVector(a,b),c),1.F/3);
        const auto out=SubtractVector(mid,center);
        if(t.normal[0]*out[0]+t.normal[2]*out[2]<0){std::swap(t.vertices[1],t.vertices[2]);t.normal=ScaleVector(t.normal,-1);}
        output.push_back(t);
    };
    const std::size_t before=output.size();
    const float low=center[1]-half_height,high=center[1]+half_height;
    for(unsigned i=0;i<sides;++i){
        const auto& p=outline[i];const auto& q=outline[(i+1)%sides];
        add({p[0],low,p[2]},{q[0],low,q[2]},{q[0],high,q[2]});
        add({p[0],low,p[2]},{q[0],high,q[2]},{p[0],high,p[2]});
    }
    return output.size()-before;
}
bool FiniteCenter(const std::array<float,3>& center){return std::ranges::all_of(center,[](float v){return std::isfinite(v);});}
std::size_t AppendBlockAllCylinder(const std::array<float,3>& center,float radius,float half_height,std::vector<CollisionTriangle>& output){
    if(!std::isfinite(radius)||!std::isfinite(half_height)||radius<=0||half_height<=0||!FiniteCenter(center))return 0;
    std::array<std::array<float,3>,kBlockAllSides> ring{};
    for(unsigned i=0;i<kBlockAllSides;++i){
        const float a=kTau*float(i)/float(kBlockAllSides);
        ring[i]={center[0]+radius*std::cos(a),0,center[2]+radius*std::sin(a)};
    }
    return AppendBlockAllWalls(center,ring.data(),kBlockAllSides,half_height,output);
}
// CT_Box, the same convention as ChallengeSpatial: half-extent `half_x`
// (CollisionRadius) along local X = (sin yaw, 0, -cos yaw) and `half_y`
// (CollisionWidth) along local Y = (cos yaw, 0, sin yaw).
std::size_t AppendBlockAllBox(const std::array<float,3>& center,float yaw,float half_x,float half_y,float half_height,
    std::vector<CollisionTriangle>& output){
    if(!std::isfinite(yaw)||!std::isfinite(half_x)||!std::isfinite(half_y)||!std::isfinite(half_height)||
       half_x<=0||half_y<=0||half_height<=0||!FiniteCenter(center))return 0;
    const float c=std::cos(yaw),s=std::sin(yaw);
    const std::array<float,3> x{s*half_x,0,-c*half_x},y{c*half_y,0,s*half_y};
    const std::array<std::array<float,3>,kBlockAllBoxSides> box{{
        {center[0]+x[0]+y[0],0,center[2]+x[2]+y[2]},{center[0]-x[0]+y[0],0,center[2]-x[2]+y[2]},
        {center[0]-x[0]-y[0],0,center[2]-x[2]-y[2]},{center[0]+x[0]-y[0],0,center[2]+x[2]-y[2]}}};
    return AppendBlockAllWalls(center,box.data(),kBlockAllBoxSides,half_height,output);
}
// A BlockAll's authored shape in Unreal units (CollisionHeight is the half height).
struct BlockAllShape {bool box=false;float radius=22,width=0,height=22;};
BlockAllShape ReadBlockAllShape(const wand::Hp1ActorVisual& a){
    // Engine.Actor defaults: CollisionRadius 22, CollisionHeight 22, CollideType CT_Cylinder.
    BlockAllShape shape;
    if(a.collision_radius_serialized)shape.radius=a.collision_radius;
    if(a.collision_height_serialized)shape.height=a.collision_height;
    for(const auto& p:a.serialized_properties){
        const auto key=AsciiFold(p.name);
        if(key=="collidetype"&&p.value.size()==1)shape.box=p.value[0]==2;
        if(key=="collisionwidth"&&p.value.size()==4)std::memcpy(&shape.width,p.value.data(),4);
    }
    return shape;
}
bool AppendBlockAllFences(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    std::vector<CollisionTriangle>& collision,unsigned* fences=nullptr,unsigned* boxes=nullptr){
    if(census.status!=wand::Hp1ProfileStatus::ok)return false;
    unsigned count=0,box_count=0;const std::size_t before=collision.size();
    for(const auto& a:census.actors){
        if(AsciiFold(a.qualified_class_name)!="engine.blockall")continue;
        bool blocks=true;
        for(const auto& p:a.serialized_properties){
            const auto key=AsciiFold(p.name);
            if((key=="bblockplayers"||key=="bcollideactors")&&p.boolean_value_serialized&&!p.boolean_value)blocks=false;
        }
        if(!blocks)continue;
        const auto shape=ReadBlockAllShape(a);
        const float radius=shape.radius*kMetersPerUnrealUnit,width=shape.width*kMetersPerUnrealUnit,height=shape.height*kMetersPerUnrealUnit;
        // CT_Box walls may be long (HF3 BlockAll: a 500 uu = 9.5 m half-length box).
        if(radius>(shape.box?16.F:8.F)||height>8||!(width<=16))return false;
        const auto center=ActorLocalPosition(a,start,yaw);
        if(shape.box){
            if(!AppendBlockAllBox(center,a.rotation_units[1]*kTau/65536-yaw,radius,width,height,collision))return false;
            ++box_count;
        }
        else if(!AppendBlockAllCylinder(center,radius,height,collision))return false;
        ++count;
    }
    if(fences)*fences=count;
    if(boxes)*boxes=box_count;
    HPVR_LOGI("[hpvr.quest.hogfront2.fences] blockall=%u boxes=%u triangles=%u",count,box_count,unsigned(collision.size()-before));
    return true;
}

// Owned-census facts of Lev2_HogFront_2.unr. Returns an empty string when the
// level matches the reversed layout; the cook and owned tests both use it.
[[maybe_unused]] std::string CheckHogFront2Census(const wand::Hp1ActorVisualCensus& census){
    if(census.status!=wand::Hp1ProfileStatus::ok)return "census rejected";
    std::map<std::string,const wand::Hp1ActorVisual*> by_name;
    std::map<std::string,unsigned> classes;
    for(const auto& a:census.actors){by_name.emplace(AsciiFold(a.object_name),&a);++classes[AsciiFold(a.qualified_class_name)];}
    const auto actor=[&](const char* name)->const wand::Hp1ActorVisual*{const auto i=by_name.find(name);return i==by_name.end()?nullptr:i->second;};
    const auto ref=[&](const char* name){const auto* a=actor(name);return a?a->actor_reference:0;};
    if(ref("harry0")!=hogfront2::kHarryActor)return "harry0 export differs";
    if(ref("cuthagridclippers0")!=hogfront2::kHagridActor)return "hagrid export differs";
    if(ref("tut1ron0")!=hogfront2::kRonActor)return "ron export differs";
    if(ref("h2crabbe1")!=hogfront2::kCrabbeGuardActor)return "crabbe guard export differs";
    if(classes["hpbase.cutscene"]!=hogfront2::kCutscenes)return "cutscene count differs";
    if(classes["engine.blockall"]!=hogfront2::kBlockAllFences)return "blockall count differs";
    if(classes["engine.patrolpoint"]!=hogfront2::kHagridLoop)return "patrol point count differs";
    if(classes["tut1.tut1fred"]||classes["hog2.snail"]||classes["hog2.venomoustent1"]||classes["hog2.venomoustent2"]||classes["hprops.wingardiumblock"])
        return "map 5 grounds enemies present";
    // Hagrid's hedge loop: PatrolPoint3 -> 2 -> 6 -> 0 -> 4 -> 1 -> 3.
    std::string point="patrolpoint3";
    for(unsigned i=0;i<hogfront2::kHagridLoop;++i){
        const auto* p=actor(point.c_str());if(!p)return "patrol loop broken at "+point;
        point=AsciiFold(SerializedName(*p,"nextpatrol_objectname"));
    }
    if(point!="patrolpoint3")return "patrol loop does not close";
    // BlockAll143 is a rotated CT_Box wall (12 x 128 half extents), not a post.
    if(const auto* wall=actor("blockall143");!wall)return "missing blockall143";
    else if(const auto shape=ReadBlockAllShape(*wall);!shape.box||shape.width!=128||shape.radius!=12)return "blockall143 is not a 12 x 128 box";
    for(const auto* name:{"cutscene0","cutscene1","cutscene4","cutscene5"})if(!actor(name))return std::string("missing ")+name;
    bool replay=false,changelevel=false;
    for(const auto& p:actor("cutscene1")->serialized_properties)
        if(AsciiFold(p.name)=="bplayonce"&&p.boolean_value_serialized&&!p.boolean_value)replay=true;
    for(const auto& p:actor("cutscene5")->serialized_properties)
        if(p.text_value_serialized&&AsciiFold(p.text_value).starts_with("changelevel ")&&
           hogfront2::ResolveLevelExit(p.text_value.substr(12)).stem==hogfront2::kExitStem)changelevel=true;
    if(!replay)return "crabbe guard scene is play-once";
    if(!changelevel)return "cutscene5 exit differs";
    return {};
}

// Load-time layout check of the HF2 grounds-lite profile.
bool ValidateHogFront2Layout(const ChallengeRuntime& challenge,const GroundsRuntime& grounds,const CharmsRuntime& charms,std::size_t doors){
    if(!challenge.graph.healthy()||challenge.scenes.size()!=hogfront2::kCutscenes)return false;
    if(!grounds.plants.empty()||grounds.sale.merchant||!charms.blocks.empty()||doors==0)return false;
    if(grounds.sale.harry_actor!=hogfront2::kHarryActor||grounds.points.size()!=hogfront2::kHagridLoop)return false;
    return std::ranges::any_of(grounds.walkers,[](const auto& w){return w.actor==hogfront2::kHagridActor&&!w.snail&&!w.initial_active;});
}

// HF2 keeps H2Crabbe1, the Quidditch-path guard, where the cut-down BSP has
// no floor directly under his authored centre (retail FootRegion zone -1).
// Search a wider band around him; failing that, stand him at his authored
// collision bottom so CutScene1 still has its speaker.
bool FindHogFront2CastFloor(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& origin,
    const std::string& object,float* floor){
    if(!floor)return false;
    for(const float rise:{1.0F,2.0F,-2.7F,-5.4F})
        if(FindPropGroundBelow(triangles,AddVector(origin,{0,rise,0}),floor)){
            HPVR_LOGI("[hpvr.quest.hogfront2.cast] actor=%s floor=WIDE_PROBE offset_m=%.3f",object.c_str(),*floor-origin[1]);return true;
        }
    if(AsciiFold(object)!="h2crabbe1")return false;
    *floor=origin[1]-40*kMetersPerUnrealUnit;
    HPVR_LOGI("[hpvr.quest.hogfront2.cast] actor=%s floor=AUTHORED_FALLBACK",object.c_str());
    return true;
}

// ---- retail-fidelity pass of Lev2_HogFront_2 -----------------------
// Class defaults the map does not serialize (Tut1Ron's GroundSpeed, the
// foliage CollisionHeight): walk the class's super chain through the owned
// System packages, as UE1 merges defaults. Returns `fallback` when no class
// in the chain serializes the property.
float ClassDefaultFloat(const std::filesystem::path& data_root,std::string qualified,std::string_view property,float fallback){
    for(unsigned depth=0;depth<8&&!qualified.empty();++depth){
        const auto dot=qualified.find('.');if(dot==std::string::npos)return fallback;
        const auto package=data_root/"system"/(qualified.substr(0,dot)+".u");
        const auto name=AsciiFold(qualified.substr(dot+1));
        const auto table=wand::inspect_hp1_package_link_table(package);
        if(table.status!=wand::Hp1ProfileStatus::ok)return fallback;
        const auto def=std::ranges::find_if(table.exports,[&](const auto& e){
            return e.qualified_class_name=="Core.Class"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())==name;});
        if(def==table.exports.end())return fallback;
        const auto defaults=wand::inspect_hp1_class_visual_defaults(package,def->reference);
        if(defaults.status!=wand::Hp1ProfileStatus::ok)return fallback;
        if(AsciiFold(property)=="collisionheight"&&defaults.collision_height_serialized)return defaults.collision_height;
        for(const auto& p:defaults.serialized_properties)if(AsciiFold(p.name)==AsciiFold(property)&&p.value.size()==4){
            float v=0;std::memcpy(&v,p.value.data(),4);if(std::isfinite(v))return v;}
        const auto& super=defaults.super_object_path;if(super.empty())return fallback;
        qualified=(super.size()>=2?super[super.size()-2]:qualified.substr(0,dot))+"."+super.back();
    }
    return fallback;
}
// GroundSpeed of a placed actor: its own value, else its class chain's.
float ActorGroundSpeed(const std::filesystem::path& data_root,const wand::Hp1ActorVisual& a){
    for(const auto& p:a.serialized_properties)if(AsciiFold(p.name)=="groundspeed"&&p.value.size()==4){
        float v=0;std::memcpy(&v,p.value.data(),4);if(std::isfinite(v)&&v>0)return v;}
    return ClassDefaultFloat(data_root,a.qualified_class_name,"groundspeed",0);
}

// CutScene tracks of HF2 take baseChar's cutscene authoring: MoveTo at the
// actor's GroundSpeed and the CutTalkStartAnim/CutTalkEndAnim around TALK.
// Harry and the camera keep the port's comfort pacing (the player's head).
struct HogFront2PacingBind {unsigned tracks=0,speeds=0,talk_starts=0,talk_ends=0;};
HogFront2PacingBind BindHogFront2CutscenePacing(ChallengeRuntime& challenge,const wand::Hp1ActorVisualCensus& census,
    const std::filesystem::path& data_root,std::int32_t harry,const std::vector<CharacterDraw>& actors){
    HogFront2PacingBind bound;std::map<std::int32_t,float> speeds;
    for(auto& [ref,scene]:challenge.scenes)for(auto& track:scene.tracks){
        track.retail_pacing=true;++bound.tracks;
        if(track.camera||!track.actor_reference||track.actor_reference==harry)continue;
        const auto a=std::ranges::find(census.actors,track.actor_reference,&wand::Hp1ActorVisual::actor_reference);
        const auto draw=std::ranges::find(actors,track.actor_reference,&CharacterDraw::actor_reference);
        if(a==census.actors.end()||draw==actors.end())continue;
        auto speed=speeds.find(track.actor_reference);
        if(speed==speeds.end())speed=speeds.emplace(track.actor_reference,ActorGroundSpeed(data_root,*a)*kMetersPerUnrealUnit).first;
        if(speed->second>0&&speed->second<20){track.cut_speed=speed->second;++bound.speeds;}
        const auto clip=[&](const char* key){auto name=GroundsClip(SerializedName(*a,key));return draw->clips.contains(name)?name:std::string{};};
        track.talk_start_clip=clip("cuttalkstartanim");track.talk_end_clip=clip("cuttalkendanim");
        // H2Crabbe1 authors Talk/Talk/Talk: a start or end equal to the loop is no transition.
        const auto loop=GroundsClip(track.talk_clip);
        if(track.talk_start_clip==loop)track.talk_start_clip.clear();
        if(track.talk_end_clip==loop)track.talk_end_clip.clear();
        bound.talk_starts+=!track.talk_start_clip.empty();bound.talk_ends+=!track.talk_end_clip.empty();
    }
    HPVR_LOGI("[hpvr.quest.hogfront2.pacing] tracks=%u ground_speeds=%u talk_start=%u talk_end=%u",bound.tracks,bound.speeds,bound.talk_starts,bound.talk_ends);
    return bound;
}
// MoveTo duration of a retail-paced track: distance / GroundSpeed (SetupMoveTo's
// timeout is that plus 1 s, so it never fires on an unobstructed straight
// line). 0 when the track has no authored speed.
float RetailMoveSeconds(const CutsceneTrack& track,float distance){
    if(!track.retail_pacing||track.camera||!(track.cut_speed>0)||!std::isfinite(distance))return 0;
    return std::clamp(distance/track.cut_speed,.05F,60.F);
}
// One-shot clips of a retail-paced track: CutTalking's start/end transitions
// and CutAnimating (PlayAnim, FinishAnim, then CutIdle's LoopAnim(CutIdleAnim)).
// Called every frame for every track of the scene, finished ones too: an end
// clip outlives its track.
void PlayRetailOnce(CutsceneTrack& track,CharacterDraw& actor,const std::string& clip,cutscene_pacing::TalkPhase phase){
    actor.active_clip=clip;actor.animation_time=0;actor.animation_loop=false;
    track.talk_phase=phase;track.phase_clip=clip;track.phase_actor=actor.actor_reference;
}
void AdvanceRetailTalk(CutsceneTrack& track,std::vector<CharacterDraw>& actors){
    using cutscene_pacing::TalkPhase;
    if(!track.retail_pacing||track.talk_phase==TalkPhase::none||track.talk_phase==TalkPhase::loop)return;
    const auto actor=std::ranges::find(actors,track.phase_actor,&CharacterDraw::actor_reference);
    // A MoveTo, TurnTo-free Animate or new line replaced the one-shot clip.
    if(actor==actors.end()||actor->active_clip!=track.phase_clip){track.talk_phase=TalkPhase::none;return;}
    const auto clip=actor->clips.find(track.phase_clip);
    if(clip!=actor->clips.end()&&actor->animation_time<clip->second.duration)return;
    if(track.talk_phase==TalkPhase::start){
        auto loop=track.emoting?track.emote_loop:GroundsClip(track.talk_clip);if(!actor->clips.contains(loop))loop=actor->clips.contains("talk2")?"talk2":"breathe";
        actor->active_clip=loop;track.talk_phase=TalkPhase::loop;
    }else{
        actor->active_clip=actor->clips.contains(track.idle_clip)?track.idle_clip:"breathe";track.talk_phase=TalkPhase::none;
    }
    actor->animation_loop=true;actor->animation_time=0;
}
// Speech start (TALK/EMOTE with an animated speaker): play CutTalkStartAnim once first.
// baseChar.CutDoEmote: Emotes[name] StartAnim once, LoopAnim while the
// line plays, StopAnim once. `name` may already be the loop clip (BindHogFront3Emotes).
void BeginRetailEmote(CutsceneTrack& track,CharacterDraw& actor,const std::map<std::int32_t,std::vector<emotes::Emote>>& tables,const std::string& name){
    if(!track.retail_pacing||actor.actor_reference!=track.actor_reference)return;
    const auto table=tables.find(actor.actor_reference);if(table==tables.end()||name.empty())return;
    const auto cooked=[&](std::string clip){  // the cook stores Talk as talk1/talk2 and Breath as breathe
        if(clip=="none"||clip.empty())return std::string{};
        if(clip=="breath")clip="breathe";
        if(clip=="talk"&&!actor.clips.contains(clip))clip=actor.clips.contains("talk1")?"talk1":"talk2";
        return actor.clips.contains(clip)?clip:std::string{};
    };
    for(const auto& e:table->second)if(e.name==name||cooked(e.loop)==name){
        track.emote_loop=cooked(e.loop);track.emote_stop=cooked(e.stop);
        if(track.emote_loop.empty())return;  // the caller's clip stays
        track.emoting=true;actor.active_clip=track.emote_loop;actor.animation_time=0;actor.animation_loop=true;
        if(const auto start=cooked(e.start);!start.empty()&&start!=track.emote_loop)PlayRetailOnce(track,actor,start,cutscene_pacing::TalkPhase::start);
        return;
    }
}
void BeginRetailTalk(CutsceneTrack& track,CharacterDraw& actor){
    if(!track.retail_pacing||track.talk_start_clip.empty()||!actor.clips.contains(track.talk_start_clip)||actor.actor_reference!=track.actor_reference)return;
    PlayRetailOnce(track,actor,track.talk_start_clip,cutscene_pacing::TalkPhase::start);
}
// Speech end: CutTalkEndAnim once, then the idle. False when the track has none.
bool EndRetailTalk(CutsceneTrack& track,CharacterDraw& actor){
    track.talk_phase=cutscene_pacing::TalkPhase::none;
    if(std::exchange(track.emoting,false)){
        if(track.emote_stop.empty()||track.emote_stop==track.emote_loop||actor.actor_reference!=track.actor_reference)return false;
        PlayRetailOnce(track,actor,track.emote_stop,cutscene_pacing::TalkPhase::end);return true;
    }
    if(!track.retail_pacing||track.talk_end_clip.empty()||!actor.clips.contains(track.talk_end_clip)||actor.actor_reference!=track.actor_reference)return false;
    PlayRetailOnce(track,actor,track.talk_end_clip,cutscene_pacing::TalkPhase::end);
    return true;
}
// ANIMATE: once, then the idle (the port loops the clip until the next command).
void BeginRetailAnimate(CutsceneTrack& track,CharacterDraw& actor){
    if(track.retail_pacing&&actor.clips.contains(actor.active_clip))PlayRetailOnce(track,actor,actor.active_clip,cutscene_pacing::TalkPhase::end);
}

// bBlockPlayers props (HProps foliage, the DragonBushHalfway Hagrid clips,
// the WoodChest): upright cylinders that stop the player only. In UE1
// bBlockPlayers does not block non-player pawns, so Hagrid's hedge loop round
// the dragon bush and every cutscene walk are unchanged.
struct PropBlocker {std::int32_t actor=0;std::array<float,3> center{};float radius=0,half_height=0;};
std::vector<PropBlocker> LoadPropBlockers(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    const std::filesystem::path& data_root){
    std::vector<PropBlocker> result;std::map<std::string,std::pair<float,float>> class_shape;
    if(census.status!=wand::Hp1ProfileStatus::ok)return result;
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if(!cls.starts_with("hprops.")||!a.location_serialized)continue;
        bool blocks=false;
        for(const auto& p:a.serialized_properties){
            const auto key=AsciiFold(p.name);
            if(key=="bblockplayers"&&p.boolean_value_serialized)blocks=p.boolean_value;
            if(key=="bcollideactors"&&p.boolean_value_serialized&&!p.boolean_value){blocks=false;break;}
        }
        if(!blocks)continue;
        // Engine.Actor defaults CollisionRadius 22 / CollisionHeight 22 under the class chain.
        if(!class_shape.contains(cls))class_shape[cls]={ClassDefaultFloat(data_root,a.qualified_class_name,"collisionradius",22),
            ClassDefaultFloat(data_root,a.qualified_class_name,"collisionheight",22)};
        const float radius=a.collision_radius_serialized?a.collision_radius:class_shape[cls].first;
        const float height=a.collision_height_serialized?a.collision_height:class_shape[cls].second;
        if(!(radius>0&&radius<=200)||!(height>0&&height<=1000))continue;
        result.push_back({a.actor_reference,ActorLocalPosition(a,start,yaw),radius*kMetersPerUnrealUnit,height*kMetersPerUnrealUnit});
    }
    HPVR_LOGI("[hpvr.quest.hogfront2.blockers] props=%zu",result.size());
    return result;
}
float PropBlockerPenalty(const std::vector<PropBlocker>& blockers,const std::array<float,3>& center){
    float penalty=0;
    for(const auto& b:blockers){
        if(center[1]+kPlayerCapsuleHalfHeightMeters<b.center[1]-b.half_height||center[1]-kPlayerCapsuleHalfHeightMeters>b.center[1]+b.half_height)continue;
        penalty+=std::max(0.F,kPlayerCapsuleRadiusMeters+b.radius-std::hypot(center[0]-b.center[0],center[2]-b.center[2]));
    }
    return penalty;
}
// Same contract as ResolveCharacterMovement: never deepen an overlap; slide on
// one axis when that helps, otherwise stop the horizontal step.
void ResolvePropBlockers(const std::vector<PropBlocker>& blockers,const std::array<float,3>& center,LocomotionMove* move){
    if(!move||blockers.empty())return;
    constexpr float kEpsilon=.002F;
    const float now=PropBlockerPenalty(blockers,center);
    if(PropBlockerPenalty(blockers,AddVector(center,move->displacement))<=now+kEpsilon)return;
    std::array<LocomotionMove,2> slides{*move,*move};slides[0].displacement[2]=0;slides[1].displacement[0]=0;
    const std::array<float,2> p{PropBlockerPenalty(blockers,AddVector(center,slides[0].displacement)),PropBlockerPenalty(blockers,AddVector(center,slides[1].displacement))};
    const std::size_t best=p[0]<=p[1]?0:1;
    if(p[best]<=now+kEpsilon)*move=slides[best];
    else{move->displacement[0]=0;move->displacement[2]=0;}
    ++move->blocked_substeps;
}
