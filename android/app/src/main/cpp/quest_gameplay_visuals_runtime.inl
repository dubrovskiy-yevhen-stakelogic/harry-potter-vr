// Scene glue for hpvr/quest_gameplay_visuals.h: feeds the objects
// the map controllers simulate (RemChase mines and Remembrall, Fire2 spikes,
// crab blasts and doxies, CreatureDirector spikes/crab shots/doxies, DragonBush
// bean arcs) to the presenter, which draws them through world_fx::World::gameplay
// on the ParticleFX GPU path. Include inside quest_scene.cpp's anonymous namespace after
// quest_fire2_scene.inl, quest_remchase_scene.inl and quest_creature_scene.inl;
// hpvr/quest_gameplay_visuals.h, quest_projectile_visuals.h and quest_spawn_visuals.h are
// included at file scope. CPU only (host scene tests and the prepare tool compile it).

struct GameplayVisualsRuntime {
    gameplay_visuals::Presenter presenter;
    projectile_visuals::ProjectileTracker spikes{projectile_visuals::SpikeClass()};
    projectile_visuals::ProjectileTracker crab_fire{projectile_visuals::CrabFireClass()};
    std::vector<spawn_visuals::Spawner> bean_spawners;     // SpawnThingy JellyBean spawners
    std::vector<gameplay_visuals::BeanFlight> beans;       // visual-only bean arcs
    std::vector<gameplay_visuals::Ending> endings;         // pushed by map runtimes, drained per tick
    std::vector<gameplay_visuals::GameplayMeshDraw> mesh_draws;  // cooked pools (kGameplayMeshes rows)
    std::vector<std::uint64_t> mine_slots;                 // Bludger pool slot -> mine key (0 = free)
    CreatureFrame frame;                                   // Unreal <-> scene (player start, yaw)
    std::uint32_t random=0x2545F491U;
    // Lev2_fire1: FireSeedPlant.TimeToNextEruption and the last seen hits per plant.
    struct PlantSteam{float wait=0;std::uint32_t hits=0;};
    std::map<std::int32_t,PlantSteam> plants;
    double plants_clock=0;
    // Harry's Alohomora / Wingardium bolt: the current cast's key.
    std::uint64_t spell_key=0;bool spell_flying=false,spell_classes=false;
    std::uint64_t bean_serial=1;
    bool loaded=false;
};

// Rows 6+ present their gameplay objects. was DrawEnabledForMap. Maps 0-5 place none of the
// kinds; from the Charms lesson (3) on only Harry's Alohomora / Wingardium bolts are presented there.
inline bool UsesGameplayVisuals(unsigned map_id){return map_id>=kCharmsTrainingMapId;}
inline bool PresentsSpell(const GameplayVisualsRuntime& r,GestureSpell spell){
    return r.loaded&&r.spell_classes&&(spell==GestureSpell::Alohomora||spell==GestureSpell::Wingardium);
}

bool LoadGameplayVisuals(GameplayVisualsRuntime& r,world_fx::World& world,const std::filesystem::path& data_root,
    const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,unsigned map_id){
    r.presenter.Clear(world);
    GameplayVisualsRuntime next;
    if(!UsesGameplayVisuals(map_id)){r=std::move(next);return false;}
    next.frame.start=start;next.frame.yaw=yaw;
    auto classes=gameplay_visuals::LoadClasses(data_root);
    const auto resolved=classes.params.size();
    // One-map kinds keep their textures out of the other rows' atlas.
    const bool spells_only=UsesChapterOneRules(map_id);
    for(const auto& style:gameplay_visuals::Styles())
        if((spells_only&&!gameplay_visuals::IsSpellKind(style.kind))||(gameplay_visuals::IsFire1Kind(style.kind)&&!HasFire1Runtime(map_id))||(gameplay_visuals::IsFinaleKind(style.kind)&&!HasFinaleRuntime(map_id)))
            for(const auto name:{style.follow[0],style.trail[0],style.end})
                if(spells_only||name!="hpparticle.smokeexplo_01")classes.params.erase(std::string(name));
    next.spell_classes=classes.params.contains("hpparticle.aloh_fly")&&classes.params.contains("hpparticle.wing_fly");
    next.presenter.Load(std::move(classes),world);
    if(!spells_only)for(auto& s:spawn_visuals::LoadSpawners(census))if(s.kind==spawn_visuals::SpawnKind::bean)next.bean_spawners.push_back(std::move(s));
    next.mesh_draws=gameplay_visuals::GameplayMeshesFor(map_id,census);
    next.mine_slots.assign(static_cast<std::size_t>(std::ranges::count_if(next.mesh_draws,[](const auto& d){
        return d.mesh->kind==gameplay_visuals::Kind::bludger_mine;})),0);
    next.loaded=true;
    HPVR_LOGI("[hpvr.quest.gameplay_fx] status=READY classes=%zu/%zu bean_spawners=%zu mesh_pools=%zu",resolved,
        gameplay_visuals::RequiredClasses().size(),next.bean_spawners.size(),next.mesh_draws.size());
    r=std::move(next);return true;
}

// Floor height (Unreal Z) under an Unreal point, over the scene collision.
inline std::optional<float> GameplayFloorBelow(const CreatureFrame& frame,const std::vector<CollisionTriangle>& triangles,
    const spawn_visuals::Vec3& unreal){
    const auto scene=frame.ToScene({unreal[0],unreal[1],unreal[2]});
    float best=-std::numeric_limits<float>::infinity();
    for(const auto& t:collision::NearPoint(triangles,scene[0],scene[2])){
        if(std::abs(t.normal[1])<kWalkableNormalY)continue;
        float height=0;
        if(CollisionTriangleHeightAtXZ(t,scene[0],scene[2],&height)&&height<=scene[1]+1e-3F)best=std::max(best,height);
    }
    if(!std::isfinite(best))return std::nullopt;
    auto probe=scene;probe[1]=best;
    return frame.ToUnreal(probe)[2];
}

// SpawnThingy actor_trigger: a JellyBean spawner that no pickup owns (a row
// without kMapCastleRewards) flies a visual bean along the retail launch arc.
// Rows with kMapCastleRewards (every kCastleWalk row, Lev2_Inc_B's DragonBush
// included) cook each spawner as a real kind-0 pickup (chest::SpawnedPickup)
// that flies its own emission arc, so this steps aside there. Never consumes
// the effect.
void TriggerGameplayBean(GameplayVisualsRuntime& r,std::int32_t reference,const std::vector<BeanDraw>& pickups,
    const std::vector<CollisionTriangle>& collision,double clock){
    if(!r.loaded||r.beans.size()>=24)return;
    const auto spawner=std::ranges::find(r.bean_spawners,reference,&spawn_visuals::Spawner::actor);
    if(spawner==r.bean_spawners.end())return;
    if(std::ranges::any_of(pickups,[&](const BeanDraw& b){return b.source_actor==reference;}))return;  // the pickup flies itself
    r.random=r.random*1664525U+1013904223U;
    const auto arc=spawn_visuals::BuildSpawnArc(*spawner,(r.random>>8)&63U,[&](const spawn_visuals::Vec3& p){
        return GameplayFloorBelow(r.frame,collision,p);});
    gameplay_visuals::BeanFlight flight;flight.key=r.bean_serial++;flight.start=clock;flight.duration=arc.duration;
    for(const auto& p:arc.path)flight.path.push_back(r.frame.ToScene({p[0],p[1],p[2]}));
    r.beans.push_back(std::move(flight));
    HPVR_LOGI("[hpvr.quest.gameplay_fx] bean=FLIGHT spawner=%d seconds=%.2f",reference,arc.duration);
}

// A pool draw's mesh centred on `centre` (scene metres): the cook anchors the
// rest pose's lowest point at base_origin, so move by the visual bounds centre.
inline void PlaceGameplayMesh(CharacterDraw& draw,const std::array<float,3>& centre){
    const auto rest=ScaleVector(AddVector(draw.visual_minimum,draw.visual_maximum),.5F);
    draw.cutscene_offset=SubtractVector(centre,rest);
    draw.yaw=draw.desired_yaw=draw.base_yaw;
    draw.enabled=true;draw.collision_disabled=true;
}

// Map 9 mesh pools: each lying mine keeps its QuidditchBludgerMesh slot, the
// thrown Remembrall shows RememberAllMesh; unused pool draws stay hidden (a
// RestartRemChase that re-enabled every draw is undone on the next tick).
// Returns, per mine, whether a mesh draws it; `remembrall` likewise.
// hide_only: the runtime RemChase meshes (retail bob and spin) own the bodies, so every pool draw
// just stays hidden.
inline std::vector<bool> PresentGameplayMeshes(GameplayVisualsRuntime& r,std::vector<CharacterDraw>& draws,
    const RemChaseRuntime& rc,bool* remembrall,bool hide_only=false){
    using gameplay_visuals::Kind;
    std::vector<std::uint64_t> keys;
    for(const auto& mine:rc.chase.mines)keys.push_back(gameplay_visuals::LocationKey(mine.location));
    const auto slots=gameplay_visuals::AssignPoolSlots(r.mine_slots,keys);
    std::vector<bool> meshed(keys.size(),false);*remembrall=false;
    std::size_t mine_slot=0;
    for(const auto& pool:r.mesh_draws){
        const auto draw=std::ranges::find(draws,pool.reference,&CharacterDraw::actor_reference);
        const bool mine=pool.mesh->kind==Kind::bludger_mine;
        const std::size_t slot=mine?mine_slot++:0;
        if(draw==draws.end())continue;
        draw->enabled=false;draw->collision_disabled=true;
        if(hide_only)continue;
        if(mine){
            for(std::size_t i=0;i<keys.size();++i)if(slots[i]&&*slots[i]==slot){
                PlaceGameplayMesh(*draw,rc.frame.ToScene(rc.chase.mines[i].location));meshed[i]=true;break;}
        }else if(pool.mesh->kind==Kind::remembrall&&rc.chase.remembrall_visible){
            PlaceGameplayMesh(*draw,rc.frame.ToScene(rc.chase.remembrall_location));*remembrall=true;
        }
    }
    return meshed;
}

// Lev2_fire1 objects. Hog2.FireCrab's spellFire flies as Crabfire; HPBase.FireSeeds carry
// FSSeedFire/FSSeedSmoke until fTemperatureSafeToTouch; every live plant burns (FSPlantFire) and
// blows FireSeedSmoke every Rand(R)+Rand(R)+2 s (two triple puffs on a hit); boulders trail dust.
inline void CollectFire1Visuals(GameplayVisualsRuntime& r,const Fire1SceneRuntime& f,std::vector<gameplay_visuals::Sample>& alive,
    std::vector<gameplay_visuals::Ending>& endings,double clock){
    using gameplay_visuals::Kind;using gameplay_visuals::End;
    r.crab_fire.Update(clock,projectile_visuals::Samples(f.level.crabs.bolts()));
    for(const auto& in:r.crab_fire.instances())alive.push_back({Kind::crab_blast,0x200000000ULL|in.id,Fire1ToScene(f,in.position)});
    (void)r.crab_fire.DrainFx();
    const auto& tuning=f.level.seeds.tuning();
    for(const auto& seed:f.level.seeds.seeds())
        if(seed.hot(tuning))alive.push_back({Kind::fire_seed,seed.serial,Fire1ToScene(f,seed.position)});
    // A seed that cooled down keeps only its body (the fx_props FireSeedMesh).
    const float step=std::clamp(static_cast<float>(clock-r.plants_clock),0.0F,.25F);r.plants_clock=clock;
    const auto roll=[&](std::uint32_t n){r.random=r.random*1664525U+1013904223U;return (r.random>>8U)%n;};
    constexpr std::uint32_t kEruptionRange=10;  // FireSeedPlant.EruptionRange class default
    for(const auto& plant:f.level.seeds.plants()){
        const auto base=Fire1ToScene(f,plant.location);
        auto [entry,fresh]=r.plants.try_emplace(plant.actor);auto& steam=entry->second;
        if(fresh)steam={2.0F+static_cast<float>(roll(kEruptionRange)+roll(kEruptionRange)),plant.hits_remaining};
        const auto top=Fire1ToScene(f,{plant.location[0],plant.location[1],plant.location[2]+80});
        if(plant.hits_remaining<steam.hits){  // GenerateHitSmoke: two FireSeedSmoke with ParticlesMax*3
            for(unsigned i=0;i<6;++i)endings.push_back({Kind::plant_steam,0,top,End::burst});
            steam.wait=2.0F+static_cast<float>(kEruptionRange+roll(kEruptionRange)+roll(kEruptionRange));
        }
        steam.hits=plant.hits_remaining;
        if(plant.wilted())continue;
        alive.push_back({Kind::fire_plant,static_cast<std::uint64_t>(plant.actor),base});
        if((steam.wait-=step)<0){
            endings.push_back({Kind::plant_steam,0,top,End::burst});
            steam.wait=2.0F+static_cast<float>(roll(kEruptionRange)+roll(kEruptionRange));
        }
    }
    for(const auto& boulder:f.level.boulders.boulders())if(boulder.state==boulder::State::rolling)
        alive.push_back({Kind::boulder,static_cast<std::uint64_t>(boulder.actor),Fire1ToScene(f,boulder.position)});
}

// One frame (QuestScene::Advance, after world_fx::Advance): the controllers'
// last simulated state becomes presenter samples.
template<class SceneState>
void TickGameplayVisuals(SceneState& s){
    auto& r=s.gameplay_visuals;
    if(!r.loaded)return;
    using gameplay_visuals::Kind;using gameplay_visuals::End;
    std::vector<gameplay_visuals::Sample> alive;
    auto endings=std::move(r.endings);r.endings.clear();
    const double clock=s.world_fx.clock;
    // spellAloho / SPELLLEV in flight and their hit burst.
    if(PresentsSpell(r,s.projectile.spell)){
        const auto& bolt=s.projectile;const auto kind=bolt.spell==GestureSpell::Alohomora?Kind::spell_aloho:Kind::spell_wing;
        if(bolt.flying){
            if(!r.spell_flying)++r.spell_key;
            alive.push_back({kind,r.spell_key,AddVector(bolt.origin,ScaleVector(bolt.direction,bolt.distance_m))});
        }else if(r.spell_flying&&bolt.impacting&&bolt.hit_effects)endings.push_back({kind,r.spell_key,bolt.impact_position,End::burst});  // a miss just fades
    }
    r.spell_flying=s.projectile.flying;
    // Map 9: Hub2.Bludger mines lying in wait and the thrown Remembrall (meshes
    // where the row cooks the pools, the core glow otherwise).
    if(IsRemChaseMap(s.map_id)&&s.remchase.loaded){
        const auto& rc=s.remchase;
        // One owner per part on row 9: the RemChase scene draws the mine and Remembrall meshes (with the retail
        // LyingInWait bob and spin) and its Quaffle_FX emitter trails the Remembrall; the presenter adds
        // Bludger_Halo / Bludger_FX to the mines and is the fallback otherwise.
        const bool m9_meshes=rc.remembrall_mesh.count>0&&rc.bludger_mesh.count>0;
        bool remembrall_mesh=false;
        const auto meshed=PresentGameplayMeshes(r,s.character_draws,rc,&remembrall_mesh,m9_meshes);
        for(std::size_t i=0;i<rc.chase.mines.size();++i){
            const auto& mine=rc.chase.mines[i];
            alive.push_back({Kind::bludger_mine,gameplay_visuals::LocationKey(mine.location),rc.frame.ToScene(mine.location),m9_meshes||meshed[i]});
        }
        if(rc.chase.remembrall_visible&&!rc.trail_fx)
            alive.push_back({Kind::remembrall,1,rc.frame.ToScene(rc.chase.remembrall_location),m9_meshes||remembrall_mesh});
    }
    // Map 11: Fire2Runtime spikes (Lift > 0) and crab blasts, doxies. The retail classes own the
    // shots (they were colour stand-ins); the thorn mesh is an fx_props draw.
    const bool thorns=s.fx_props.Find("skspikybushthornmesh").count>0;
    if(s.fire2.loaded){
        for(const auto& shot:s.fire2.shots)if(shot.visual_id)
            alive.push_back({shot.lift>0?Kind::spike:Kind::crab_blast,shot.visual_id,shot.position,shot.lift>0&&thorns});
        for(const auto& end:s.fire2.shot_ends)
            endings.push_back({end.spike?Kind::spike:Kind::crab_blast,end.id,end.position,end.touched&&!end.spike?End::burst:End::fade});
        s.fire2.shot_ends.clear();
        for(const auto& d:s.fire2.doxies){
            const auto draw=std::ranges::find(s.character_draws,d.actor,&CharacterDraw::actor_reference);
            if(draw!=s.character_draws.end()&&draw->enabled&&d.state.phase!=doxie::Phase::gone)
                alive.push_back({Kind::doxie,static_cast<std::uint64_t>(d.actor),d.state.position});
        }
    }
    // CreatureDirector rows: spikes and crab shots through the projectile trackers (stable ids), doxies by pose.
    if(HasCreatureRuntime(s.map_id)){
        auto& k=s.creatures;auto& director=k.director;
        r.spikes.Update(clock,projectile_visuals::Samples(director.bushes().spikes()));
        r.crab_fire.Update(clock,projectile_visuals::Samples(director.crabs().shots()));
        for(const auto& in:r.spikes.instances())alive.push_back({Kind::spike,0x100000000ULL|in.id,k.frame.ToScene(in.position),thorns});
        for(const auto& in:r.crab_fire.instances())alive.push_back({Kind::crab_blast,0x100000000ULL|in.id,k.frame.ToScene(in.position)});
        (void)r.spikes.DrainFx();(void)r.crab_fire.DrainFx();  // trails/bursts come from the presenter
        for(const auto& pose:director.Poses()){
            const auto cls=k.census.class_of.find(pose.actor);
            if(cls!=k.census.class_of.end()&&cls->second=="hog2.doxie1"&&pose.visible)
                alive.push_back({Kind::doxie,static_cast<std::uint64_t>(pose.actor),k.frame.ToScene(pose.position)});
        }
    }
    // Map 12: fire1::Level owns the FireCrabs, FireSeeds, plants and boulders.
    if(HasFire1Runtime(s.map_id)&&s.fire1.loaded)CollectFire1Visuals(r,s.fire1,alive,endings,clock);
    if(HasFinaleRuntime(s.map_id)&&s.finale.active){  // Voldemort's bolts and the moving emitters
        for(const auto& spell:s.finale.runtime.spells)if(spell.alive)
            alive.push_back({spell.kind==finale::VoldSpellKind::Tracking?Kind::vold_tracking:Kind::vold_straight,spell.serial,FinaleToLocal(spell.position,s.finale.start,s.finale.yaw)});
        const auto& potion=s.finale.runtime.potion;
        for(std::size_t slot=0;slot<potion.slot_bottle.size();++slot){  // position[] is per bottle
            const auto bottle=potion.slot_bottle[slot];const bool magic=bottle==finale::Bottle::Magic;
            if(magic?!potion.sparkle:potion.flash_clock<0)continue;
            alive.push_back({magic?Kind::potion_sparkle:Kind::potion_flash,static_cast<std::uint64_t>(bottle)+1,
                FinaleToLocal(potion.position[static_cast<std::size_t>(bottle)],s.finale.start,s.finale.yaw)});
        }
        for(const auto& b:s.fx_props.debris.bodies())if(!debris::HasMesh(b.kind))
            alive.push_back({b.kind==debris::Kind::fireball?Kind::vold_fireball:b.kind==debris::Kind::circling?Kind::vold_circling:Kind::vold_lob,
                b.id,FinaleToLocal(b.position,s.finale.start,s.finale.yaw)});
    }
    // Visual bean arcs.
    std::erase_if(r.beans,[&](const auto& flight){
        const auto p=gameplay_visuals::BeanFlightPosition(flight,clock);
        if(p)alive.push_back({Kind::bean,flight.key,*p});
        return !p;
    });
    r.presenter.Update(s.world_fx,alive,endings);
}
// ShowCreatureMeshVariants (SpikyBushNoThorns) lives in quest_creature_scene.inl: PoseCreatures calls it.
