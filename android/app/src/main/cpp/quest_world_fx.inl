// Scene glue for the generic world effects (ParticleFX emitters,
// ParticleTrigger toggles, HPParticle spawn bursts, TriggerLight ramps,
// TriggeredViewFlash and zone texture pan). The systems themselves live in
// src/quest (quest_world_fx.h) and are host-tested; this file only adapts the
// scene's frame, package paths and logging. Included after quest_ambient_restore.inl
// (inside namespace hpvr::quest, so world_fx:: and particle_fx:: resolve directly).

void LoadSceneWorldFx(world_fx::World& world,const std::filesystem::path& data_root,
    const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    bool attached_particles=false){  // baseProps attachedParticleClass (potions cauldrons)
    hpvr::quest::particle_fx::Frame frame;
    frame.origin_m={start.position_m[0],start.position_m[1],start.position_m[2]};
    frame.yaw=yaw;frame.meters_per_unit=kMetersPerUnrealUnit;
    std::filesystem::path package=data_root/"system/HPParticle.u";
    if(!std::filesystem::exists(package))package=data_root/"System/HPParticle.u";
    if(!std::filesystem::exists(package))package.clear();
    hpvr::quest::particle_fx::CensusOptions options;
    if(attached_particles)options.attached_particle_owners={"hprops.potionsteachercauldron","hprops.potionsmastercauldron","harrypotter.chocolatefrog"};  // frogs: TickPawnFx shuts them down
    const auto report=world_fx::Load(world,census,package,frame,options);
    HPVR_LOGI("[hpvr.quest.worldfx] emitters=%zu spawners=%zu lights=%zu zones=%zu classes=%zu rejected=%zu",
        report.emitters,report.spawners,report.lights,report.zones,report.classes,report.rejected_classes);
}

// Per-frame on event-graph maps: follow ParticleTrigger state from the graph
// (covers every save/death restore path without extra hooks). The world clock
// itself advances in QuestScene::Advance for every map.
void SyncSceneWorldFx(world_fx::World& world,const hpvr::quest::MapEventGraph& graph){
    for(auto& e:world.emitters){
        const auto* node=graph.Find(e.actor_reference);
        if(!node||node->kind!=hpvr::quest::MapEventNodeKind::particle)continue;
        if(e.emitting!=node->active)hpvr::quest::particle_fx::SetEmission(e,node->active,world.clock);
        e.hidden=node->initial_hidden!=node->parity;
    }
}
