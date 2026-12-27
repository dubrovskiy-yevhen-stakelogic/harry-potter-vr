// Draws the static world cache (quest_static_world_gpu.inl). Included after QuestScene::State.

// The visible runs of one class with the pipeline that is bound; expects the static buffers and the world push constants.
void QuestScene::State::DrawWorldClass(VkCommandBuffer command,const perf::Frustum& frustum,static_world::Class surface)const{
    auto& eye=static_world.eye;
    static_world::RunOptions options;
    options.max_draws=surface==static_world::kPlain||surface==static_world::kPlainBack?128:32;
    options.minimum_angular_radius=eye.minimum_angular_radius;
    options.near_first=HPVR_PERF_SWITCH("order",1)!=0;
    const auto stats=static_world::VisibleRuns(static_world.world.clusters[surface],frustum,eye.position,options,eye.runs);
    for(const auto& run:eye.runs)vkCmdDrawIndexed(command,run.count,1,run.first,0,0);
    eye.total.visible+=stats.visible;eye.total.ranges+=stats.ranges;eye.total.vertices+=stats.vertices;
    eye.draws[surface]=stats.ranges;
}

// The opaque world except wood, then its sky room. With separate_wood the pass of quest_wood_pass.inl draws every
// reflecting floor, also those among the ordered and special faces.
void QuestScene::State::DrawStaticWorld(VkCommandBuffer command,const perf::Frustum& frustum,bool separate_wood)const{
    const auto& gpu=static_world;
    const VkPipeline full=separate_wood?wood.world:pipeline,special=separate_wood?wood.world_culled:mover_pipeline;
    gpu.eye.total={};gpu.eye.total.chunks=gpu.world.cluster_count();gpu.eye.draws={};
    constexpr VkDeviceSize offset=0;
    vkCmdBindVertexBuffers(command,0,1,&gpu.vertices,&offset);
    vkCmdBindIndexBuffer(command,gpu.indices,0,VK_INDEX_TYPE_UINT32);
    const auto range=[&](const perf::DrawRange& r){
        if(!r.count)return;
        vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,full);
        vkCmdDrawIndexed(command,r.count,1,r.first,0,0);
        ++gpu.eye.total.ranges;gpu.eye.total.vertices+=r.count;
    };
    range(gpu.world.ordered);
    const bool small=HPVR_PERF_SWITCH("worldfs",1)!=0;
    for(const auto surface:{static_world::kPlain,static_world::kMasked,static_world::kSpecial,static_world::kPlainBack}){
        if(surface==static_world::kPlainBack&&!HPVR_PERF_SWITCH("backs",1))continue;
        if(gpu.world.clusters[surface].empty())continue;
        const auto own=surface==static_world::kPlain||surface==static_world::kPlainBack?gpu.plain:surface==static_world::kMasked?gpu.masked:VK_NULL_HANDLE;
        vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,small&&own?own:special);
        DrawWorldClass(command,frustum,surface);
    }
    range(gpu.world.sky);  // at depth 0.99999 it only fills what the world left open
    vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
    vkCmdBindVertexBuffers(command,0,1,&vertex_buffer,&offset);
}

// The reflecting floors. Sets all it needs and leaves the scene pipeline and buffer bound, so it can move in the frame.
void QuestScene::State::DrawWorldWood(VkCommandBuffer command,const perf::Frustum& frustum)const{
    const auto& gpu=static_world;
    if(gpu.world.clusters[static_world::kWood].empty())return;
    constexpr VkDeviceSize offset=0;
    vkCmdPushConstants(command,pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(gpu.eye.view_projection),gpu.eye.view_projection.data());
    vkCmdPushConstants(command,pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,sizeof(float)*16,sizeof(gpu.eye.lights),&gpu.eye.lights);
    vkCmdBindVertexBuffers(command,0,1,&gpu.vertices,&offset);
    vkCmdBindIndexBuffer(command,gpu.indices,0,VK_INDEX_TYPE_UINT32);
    vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,mover_pipeline);
    DrawWorldClass(command,frustum,static_world::kWood);
    if(HPVR_PERF_SWITCH("backs",1))DrawWorldClass(command,frustum,static_world::kWoodBack);
    vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
    vkCmdBindVertexBuffers(command,0,1,&vertex_buffer,&offset);
}

#if defined(HPVR_DEVELOPER_MAPS)
// Once a second, both eyes of the same frame.
void LogStaticWorld(const StaticWorldGpu& gpu,unsigned eye){
    static std::chrono::steady_clock::time_point last{};static bool right=false;
    const auto now=std::chrono::steady_clock::now();
    if(eye==0){right=now-last>=std::chrono::seconds(1);if(right)last=now;}
    if(!right)return;
    const auto& e=gpu.eye;
    HPVR_LOGI("[hpvr.quest.world.static] eye=%u clusters=%zu visible=%zu draws=%zu vertices=%llu plain=%zu masked=%zu special=%zu wood=%zu backs=%zu",
        eye,e.total.chunks,e.total.visible,e.total.ranges,static_cast<unsigned long long>(e.total.vertices),
        e.draws[static_world::kPlain],e.draws[static_world::kMasked],e.draws[static_world::kSpecial],e.draws[static_world::kWood],
        e.draws[static_world::kPlainBack]+e.draws[static_world::kWoodBack]);
}
#endif
