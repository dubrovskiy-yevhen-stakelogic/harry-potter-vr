// Shared CPU scene preparation for the owned Flipendo challenge map.
// Included inside quest_scene.cpp's private namespace; also exercised by host probes.
struct ChallengeProp {
    std::int32_t reference=0;
    std::string name;
    std::uint32_t first=0,count=0;
    std::array<float,3> minimum{},maximum{};
    bool breakable=false;
    bool spell_target=false;
    std::uint32_t animation_first=0,animation_frames=0,settled_first=0,settled_frames=0,broken_first=0,broken_count=0;
    float animation_duration=1,settled_duration=1;
    bool cauldron=false,savebook=false;
    bool cauldron_tip_valid=false; // Derived after loading; never serialized in the prepared cache.
    std::array<float,3> cauldron_mouth{},cauldron_direction{};
    float activation_time=-1; // Transient. Activated checkpoints restore the completed visual state.
    bool spawner_inside=false; // runtime only (BeanSpawnerSource): a SpawnThingy bean starting inside this prop
};
std::pair<std::uint32_t,std::uint32_t> ChallengePropDrawRange(const ChallengeProp& prop,bool activated,float scene_time){
    if(prop.savebook&&activated)return {0,0};
    if(prop.name=="hprops.padlock"&&activated)return {0,0};
    if(dungeon::IngredientForClass(prop.name)&&activated)return {0,0};  // picked-up Moly/Bark/Dittany/Mucus
    if(prop.breakable&&activated)return {prop.broken_first,prop.broken_count};
    if((prop.cauldron||(prop.spell_target&&chest::IsChest(prop.name)))&&activated){
        if(prop.activation_time>=0&&prop.activation_time<prop.animation_duration&&prop.animation_frames){
            const auto frame=std::min(prop.animation_frames-1,static_cast<unsigned>(prop.activation_time/prop.animation_duration*prop.animation_frames));
            return {prop.animation_first+frame*prop.count,prop.count};
        }
        if(prop.settled_frames){
            const float elapsed=std::max(0.0F,scene_time);
            const auto frame=static_cast<unsigned>(std::fmod(elapsed,prop.settled_duration)/prop.settled_duration*prop.settled_frames);
            return {prop.settled_first+std::min(frame,prop.settled_frames-1)*prop.count,prop.count};
        }
    }
    return {prop.first,prop.count};
}
std::array<float,3> ChallengePropOffset(const ChallengeProp& prop,float scene_time){
    // HPBase.baseProps: authored Z + fBobAmount + 3.5 + fBobAmount*sin(8*t), in Unreal units.
    return prop.savebook?std::array<float,3>{0,.10F+.03F*std::sin(8*scene_time),0}:std::array<float,3>{};
}
struct ChallengeSpatial {
    std::int32_t reference=0;
    std::string name,tag,event;
    std::array<float,3> position{};
    float radius=.6F,height=.7F;
    bool spell=false,inside=false,checkpoint=false;
    float arm_time=1;bool armed=false; // SavePoint's initial proximity guard; not checkpoint data.
    std::string spell_name="spellflip",proximity_class;
    // CT_Box triggers: CollisionRadius along the actor's local X and
    // CollisionWidth along its local Y. yaw is the actor yaw minus the
    // PlayerStart yaw, i.e. local X in scene space is (sin yaw, 0, -cos yaw).
    bool box=false;float width=0,yaw=0;
    // retail's captured Harry touches this player trigger on a
    // cutscene walk, so it also fires from the cutscene body while control is held.
    bool captured_walk=false;
    // TT_PawnProximity/TT_AnyProximity: scripted pawns (Ron) fire it too.
    bool pawn_touch=false,pawn_inside=false;
};
// `pad`: the toucher's own collision radius. Engine Touch fires when the two
// cylinders overlap (XZ distance < Trigger.CollisionRadius + Pawn.CollisionRadius);
// a CT_Box trigger grows by it on both axes.
inline bool SpatialContainsXZ(const ChallengeSpatial& zone,const std::array<float,3>& d,float pad=0){
    if(!zone.box)return std::hypot(d[0],d[2])<=zone.radius+pad;
    const float c=std::cos(zone.yaw),s=std::sin(zone.yaw);
    return std::abs(d[0]*s-d[2]*c)<=zone.radius+pad&&std::abs(d[0]*c+d[2]*s)<=zone.width+pad;
}
inline float SpatialExtentXZ(const ChallengeSpatial& zone){return zone.box?std::max(zone.radius,zone.width):zone.radius;}
// CutScene50 swaps Quirrell4 into the offstage OutQ mark and places
// AfterBridgeQ (Quirrell1) at NewQLoc. Do not ground the retired clone
// back into the room, or expose the waiting replacement through the gate.
void SetBridgeProfessor(std::vector<CharacterDraw>& actors,bool swapped){
    for(auto& actor:actors){
        if(actor.actor_reference==2047)actor.enabled=!swapped;
        if(actor.actor_reference==2386)actor.enabled=swapped;
    }
}
// A placed knight the retail reticle locks (quest_knight_targets.inl). minimum/maximum: its collision
// cylinder as a box (scene metres); draw_minimum/draw_maximum: the drawn prop box (ExtendTarget stand-in).
struct SpellAbsorber {
    std::int32_t reference=0;
    std::array<float,3> minimum{},maximum{};
    std::array<float,3> draw_minimum{},draw_maximum{};
};
struct ChallengeRuntime {
    MapEventGraph graph;
    zones::Query zones;
    std::array<float,3> source_origin{};
    float source_yaw=0;
    std::map<std::int32_t,IntroCutscene> scenes;
    std::vector<ChallengeSpatial> spatial;
    std::vector<SpellAbsorber> spell_absorbers;  // placed knights that take Flipendo with no effect (runtime, not cooked)
    std::vector<ChallengeProp> props;
    std::vector<std::vector<CollisionTriangle>> mover_triangles;
    std::vector<std::int32_t> pending_scenes;
    std::map<std::int32_t,unsigned> gnome_hits;
    std::map<std::int32_t,gnome::Motion> gnome_motion;
    grid_push::PendingHits grid_hit_positions;
    std::set<std::int32_t> gnome_active;
    std::array<std::array<float,3>,4> barrel_route{};
    unsigned barrel_stage=0;
    float barrel_time=0,hurt_time=0;
    std::int32_t active_scene=0,impact_actor=0;
    // The spell the in-flight projectile carries: Fire2 creatures react to the cast spell, not to
    // their own vulnerability.
    GestureSpell impact_spell=GestureSpell::Flipendo;
    std::size_t collision_base=0;
    bool complete=false,collision_dirty=false,checkpoint_pending=false;
    bool authored_checkpoint_pending=false;
    campaign_flow::CheckpointGate checkpoint_gate;
    std::string next_level; // Stem from the exit cutscene's ChangeLevel; empty before it runs.
    bool exit_shown=false;
};
bool ChallengeCollected(const ProgressSave& p,std::int32_t ref){
    return std::ranges::binary_search(p.collected_beans,ref);
}
void RememberChallengeEvent(ProgressSave& p,std::int32_t ref){
    if(ref>0&&!std::ranges::binary_search(p.activated_events,ref))
        p.activated_events.insert(std::lower_bound(p.activated_events.begin(),p.activated_events.end(),ref),ref);
}
bool ChallengeActivated(const ProgressSave& p,std::int32_t ref){
    return std::ranges::binary_search(p.activated_events,ref);
}
// A hidden padlock is drawn between its two Triggers.
bool PadlockVisible(const ProgressSave& p,const ChallengeProp& prop){
    return prop.name!=kHiddenPadlock||(ChallengeActivated(p,prop.reference)&&!ChallengeActivated(p,prop.reference+kPadlockOpened));
}
bool ChallengeRewardsReady(const std::vector<ChallengeProp>& props,std::int32_t source,const ProgressSave& progress){
    if(!source)return true;
    if(!ChallengeActivated(progress,source))return false;
    const auto prop=std::ranges::find_if(props,[&](const auto& p){return p.reference==source;});
    return prop==props.end()||(!prop->cauldron&&!chest::IsChest(prop->name))||prop->activation_time>=prop->animation_duration;
}
float ChallengeBeanSweepFraction(const std::vector<CollisionTriangle>& collision,const ChallengeProp& source,
    const std::array<float,3>& from,const std::array<float,3>& to){
    const auto delta=SubtractVector(to,from);const float length=std::sqrt(DotVector(delta,delta));
    if(length<.00001F)return 1;
    float fraction=1;
    constexpr float radius=.065F;
    constexpr std::array<std::array<float,3>,7> offsets{{{0,0,0},{radius,0,0},{-radius,0,0},
        {0,radius,0},{0,-radius,0},{0,0,radius},{0,0,-radius}}};
    for(const auto& triangle:collision::Near(collision,std::min(from[0],to[0])-radius,std::max(from[0],to[0])+radius,
            std::min(from[2],to[2])-radius,std::max(from[2],to[2])+radius)){
        bool overlap=true,source_triangle=true;
        for(unsigned axis=0;axis<3;++axis){
            if(triangle.maximum[axis]<std::min(from[axis],to[axis])-radius||
               triangle.minimum[axis]>std::max(from[axis],to[axis])+radius)overlap=false;
            if(triangle.minimum[axis]<source.minimum[axis]-.002F||triangle.maximum[axis]>source.maximum[axis]+.002F)source_triangle=false;
        }
        // A bean is created inside its source. Ignore only triangles wholly
        // contained by that source's bounds, not nearby floor/wall surfaces.
        if(!overlap||source_triangle)continue;
        const auto e1=SubtractVector(triangle.vertices[1],triangle.vertices[0]);
        const auto e2=SubtractVector(triangle.vertices[2],triangle.vertices[0]);
        const auto cross=CrossVector(delta,e2);const float determinant=DotVector(e1,cross);
        if(std::abs(determinant)<1e-8F)continue;
        for(const auto& offset:offsets){
            const auto relative=SubtractVector(AddVector(from,offset),triangle.vertices[0]);
            const float u=DotVector(relative,cross)/determinant;if(u<0||u>1)continue;
            const auto q=CrossVector(relative,e1);const float v=DotVector(delta,q)/determinant;if(v<0||u+v>1)continue;
            const float hit=DotVector(e2,q)/determinant;
            if(hit>=-.00001F&&hit<=1)fraction=std::min(fraction,std::max(0.0F,hit-.012F/length));
        }
    }
    return fraction;
}
bool RewardStatue(const std::string& name){return name=="hprops.knight"||name=="hprops.hunchbackwitch"||name=="hprops.gregorysmarmy";}
// The two rotating ingredient pickups (PHYS_Rotating, bAlignBottom): lowest point CollisionHeight under Location.
std::optional<float> PickupBottomUnits(const std::string& name){
    if(name=="hprops.molly")return 32.0F;
    if(name=="hprops.flobberwormmucus")return 30.0F;
    return std::nullopt;
}
bool CharacterMatchesProximity(const CharacterDraw& actor,const std::string& type){
    const auto cls=AsciiFold(actor.class_name);
    return cls==type||cls.ends_with("."+type)||
        (type=="basechar"&&cls.starts_with("harrypotter.")&&!actor.flying);
}
bool CharacterTouchesProximity(const CharacterDraw& actor,ChallengeSpatial zone){
    if(!actor.enabled||!CharacterMatchesProximity(actor,zone.proximity_class))return false;
    const auto delta=SubtractVector(AddVector(actor.base_origin,actor.cutscene_offset),zone.position);
    if(zone.proximity_class=="basechar"){
        zone.radius+=actor.collision_radius;zone.width+=actor.collision_radius;
    }
    return SpatialContainsXZ(zone,delta)&&std::abs(delta[1])<=zone.height+kPlayerCapsuleHalfHeightMeters;
}
// TT_PawnProximity/TT_AnyProximity zones also fire for the
// scripted pawns (the player's own touch stays in the player loop). Edges use
// pawn_inside, so the player loop's `inside` edge is untouched.
unsigned TouchPawnProximityTriggers(ChallengeRuntime& c,const std::vector<CharacterDraw>& actors){
    unsigned touched=0;
    for(auto& zone:c.spatial){
        if(!zone.pawn_touch)continue;
        bool inside=false;
        for(const auto& actor:actors){
            if(!actor.enabled||actor.player)continue;
            auto pawn=zone;pawn.radius+=actor.collision_radius;pawn.width+=actor.collision_radius;
            const auto delta=SubtractVector(AddVector(actor.base_origin,actor.cutscene_offset),zone.position);
            if(SpatialContainsXZ(pawn,delta)&&std::abs(delta[1])<=zone.height+kPlayerCapsuleHalfHeightMeters){inside=true;break;}
        }
        if(inside&&!zone.pawn_inside){(void)c.graph.Touch(zone.reference);++touched;}
        zone.pawn_inside=inside;
    }
    return touched;
}
// SpawnThingy.Trigger spawns a fresh actor each time. A repeat reuses the
// spawner's cooked bean mesh under its own persistent pickup id; cards stay
// unique. Returns the index of that repeat's pickup, or nothing when the
// spawner has no repeatable bean or every repeat slot is already used.
std::optional<std::size_t> SpawnRepeatPickup(std::vector<BeanDraw>& beans,const ProgressSave& p,std::int32_t spawner){
    const auto base=std::ranges::find_if(beans,[&](const auto& b){
        return b.source_actor==spawner&&b.actor_reference==chest::SpawnedPickup(spawner)&&b.kind==0;});
    if(base==beans.end())return std::nullopt;
    for(unsigned repeat=1;repeat<=chest::kMaximumSpawnRepeats;++repeat){
        const auto id=chest::SpawnedPickup(spawner,repeat);
        if(ChallengeActivated(p,id))continue;
        const auto found=std::ranges::find(beans,id,&BeanDraw::actor_reference);
        if(found!=beans.end())return static_cast<std::size_t>(found-beans.begin());
        auto copy=*base;copy.actor_reference=copy.source_actor=id;copy.emission_time=0;
        beans.push_back(copy);return beans.size()-1;
    }
    return std::nullopt;
}
// Recreate the repeat pickups a checkpoint has already emitted.
void RestoreSpawnRepeats(std::vector<BeanDraw>& beans,const ProgressSave& p){
    for(const auto id:p.activated_events){
        const int repeat=chest::SpawnRepeat(id);if(repeat<1)continue;
        const auto spawner=(id-chest::kSpawnedPickupBase)%chest::kSpawnRepeatStride;
        if(std::ranges::find(beans,id,&BeanDraw::actor_reference)!=beans.end())continue;
        const auto base=std::ranges::find_if(beans,[&](const auto& b){
            return b.source_actor==spawner&&b.actor_reference==chest::SpawnedPickup(spawner)&&b.kind==0;});
        if(base==beans.end())continue;
        auto copy=*base;copy.actor_reference=copy.source_actor=id;beans.push_back(copy);
    }
}
ChallengeProp BeanSpawnerSource(const BeanDraw& bean,const std::vector<ChallengeProp>& props){
    for(const auto& prop:props)if(RewardStatue(prop.name)){
        bool contains=true;
        for(unsigned axis=0;axis<3;++axis)
            if(bean.emission[axis]<prop.minimum[axis]-.3F||bean.emission[axis]>prop.maximum[axis]+.3F)contains=false;
        if(contains)return prop;
    }
    // A SpawnThingy inside a mesh prop (the DragonBush mouth, a
    // tree_01 canopy). Retail Jellybean.Spawned is PHYS_Falling and the bean leaves the mesh it starts in
    // (the census landings lie on the floor in front of the bush); the port swept it against that mesh's
    // own triangles and left it hanging there. The bean keeps its Location and ignores the triangles inside
    // the prop's box, except those at its foot (the floor it stands on).
    const ChallengeProp* inside=nullptr;
    for(const auto& prop:props){
        if(chest::IsChest(prop.name)||prop.cauldron||prop.breakable||prop.savebook)continue;
        bool contains=true;
        for(unsigned axis=0;axis<3;++axis)
            if(bean.emission[axis]<prop.minimum[axis]||bean.emission[axis]>prop.maximum[axis])contains=false;
        if(contains&&(!inside||prop.maximum[1]-prop.minimum[1]<inside->maximum[1]-inside->minimum[1]))inside=&prop;
    }
    if(inside){
        ChallengeProp source;source.reference=inside->reference;source.spawner_inside=true;
        source.minimum=inside->minimum;source.maximum=inside->maximum;source.minimum[1]+=.05F;
        return source;
    }
    ChallengeProp source;source.minimum=source.maximum=bean.emission;return source;
}
// Highest walkable floor under `point` (30 m down), the source's own shell ignored.
std::optional<float> RewardFloorBelow(const std::vector<CollisionTriangle>& collision,const ChallengeProp& source,const std::array<float,3>& point){
    float floor=-std::numeric_limits<float>::infinity();
    for(const auto& triangle:collision::NearPoint(collision,point[0],point[2])){
        if(std::abs(triangle.normal[1])<kWalkableNormalY)continue;
        bool inside_source=true;
        for(unsigned axis=0;axis<3;++axis)
            if(triangle.minimum[axis]<source.minimum[axis]-.002F||triangle.maximum[axis]>source.maximum[axis]+.002F)inside_source=false;
        if(inside_source)continue;
        float height=0;
        if(CollisionTriangleHeightAtXZ(triangle,point[0],point[2],&height)&&height<=point[1]&&height>=point[1]-30)floor=std::max(floor,height);
    }
    if(!std::isfinite(floor))return std::nullopt;
    return floor;
}
// Retail bronzechest.generateobject throws slot i from ObjectStartPoint[i]
// with ObjectStartVelocity[i] (frogs twice as fast) in the chest's own frame, whoever
// opened it. The cook's landing (bean.position) is start + 0.7 s * ObjectStartVelocity:
// the slot's retail direction, but not its exact retail spot (retail adds a random
// vel.x of -16..+79 uu/s and JellyBean bounces on). Each slot keeps that direction at
// distance max(d, R + d / 2) from the chest, R = radius + .5 m (the fallback's ring):
// monotonic in d, never inside the chest, and the cooked point itself only beyond 2 R.
// Kept when it is on the chest's storey and the way from the lid is clear; otherwise the caller
// aims at the player.
std::optional<std::array<float,3>> ChestSlotLanding(const BeanDraw& bean,const ChallengeProp& source,const std::array<float,3>& anchor,
    const std::vector<CollisionTriangle>& collision){
    auto offset=SubtractVector(bean.position,anchor);offset[1]=0;
    const float length=std::hypot(offset[0],offset[2]);
    if(!std::isfinite(length)||length<.05F||length>5)return std::nullopt;
    const float radius=.5F*std::hypot(source.maximum[0]-source.minimum[0],source.maximum[2]-source.minimum[2]);
    const float ring=radius+.5F;
    // The slot must also leave the bean room on its storey: floor 0.35 m
    // around it and the way clear 0.35 m past it. A slot on the lip of a ledge or against a wall (Lev3_DungeonB
    // GoldChest0: 0.1 m from a pit edge, in a wall corner Harry cannot walk into) is pulled back toward the chest
    // in 0.15 m steps, never inside the ring; with no such spot the caller aims at the player.
    constexpr float kRoom=.35F;
    const auto along=ScaleVector(offset,1/length),across=std::array<float,3>{-along[2],0,along[0]};
    const auto on_storey=[&](const std::array<float,3>& at){
        const auto floor=RewardFloorBelow(collision,source,at);return floor&&std::abs(*floor-source.minimum[1])<=.6F;};
    const float first=std::max(length,ring+.5F*length);
    for(float distance=first;distance>=ring-.001F&&distance>first-.95F;distance-=.15F){
        const auto landing=AddVector(anchor,ScaleVector(along,distance));
        if(ChallengeBeanSweepFraction(collision,source,anchor,AddVector(landing,ScaleVector(along,kRoom)))<.99F||!on_storey(landing))continue;
        if(on_storey(AddVector(landing,ScaleVector(along,kRoom)))&&on_storey(AddVector(landing,ScaleVector(across,kRoom)))&&
           on_storey(AddVector(landing,ScaleVector(across,-kRoom))))return landing;
    }
    return std::nullopt;
}
void PrepareChallengeBeanEmission(BeanDraw& bean,const ChallengeProp& source,const std::vector<CollisionTriangle>& collision,
    const std::array<float,3>* approach=nullptr){
    bean.ToSpawn();  // always from the cooked slot, so a repeated call lands where the first one did
    // a SpawnThingy spawns at its own Location, so Harry's stand never
    // moves it (the approach sweep below is for props on shelves).
    const bool spawn_point=source.spawner_inside||(source.name.empty()&&source.minimum==source.maximum);
    if(spawn_point)approach=nullptr;
    auto anchor=ScaleVector(AddVector(source.minimum,source.maximum),.5F);
    anchor[1]=std::clamp(bean.emission[1],source.minimum[1]+.12F,std::max(source.minimum[1]+.12F,source.maximum[1]));
    if(source.spawner_inside)anchor=bean.emission;
    auto desired_origin=bean.emission,desired_landing=bean.position;
    const auto slot=chest::IsChest(source.name)?ChestSlotLanding(bean,source,anchor,collision):std::nullopt;
    if(slot){
        auto direction=SubtractVector(*slot,anchor);direction[1]=0;
        desired_landing=*slot;desired_origin=AddVector(anchor,ScaleVector(direction,.15F/std::hypot(direction[0],direction[2])));
    }else if(RewardStatue(source.name)||chest::IsChest(source.name)){
        auto direction=SubtractVector(approach?*approach:bean.position,anchor);direction[1]=0;
        float length=std::hypot(direction[0],direction[2]);
        if(!approach||length>8||length<.01F||ChallengeBeanSweepFraction(collision,source,*approach,anchor)<.99F){
            // A restored checkpoint can be behind a wall, far from the knight.
            // Choose a clear exit instead of aiming its recovered reward there.
            float best=-std::numeric_limits<float>::infinity();
            const auto preferred=length>.01F?ScaleVector(direction,1/length):std::array<float,3>{0,0,1};
            for(const auto& candidate:std::array<std::array<float,3>,4>{{{0,0,1},{0,0,-1},{1,0,0},{-1,0,0}}}){
                const auto probe=AddVector(anchor,ScaleVector(candidate,2));
                const float score=DotVector(candidate,preferred);
                if(score>best&&ChallengeBeanSweepFraction(collision,source,probe,anchor)>.99F){best=score;direction=candidate;length=1;}
            }
        }
        if(length>.01F){
            direction=ScaleVector(direction,1/length);
            const float radius=.5F*std::hypot(source.maximum[0]-source.minimum[0],source.maximum[2]-source.minimum[2]);
            desired_landing=AddVector(anchor,ScaleVector(direction,radius+.5F));
            if(chest::IsChest(source.name)){
                // Scatter from the rim toward accessible floor, not behind the chest.
                desired_origin=AddVector(anchor,ScaleVector(direction,.15F));
                const float spread=(float((static_cast<unsigned>(bean.actor_reference)*17U)%7U)-3)*.055F;
                desired_landing=AddVector(desired_landing,{-direction[2]*spread,0,direction[0]*spread});
            }
        }
    }
    if(source.cauldron&&source.cauldron_tip_valid){
        anchor=source.cauldron_mouth;
        auto lateral=SubtractVector(bean.emission,anchor);lateral[1]=0;
        lateral=SubtractVector(lateral,ScaleVector(source.cauldron_direction,DotVector(lateral,source.cauldron_direction)));
        const float width=std::hypot(lateral[0],lateral[2]);
        if(width>.30F)lateral=ScaleVector(lateral,.30F/width);
        desired_origin=AddVector(AddVector(anchor,lateral),ScaleVector(source.cauldron_direction,.07F));
        auto travel=SubtractVector(bean.position,bean.emission);travel[1]=0;
        desired_landing=AddVector(desired_origin,travel);
    }
    const auto sweep=[&](const auto& a,const auto& b){return ChallengeBeanSweepFraction(collision,source,a,b);};
    if(approach&&!RewardStatue(source.name)&&!chest::IsChest(source.name)){
        const auto toward=SubtractVector(anchor,*approach);
        if(DotVector(toward,toward)<64){
            const float fraction=sweep(*approach,anchor);
            if(fraction<1)anchor=AddVector(*approach,ScaleVector(toward,fraction));
        }
    }
    const auto origin=AddVector(anchor,ScaleVector(SubtractVector(desired_origin,anchor),sweep(anchor,desired_origin)));
    const auto ground=[&](const auto& point){
        auto result=point;
        if(const auto floor=RewardFloorBelow(collision,source,point))result[1]=std::min(point[1],*floor+.18F);
        return result;
    };
    // Cached reward Y may have been grounded on the old wall-facing side.
    // Re-query at the restored destination for vases as well as cauldrons.
    desired_landing[1]=origin[1];
    desired_landing=ground(desired_landing);
    bean.emission_path=props::BuildEmissionPath(origin,desired_landing,sweep,ground);
    bean.emission_points=static_cast<unsigned>(bean.emission_path.size());
    if(bean.kind==1)for(unsigned i=0;i<bean.emission_points;++i)  // a frog sits on the floor, a bean hovers .18 m over it
        bean.emission_path[i][1]-=.18F*float(i)/float(bean.emission_points-1);
    bean.emission=bean.emission_path.front();bean.position=bean.emission_path.back();
    if(bean.kind==2||bean.kind==4){
        float floor;
        if(FindPropGroundBelow(collision,bean.position,&floor))bean.card_floor=floor;
    }
}
std::array<float,3> MoverPoint(const DoorDraw& d,const std::array<float,3>& p);
enum class MoverCue:unsigned{opening,opened,closing,closed};
// Engine.Mover authoring the cooked geometry does not carry: DelayTime (the
// wait at each Open label before DoOpen) and the four MoverSounds.
void BindMoverAuthoring(std::vector<DoorDraw>& doors,const wand::Hp1ActorVisualCensus& census){
    constexpr std::array<const char*,4> names{"openingsound","openedsound","closingsound","closedsound"};
    for(const auto& actor:census.actors){
        const auto door=std::ranges::find(doors,actor.actor_reference,&DoorDraw::actor_reference);
        if(door==doors.end())continue;
        door->delay=std::clamp(SerializedFloat(actor,"delaytime",0,0),0.0F,60.0F);door->delay_pending=0;
        door->other_time=std::clamp(SerializedFloat(actor,"othertime",0,0),0.0F,60.0F);
        BindRetailMoverKey(*door,actor);  // after delay: a keyed TriggerOpenTimed adds its no-op DoOpen
        // A brush stops the player only with bBlockPlayers, and is hit at all only with bCollideActors.
        door->passable=false;
        for(const auto& p:actor.serialized_properties)if(const auto key=AsciiFold(p.name);
            (key=="bblockplayers"||key=="bcollideactors")&&p.boolean_value_serialized&&!p.boolean_value)door->passable=true;
        // ME_IgnoreWhenEncroach (3): the brush moves through Harry (quest_mover_encroach.inl).
        door->ignore_encroach=false;door->encroach_ghost=false;
        for(const auto& p:actor.serialized_properties)
            if(AsciiFold(p.name)=="moverencroachtype"&&p.value.size()==1&&p.value[0]==3)door->ignore_encroach=true;
        for(unsigned cue=0;cue<names.size();++cue){
            door->sounds[cue].clear();
            for(const auto& p:actor.serialized_properties)
                if(AsciiFold(p.name)==names[cue]&&p.object_reference_serialized&&!p.object_path.empty())door->sounds[cue]=p.object_path.back();
        }
    }
}
// Engine.Mover state TriggerPound (Lev2_Inc_A carousels Spinner1-3): Trigger
// opens through every key, sleeps OtherTime, closes, sleeps StayOpenTime and
// opens again while SavedTrigger is set, which nothing ever clears. A
// pounding mover keeps loop_started set, so checkpoints need no new field.
bool IsPoundingMover(const DoorDraw& d){return !d.looping&&!d.grid&&d.initial_state=="triggerpound";}
// Checkpoints keep their layout: a pending DelayTime is banked as a negative
// hold, which is otherwise never negative and is zero while a delay waits.
float SavedMoverHold(const DoorDraw& d){return d.delay_pending>0?-d.delay_pending:d.hold;}
void RestoreMoverHold(DoorDraw& d){
    d.delay_pending=0;
    if(std::isfinite(d.hold)&&d.hold<0&&d.hold>=-60){d.delay_pending=-d.hold;d.hold=0;}
}
// Model matrix for geometry baked in scene space and based on mover d, plus a
// local scene offset applied before the mover pose.
Matrix4 AttachedMoverModel(const DoorDraw& d,const std::array<float,3>& offset){
    const auto origin=MoverPoint(d,offset);
    const auto x=SubtractVector(MoverPoint(d,AddVector(offset,{1,0,0})),origin);
    const auto y=SubtractVector(MoverPoint(d,AddVector(offset,{0,1,0})),origin);
    const auto z=SubtractVector(MoverPoint(d,AddVector(offset,{0,0,1})),origin);
    return {x[0],x[1],x[2],0,y[0],y[1],y[2],0,z[0],z[1],z[2],0,origin[0],origin[1],origin[2],1};
}
std::array<float,3> MoverPoint(const DoorDraw& d,const std::array<float,3>& p){
    if(d.challenge)return AddVector(movers::TransformPoint(p,d.placement,d.motion.pose),d.grid_offset);
    return AddVector(AddVector(d.pivot,RotateYaw(SubtractVector(p,d.pivot),d.open_yaw*d.phase)),
        AddVector(ScaleVector(d.open_offset,d.phase),d.grid_offset));
}
// Appends only the layers of `mesh` whose pixels
// are not already in `pixels`, and rewrites its vertices to absolute layers.
inline bool SharePixelIdenticalLayers(LoadedStaticMesh& mesh,std::vector<std::uint8_t>& pixels,std::uint32_t& layers){
    constexpr std::size_t layer_bytes=std::size_t(HPVR_HP1_SKELETAL_TEXTURE_SIZE)*HPVR_HP1_SKELETAL_TEXTURE_SIZE*4;
    if(mesh.textures.size()!=layer_bytes*mesh.report.texture_layer_count||pixels.size()!=layer_bytes*layers)return false;
    std::vector<std::uint32_t> remap(mesh.report.texture_layer_count);
    for(std::uint32_t layer=0;layer<mesh.report.texture_layer_count;++layer){
        const auto source=mesh.textures.begin()+std::ptrdiff_t(layer*layer_bytes);
        std::uint32_t shared=0;
        for(;shared<layers;++shared)
            if(std::equal(source,source+std::ptrdiff_t(layer_bytes),pixels.begin()+std::ptrdiff_t(shared*layer_bytes)))break;
        if(shared==layers){
            if(layers>=kMaximumCombinedTextureLayers)return false;
            pixels.insert(pixels.end(),source,source+std::ptrdiff_t(layer_bytes));++layers;
        }
        remap[layer]=shared;
    }
    for(auto& v:mesh.vertices){if(v.texture_layer>=remap.size())return false;v.texture_layer=remap[v.texture_layer];}
    mesh.layer_base=0;
    return true;
}
// Retail Actor collision of a placed HProps decoration: it blocks Harry only
// when the instance serializes bBlockPlayers=True with bCollideActors left on (the
// HProps / baseProps / Decoration / Actor class defaults never set bBlockPlayers;
// baseProps sets bCollideActors and CollisionRadius = CollisionHeight = 30).
// Not to be confused with PropBlocker in quest_hogfront2_scene.inl (the row 8 runtime blockers).
struct AuthoredPropCylinder {float radius=30,height=30;};
std::optional<AuthoredPropCylinder> AuthoredPropBlocker(const wand::Hp1ActorVisual& a){
    bool blocks=false,collides=true;
    for(const auto& p:a.serialized_properties){
        const auto key=AsciiFold(p.name);
        if(key=="bblockplayers"&&p.boolean_value_serialized)blocks=p.boolean_value;
        if(key=="bcollideactors"&&p.boolean_value_serialized)collides=p.boolean_value;
    }
    if(!blocks||!collides)return std::nullopt;
    AuthoredPropCylinder b;
    if(a.collision_radius_serialized)b.radius=a.collision_radius;
    if(a.collision_height_serialized)b.height=a.collision_height;
    if(!std::isfinite(b.radius)||!std::isfinite(b.height)||b.radius<=0||b.height<=0||b.radius>1000||b.height>2000)return std::nullopt; // TreeSprite01: 40 x 500 uu
    return b;
}
std::size_t AppendBlockAllCylinder(const std::array<float,3>& center,float radius,float half_height,std::vector<CollisionTriangle>& output); // quest_hogfront2_scene.inl
// HProps foliage (TreeSprite*, BushSprite*, FirTree, the forest trees,
// Flower2): masked crossed-card meshes whose cards reach 2-4 m from the trunk. Retail
// collides with the Actor cylinder only (no CollideType; baseProps 30/30 unless the
// instance sets it, solid only with bBlockPlayers), so a walking row takes
// AuthoredPropBlocker for them on every row, not their mesh triangles (Lev2_Fire2
// TreeSprite7/8 walled the hut path 2-3 m from their trunks). Flight rows keep the mesh.
inline bool IsFoliagePropClass(std::string_view cls){
    return cls.starts_with("hprops.treesprite")||cls.starts_with("hprops.bushsprite")||cls.starts_with("hprops.forbidforesttree")||
        cls=="hprops.firtree"||cls=="hprops.birchtree"||cls=="hprops.mapletree"||cls=="hprops.tree_01"||cls=="hprops.flower2";
}
inline bool UsesFoliageCylinders(unsigned id){return !IsBroomMap(id)&&!IsRemembrallChase(id)&&!IsQuidditchMap(id);}
// Retail UModel::PointRegion on the world BSP (Unreal units): true when the
// point is in solid space (no leaf), i.e. outside every room of the level.
inline bool RetailSolidPoint(const wand::Hp1BspTopology& world,float x,float y,float z){
    if(world.nodes.empty())return false;
    std::int32_t node=0,parent=0;bool front=false;
    while(node>=0&&static_cast<std::size_t>(node)<world.nodes.size()){
        parent=node;const auto& n=world.nodes[static_cast<std::size_t>(node)];
        front=n.plane[0]*x+n.plane[1]*y+n.plane[2]*z-n.plane[3]>=0;
        node=front?n.front_node_index:n.back_node_index;
    }
    return world.nodes[static_cast<std::size_t>(parent)].leaf_indices[front?1:0]<0;
}
// A spell prop sealed inside solid BSP: its Location and 8 points around it at its half
// width all lie in solid space. Retail never shows it and its spell cannot reach it (the
// target trace stops at the wall), so the port keeps it drawn but not a spell target.
// Lev2_Inc_B bronzechest1 (2.2 m behind the x 49.63 greenhouse wall) and bronzechest0
// (1.2 m behind the x 56.03 alcove wall) are the only ones on rows 0-29.
inline bool RetailSealedProp(const wand::Hp1BspTopology& world,const wand::Hp1BspVector& location,float radius_units){
    const float z=location.z+16;
    if(!RetailSolidPoint(world,location.x,location.y,z))return false;
    for(unsigned i=0;i<8;++i){
        const float angle=float(i)*kTau/8;
        if(!RetailSolidPoint(world,location.x+radius_units*std::cos(angle),location.y+radius_units*std::sin(angle),z))return false;
    }
    return true;
}
// kMapAuthoredMeshActors rows: visible mesh actors that are not HProps but
// that the retail renderer draws. Engine.Light with DrawType Mesh and bHidden=False
// (Lev2_Fire2's seven sklogMesh logs) and HPModels classes whose parent is
// Engine.Actor (HagridHutRock). Returned as manifest entries for the prop loop.
// Collision follows the instance: Actor/Light/HagridHutRock defaults leave
// bCollideActors and bBlockPlayers False, so only an actor that serializes both True
// (the seven logs and HagridHutRock6, CollideType 3) blocks Harry; its id goes to *solid.
inline bool AuthoredMeshActorBlocks(const wand::Hp1ActorVisual& a){
    return a.collide_actors_serialized&&a.collide_actors&&a.block_players_serialized&&a.block_players;}
inline std::vector<wand::Hp1CharacterActor> AuthoredMeshActors(const std::filesystem::path& root,const std::filesystem::path& map,
    std::set<std::int32_t>* solid=nullptr){
    std::vector<wand::Hp1CharacterActor> out;
    const auto census=wand::inspect_hp1_actor_visuals(map);
    const auto table=wand::inspect_hp1_package_link_table(map);
    if(census.status!=wand::Hp1ProfileStatus::ok||table.status!=wand::Hp1ProfileStatus::ok)return out;
    std::map<std::string,wand::Hp1PackageLinkTable> packages;
    const auto package=[&](const std::string& name)->const wand::Hp1PackageLinkTable*{
        const auto key=AsciiFold(name);
        if(!packages.contains(key))packages.emplace(key,wand::inspect_hp1_package_link_table(root/"System"/(name+".u")));
        const auto& t=packages.at(key);return t.status==wand::Hp1ProfileStatus::ok?&t:nullptr;};
    const auto named=[](const wand::Hp1PackageLinkTable& t,std::string_view cls,std::string_view name)->std::int32_t{
        for(const auto& e:t.exports)if(e.qualified_class_name==cls&&!e.object_path.empty()&&AsciiFold(e.object_path.back())==AsciiFold(std::string(name)))return e.reference;
        return 0;};
    for(const auto& a:census.actors){
        if(!a.location_serialized||(a.hidden_serialized&&a.hidden))continue;
        const auto cls=AsciiFold(a.qualified_class_name);
        std::string mesh_package;std::int32_t mesh=0;
        if(cls=="engine.light"){
            if(!a.mesh_serialized||!a.draw_type_serialized||a.draw_type!=2||!a.hidden_serialized)continue;
            const auto i=std::ranges::find(table.imports,a.mesh_reference,&wand::Hp1PackageImport::reference);
            if(i==table.imports.end()||i->qualified_class_name!="Engine.SkeletalMesh"||i->object_path.size()<2)continue;
            mesh_package=i->object_path.front();
            if(const auto* t=package(mesh_package))mesh=named(*t,"Engine.SkeletalMesh",i->object_path.back());
        }else if(cls.starts_with("hpmodels.")){
            const auto* t=package("HPModels");if(!t)continue;
            const auto type=named(*t,"Core.Class",cls.substr(9));if(!type)continue;
            const auto defaults=wand::inspect_hp1_class_visual_defaults(root/"System/HPModels.u",type);
            // HPMeshActor is the package's own plain Engine.Actor base (the hut's skNorbertEggShake).
            const auto& super=defaults.super_object_path;
            const bool plain=!super.empty()&&(AsciiFold(super.back())=="hpmeshactor"||
                (super.size()>=2&&AsciiFold(super.front())=="engine"&&AsciiFold(super.back())=="actor"));
            if(defaults.status!=wand::Hp1ProfileStatus::ok||!defaults.mesh_serialized||defaults.mesh_reference<=0||!plain||(defaults.draw_type_serialized&&defaults.draw_type!=2)||
               (!a.hidden_serialized&&defaults.hidden_serialized&&defaults.hidden))continue;
            mesh_package="HPModels";mesh=defaults.mesh_reference;
        }else continue;
        if(mesh<=0)continue;
        wand::Hp1CharacterActor m;m.actor_reference=a.actor_reference;m.class_reference=a.class_reference;m.object_name=a.object_name;
        m.qualified_class_name=a.qualified_class_name;m.location_unreal=a.location_unreal;m.rotation_units=a.rotation_units;
        m.draw_scale=a.draw_scale_serialized?a.draw_scale:1.F;m.mesh_package=root/"System"/(mesh_package+".u");m.mesh_package_name=mesh_package;
        m.mesh_reference=mesh;out.push_back(std::move(m));
        if(solid&&AuthoredMeshActorBlocks(a))solid->insert(a.actor_reference);
    }
    return out;
}
// Placed decorations outside HProps that the retail renderer draws, by class.
// On every row: HarryPotter.TransTeachersDesk (Lev2_Inc_A basement; Lev_Tut3 keeps its BSP fit).
// On kMapAuthoredMeshActors rows: DProps (Dursley props reused in Lev3_Troll) and its two exhibits.
inline bool IsAuthoredDecorClass(std::string_view cls,bool mesh_actor_row){
    return cls=="harrypotter.transteachersdesk"||(mesh_actor_row&&(cls.starts_with("dprops.")||cls=="hog1.h202gargoyle"||cls=="tut1.tut1gnomegeneric"));
}
bool LoadChallengeProps(const std::filesystem::path& root,const std::filesystem::path& map,
    const hpvr_hp1_player_start_report& start,float yaw,const std::vector<SceneLight>& lights,
    std::vector<GpuVertex>& vertices,std::vector<std::uint8_t>& pixels,std::uint32_t& layers,
    std::vector<CollisionTriangle>& collision,std::vector<ChallengeProp>& props,
    std::vector<FlameEmitter>& flames,std::vector<GlowEmitter>& glows,bool skip_unloadable=false){
    const auto manifest=wand::build_hp1_character_manifest(root,map,0,{},true);
    if(manifest.status!=wand::Hp1ProfileStatus::ok)return false;
    // Generic-cast maps (Lev2_Inc_A on) skip a prop whose mesh cannot be read
    // instead of rejecting the map; shipped maps keep the strict contract.
    std::set<std::vector<std::string>> unloadable;
    const auto map_name=AsciiFold(map.stem().string());
    const bool castle_props=map_name=="lev_tut3"||map_name=="lev_tut3b"||map_name=="lev2_hogfront"||map_name==hogfront2::kStem;
    const auto* finale_row=FindQuestMapByStem(map.filename().string());
    // HProps.bronzechest and its subclasses open on Alohomora wherever they stand
    // (class default eVulnerableToSpell 1): every row that cooks their contents, not a map list.
    const bool chest_rewards=finale_row&&HasCastleRewards(finale_row->id);
    const bool finale_props=finale_row&&HasFinaleRuntime(finale_row->id);
    broom::LessonMetadata flight;
    if(AsciiFold(map.stem().string())=="lev_tut2"){
        flight=broom::LoadLessonMetadata(root,wand::inspect_hp1_actor_visuals(map));
        if(!flight.valid)return false;
    }
    std::map<std::vector<std::string>,LoadedStaticMesh> meshes;
    std::map<std::vector<std::string>,std::pair<wand::Hp1SkeletalSkin,wand::Hp1Animation>> animations;
    auto ordered=manifest.actors;
    // Authored mesh actors (kMapAuthoredMeshActors) join the props; only the ones that
    // serialize bCollideActors and bBlockPlayers True get prop collision.
    std::set<std::int32_t> mesh_actors,solid_mesh_actors;
    const auto* mesh_row=FindQuestMapByStem(map.filename().string());
    const bool mesh_actor_row=mesh_row&&CooksAuthoredMeshActors(mesh_row->id);
    std::optional<wand::Hp1ActorVisualCensus> decor_census;
    std::optional<wand::Hp1BspTopology> world_bsp;  // RetailSealedProp
    if(mesh_actor_row){
        for(auto& m:AuthoredMeshActors(root,map,&solid_mesh_actors))if(std::ranges::none_of(ordered,[&](const auto& o){return o.actor_reference==m.actor_reference;})){
            mesh_actors.insert(m.actor_reference);ordered.push_back(std::move(m));}
        HPVR_LOGI("[hpvr.quest.challenge.mesh_actors] actors=%zu solid=%zu",mesh_actors.size(),solid_mesh_actors.size());
    }
    std::set<std::int32_t> hidden_locks;  // Lev4_Sneak2 PadLock0/6/8
    for(auto& lock:HiddenPadlocks(ordered,wand::inspect_hp1_actor_visuals(map))){hidden_locks.insert(lock.actor_reference);ordered.push_back(std::move(lock));}
    const auto support_rank=[](const auto& actor){
        const auto cls=AsciiFold(actor.qualified_class_name);
        if(cls.ends_with("table")||cls=="harrypotter.transteachersdesk")return 0;
        if(cls.find("candle")!=std::string::npos||cls.find("book")!=std::string::npos)return 2;
        return 1;
    };
    std::stable_sort(ordered.begin(),ordered.end(),[&](const auto& a,const auto& b){return support_rank(a)<support_rank(b);});
    // kMapAuthoredPropBlocking rows: the placed actors' bBlockPlayers / CollisionRadius / CollisionHeight.
    const auto* blocking_row=FindQuestMapByStem(map.filename().string());
    const bool authored_blocking=blocking_row&&UsesAuthoredPropBlocking(blocking_row->id);
    const auto blocking_census=authored_blocking?wand::inspect_hp1_actor_visuals(map):wand::Hp1ActorVisualCensus{};
    if(authored_blocking&&blocking_census.status!=wand::Hp1ProfileStatus::ok)return false;
    const auto mesh_key=[](const auto& a){
        std::vector<std::string> key{a.mesh_package.string(),std::to_string(a.mesh_reference),a.render_style==2?"masked":"normal"};
        for(const auto& skin:a.skins){
            key.push_back(std::to_string(skin.material_slot));
            key.push_back(skin.package.string());key.push_back(std::to_string(skin.reference));
        }
        return key;
    };
    // Bottleflash's blue mesh: the census actor that draws it (MagicPotionBottle0).
    const wand::Hp1CharacterActor* blue_bottle=nullptr;
    struct BlueDummy {std::size_t prop=0;std::array<float,3> origin{};authored_pose::MeshPose pose;float scale=1;};
    std::vector<BlueDummy> blue_dummies;
    if(finale_props)for(const auto& a:manifest.actors)if(AsciiFold(a.mesh_object_path).ends_with(finale::kPotionBlueMeshName)){blue_bottle=&a;break;}
    for(const auto& a:ordered){
        const auto cls=AsciiFold(a.qualified_class_name);
        const bool savebook=cls=="harrypotter.savepoint";
        const bool chest=chest_rewards&&chest::IsChest(cls);
        const bool teachers_desk=AsciiFold(map.stem().string())=="lev_tut3"&&cls=="harrypotter.transteachersdesk";
        const bool troll_club=cls=="hub3.bathroomclub";  // HProps.TrollClubMesh, levitated by BathroomRon
        const bool mesh_actor=mesh_actors.contains(a.actor_reference);
        const bool finale_prop=finale_props&&finale::IsFinalePropClass(cls);  // potion bottles, Hub5 columns and gargoyles
        const bool decor=!teachers_desk&&!mesh_actor&&IsAuthoredDecorClass(cls,mesh_actor_row);
        if((!cls.starts_with("hprops.")&&!savebook&&!teachers_desk&&!troll_club&&!mesh_actor&&!decor&&!finale_prop)||cls.ends_with("bean")||cls=="hprops.star"||
           cls.starts_with("hprops.wc"))continue;
        auto key=mesh_key(a);
        const std::string_view decor_pose=!decor?"":cls=="hog1.h202gargoyle"?"red":cls=="tut1.tut1gnomegeneric"?"downbreath":"";
        if(!decor_pose.empty())key.emplace_back(decor_pose);
        if(unloadable.contains(key))continue;
        if(!meshes.contains(key)){
            LoadedStaticMesh mesh;if(!LoadStaticMesh(a.mesh_package.string(),a.mesh_reference,layers,&mesh)||!ApplyMaskedPropStyle(a,mesh)){
                if(!skip_unloadable)return false;
                HPVR_LOGI("[hpvr.quest.fixtures.mesh] status=SKIPPED class=%s actor=%d mesh=%s:%d",cls.c_str(),a.actor_reference,
                    a.mesh_package.filename().string().c_str(),a.mesh_reference);
                unloadable.insert(key);continue;
            }
            if(chest||(castle_props&&cls=="hprops.knight"))
                if(!PoseStaticMesh(a.mesh_package,a.mesh_reference,chest?"start":"idle",mesh))return false;
            if(!decor_pose.empty()&&!PoseStaticMesh(a.mesh_package,a.mesh_reference,decor_pose,mesh))
                HPVR_LOGI("[hpvr.quest.fixtures.mesh] status=POSE_SKIPPED class=%s pose=%s",cls.c_str(),std::string(decor_pose).c_str());
            for(const auto& skin:a.skins){
                if(skin.material_slot>=mesh.report.texture_layer_count)return false;
                const bool masked=std::ranges::any_of(mesh.vertices,[&](const auto& v){
                    return v.texture_layer==skin.material_slot&&(v.polygon_flags&2U)!=0;
                });
                const auto texture=wand::load_hp1_p8_texture(skin.package,skin.reference,masked);
                if(texture.status!=wand::Hp1ProfileStatus::ok||texture.mips.empty())return false;
                const auto& mip=texture.mips.front();
                constexpr std::size_t size=HPVR_HP1_SKELETAL_TEXTURE_SIZE;
                for(std::size_t y=0;y<size;++y)for(std::size_t x=0;x<size;++x){
                    const auto source=((y*mip.height/size)*mip.width+x*mip.width/size)*4;
                    const auto target=(skin.material_slot*size*size+y*size+x)*4;
                    std::copy_n(texture.rgba8.begin()+source,4,mesh.textures.begin()+target);
                }
            }
            // Budgeted maps share pixel-identical prop layers.
            if(const auto* prop_map=FindQuestMapByStem(map.filename().string());prop_map&&SceneTextureLayerBudget(prop_map->id)){
                if(!SharePixelIdenticalLayers(mesh,pixels,layers))return false;meshes.emplace(key,std::move(mesh));
            // Sneak previews share pixel-identical prop layers: Lev4_Sneak2 would
            // otherwise leave too few of the 256 layers for the frontend. Shipped maps are unchanged.
            }else if(const auto* sneak_row=FindQuestMapByStem(map.string());sneak_row&&IsSneakQuestMap(sneak_row->id)){
                constexpr std::size_t layer_bytes=std::size_t(HPVR_HP1_SKELETAL_TEXTURE_SIZE)*HPVR_HP1_SKELETAL_TEXTURE_SIZE*4;
                if(mesh.textures.size()!=layer_bytes*mesh.report.texture_layer_count)return false;
                std::vector<std::uint32_t> remap(mesh.report.texture_layer_count);
                for(std::uint32_t layer=0;layer<mesh.report.texture_layer_count;++layer){
                    const auto source=mesh.textures.begin()+std::ptrdiff_t(layer*layer_bytes);
                    std::uint32_t shared=0;
                    for(;shared<layers;++shared)
                        if(std::equal(source,source+std::ptrdiff_t(layer_bytes),pixels.begin()+std::ptrdiff_t(shared*layer_bytes)))break;
                    if(shared==layers){
                        if(layers>=kMaximumCombinedTextureLayers)return false;
                        pixels.insert(pixels.end(),source,source+std::ptrdiff_t(layer_bytes));++layers;
                    }
                    remap[layer]=shared;
                }
                for(auto& v:mesh.vertices)v.texture_layer=remap.at(v.texture_layer);
                mesh.layer_base=0;meshes.emplace(key,std::move(mesh));
            }else{
            if(layers+mesh.report.texture_layer_count>kMaximumCombinedTextureLayers)return false;
            pixels.insert(pixels.end(),mesh.textures.begin(),mesh.textures.end());
            layers+=mesh.report.texture_layer_count;meshes.emplace(key,std::move(mesh));
            }
        }
        const auto& mesh=meshes.at(key);
        auto origin=RotateYaw({a.location_unreal.y*kMetersPerUnrealUnit-start.position_m[0],
            a.location_unreal.z*kMetersPerUnrealUnit-start.position_m[1],
            -a.location_unreal.x*kMetersPerUnrealUnit-start.position_m[2]},yaw);
        const bool chandelier=cls.find("chandalier")!=std::string::npos;
        const auto hoop=std::ranges::find_if(flight.hoops,[&](const auto& h){return h.id==a.actor_reference;});
        const bool flying_hoop=hoop!=flight.hoops.end();
        const float draw_scale=flying_hoop?hoop->play_scale:a.draw_scale;
        // Every placed prop: Mesh.Origin on Location and the whole authored
        // rotation (quest_authored_pose.h). Only what retail lets fall is dropped to
        // the floor: the levitated blocks and the PHYS_Falling bush. Flitwick's lesson
        // desk needs no fitting: he stands on HogBigBook0, whose top meets his feet.
        const auto& frame=mesh.frame;
        const auto pose=authored_pose::MakeMeshPose(yaw,a.rotation_units,frame.rotation);
        const float bottom=(mesh.report.bounds_min_m[1]-frame.pivot[1])*frame.scale[1]*draw_scale;
        float ground=0;
        const bool grounded=(cls=="hprops.wingardiumblock"||cls=="hprops.dragonbushhalfway"||chest)&&
            FindPropGroundBelow(collision,origin,&ground);
        if(grounded&&!chest)origin[1]=ground-bottom;
        if(const auto drop=PickupBottomUnits(cls))origin[1]-=*drop*kMetersPerUnrealUnit+bottom;
        // Separate the original zero-thickness chest bottom from the floor.
        if(chest&&grounded)origin[1]=std::max(origin[1],ground+.012F-bottom);
        const auto transform=[&](const std::array<float,3>& p){
            return AddVector(origin,pose.Rotate(frame.Place(p,draw_scale)));};
        ChallengeProp prop;prop.reference=a.actor_reference;prop.name=hidden_locks.contains(a.actor_reference)?std::string(kHiddenPadlock):cls;
        prop.breakable=cls.starts_with("hprops.flipendovase");
        prop.cauldron=cls=="hprops.bronzecauldron";prop.savebook=savebook;
        prop.spell_target=prop.breakable||prop.cauldron||chest;
        prop.first=static_cast<std::uint32_t>(vertices.size());
        prop.minimum={10000,10000,10000};prop.maximum={-10000,-10000,-10000};
        for(const auto& v:mesh.vertices){
            const auto p=transform({v.position_m[0],v.position_m[1],v.position_m[2]});
            for(unsigned axis=0;axis<3;++axis){prop.minimum[axis]=std::min(prop.minimum[axis],p[axis]);prop.maximum[axis]=std::max(prop.maximum[axis],p[axis]);}
            vertices.push_back({{p[0],p[1],p[2]},{v.texture_uv[0],v.texture_uv[1]},{0,0},
                mesh.layer_base+v.texture_layer,v.polygon_flags,0,PackAuthoredLighting(p,lights)});
        }
        prop.count=static_cast<std::uint32_t>(vertices.size())-prop.first;
        if(prop.spell_target){  // sealed in solid BSP: retail cannot target it
            if(!world_bsp)world_bsp=wand::load_hp1_bsp_topology(map);
            const float half=.5F*std::min(prop.maximum[0]-prop.minimum[0],prop.maximum[2]-prop.minimum[2])/kMetersPerUnrealUnit;
            if(world_bsp->status==wand::Hp1ProfileStatus::ok&&RetailSealedProp(*world_bsp,a.location_unreal,half)){
                prop.spell_target=false;
                HPVR_LOGI("[hpvr.quest.fixtures.sealed] class=%s actor=%d reason=RETAIL_SOLID_SPACE",cls.c_str(),a.actor_reference);
            }
        }
        bool decor_solid=false;  // the placed decoration's own bBlockPlayers
        if(decor){
            if(!decor_census)decor_census=wand::inspect_hp1_actor_visuals(map);
            const auto placed=std::ranges::find(decor_census->actors,a.actor_reference,&wand::Hp1ActorVisual::actor_reference);
            decor_solid=placed!=decor_census->actors.end()&&AuthoredPropBlocker(*placed).has_value();
        }
        if(!chandelier&&!prop.breakable&&!savebook&&!flying_hoop&&cls!="hprops.padlock"&&cls!="hprops.wingardiumblock"&&(!decor||decor_solid)&&(!mesh_actor||solid_mesh_actors.contains(a.actor_reference))&&
           !finale_prop&&/*live blockers*/
           !dungeon::IngredientForClass(cls)&&  // touch pickups, gone once collected
           !(flight.valid&&cls=="hprops.rememberallbroom")){
            const bool foliage=!authored_blocking&&blocking_row&&UsesFoliageCylinders(blocking_row->id)&&IsFoliagePropClass(cls);
            if(foliage&&!decor_census)decor_census=wand::inspect_hp1_actor_visuals(map);
            const auto& placed_census=foliage?*decor_census:blocking_census;
            if(authored_blocking||foliage){ // retail Actor collision: a bBlockPlayers cylinder or nothing
                const auto placed=std::ranges::find(placed_census.actors,a.actor_reference,&wand::Hp1ActorVisual::actor_reference);
                if(placed==placed_census.actors.end()){
                    if(!foliage)return false;  // one uncensused plant: no cylinder, the map still loads
                    HPVR_LOGI("[hpvr.quest.fixtures.foliage] status=NO_CENSUS class=%s actor=%d",cls.c_str(),a.actor_reference);
                }else if(const auto blocker=AuthoredPropBlocker(*placed)){
                    const auto center=ActorLocalPosition(*placed,start,yaw);
                    if(!AppendBlockAllCylinder(center,blocker->radius*kMetersPerUnrealUnit,blocker->height*kMetersPerUnrealUnit,collision))return false;
                }
            }else{
            std::vector<GpuVertex> solid(vertices.begin()+prop.first,vertices.begin()+prop.first+prop.count);
            auto extra=BuildCollisionTriangles(solid,prop.count);collision.insert(collision.end(),extra.begin(),extra.end());
            }
        }
        if(prop.cauldron||chest){
            if(!animations.contains(key)){
                auto skin=wand::load_hp1_skeletal_skin(a.mesh_package,a.mesh_reference);
                if(skin.status!=wand::Hp1ProfileStatus::ok)return false;
                auto animation=wand::load_hp1_animation(a.mesh_package,skin.census.animation_reference);
                if(animation.status!=wand::Hp1ProfileStatus::ok)return false;
                animations.emplace(key,std::make_pair(std::move(skin),std::move(animation)));
            }
            const auto& [skin,animation]=animations.at(key);
            for(const bool settled:{false,true}){
                const auto found=std::ranges::find_if(animation.sequences,[&](const auto& sequence){
                    return AsciiFold(sequence.name)==(chest?(settled?"end":"open"):(settled?"tipped":"tipover"));});
                if(found==animation.sequences.end())return false;
                const auto sequence=static_cast<std::size_t>(found-animation.sequences.begin());
                if(sequence>=animation.moves.size()||found->frame_count<=0||found->frame_count>256)return false;
                const float duration=animation.moves[sequence].track_time;
                if(!std::isfinite(duration)||duration<=0)return false;
                auto& first=settled?prop.settled_first:prop.animation_first;
                auto& frames=settled?prop.settled_frames:prop.animation_frames;
                auto& seconds=settled?prop.settled_duration:prop.animation_duration;
                first=static_cast<std::uint32_t>(vertices.size());frames=static_cast<unsigned>(found->frame_count);seconds=duration;
                for(unsigned frame=0;frame<frames;++frame){
                    const float elapsed=duration*float(frame)/float(settled?frames:std::max(1U,frames-1));
                    const auto pose=wand::sample_hp1_skeletal_animation(skin,animation,sequence,elapsed,settled,false);
                    if(pose.status!=wand::Hp1ProfileStatus::ok)return false;
                    for(const auto& v:mesh.vertices){
                        if(v.point_index>=pose.points.size())return false;
                        const auto& point=pose.points[v.point_index];
                        const auto p=transform({point.y*kMetersPerUnrealUnit,point.z*kMetersPerUnrealUnit,point.x*kMetersPerUnrealUnit});
                        vertices.push_back({{p[0],p[1],p[2]},{v.texture_uv[0],v.texture_uv[1]},{0,0},
                            mesh.layer_base+v.texture_layer,v.polygon_flags,0,PackAuthoredLighting(p,lights)});
                    }
                }
            }
        }
        if(prop.breakable){
            const std::int32_t reference=cls=="hprops.flipendovasebronze"?985:
                cls=="hprops.flipendovasegreen"?1007:cls=="hprops.flipendovaseming"?1010:0;
            if(!reference)return false;
            const auto package=root/"System/HProps.u";
            const std::vector<std::string> broken_key{package.string(),std::to_string(reference)};
            if(!meshes.contains(broken_key)){
                LoadedStaticMesh broken;
                if(!LoadStaticMesh(package.string(),reference,layers,&broken)||layers+broken.report.texture_layer_count>kMaximumCombinedTextureLayers)return false;
                pixels.insert(pixels.end(),broken.textures.begin(),broken.textures.end());
                layers+=broken.report.texture_layer_count;meshes.emplace(broken_key,std::move(broken));
            }
            const auto& broken=meshes.at(broken_key);
            // generateobject() spawns it on the vase's Location, turned by 32000 (same bounds as the whole vase).
            const auto broken_pose=authored_pose::MakeMeshPose(yaw,{a.rotation_units[0],a.rotation_units[1]+32000,a.rotation_units[2]});
            prop.broken_first=static_cast<std::uint32_t>(vertices.size());prop.broken_count=static_cast<std::uint32_t>(broken.vertices.size());
            for(const auto& v:broken.vertices){
                const auto p=AddVector(origin,broken_pose.Rotate(broken.frame.Place({v.position_m[0],v.position_m[1],v.position_m[2]},a.draw_scale)));
                vertices.push_back({{p[0],p[1],p[2]},{v.texture_uv[0],v.texture_uv[1]},{0,0},
                    broken.layer_base+v.texture_layer,v.polygon_flags,0,PackAuthoredLighting(p,lights)});
            }
        }
        if(finale_prop&&cls=="hub5.hub5gargoyle"){  // Broke2, then Broke3 after two hits
            const auto package=root/"System/HProps.u";
            std::array<const LoadedStaticMesh*,2> stages{};
            for(int stage=0;stage<2;++stage){
                const auto name=AsciiFold(finale::GargoyleMesh(stage+1));
                const std::vector<std::string> broken_key{package.string(),name};
                if(!meshes.contains(broken_key)){
                    const auto table=wand::inspect_hp1_package_link_table(package);
                    const auto entry=std::ranges::find_if(table.exports,[&](const auto& e){return !e.object_path.empty()&&
                        AsciiFold(e.object_path.back())==name&&AsciiFold(e.qualified_class_name).ends_with("mesh");});
                    LoadedStaticMesh broken;
                    if(table.status!=wand::Hp1ProfileStatus::ok||entry==table.exports.end()||
                       !LoadStaticMesh(package.string(),entry->reference,layers,&broken)||
                       layers+broken.report.texture_layer_count>kMaximumCombinedTextureLayers)return false;
                    pixels.insert(pixels.end(),broken.textures.begin(),broken.textures.end());
                    layers+=broken.report.texture_layer_count;meshes.emplace(broken_key,std::move(broken));
                }
                stages[static_cast<std::size_t>(stage)]=&meshes.at(broken_key);
            }
            const std::size_t half=std::max(stages[0]->vertices.size(),stages[1]->vertices.size());
            prop.broken_first=static_cast<std::uint32_t>(vertices.size());prop.broken_count=static_cast<std::uint32_t>(half*2);
            for(const auto* broken:stages)for(std::size_t i=0;i<half;++i){
                const auto& v=broken->vertices[std::min(i,broken->vertices.size()-1)]; // padding collapses to one point
                const auto p=AddVector(origin,pose.Rotate(broken->frame.Place({v.position_m[0],v.position_m[1],v.position_m[2]},draw_scale)));  // its own Mesh.Origin
                vertices.push_back({{p[0],p[1],p[2]},{v.texture_uv[0],v.texture_uv[1]},{0,0},
                    broken->layer_base+v.texture_layer,v.polygon_flags,0,PackAuthoredLighting(p,lights)});
            }
        }
        if(finale_prop&&blue_bottle&&cls==finale::kDummyPotionBottleClass&&mesh_key(*blue_bottle)!=key)
            blue_dummies.push_back({props.size(),origin,pose,draw_scale});
        props.push_back(prop);
        if(cls=="hprops.singlecandlestick"||cls=="hprops.threearmfloorcandlestick"||cls=="hprops.plaincandle"){
            const bool three=cls=="hprops.threearmfloorcandlestick";
            for(unsigned wick=0;wick<(three?3U:1U);++wick){
                float high=-1000,min_x=1000,max_x=-1000,min_z=1000,max_z=-1000;
                for(const auto& v:mesh.vertices){
                    const unsigned group=v.position_m[0]<-.12F?0U:v.position_m[0]>.12F?2U:1U;
                    if(!three||group==wick)high=std::max(high,v.position_m[1]);
                }
                for(const auto& v:mesh.vertices){
                    const unsigned group=v.position_m[0]<-.12F?0U:v.position_m[0]>.12F?2U:1U;
                    if((three&&group!=wick)||v.position_m[1]<high-(mesh.report.bounds_max_m[1]-mesh.report.bounds_min_m[1])*.12F)continue;
                    min_x=std::min(min_x,v.position_m[0]);max_x=std::max(max_x,v.position_m[0]);
                    min_z=std::min(min_z,v.position_m[2]);max_z=std::max(max_z,v.position_m[2]);
                }
                if(high>-100)flames.push_back({transform({(min_x+max_x)*.5F,high,(min_z+max_z)*.5F}),float(a.actor_reference%71)+wick,.32F});
            }
        }else if(chandelier){
            const auto wicks=fixtures::ChandelierWickPositions(mesh.vertices);
            for(std::size_t wick=0;wick<wicks.size();++wick)
                flames.push_back({transform(wicks[wick]),float(a.actor_reference%71)+float(wick),.32F});
            glows.push_back({origin,.45F*a.draw_scale,.35F,float(a.actor_reference%41)});
        }
    }
    // BathroomTroll spawns its BaseToiletObjects (TrollThrowPipe, Toilet,
    // Sink, Stone, Wood: HProps class meshes, DrawScale 1) and the map places
    // none of them except the 0.8-scale sink row. Cook each mesh once, baked
    // at BathroomClub0 (washroom lighting), as a hidden prop the throwable
    // pass re-poses (troll::kThrowMeshReference + ThrowKind). No collision.
    if(const auto* throw_map=FindQuestMapByStem(map.filename().string());throw_map&&HasTrollChase(throw_map->id)){
        const auto club=std::ranges::find_if(manifest.actors,[](const auto& a){return AsciiFold(a.qualified_class_name)=="hub3.bathroomclub";});
        const auto package=root/"System/HProps.u";
        const auto table=wand::inspect_hp1_package_link_table(package);
        if(club==manifest.actors.end()||table.status!=wand::Hp1ProfileStatus::ok)return false;
        const auto origin=RotateYaw({club->location_unreal.y*kMetersPerUnrealUnit-start.position_m[0],
            club->location_unreal.z*kMetersPerUnrealUnit-start.position_m[1],-club->location_unreal.x*kMetersPerUnrealUnit-start.position_m[2]},yaw);
        for(std::size_t kind=0;kind<troll::kThrowMeshes.size();++kind){
            const auto exported=std::ranges::find_if(table.exports,[&](const auto& e){
                return !e.object_path.empty()&&AsciiFold(e.object_path.back())==troll::kThrowMeshes[kind]&&AsciiFold(e.qualified_class_name).ends_with("mesh");});
            LoadedStaticMesh mesh;
            if(exported==table.exports.end()||!LoadStaticMesh(package.string(),exported->reference,layers,&mesh)||
               layers+mesh.report.texture_layer_count>kMaximumCombinedTextureLayers)return false;
            pixels.insert(pixels.end(),mesh.textures.begin(),mesh.textures.end());layers+=mesh.report.texture_layer_count;
            ChallengeProp prop;prop.reference=troll::kThrowMeshReference+static_cast<std::int32_t>(kind);
            prop.name=std::string(troll::kThrowSpecs[kind].class_name);
            const auto pose=authored_pose::MakeMeshPose(yaw,{0,0,0},mesh.frame.rotation);  // Rotation 0; the draw turns it
            prop.first=static_cast<std::uint32_t>(vertices.size());
            prop.minimum={10000,10000,10000};prop.maximum={-10000,-10000,-10000};
            for(const auto& v:mesh.vertices){
                const auto p=AddVector(origin,pose.Rotate(mesh.frame.Place({v.position_m[0],v.position_m[1],v.position_m[2]},1)));
                for(unsigned axis=0;axis<3;++axis){prop.minimum[axis]=std::min(prop.minimum[axis],p[axis]);prop.maximum[axis]=std::max(prop.maximum[axis],p[axis]);}
                vertices.push_back({{p[0],p[1],p[2]},{v.texture_uv[0],v.texture_uv[1]},{0,0},
                    mesh.layer_base+v.texture_layer,v.polygon_flags,0,PackAuthoredLighting(p,lights)});
            }
            prop.count=static_cast<std::uint32_t>(vertices.size())-prop.first;
            props.push_back(prop);
        }
    }
    // HPBase.SpawnThingy with an HProps SpawnClass that is no pickup (Lev5_Final
    // SpawnThingy1, the Sorcerer's Stone): cooked at the spawner, drawn from its Trigger until the
    // DestroyTrigger that names its SpawnTag (FinaleScene::prop_spawners). No collision.
    if(finale_props)for(const auto& a:wand::inspect_hp1_actor_visuals(map).actors){
        const auto spawn=FinalePropSpawnClass(a);if(spawn.empty())continue;
        const auto package=root/"System/HProps.u";
        const auto table=wand::inspect_hp1_package_link_table(package);
        const auto exported=std::ranges::find_if(table.exports,[&](const auto& e){return !e.object_path.empty()&&
            AsciiFold(e.object_path.back())==spawn+"mesh"&&AsciiFold(e.qualified_class_name).ends_with("mesh");});
        LoadedStaticMesh mesh;
        if(table.status!=wand::Hp1ProfileStatus::ok||exported==table.exports.end()||!LoadStaticMesh(package.string(),exported->reference,layers,&mesh)||
           layers+mesh.report.texture_layer_count>kMaximumCombinedTextureLayers)return false;
        pixels.insert(pixels.end(),mesh.textures.begin(),mesh.textures.end());layers+=mesh.report.texture_layer_count;
        ChallengeProp prop;prop.reference=a.actor_reference;prop.name="hprops."+spawn;
        prop.first=static_cast<std::uint32_t>(vertices.size());
        prop.minimum={10000,10000,10000};prop.maximum={-10000,-10000,-10000};
        const auto origin=ActorLocalPosition(a,start,yaw);
        const auto pose=authored_pose::MakeMeshPose(yaw,a.rotation_units,mesh.frame.rotation);
        for(const auto& v:mesh.vertices){
            const auto p=AddVector(origin,pose.Rotate(mesh.frame.Place({v.position_m[0],v.position_m[1],v.position_m[2]},1)));
            for(unsigned axis=0;axis<3;++axis){prop.minimum[axis]=std::min(prop.minimum[axis],p[axis]);prop.maximum[axis]=std::max(prop.maximum[axis],p[axis]);}
            vertices.push_back({{p[0],p[1],p[2]},{v.texture_uv[0],v.texture_uv[1]},{0,0},
                mesh.layer_base+v.texture_layer,v.polygon_flags,0,PackAuthoredLighting(p,lights)});
        }
        prop.count=static_cast<std::uint32_t>(vertices.size())-prop.first;
        props.push_back(prop);
    }
    // Each dummy bottle gets the blue mesh as its alternate range
    // (broken_first/broken_count; dummies are not breakable, so the generic
    // draw keeps the authored colour until the finale scene selects it).
    if(blue_bottle&&!blue_dummies.empty())if(const auto blue=meshes.find(mesh_key(*blue_bottle));blue!=meshes.end())
        for(const auto& d:blue_dummies){
            auto& prop=props[d.prop];
            prop.broken_first=static_cast<std::uint32_t>(vertices.size());prop.broken_count=static_cast<std::uint32_t>(blue->second.vertices.size());
            for(const auto& v:blue->second.vertices){
                const auto p=AddVector(d.origin,d.pose.Rotate(blue->second.frame.Place({v.position_m[0],v.position_m[1],v.position_m[2]},d.scale)));
                vertices.push_back({{p[0],p[1],p[2]},{v.texture_uv[0],v.texture_uv[1]},{0,0},
                    blue->second.layer_base+v.texture_layer,v.polygon_flags,0,PackAuthoredLighting(p,lights)});
            }
        }
    HPVR_LOGI("[hpvr.quest.challenge.props] actors=%zu meshes=%zu",props.size(),meshes.size());
    // Lev2_Quid1 places no HProps (its QuidGoal posts are skeletal cast).
    const auto* prop_map=FindQuestMapByStem(map.filename().string());
    return !props.empty()||(prop_map&&HasQuidditchMatch(prop_map->id));
}
bool LoadChallengeStars(const std::filesystem::path& root,const std::filesystem::path& map,
    const hpvr_hp1_player_start_report& start,float yaw,
    std::vector<GpuVertex>& vertices,std::vector<std::uint8_t>& pixels,std::uint32_t& layers,std::vector<BeanDraw>& pickups,unsigned expected_stars=8){
    const auto manifest=wand::build_hp1_character_manifest(root,map,0,{},true);
    if(manifest.status!=wand::Hp1ProfileStatus::ok)return false;
    LoadedStaticMesh mesh;bool loaded=false;unsigned stars=0;
    for(const auto& a:manifest.actors)if(AsciiFold(a.qualified_class_name)=="hprops.star"){
        if(!loaded){if(!LoadStaticMesh(a.mesh_package.string(),a.mesh_reference,layers,&mesh))return false;
            if(layers+mesh.report.texture_layer_count>kMaximumCombinedTextureLayers)return false;
            pixels.insert(pixels.end(),mesh.textures.begin(),mesh.textures.end());layers+=mesh.report.texture_layer_count;loaded=true;}
        const auto origin=RotateYaw({a.location_unreal.y*kMetersPerUnrealUnit-start.position_m[0],a.location_unreal.z*kMetersPerUnrealUnit-start.position_m[1],
            -a.location_unreal.x*kMetersPerUnrealUnit-start.position_m[2]},yaw);
        BeanDraw star{a.actor_reference,static_cast<std::uint32_t>(vertices.size()),static_cast<std::uint32_t>(mesh.vertices.size()),origin,3};
        for(const auto& v:mesh.vertices)vertices.push_back({{v.position_m[0]*a.draw_scale,v.position_m[1]*a.draw_scale,v.position_m[2]*a.draw_scale},
            {v.texture_uv[0],v.texture_uv[1]},{0,0},mesh.layer_base+v.texture_layer,v.polygon_flags,0,0xffffff});
        pickups.push_back(star);++stars;
    }
    HPVR_LOGI("[hpvr.quest.challenge.stars] count=%u",stars);return stars==expected_stars;
}
// expected_scenes comes from the campaign row; 0 accepts the census count.
// travel_triggers adds touch zones for the travel Trigger subclasses
// (TriggerChangeLevel, TriggerReportCard, TriggerGotoStoryBook) whose authored
// bCollideActors leaves them touchable (shared-exit maps only).
bool LoadChallengeMetadata(const wand::Hp1ActorVisualCensus& census,
    const hpvr_hp1_player_start_report& start,float yaw,ChallengeRuntime& challenge,unsigned expected_scenes=15,
    bool hogwarts_return=false,bool travel_triggers=false,bool retail_dispatcher_delays=false){
    if(!challenge.graph.Load(census,retail_dispatcher_delays))return false;
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if(cls=="hpbase.cutscene"){
            IntroCutscene scene;
            if(!LoadIntroCutscene(census,start,yaw,&scene,a.object_name,false))return false;
            scene.playing=false;challenge.scenes.emplace(a.actor_reference,std::move(scene));
        }
        const bool spell=cls=="hpbase.spelltrigger";
        const bool travel=travel_triggers&&(cls=="hpbase.triggerchangelevel"||cls=="hpmenu.triggerreportcard"||cls=="harrypotter.triggergotostorybook")&&
            std::ranges::none_of(a.serialized_properties,[](const auto& p){
                return p.boolean_value_serialized&&!p.boolean_value&&AsciiFold(p.name)=="bcollideactors";});
        if(spell||cls=="engine.trigger"||cls=="harrypotter.savepoint"||cls=="hpbase.starstrigger"||cls=="hpbase.cutscene"||travel){
            const bool checkpoint=cls=="harrypotter.savepoint";
            const float radius=a.collision_radius_serialized?a.collision_radius*kMetersPerUnrealUnit:
                checkpoint?.6F:cls=="hpbase.cutscene"?.8F:spell?.64F:.8F;
            if(radius<=0&&!spell)continue;
            challenge.spatial.push_back({a.actor_reference,cls,AsciiFold(a.tag),AsciiFold(a.event),ActorLocalPosition(a,start,yaw),std::max(radius,.05F),
                a.collision_height_serialized?a.collision_height*kMetersPerUnrealUnit:checkpoint?.6F:.8F,spell,false,checkpoint,1,false,"spellflip",{}});
            auto& zone=challenge.spatial.back();
            bool spell_name_serialized=false,box=false;float width=0;
            for(const auto& property:a.serialized_properties){
                const auto name=AsciiFold(property.name);
                if(name=="spellname"&&property.text_value_serialized){zone.spell_name=AsciiFold(property.text_value);spell_name_serialized=true;}
                if(name=="classproximitytype"&&property.object_reference_serialized&&!property.object_path.empty())
                    zone.proximity_class=AsciiFold(property.object_path.back());
                if(name=="collidetype"&&property.value.size()==1)box=property.value[0]==2;
                if(name=="collisionwidth"&&property.value.size()==4){
                    float value=0;std::memcpy(&value,property.value.data(),4);
                    if(std::isfinite(value)&&value>0&&value<10000)width=value*kMetersPerUnrealUnit;
                }
                // spellTrigger.SelectSpell: a zone authored only with the
                // eSpellType enum (map 4's padlock, Lev2_Inc_A's Incendio pot)
                // accepts that spell on every map. An explicit spellName wins.
                if(!spell_name_serialized&&name=="evulnerabletospell"&&property.value.size()==1)
                    if(const auto spell=SpellClassForVulnerability(property.value[0]);!spell.empty())zone.spell_name=spell;
                // spellTrigger.BeginPlay derives spellName from the enum on every map;
                // SPELL_Lumos (4) -> 'spelllumas'. Every other value is resolved above.
                if(spell&&name=="evulnerabletospell"&&property.value.size()==1&&lumos::IsLumosVulnerability(property.value[0]))
                    zone.spell_name=std::string(lumos::kSpellClass);
            }
            // Released maps keep their tuned cylinders; the Peeves arena needs
            // the authored thin box or its doors seal before Harry enters.
            if(hogwarts_return&&box&&width>0){
                zone.box=true;zone.width=width;zone.yaw=a.rotation_units[1]*kTau/65536-yaw;
            }
            if(hogwarts_return&&zone.proximity_class=="basechar"){
                if(!a.collision_radius_serialized)zone.radius=.4F;
                if(!a.collision_height_serialized)zone.height=.4F;
            }
        }
        const auto object=AsciiFold(a.object_name);
        constexpr std::array<const char*,4> route{"hpath_a0","basestation0","hpath_b0","basestation3"};
        for(unsigned i=0;i<route.size();++i)if(object==route[i])challenge.barrel_route[i]=ActorLocalPosition(a,start,yaw);
    }
    HPVR_LOGI("[hpvr.quest.challenge.graph] scenes=%zu spatial=%zu",challenge.scenes.size(),challenge.spatial.size());
    return expected_scenes==0||challenge.scenes.size()==expected_scenes;
}

