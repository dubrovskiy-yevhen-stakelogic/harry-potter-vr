// Lev5_Final and Snapes_Office scene glue. The controllers live in
// src/quest (hpvr/quest_final_runtime.h) and work in owned-map Unreal units;
// this file converts to the scene's local metres and routes map events.
// Include it inside hpvr::quest's anonymous namespace after the core scene
// helpers (ActorLocalPosition, RotateYaw, AsciiFold, MapEventGraph).

// Harry spell target bound to a census actor (bottle, mirror or column).
struct FinaleTarget {std::int32_t reference=0;finale::HarryTarget kind=finale::HarryTarget::None;unsigned index=0;};

inline constexpr std::size_t kFinaleSpriteBolts=64; // two sprites each in the candle batch

struct FinaleScene {
    finale::FinaleRuntime runtime;
    hpvr_hp1_player_start_report start{};
    float yaw=0;
    bool active=false;
    std::uint32_t frames=0;
    std::vector<finale::BlockBox> block_boxes;    // VoldGridMover brush bounds, level.flip_blocks order
    // runtime bindings (BindFinaleActors)
    std::vector<FinaleTarget> targets;
    std::map<std::string,std::int32_t> tag_refs;  // folded Tag -> first census actor
    std::vector<int> block_doors;                 // level.flip_blocks -> DoorDraw index (-1 unbound)
    std::int32_t boss_ref=0,flip_ref=0,potion_ref=0,encounter_ref=0;
    finale::FinaleFrame pending;                  // spell hits and actor triggers of this frame
    std::array<float,3> last_body{};
    bool has_body=false;
    // SpecialEvent DamageInstigator (PotionsFireDamageSpecial, Damage 200): the
    // fire walls (Trigger7/8) and KillHarry (Trigger14) call Harry.TakeDamage.
    std::map<std::int32_t,unsigned> damage_events;
    unsigned pending_damage=0;                    // applied once no cutscene plays
    // A wrong bottle (PotionLose): 1 = waiting for CutScene10, 2 = it played.
    // Harry dies when it ends even if KillHarry's touch never registers.
    std::uint8_t potion_lost_stage=0;
    float potion_lost_wait=0;
    float drink_clock=-1;bool drink_lost=false;std::uint32_t drink_seed=1;  // *PotionBottle.DrinkingPotion
    // draw/collision bindings: census gargoyles, the Mirror mover and
    // the live blocker set (columns standing, gargoyles alive) last rebuilt.
    std::map<std::int32_t,unsigned> gargoyle_refs;
    RigidClip column_teeter,column_fall; // Column PlayAnim('teeter'/'fall')
    // Scenery a SpawnThingy creates: folded spawner Tag -> prop reference and SpawnTag,
    // DestroyTrigger Tag -> victim tag, and the props alive now (never saved: one cutscene owns them).
    struct PropSpawner {std::int32_t reference=0;std::string spawn_tag;};
    std::map<std::string,PropSpawner> prop_spawners;std::map<std::string,std::string> prop_destroyers;
    std::set<std::int32_t> live_props;float prop_clock=0;
    int mirror_door=-1,mirror_base_yaw=0;
    std::uint64_t blocker_signature=~0ULL;
};

std::array<float,3> FinaleToLocal(const finale::Vec3& u,const hpvr_hp1_player_start_report& start,float yaw){
    const std::array<float,3> package{u[1]*kMetersPerUnrealUnit,u[2]*kMetersPerUnrealUnit,-u[0]*kMetersPerUnrealUnit};
    return RotateYaw({package[0]-start.position_m[0],package[1]-start.position_m[1],package[2]-start.position_m[2]},yaw);
}
finale::Vec3 FinaleToUnreal(const std::array<float,3>& local,const hpvr_hp1_player_start_report& start,float yaw){
    const auto unrotated=RotateYaw(local,-yaw);
    const std::array<float,3> package{unrotated[0]+start.position_m[0],unrotated[1]+start.position_m[1],unrotated[2]+start.position_m[2]};
    return {-package[2]/kMetersPerUnrealUnit,package[0]/kMetersPerUnrealUnit,package[1]/kMetersPerUnrealUnit};
}
finale::Vec3 FinaleDirectionToUnreal(const std::array<float,3>& local,float yaw){
    const auto d=RotateYaw(local,-yaw);
    return {-d[2]/kMetersPerUnrealUnit,d[0]/kMetersPerUnrealUnit,d[1]/kMetersPerUnrealUnit};
}

// Host tests only; [[maybe_unused]] keeps the -Werror Android build quiet.
[[maybe_unused]] bool IsFinaleStem(std::string_view stem){
    const auto s=finale::FinaleTravelStem(stem);
    return s==finale::kLev5FinalStem||s==finale::kSnapesOfficeStem;
}

bool LoadFinaleStoryBooks(const std::filesystem::path& root,finale::StoryBooks& books,std::string* error){
    const auto package=root/"System/HPMenu.u";
    const auto table=wand::inspect_hp1_package_link_table(package);
    if(table.status!=wand::Hp1ProfileStatus::ok){if(error)*error="HPMenu.u link table";return false;}
    for(const auto& e:table.exports)
        if(e.qualified_class_name=="Core.Class"&&e.object_path.size()==1&&AsciiFold(e.object_path[0])=="festorybookpage"){
            const auto defaults=wand::inspect_hp1_class_visual_defaults(package,e.reference);
            if(defaults.status!=wand::Hp1ProfileStatus::ok){if(error)*error=defaults.error;return false;}
            return finale::LoadStoryBooks(defaults.serialized_properties,books,error);
        }
    if(error)*error="FEStoryBookPage class missing";
    return false;
}

// Brush bounds of each corridor GridMover (matched to level.flip_blocks by
// Location) from the authored brush model, so bolts and cover use the real
// mixed-height blocks.
bool LoadFinaleBlockBoxes(const std::filesystem::path& map_package,const wand::Hp1ActorVisualCensus& census,
    const std::vector<finale::Vec3>& blocks,std::vector<finale::BlockBox>& out,std::string* error){
    out.assign(blocks.size(),finale::BlockBox{});
    for(std::size_t i=0;i<blocks.size();++i){
        const wand::Hp1ActorVisual* mover=nullptr;
        for(const auto& a:census.actors)
            if(AsciiFold(a.qualified_class_name)=="engine.gridmover"&&std::abs(a.location_unreal.x-blocks[i][0])<.5F&&
                std::abs(a.location_unreal.y-blocks[i][1])<.5F&&std::abs(a.location_unreal.z-blocks[i][2])<.5F){mover=&a;break;}
        if(!mover){if(error)*error="corridor GridMover missing";return false;}
        std::int32_t brush=0;
        for(const auto& p:mover->serialized_properties)if(AsciiFold(p.name)=="brush"&&p.object_reference_serialized)brush=p.object_reference;
        const auto topology=brush>0?wand::load_hp1_brush_topology(map_package,brush):wand::Hp1BspTopology{};
        if(topology.status!=wand::Hp1ProfileStatus::ok||topology.vertices.empty()){if(error)*error="corridor GridMover brush";return false;}
        finale::Vec3 lo{1e9F,1e9F,1e9F},hi{-1e9F,-1e9F,-1e9F};
        for(const auto& v:topology.vertices){       // node-referenced points only
            if(v.point_index<0||static_cast<std::size_t>(v.point_index)>=topology.points.size())continue;
            const auto& q=topology.points[static_cast<std::size_t>(v.point_index)];const finale::Vec3 p{q.x,q.y,q.z};
            for(int k=0;k<3;++k){lo[k]=std::min(lo[k],p[k]);hi[k]=std::max(hi[k],p[k]);}
        }
        if(lo[0]>hi[0]){if(error)*error="corridor GridMover brush empty";return false;}
        out[i]={lo,hi};
    }
    return true;
}

// SpecialEvent Damage (int).
inline std::uint32_t FinaleSerializedInteger(const wand::Hp1ActorVisual& actor,std::string_view name,std::uint32_t fallback){
    for(const auto& p:actor.serialized_properties)
        if(AsciiFold(p.name)==name&&p.value.size()==4){std::uint32_t value=0;std::memcpy(&value,p.value.data(),4);return value;}
    return fallback;
}

bool LoadFinaleScene(const std::filesystem::path& root,const std::filesystem::path& map_package,const wand::Hp1ActorVisualCensus& census,
    std::string_view stem,const hpvr_hp1_player_start_report& start,float yaw,FinaleScene& out,std::string* error){
    finale::FinaleLevel level;finale::StoryBooks books;
    if(!finale::LoadFinaleLevel(census,stem,level,error)||!LoadFinaleStoryBooks(root,books,error))return false;
    FinaleScene scene;scene.start=start;scene.yaw=yaw;
    if(!LoadFinaleBlockBoxes(map_package,census,level.flip_blocks,scene.block_boxes,error))return false;
    for(const auto& a:census.actors)
        if(AsciiFold(a.qualified_class_name)=="engine.specialevent"&&AsciiFold(a.initial_state)=="damageinstigator")
            scene.damage_events.emplace(a.actor_reference,std::min<std::uint32_t>(FinaleSerializedInteger(a,"damage",0),1000));
    for(const auto& a:census.actors){
        const auto text=[&](const char* key){for(const auto& p:a.serialized_properties)if(AsciiFold(p.name)==key&&p.text_value_serialized)return AsciiFold(p.text_value);return std::string{};};
        if(!FinalePropSpawnClass(a).empty())scene.prop_spawners[AsciiFold(a.tag)]={a.actor_reference,text("spawntag")};
        if(AsciiFold(a.qualified_class_name)=="hpbase.destroytrigger"&&!a.event.empty())scene.prop_destroyers[AsciiFold(a.tag)]=AsciiFold(a.event);
    }
    // Seed from the census fingerprint so replays of one install are stable.
    std::uint32_t seed=2166136261U;for(const auto& a:census.actors)seed=(seed^static_cast<std::uint32_t>(a.actor_reference))*16777619U;
    if(!finale::InitializeFinale(scene.runtime,std::move(level),std::move(books),seed)){if(error)*error="finale controllers rejected the level";return false;}
    // The columns are one-bone meshes: their two clips move the baked prop as a whole.
    if(stem==finale::kLev5FinalStem)for(const auto& [clip,target]:{std::pair{"teeter",&scene.column_teeter},std::pair{"fall",&scene.column_fall}})
        if(!LoadRigidClip(root/"System/HProps.u","voldmortchallengepillarmesh",clip,*target)){if(error)*error=std::string("finale column clip missing: ")+clip;return false;}
    scene.active=true;out=std::move(scene);return true;
}

// Every finale trigger (PotionShuffeStart1, PotionWin, GotoStoryBook, ...) is
// an ordinary map event for the authored graph (cutscenes, dispatchers).
// Only the triggers appended since `first` are sent, so one per-frame
// FinaleFrame can be shared by every dispatch/advance call without re-firing
// earlier tags. The tail is copied first: a re-entrant FinaleSceneDispatch
// from the graph may append to the same frame while this loop runs.
void ForwardFinaleTriggers(MapEventGraph& graph,const finale::FinaleFrame& frame,std::size_t first){
    if(first>=frame.triggers.size())return;
    const std::vector<std::string> fresh(frame.triggers.begin()+static_cast<std::ptrdiff_t>(first),frame.triggers.end());
    for(const auto& tag:fresh)(void)graph.Dispatch(AsciiFold(tag));
}

// Hook for cutscene `Trigger X`, dispatcher outputs and actor_trigger effects
// whose tag belongs to a finale actor. Returns true when consumed.
bool FinaleSceneDispatch(FinaleScene& s,MapEventGraph& graph,std::string_view tag,finale::FinaleFrame& frame){
    if(!s.active)return false;
    const auto first=frame.triggers.size();
    const bool used=finale::FinaleEvent(s.runtime,tag,frame);
    ForwardFinaleTriggers(graph,frame,first);
    return used;
}

struct FinaleScenePose {
    std::array<float,3> harry_local{},harry_velocity_local{};
    float harry_radius_m=17*kMetersPerUnrealUnit,harry_half_height_m=42*kMetersPerUnrealUnit;
    bool harry_dead=false,flip_line_of_sight=false;
    std::vector<std::array<float,3>> blocks_local;
};

void AdvanceFinaleScene(FinaleScene& s,MapEventGraph& graph,float dt,const FinaleScenePose& pose,finale::FinaleFrame& frame){
    if(!s.active)return;
    finale::FinaleInput in;
    in.harry=FinaleToUnreal(pose.harry_local,s.start,s.yaw);
    in.harry_velocity=FinaleDirectionToUnreal(pose.harry_velocity_local,s.yaw);
    in.harry_radius=pose.harry_radius_m/kMetersPerUnrealUnit;in.harry_half_height=pose.harry_half_height_m/kMetersPerUnrealUnit;
    in.harry_dead=pose.harry_dead;in.flip_line_of_sight=pose.flip_line_of_sight;
    for(const auto& b:pose.blocks_local)in.blocks.push_back(FinaleToUnreal(b,s.start,s.yaw));
    in.block_boxes=s.block_boxes;
    const auto first=frame.triggers.size();
    finale::AdvanceFinale(s.runtime,dt,in,frame);
    ForwardFinaleTriggers(graph,frame,first);
    ++s.frames;
}

// Draw list for active Voldemort bolts, in scene metres.
[[maybe_unused]] std::vector<std::array<float,3>> FinaleSpellPositions(const FinaleScene& s){
    std::vector<std::array<float,3>> out;
    for(const auto& spell:s.runtime.spells)if(spell.alive)out.push_back(FinaleToLocal(spell.position,s.start,s.yaw));
    return out;
}
std::array<float,3> FinaleBossPosition(const FinaleScene& s){return FinaleToLocal(s.runtime.boss.position,s.start,s.yaw);}
// Scene-space unit forward for an Unreal yaw (rotation units), so the caller
// applies its own facing convention to the boss, Quirrell and the mirror.
[[maybe_unused]] std::array<float,3> FinaleSceneForward(const FinaleScene& s,int unreal_yaw){
    const auto tip=FinaleToLocal(finale::YawVector(unreal_yaw),s.start,s.yaw),origin=FinaleToLocal({0,0,0},s.start,s.yaw);
    std::array<float,3> d{tip[0]-origin[0],tip[1]-origin[1],tip[2]-origin[2]};
    const float l=std::sqrt(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
    if(l>0)for(auto& v:d)v/=l;
    return d;
}

// Scene bindings used by quest_finale_runtime.inl.
// Binds the finale controllers to census actors (spell targets, the boss and
// Quirrell draws, the corridor GridMovers) by authored class and Location.
bool BindFinaleActors(FinaleScene& s,const wand::Hp1ActorVisualCensus& census,const std::vector<DoorDraw>& doors,std::string* error){
    s.targets.clear();s.tag_refs.clear();s.block_doors.assign(s.runtime.level.flip_blocks.size(),-1);
    const auto located=[](const wand::Hp1ActorVisual& a,const finale::Vec3& p){
        return std::abs(a.location_unreal.x-p[0])<1&&std::abs(a.location_unreal.y-p[1])<1&&std::abs(a.location_unreal.z-p[2])<1;};
    const auto& r=s.runtime;
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if(!a.tag.empty())s.tag_refs.emplace(AsciiFold(a.tag),a.actor_reference);
        if(cls=="hub5.bossquirrel")s.boss_ref=a.actor_reference;
        if(cls=="hub5.bossquirrelflip")s.flip_ref=a.actor_reference;
        if(cls=="hub4.potionpuzzlecontroler")s.potion_ref=a.actor_reference;
        if(cls=="hpbase.bossencountertrigger"&&!r.level.encounters.empty()&&AsciiFold(a.tag)==r.level.encounters.front().tag)s.encounter_ref=a.actor_reference;
        if(r.level.stem!=finale::kLev5FinalStem)continue;
        if(cls=="hub4.dummypotionbottle"||cls=="hub4.magicpotionbottle")
            for(unsigned i=0;i<finale::kBottleCount;++i)if(located(a,r.potion.config.bottle_start[i]))
                s.targets.push_back({a.actor_reference,finale::HarryTarget::Bottle,i});
        if(cls=="hub5.mirror"&&located(a,r.mirror.position))s.targets.push_back({a.actor_reference,finale::HarryTarget::Mirror,0});
        if(cls.find("column")!=std::string::npos)
            for(unsigned i=0;i<r.columns.size();++i)if(located(a,r.columns[i].position)){
                s.targets.push_back({a.actor_reference,finale::HarryTarget::Column,i});break;}
        if(cls=="engine.gridmover")for(std::size_t i=0;i<r.level.flip_blocks.size();++i)if(located(a,r.level.flip_blocks[i]))
            for(std::size_t d=0;d<doors.size();++d)if(doors[d].actor_reference==a.actor_reference)s.block_doors[i]=static_cast<int>(d);
        // Gargoyles (draw/collision follow their life) and the Mirror mover (its yaw follows the runtime).
        if(cls=="hub5.hub5gargoyle")for(unsigned i=0;i<r.gargoyles.size();++i)if(located(a,r.gargoyles[i].position)){s.gargoyle_refs.emplace(a.actor_reference,i);break;}
        if(cls=="hub5.mirror"&&located(a,r.mirror.position))
            for(std::size_t d=0;d<doors.size();++d)if(doors[d].actor_reference==a.actor_reference){s.mirror_door=static_cast<int>(d);s.mirror_base_yaw=r.mirror.yaw;}
    }
    if(r.level.stem!=finale::kLev5FinalStem)return true;
    s.blocker_signature=~0ULL; // first tick rebuilds the live blockers
    const auto count=[&](finale::HarryTarget k){return static_cast<std::size_t>(std::ranges::count(s.targets,k,&FinaleTarget::kind));};
    if(count(finale::HarryTarget::Bottle)!=finale::kBottleCount||count(finale::HarryTarget::Mirror)!=1||
       count(finale::HarryTarget::Column)!=r.columns.size()||!s.boss_ref||!s.flip_ref||!s.potion_ref){
        if(error)*error="finale actors do not bind to the census";return false;}
    return true;
}
// Scene-metre AABB of a live finale target; false while it cannot be hit.
bool FinaleTargetBounds(const FinaleScene& s,const FinaleTarget& t,std::array<float,3>& low,std::array<float,3>& high){
    const auto& r=s.runtime;finale::Vec3 p{};float radius=0,half=0;
    switch(t.kind){
    case finale::HarryTarget::Bottle:
        if(!r.potion.collisions||t.index>=finale::kBottleCount)return false;
        p=r.potion.position[t.index];radius=8;half=12;break;
    case finale::HarryTarget::Mirror:p=r.mirror.position;radius=80;half=104;break;
    case finale::HarryTarget::Column:
        if(t.index>=r.columns.size()||r.columns[t.index].state==finale::ColumnState::Destroyed||
           r.columns[t.index].state==finale::ColumnState::Falling)return false;
        p=r.columns[t.index].position;radius=r.columns[t.index].radius;half=r.columns[t.index].half_height;break;
    default:return false;
    }
    const auto c=FinaleToLocal(p,s.start,s.yaw);const float rm=radius*kMetersPerUnrealUnit,hm=half*kMetersPerUnrealUnit;
    low={c[0]-rm,c[1]-hm,c[2]-rm};high={c[0]+rm,c[1]+hm,c[2]+rm};return true;
}
// Harry's projectile reached a census actor. True when it was a finale target.
// The hit's triggers (PotionLose, PotionWin, PotionShuffeStart<n>) go to the
// graph now: the next tick's AdvanceFinaleScene only forwards its own.
bool FinaleSpellHit(FinaleScene& s,MapEventGraph& graph,std::int32_t reference,bool flipendo){
    if(!s.active)return false;
    for(const auto& t:s.targets)if(t.reference==reference){
        const auto first=s.pending.triggers.size();
        finale::FinaleHarryHit(s.runtime,t.kind,t.index,flipendo,s.pending);
        ForwardFinaleTriggers(graph,s.pending,first);return true;}
    return false;
}
// actor_trigger effect for a finale receiver. The BossEncounterTrigger relays
// its Event (the boss tag) through the graph, so a relayed boss tag starts the
// encounter that owns it (StartBossEncounter + boss.Trigger, once).
bool FinaleActorTrigger(FinaleScene& s,MapEventGraph& graph,std::string_view tag){
    if(!s.active||tag.empty())return false;
    const auto folded=AsciiFold(std::string(tag));
    if(const auto spawner=s.prop_spawners.find(folded);spawner!=s.prop_spawners.end()){
        s.live_props.insert(spawner->second.reference);HPVR_LOGI("[hpvr.quest.finale] status=PROP_SPAWNED ref=%d",spawner->second.reference);return true;}
    if(const auto destroyer=s.prop_destroyers.find(folded);destroyer!=s.prop_destroyers.end())
        for(const auto& [name,spawner]:s.prop_spawners)if(spawner.spawn_tag==destroyer->second&&s.live_props.erase(spawner.reference)){
            HPVR_LOGI("[hpvr.quest.finale] status=PROP_DESTROYED ref=%d",spawner.reference);return true;}
    for(const auto& e:s.runtime.level.encounters)if(e.event==folded&&!s.runtime.encounter)
        return FinaleSceneDispatch(s,graph,e.tag,s.pending);
    return FinaleSceneDispatch(s,graph,folded,s.pending);
}
// Checkpoint milestones kept in ProgressSave::activated_events: the potion
// puzzle win, the encounter start and the boss defeat. A restore rebuilds the
// controllers from the fresh level and replays these, so a death during the
// fight restarts it at full health instead of leaving Quirrell idle.
void RestoreFinaleMilestones(FinaleScene& s,const FinaleScene& initial,MapEventGraph& graph,bool potion_won,bool encounter,bool boss_defeated){
    if(!initial.active)return;
    auto keep=std::move(s.targets);auto tags=std::move(s.tag_refs);auto blocks=std::move(s.block_doors);
    s=initial;s.targets=std::move(keep);s.tag_refs=std::move(tags);s.block_doors=std::move(blocks);
    if(potion_won){s.runtime.potion.phase=finale::PotionPhase::Won;s.runtime.potion.collisions=false;
        s.runtime.potion.blue=true;}  // a won puzzle went through Bottleflash: the dummies stay blue
    if(boss_defeated){s.runtime.boss.health=0;s.runtime.boss.state=finale::BossState::Dead;s.runtime.encounter=true;
        // CutScene17 is behind this save: go on with its last line, `Trigger ReallyGotoStoryBook`.
        // The graph owns that relay (story_book effect -> BeginStoryInterlude).
        (void)graph.Dispatch("reallygotostorybook");}
    else if(encounter&&!s.runtime.level.encounters.empty()){
        finale::FinaleFrame ignored;(void)FinaleSceneDispatch(s,graph,s.runtime.level.encounters.front().tag,ignored);}
}

// The checkpoint keeps the scenes but not the puzzle. A bank whose CutScene3 (the only
// thing that starts the potion round) is already used starts the round itself, and one whose
// CutScene2 is over finds the potion room open even when Hermione never got to the door
// (earlier builds, or a save written while she was still walking).
std::string PotionRoomRepair(const std::function<bool(std::string_view)>& used,bool scene_waiting,bool potion_won,bool door_shut){
    if(potion_won||scene_waiting)return {};
    if(used("cutscene3"))return "potionpuzzlecontroler";
    return used("cutscene2")&&door_shut?"potionsroomdoor":std::string{};
}

// Presentation of the finale props and bolts.
// Draw pose of a finale prop. False when it is gone (shattered column,
// destroyed gargoyle). Bottles slide with the shuffle; a wobbling column
// teeters and a falling one tips over along yaw+90 with the authored one-bone
// 'teeter' and 'fall' clips.
bool FinalePropModel(const FinaleScene& s,std::int32_t reference,const std::array<float,3>& offset,
    [[maybe_unused]] const std::array<float,3>& minimum,[[maybe_unused]] const std::array<float,3>& maximum,Matrix4& model){
    model=Matrix4{1,0,0,0,0,1,0,0,0,0,1,0,offset[0],offset[1],offset[2],1};
    if(!s.active)return true;
    const auto& r=s.runtime;
    for(const auto& [name,spawner]:s.prop_spawners)if(spawner.reference==reference){
        model[13]+=7.5F*kMetersPerUnrealUnit*std::sin(2*s.prop_clock);  // SorcerersStone.Tick
        return s.live_props.contains(reference);}
    if(const auto g=s.gargoyle_refs.find(reference);g!=s.gargoyle_refs.end())return g->second<r.gargoyles.size()&&r.gargoyles[g->second].alive;
    for(const auto& t:s.targets){
        if(t.reference!=reference)continue;
        if(t.kind==finale::HarryTarget::Bottle&&t.index<finale::kBottleCount){
            const auto d=SubtractVector(FinaleToLocal(r.potion.position[t.index],s.start,s.yaw),FinaleToLocal(r.potion.config.bottle_start[t.index],s.start,s.yaw));
            for(unsigned i=0;i<3;++i)model[12+i]+=d[i];
            return true;
        }
        if(t.kind!=finale::HarryTarget::Column||t.index>=r.columns.size())return true;
        const auto& c=r.columns[t.index];
        if(c.state==finale::ColumnState::Destroyed)return false;
        const bool falling=c.state==finale::ColumnState::Falling;
        if(!falling&&c.state!=finale::ColumnState::Wobbling)return true;
        const auto& clip=falling?s.column_fall:s.column_teeter;if(clip.frames.empty())return true;
        const auto at=FinaleToLocal(c.position,s.start,s.yaw);
        const auto& timing=r.column_timing;
        auto pose=RigidClipFrame(clip,c.clock/std::max(.01F,falling?timing.fall_seconds:timing.teeter_seconds));
        if(falling&&!s.column_teeter.frames.empty()&&c.clock<timing.fall_tween_seconds){  // TweenAlpha
            const auto from=RigidClipFrame(s.column_teeter,c.teeter_clock/std::max(.01F,timing.teeter_seconds));
            const float alpha=c.clock/timing.fall_tween_seconds;
            for(unsigned i=0;i<12;++i)pose[i]=from[i]+(pose[i]-from[i])*alpha;
        }
        const float angle=authored_pose::MeshYaw(s.yaw,float(c.yaw));
        model=RigidClipModel(pose,SubtractVector(at,RotateYaw(clip.pivot,angle)),angle,offset);  // Mesh.Origin on Location
        return true;
    }
    return true;
}
// Draw range of a finale prop: a dummy bottle switches to its cooked
// PotionBottleBlueMesh range (broken_first/broken_count) once Bottleflash has
// turned the dummies blue, so the real bottle cannot be told apart by colour.
std::pair<std::uint32_t,std::uint32_t> FinalePropDrawRange(const FinaleScene& s,const ChallengeProp& prop,std::pair<std::uint32_t,std::uint32_t> range){
    // Hub5Gargoyle.TakeSpellEffect: Broke2 after the first Voldemort hit, Broke3 after
    // the second. Both meshes sit in the broken range, padded to equal halves.
    if(s.active&&prop.broken_count&&prop.name=="hub5.hub5gargoyle"){
        const auto g=s.gargoyle_refs.find(prop.reference);
        const int life=g!=s.gargoyle_refs.end()&&g->second<s.runtime.gargoyles.size()?s.runtime.gargoyles[g->second].life:0;
        if(life<=0)return range;
        const std::uint32_t half=prop.broken_count/2;return {prop.broken_first+(life>1?half:0U),half};
    }
    if(!s.active||!prop.broken_count||prop.breakable||prop.name!=finale::kDummyPotionBottleClass||!finale::PotionDummiesBlue(s.runtime.potion))return range;
    return {prop.broken_first,prop.broken_count};
}
// Standing columns and live gargoyles block Harry (Column/Hub5Gargoyle
// bBlockPlayers cylinders as scene boxes). The signature changes when one
// falls or breaks, so the scene rebuilds its collision then.
std::uint64_t FinaleBlockerSignature(const FinaleScene& s){
    std::uint64_t h=1469598103934665603ULL;
    for(const auto& c:s.runtime.columns)h=(h^static_cast<std::uint64_t>(c.state==finale::ColumnState::Stationary||c.state==finale::ColumnState::Wobbling))*1099511628211ULL;
    for(const auto& g:s.runtime.gargoyles)h=(h^static_cast<std::uint64_t>(g.alive))*1099511628211ULL;
    return h;
}
void AppendFinaleBlockers(const FinaleScene& s,std::vector<CollisionTriangle>& triangles){
    if(!s.active||s.runtime.level.stem!=finale::kLev5FinalStem)return;
    const auto add=[&](const finale::Vec3& at,float radius,float half){
        const auto c=FinaleToLocal(at,s.start,s.yaw);const float rm=radius*kMetersPerUnrealUnit,hm=half*kMetersPerUnrealUnit;
        charms_block::AppendBox(triangles,{{c[0]-rm,c[1]-hm,c[2]-rm},{c[0]+rm,c[1]+hm,c[2]+rm}});
    };
    for(const auto& c:s.runtime.columns)if(c.state==finale::ColumnState::Stationary||c.state==finale::ColumnState::Wobbling)add(c.position,c.radius,c.half_height);
    for(const auto& g:s.runtime.gargoyles)if(g.alive)add(g.position,g.radius,g.half_height);
}
// Mirror mover yaw from the runtime (Flipendo turns it to face the boss), as
// a KeyRot-style pose offset on the authored rotation. True when it changed.
bool SyncFinaleMirror(const FinaleScene& s,std::vector<DoorDraw>& doors){
    if(!s.active||s.mirror_door<0||static_cast<std::size_t>(s.mirror_door)>=doors.size())return false;
    auto& pose=doors[static_cast<std::size_t>(s.mirror_door)].motion.pose;
    int delta=finale::WrapYaw(s.runtime.mirror.yaw-s.mirror_base_yaw);if(delta>32768)delta-=65536;
    const float yaw=static_cast<float>(delta);
    if(pose.rotation_units[1]==yaw)return false;
    pose.rotation_units[1]=yaw;return true;
}
