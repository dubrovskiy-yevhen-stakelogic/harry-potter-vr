// Included after QuestScene::State. Runs once per tick on
// kMapActorMeshSwaps rows; also the reset path, because a restart restores the
// table and this puts the authored geometry back.
template<class SceneState>
void SyncMeshVariants(SceneState& s){
    auto& draws=s.character_draws;
    const auto index_of=[&](std::int32_t reference){return static_cast<std::size_t>(
        std::ranges::find(draws,reference,&CharacterDraw::actor_reference)-draws.begin());};
    const auto exchange=[&](std::size_t a,std::size_t b){
        std::swap(draws[a].clips,draws[b].clips);std::swap(draws[a].first_vertex,draws[b].first_vertex);
        std::swap(draws[a].vertex_count,draws[b].vertex_count);
        std::swap(draws[a].visual_minimum,draws[b].visual_minimum);std::swap(draws[a].visual_maximum,draws[b].visual_maximum);
        if(std::max(a,b)<s.culling.characters.size())std::swap(s.culling.characters[a],s.culling.characters[b]);
    };
    const auto& table=HasFire1Runtime(s.map_id)?s.fire1.level.meshes:s.mesh_variants.table;
    for(const auto& v:s.mesh_variants.plan){
        const auto target=index_of(v.target);if(target>=draws.size())continue;
        auto& draw=draws[target];
        const auto wanted=mesh_variants::Wanted(s.mesh_variants.plan,table,v.target);
        if(draw.mesh_variant==wanted)continue;
        if(draw.mesh_variant)if(const auto old=index_of(draw.mesh_variant);old<draws.size())exchange(target,old);
        draw.mesh_variant=0;
        if(wanted){const auto next=index_of(wanted);if(next>=draws.size())continue;exchange(target,next);draw.mesh_variant=wanted;}
        if(!draw.clips.contains(draw.active_clip)){draw.active_clip="breathe";draw.animation_loop=true;}
        draw.animation_time=0;
        HPVR_LOGI("[hpvr.quest.mesh_swap] actor=%d variant=%s vertices=%u",v.target,wanted?wanted==v.reference?v.mesh.c_str():"other":"authored",draw.vertex_count);
    }
}
