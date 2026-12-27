// Draws of baked meshes in the eye pass: the scene names a pipeline and a cooked vertex range as before, MeshDraws
// draws the same faces from the mesh cache, or leaves them out when their box is outside the view.
class QuestScene::MeshDraws {
public:
    MeshDraws(VkCommandBuffer command,const State& state):command_(command),state_(state),
        cached_(state.meshes.buffer&&(state.meshes.compact||HPVR_PERF_SWITCH("mesh",1))),cull_(HPVR_PERF_SWITCH("meshcull",1)!=0),reorder_(HPVR_PERF_SWITCH("meshorder",1)!=0){}
    // What the pipeline is for the draws that follow.
    void Bind(VkPipeline scene){
        scene_=scene;twin_=nullptr;
        if(!cached_){Pipeline(scene);return;}
        for(const auto& twin:state_.meshes.twins)if(twin.scene==scene)twin_=&twin;
    }
    // The dark-light push of the draws that follow has a light in reach.
    void Lights(bool any){lights_=any;}
    void Draw(const Matrix4& mvp,std::uint32_t count,std::uint32_t first){
        if(!count)return;
        if(!cached_||!twin_||!state_.meshes.cache.Covers(first,count)){
            Scene();Push(mvp);
            vkCmdDraw(command_,count,1,state_.meshes.InScene(first),0);
            return;
        }
        const auto& gpu=state_.meshes;bool pushed=false;
        mesh_cache::Pieces(gpu.cache,first,count,[&](const mesh_cache::Piece& piece){
            const auto& mesh=*piece.mesh;
            if(cull_&&mesh_cache::Outside(mvp,gpu.cache.boxes[piece.range->first_box+piece.frame]))return;
            const bool whole=piece.count==mesh.corners;
            if(whole&&!mesh.ordered)return;  // collision only
            if(!pushed){Push(mvp);pushed=true;}
            Pipeline(twin_->pipelines[(lights_?1U:0U)|(twin_->cooked_order||(mesh.flags&2U)?2U:0U)]);
            Bind(command_,gpu,piece,&indices_);vertices_=false;
            if(whole&&!twin_->cooked_order&&reorder_)vkCmdDrawIndexed(command_,mesh.ordered,1,mesh.first_index+mesh.corners,0,0);
            else vkCmdDrawIndexed(command_,piece.count,1,mesh.first_index+piece.corner,0,0);
        });
    }
    // For code that binds its own vertices: the scene pipeline and buffer are bound after this call. When that code is
    // done, Changed() says that anything may be bound now.
    void Scene(){
        Pipeline(scene_);
        if(!vertices_){constexpr VkDeviceSize offset=0;vkCmdBindVertexBuffers(command_,0,1,&state_.vertex_buffer,&offset);vertices_=true;}
    }
    void Changed(){pipeline_=VK_NULL_HANDLE;vertices_=indices_=false;}

    static void Bind(VkCommandBuffer command,const MeshCacheGpu& gpu,const mesh_cache::Piece& piece,bool* indices){
        const std::array<VkBuffer,2> buffers{gpu.buffer,gpu.buffer};
        const std::array<VkDeviceSize,2> offsets{
            (piece.range->first_vertex+VkDeviceSize(piece.frame)*piece.mesh->vertices)*sizeof(mesh_cache::FrameVertex),
            gpu.faces_at+VkDeviceSize(piece.mesh->first_face)*sizeof(mesh_cache::FaceVertex)};
        vkCmdBindVertexBuffers(command,0,2,buffers.data(),offsets.data());
        if(!*indices)vkCmdBindIndexBuffer(command,gpu.buffer,gpu.indices_at,VK_INDEX_TYPE_UINT16);
        *indices=true;
    }
private:
    void Pipeline(VkPipeline pipeline){
        if(pipeline!=pipeline_)vkCmdBindPipeline(command_,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
        pipeline_=pipeline;
    }
    void Push(const Matrix4& mvp){
        vkCmdPushConstants(command_,state_.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(float)*mvp.size(),mvp.data());
    }
    VkCommandBuffer command_;const State& state_;
    const bool cached_,cull_,reorder_;
    const MeshCacheGpu::Twin* twin_=nullptr;
    VkPipeline scene_=VK_NULL_HANDLE,pipeline_=VK_NULL_HANDLE;
    bool lights_=false,vertices_=false,indices_=false;
};

void QuestScene::State::BuildMeshes(){
    meshes.cache={};meshes.kept.clear();meshes.kept_vertices=meshes.front_shift=0;meshes.compact=false;
    if(!kMeshSwitchesLive&&!HPVR_PERF_SWITCH("mesh",1))return;
    const auto begin=std::chrono::steady_clock::now();
    std::vector<mesh_cache::Source> extra;
    for(const auto& k:knight_heads.heads)extra.push_back({{{k.first,k.count,4U*kKnightTurnFrames}}});
    for(const auto& visual:{remchase.remembrall_mesh,remchase.bludger_mesh})extra.push_back({{{visual.first,visual.count,1}}});
    for(const auto& [name,mesh]:fx_props.meshes)extra.push_back({{{mesh.first,mesh.count,1}}});
    for(const auto& visual:{return_scroll,return_apple})extra.push_back({{{visual.first,visual.count,1}}});
    mesh_cache::Source cracker;
    for(const auto& [name,clip]:return_cracker.clips)cracker.blocks.push_back({clip.first_vertex,static_cast<std::uint32_t>(return_cracker.count),clip.frame_count});
    extra.push_back(std::move(cracker));
    meshes.cache=BuildMeshCache(vertices,map_vertex_count,fixture_vertex_count,challenge.props,knights,doors,character_draws,beans,extra);
    const auto& cache=meshes.cache;
    // What no mesh covers.
    std::vector<std::pair<std::uint32_t,std::uint32_t>> covered;
    for(const auto& range:cache.ranges)covered.push_back({range.first,range.end()});
    for(const auto& door:doors)if(door.collision_only)covered.push_back({door.first_vertex,door.first_vertex+door.vertex_count});
    covered.push_back({static_cast<std::uint32_t>(vertices.size()),static_cast<std::uint32_t>(vertices.size())});
    std::ranges::sort(covered);
    std::uint32_t at=0;
    for(const auto& [from,to]:covered){
        if(from>at){meshes.kept.push_back({at,from-at,meshes.kept_vertices});meshes.kept_vertices+=from-at;}
        at=std::max(at,to);
    }
    // The small buffer needs every mesh cached, the world at its start and the whole menu in one kept range.
    const auto front=std::ranges::find_if(front_draws,[](const auto& entry){return entry.second.count!=0;});
    const auto menu=front==front_draws.end()?meshes.kept.end():std::ranges::find_if(meshes.kept,[&](const auto& k){
        return front->second.first>=k.first&&front->second.first-k.first<k.count;});
    const bool fits=!cache.empty()&&!cache.rejected&&!meshes.kept.empty()&&meshes.kept.front().first==0&&meshes.kept.front().count>=map_vertex_count&&
        std::ranges::all_of(front_draws,[&](const auto& entry){const auto& range=entry.second;
            return !range.count||(menu!=meshes.kept.end()&&range.first>=menu->first&&std::uint64_t(range.first)+range.count<=std::uint64_t(menu->first)+menu->count);});
    // Test builds: a level loaded with mesh=0 keeps the full buffer; to switch mesh inside a level set meshkeep=1 before the load.
    if(fits&&(!kMeshSwitchesLive||!HPVR_PERF_SWITCH("meshkeep",HPVR_PERF_SWITCH("mesh",1)?0:1))){
        meshes.compact=true;
        if(front!=front_draws.end())meshes.front_shift=menu->first-menu->at;
        for(auto& [key,range]:front_draws)range.first-=meshes.front_shift;
    }
    std::size_t corners=0,welded=0;for(const auto& mesh:cache.meshes){corners+=mesh.corners;welded+=mesh.vertices;}
    HPVR_LOGI("[hpvr.quest.meshes] status=BUILT map=%u meshes=%zu frames=%zu vertices_one_frame=%zu welded=%zu rejected=%zu small_buffer=%d bytes=%zu scene_vertices=%u of %zu ms=%lld",
        map_id,cache.meshes.size(),cache.boxes.size(),corners,welded,cache.rejected,meshes.compact?1:0,
        cache.frame_vertices.size()*sizeof(mesh_cache::FrameVertex)+cache.faces.size()*sizeof(mesh_cache::FaceVertex)+cache.indices.size()*sizeof(std::uint16_t),
        meshes.kept_vertices,vertices.size(),
        static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-begin).count()));
#ifdef HPVR_DEVELOPER_MAPS
    if(HPVR_PERF_SWITCH("meshverify",0)){
        const auto error=MeshCacheError(vertices,cache,MeshFlags(vertices,doors));
        HPVR_LOGI("[hpvr.quest.meshes] verify=%s map=%u world=%u front=%u %s",error.empty()?"PASS":"FAIL",map_id,map_vertex_count,front_vertex_count,error.c_str());
        for(const auto& k:meshes.kept)HPVR_LOGI("[hpvr.quest.meshes] kept first=%u count=%u",k.first,k.count);
    }
#endif
}

// Everything that is written once and only drawn from then on.
bool QuestScene::State::UploadMeshes(){
    VkDeviceSize mesh_bytes=0;
    if(!CreateMeshBuffer(physical_device,device,&meshes,&mesh_bytes))return false;
    constexpr VkBufferUsageFlags kVertices=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    std::vector<DeviceLocalMove> moves{{&meshes.buffer,&meshes.memory,mesh_bytes,kVertices|VK_BUFFER_USAGE_INDEX_BUFFER_BIT}};
    if(HPVR_PERF_SWITCH("devlocal",1)){
        if(meshes.compact)moves.push_back({&vertex_buffer,&vertex_memory,VkDeviceSize(meshes.kept_vertices)*sizeof(GpuVertex),kVertices});
        moves.push_back({&sky_backdrop_buffer,&sky_backdrop_memory,VkDeviceSize(sky_prepass_vertices+backdrop_prepass_vertices)*sizeof(GpuVertex),kVertices});
        moves.push_back({&surface_pass.buffer,&surface_pass.memory,surface_pass.bytes,kVertices});
        moves.push_back({&broom_avatar_buffer,&broom_avatar_memory,broom_avatar.vertices.size()*sizeof(GpuVertex),kVertices});
    }
    MoveToDeviceLocal(physical_device,device,queue,queue_family,moves);
    // The CPU copies of the streams stay for a second CreateGpu after a failed map change.
    return true;
}
