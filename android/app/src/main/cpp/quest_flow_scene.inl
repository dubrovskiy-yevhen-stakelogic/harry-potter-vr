// Campaign-flow glue shared by every walking row: the placed-Harry
// spawn, the triggers his captured opening walk touches, retail BaseCam cutscene
// legs and the authored-checkpoint gate. Included by quest_scene.cpp inside its
// anonymous namespace, after the map *_scene.inl files.

// Retail possesses the placed Harry pawn, never a PlayerStart. Rows 10, 14 and 19
// keep their own profiles (they also validate the story); row 5 starts its opening
// walk at the PlayerStart on purpose (SkipsFirstPersonOpeningWalk); rows 1 and 3
// are released maps whose approved openings start at the PlayerStart; rows 25 and 29
// park Harry off stage (25: behind the root wall until CutScene0 teleports him in, so
// first-person eyes there see 20 s of wall; the PlayerStart is in the room).
constexpr bool UsesPlacedHarrySpawn(unsigned map_id){
    return IsWalkingSpellMap(map_id)&&map_id>kCharmsTrainingMapId&&map_id!=kHogwartsGroundsMapId&&
        map_id!=kHogwartsFront3MapId&&map_id!=kLev3IntroMapId&&!IsPreTrollMap(map_id)&&!HasSnareRoom(map_id)&&!HasEndingScene(map_id);
}
inline HogFront3Spawn FlowPlacedSpawn(const wand::Hp1ActorVisualCensus& census,const std::vector<CharacterDraw>& cast,
    std::int32_t harry_actor,float player_start_yaw){
    HogFront3Spawn spawn;
    const auto actor=std::ranges::find(census.actors,harry_actor,&wand::Hp1ActorVisual::actor_reference);
    const auto draw=std::ranges::find(cast,harry_actor,&CharacterDraw::actor_reference);
    if(!harry_actor||actor==census.actors.end()||draw==cast.end())return spawn;
    spawn.valid=true;spawn.feet=draw->base_origin;
    spawn.yaw=std::remainder(player_start_yaw-static_cast<float>(actor->rotation_units[1])*kTau/65536.0F,kTau);
    return spawn;
}

// Retail runs every CutScene actor on its own. One that only parks props (teleport, sleep)
// and is triggered from a running scene joins it as extra tracks instead of waiting for the scene to end:
// CutScene4 of map 12 holds the fire at the egg for 11 s while CutScene2 goes on.
inline bool JoinPropScene(IntroCutscene& running,const IntroCutscene& props,std::int32_t harry){
    bool any=false;
    for(const auto& t:props.tracks){
        if(t.camera||t.actor_reference==harry||std::ranges::any_of(running.tracks,[&](const auto& r){return r.actor_reference==t.actor_reference;}))return false;
        for(const auto& line:t.commands){
            const auto op=AsciiFold(line.substr(0,line.find(' ')));
            if(!op.empty()&&op!="teleport"&&op!="sleep")return false;
            any=any||!op.empty();
        }
    }
    if(!running.playing||running.control_released||!any)return false;
    running.tracks.insert(running.tracks.end(),props.tracks.begin(),props.tracks.end());
    running.locations.insert(running.locations.end(),props.locations.begin(),props.locations.end());
    return true;
}

// Engine.Trigger volumes the captured Harry crosses on his scripted walks. Retail
// moves the pawn, so they fire while the scene still holds control (level music,
// stage doors); AdvanceChallenge fires captured_walk zones from the cutscene body.
// Only a level-load scene knows where the walk starts (the spawn); every other
// scene is swept from its own touch volume.
inline unsigned MarkCapturedWalkTriggers(ChallengeRuntime& c,std::int32_t harry_actor,const std::array<float,3>& spawn_feet){
    const auto trim=[](std::string value){value=AsciiFold(value);
        while(!value.empty()&&(value.back()==' '||value.back()=='\r'||value.back()=='\t'))value.pop_back();return value;};
    unsigned marked=0;
    for(const auto& [reference,scene]:c.scenes)for(const auto& track:scene.tracks){
        if(track.camera||track.actor_reference!=harry_actor)continue;
        std::optional<std::array<float,3>> at;
        if(scene.play_on_load)at=AddVector(spawn_feet,{0,kPlayerCapsuleHalfHeightMeters,0});
        else for(const auto& zone:c.spatial)if(zone.reference==reference)at=zone.position;
        const auto touch=[&](const std::array<float,3>& body){
            for(auto& zone:c.spatial){
                if(zone.captured_walk||zone.name!="engine.trigger"||zone.spell||zone.checkpoint||
                   (!zone.proximity_class.empty()&&zone.proximity_class!="harry"))continue;
                const auto d=SubtractVector(body,zone.position);
                if(!SpatialContainsXZ(zone,d,kPlayerCapsuleRadiusMeters)||std::abs(d[1])>zone.height+kPlayerCapsuleHalfHeightMeters)continue;  // Touch = cylinder overlap
                zone.captured_walk=true;++marked;
                HPVR_LOGI("[hpvr.quest.flow] status=CAPTURED_WALK ref=%d event=%s scene=%s",zone.reference,zone.event.c_str(),scene.object_name.c_str());
            }
        };
        for(const auto& line:track.commands){
            const auto split=line.find(' ');if(split==std::string::npos)continue;
            const auto op=AsciiFold(line.substr(0,split));
            if(op!="moveto"&&op!="teleport"&&op!="goto")continue;
            const auto alias=trim(line.substr(split+1));
            for(const auto& loc:scene.locations)if(trim(loc.alias)==alias){
                if(op=="moveto"&&at){
                    const auto leg=SubtractVector(loc.position,*at);
                    const int steps=std::clamp(static_cast<int>(std::ceil(std::sqrt(DotVector(leg,leg))/.1F)),1,600);
                    for(int k=1;k<=steps;++k)touch(AddVector(*at,ScaleVector(leg,static_cast<float>(k)/static_cast<float>(steps))));
                }else touch(loc.position);
                at=loc.position;break;
            }
        }
    }
    return marked;
}

inline float CutsceneLegMetres(const CutsceneTrack& track){
    const auto d=SubtractVector(track.move_target,track.move_start);return std::sqrt(DotVector(d,d));
}
// Released maps 0-5 keep their approved shots (constant-speed legs).
constexpr bool UsesRetailCutsceneCamera(unsigned map_id){return !UsesChapterOneRules(map_id);}
// CutState starts from the current view: a shot whose first camera order is a Moveto
// begins behind the player (BaseCam CameraDistance 80, CameraHeight 120), not at the
// parked PotCam, which can sit a level's length away.
inline void SeedRetailCutsceneCamera(IntroCutscene& scene,const std::array<float,3>& player_eye,float player_yaw){
    if(scene.camera_position_valid)return;
    scene.camera_position=AddVector(player_eye,{std::sin(player_yaw)*80*kMetersPerUnrealUnit,
        .35F,std::cos(player_yaw)*80*kMetersPerUnrealUnit});
    scene.camera_position_valid=true;
}

// CollideType CT_Box on the released Flipendo Challenge (row 1; every later row reads it in
// LoadChallengeMetadata): CutScene3 R260 W20 H50 and CutScene54 R260 W20 H80 are 5.2 x 0.4 m
// slabs across the walkway, not 5.2 m cylinders that start the scene two rooms early.
void HonorTouchBoxes(const wand::Hp1ActorVisualCensus& census,ChallengeRuntime& challenge,float start_yaw){
    for(auto& zone:challenge.spatial){
        if(zone.box||zone.checkpoint||zone.spell)continue;
        const auto actor=std::ranges::find(census.actors,zone.reference,&wand::Hp1ActorVisual::actor_reference);
        if(actor==census.actors.end())continue;
        bool box=false;float width=0;
        for(const auto& p:actor->serialized_properties){
            const auto name=AsciiFold(p.name);
            if(name=="collidetype"&&p.value.size()==1)box=p.value[0]==2;
            if(name=="collisionwidth"&&p.value.size()==4)std::memcpy(&width,p.value.data(),4);
        }
        if(!box||!std::isfinite(width)||width<=0)continue;
        zone.box=true;zone.width=width*kMetersPerUnrealUnit;zone.yaw=actor->rotation_units[1]*kTau/65536-start_yaw;
        HPVR_LOGI("[hpvr.quest.flow] status=TOUCH_BOX ref=%d half=%.2fx%.2f",zone.reference,zone.radius,zone.width);
    }
}

// FEBook.EndGame panels (Snapes_Office): the book-16 folio pages and the credits roll.
// The roll is baked once per line and scrolled with a per-line offset; one bake per
// scrolled pixel would be thousands of panels.
inline constexpr const char* kCreditsPageKey="credits_page";
inline std::string CreditsLineKey(std::size_t line){return "credits_line_"+std::to_string(line);}
template<class EmitQuads>
void BakeEndGamePanels(const QuestFrontEnd& front,const EmitQuads& emit_quads){
    if(!HasEndingScene(front.assets.map_id))return;
    QuestFrontEnd layout;layout.assets=front.assets;
    for(bool secret:{false,true}){
        layout.ShowEndGameFolio(secret);
        for(layout.card_page=0;layout.card_page<cards::kFolioPageCount;++layout.card_page)emit_quads(layout.DrawKey(),layout.Quads(false));
    }
    layout.ShowCredits();
    const auto lines=layout.assets.credits;layout.assets.credits.clear();
    if(lines.empty()){emit_quads(kCreditsPageKey,layout.Quads());return;}  // THE END
    emit_quads(kCreditsPageKey,{{0,0,640,480,0,0,1,1,layout.assets.white,0x000000}});
    const flow::CreditsLayout roll;
    for(std::size_t i=0;i<lines.size();++i){
        if(lines[i].text.empty())continue;
        auto quads=flow::CreditsQuads(layout.assets,{lines[i]},roll.height/roll.speed);  // the line at window y 0
        quads.erase(quads.begin());emit_quads(CreditsLineKey(i),quads);
    }
}
template<class DrawAt>  // draw(key, y offset in panel pixels)
void DrawCreditsRoll(const QuestFrontEnd& front,const DrawAt& draw){
    const flow::CreditsLayout roll;
    for(const auto& placed:flow::VisibleCredits(front.assets.credits,front.credits_time)){
        const auto& line=front.assets.credits[placed.line];
        if(placed.y<0||placed.y+7*(line.bold?roll.bold_scale:roll.scale)>roll.height)continue;  // ClipText
        draw(CreditsLineKey(placed.line),placed.y);
    }
}

// Lev_Tut1 CutScene2 has no camera, location or Capture, only two `Animate Plot` lines, so
// LoadIntroCutscene has nothing to read: the runtime needs just its touch cylinder.
struct TouchCylinder{std::array<float,3> position{};float radius=-1;};
inline TouchCylinder TwinsPlotTouch(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw){
    for(const auto& a:census.actors)if(AsciiFold(a.object_name)=="cutscene2"&&AsciiFold(a.qualified_class_name)=="hpbase.cutscene")
        return {ActorLocalPosition(a,start,yaw),a.collision_radius*kMetersPerUnrealUnit};
    return {};
}

// HPBase.TriggerSetBaseCharOnPatrolPath on a cast student: Lev5_fluffy CutScene4 `Trigger
// gen_male_6SetOnPath` walks gen_male_0 over PatrolPoint2..5 (pause and `look` at 4) and
// PatrolPoint5.bDestroyPawn removes him. The other rows' uses belong to their own runtimes.
struct PathWalk{
    std::int32_t trigger=0,actor=0;std::string tag;std::vector<patrol_loop::Point> points;
    float speed=0,pause=0;std::size_t at=0;bool walking=false,leaves=false;std::array<float,3> home{},position{};
};
constexpr bool HasPathWalks(unsigned map_id){return HasFluffyBoss(map_id);}
inline std::vector<PathWalk> LoadPathWalks(const wand::Hp1ActorVisualCensus& census,const std::vector<CharacterDraw>& cast,
    const hpvr_hp1_player_start_report& start,float yaw){
    std::vector<PathWalk> walks;
    std::map<std::string,const wand::Hp1ActorVisual*> named;for(const auto& a:census.actors)named.emplace(AsciiFold(a.object_name),&a);
    for(const auto& trigger:census.actors){
        if(AsciiFold(trigger.qualified_class_name)!="hpbase.triggersetbasecharonpatrolpath"||trigger.event.empty())continue;
        for(const auto& a:census.actors){
            const auto draw=std::ranges::find(cast,a.actor_reference,&CharacterDraw::actor_reference);
            if(AsciiFold(a.tag)!=AsciiFold(trigger.event)||draw==cast.end())continue;
            PathWalk walk;walk.trigger=trigger.actor_reference;walk.actor=a.actor_reference;walk.tag=AsciiFold(trigger.tag);
            walk.speed=SerializedFloat(a,"groundspeed",0,100)*kMetersPerUnrealUnit;walk.home=ActorLocalPosition(a,start,yaw);
            auto next=AsciiFold(SerializedName(trigger,"destpatrolpoint_objectname"));
            for(unsigned guard=0;guard<64&&!next.empty()&&next!="none";++guard){
                const auto found=named.find(next);if(found==named.end())break;
                const auto& node=*found->second;patrol_loop::Point point;
                point.actor=node.actor_reference;point.position=ActorLocalPosition(node,start,yaw);
                point.pause_seconds=SerializedFloat(node,"pausetime",0,0);point.pause_anim=AsciiFold(SerializedName(node,"pauseanim"));
                if(std::ranges::any_of(walk.points,[&](const auto& known){return known.actor==point.actor;}))break;  // a loop belongs to the patrol runtimes
                walk.points.push_back(std::move(point));
                walk.leaves=std::ranges::any_of(node.serialized_properties,[](const auto& p){
                    return AsciiFold(p.name)=="bdestroypawn"&&p.boolean_value_serialized&&p.boolean_value;});
                next=AsciiFold(SerializedName(node,"nextpatrol_objectname"));
            }
            if(!walk.points.empty()&&walk.speed>0)walks.push_back(std::move(walk));
        }
    }
    return walks;
}
inline std::int32_t TriggerPathWalks(std::vector<PathWalk>& walks,std::string_view folded_tag){
    std::int32_t fired=0;
    for(auto& walk:walks)if(walk.tag==folded_tag){walk.walking=true;walk.at=0;walk.pause=0;walk.position=walk.home;fired=walk.trigger;
        HPVR_LOGI("[hpvr.quest.flow] status=PATH_WALK actor=%d points=%zu",walk.actor,walk.points.size());}
    return fired;
}
inline void AdvancePathWalks(std::vector<PathWalk>& walks,std::vector<CharacterDraw>& cast,float step){
    for(auto& walk:walks){
        const auto draw=std::ranges::find(cast,walk.actor,&CharacterDraw::actor_reference);
        if(!walk.walking||draw==cast.end())continue;
        auto clip=std::string(draw->clips.contains("walk")?"walk":draw->active_clip);
        const auto& point=walk.points[walk.at];
        const auto d=SubtractVector(point.position,walk.position);const float gap=std::hypot(d[0],d[2]),reach=walk.speed*step;
        if(walk.pause>0){walk.pause-=step;clip=point.pause_anim.empty()?"breathe":point.pause_anim;
            if(walk.pause<=0&&++walk.at>=walk.points.size())walk.walking=false;
        }else if(gap<=reach){
            walk.position={point.position[0],walk.position[1],point.position[2]};
            if(point.pause_seconds>0)walk.pause=point.pause_seconds;
            else if(++walk.at>=walk.points.size())walk.walking=false;
        }else{walk.position[0]+=d[0]*reach/gap;walk.position[2]+=d[2]*reach/gap;draw->desired_yaw=std::atan2(d[0],d[2]);}
        const auto offset=SubtractVector(walk.position,walk.home);draw->cutscene_offset={offset[0],0,offset[2]};
        if(!walk.walking){clip="breathe";if(walk.leaves)draw->enabled=false;}
        if(draw->active_clip!=clip&&draw->clips.contains(clip)){draw->active_clip=clip;draw->animation_time=0;draw->animation_loop=true;}
    }
}
// A restored row: a walk that already ran has ended (its pawn left at bDestroyPawn).
template<class Activated>
void RestorePathWalks(std::vector<PathWalk>& walks,std::vector<CharacterDraw>& cast,const Activated& activated){
    for(auto& walk:walks){walk.walking=false;walk.at=0;walk.pause=0;
        if(walk.leaves&&activated(walk.trigger))for(auto& draw:cast)if(draw.actor_reference==walk.actor)draw.enabled=false;}
}
