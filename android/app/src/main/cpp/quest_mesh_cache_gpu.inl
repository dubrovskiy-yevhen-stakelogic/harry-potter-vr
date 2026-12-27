// GPU half of hpvr/quest_mesh_cache.h: one device-local buffer (vertices of every baked frame, what the frames share,
// 16-bit indices) and a twin of each scene pipeline that reads it. Drawn through MeshDraws in quest_mesh_cache_draw.inl.
#ifdef HPVR_PERF_SWITCH_LIVE
inline constexpr bool kMeshSwitchesLive=true;   // both paths stay loaded
#else
inline constexpr bool kMeshSwitchesLive=false;
#endif

struct MeshCacheGpu {
    mesh_cache::Cache cache;  // kept: a failed map change creates the GPU side again without a load
    // Without the old path the scene buffer holds only what no mesh covers: the world, water, the menu.
    struct Kept { std::uint32_t first=0,count=0,at=0; };  // cooked vertices `first`.. are at `at`.. in that buffer
    std::vector<Kept> kept;
    std::uint32_t kept_vertices=0;
    std::uint32_t front_shift=0;  // front_draws count in the scene buffer: + this is the cooked vertex
    bool compact=false;
    VkBuffer buffer=VK_NULL_HANDLE;VkDeviceMemory memory=VK_NULL_HANDLE;
    VkDeviceSize faces_at=0,indices_at=0;
    struct Twin {
        VkPipeline scene=VK_NULL_HANDLE;           // drawn instead of this one
        bool cooked_order=false;                   // blended: the faces as cooked
        std::array<VkPipeline,4> pipelines{};      // 1: movers in reach of a dark light, 2: masked faces
    };
    std::vector<Twin> twins;
    VkPipeline mirror=VK_NULL_HANDLE;
    [[nodiscard]] std::uint32_t InScene(std::uint32_t vertex)const{
        if(compact)for(const auto& k:kept)if(vertex>=k.first&&vertex-k.first<k.count)return k.at+(vertex-k.first);
        return vertex;
    }
};

struct MeshVertexInput {
    std::array<VkVertexInputBindingDescription,2> bindings{{{0,sizeof(mesh_cache::FrameVertex),VK_VERTEX_INPUT_RATE_VERTEX},
        {1,sizeof(mesh_cache::FaceVertex),VK_VERTEX_INPUT_RATE_VERTEX}}};
    // Location 5 is the light map: no mesh has one, the shaders leave it out.
    std::array<VkVertexInputAttributeDescription,7> attributes{{
        {0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(mesh_cache::FrameVertex,position)},
        {1,1,VK_FORMAT_R32G32_SFLOAT,offsetof(mesh_cache::FaceVertex,texture_uv)},
        {2,1,VK_FORMAT_R16_UINT,offsetof(mesh_cache::FaceVertex,texture_layer)},
        {3,1,VK_FORMAT_R32_UINT,offsetof(mesh_cache::FaceVertex,polygon_flags)},
        {4,0,VK_FORMAT_R32_UINT,offsetof(mesh_cache::FrameVertex,packed_light)},
        {5,1,VK_FORMAT_R32G32_SFLOAT,offsetof(mesh_cache::FaceVertex,texture_uv)},
        {6,1,VK_FORMAT_R16_UINT,offsetof(mesh_cache::FaceVertex,has_lightmap)}}};
    VkPipelineVertexInputStateCreateInfo info{};
    MeshVertexInput(){
        info.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        info.vertexBindingDescriptionCount=static_cast<std::uint32_t>(bindings.size());info.pVertexBindingDescriptions=bindings.data();
        info.vertexAttributeDescriptionCount=static_cast<std::uint32_t>(attributes.size());info.pVertexAttributeDescriptions=attributes.data();
    }
    MeshVertexInput(const MeshVertexInput&)=delete;
    MeshVertexInput& operator=(const MeshVertexInput&)=delete;
};

// A host buffer that is never written again moves to device-local memory. `usage` needs TRANSFER_SRC on the old one.
struct DeviceLocalMove { VkBuffer* buffer;VkDeviceMemory* memory;VkDeviceSize bytes;VkBufferUsageFlags usage; };
// A buffer that cannot move stays where it is and draws as before.
void MoveToDeviceLocal(VkPhysicalDevice physical_device,VkDevice device,VkQueue queue,std::uint32_t queue_family,std::span<const DeviceLocalMove> moves){
    struct Copy { VkBuffer buffer=VK_NULL_HANDLE;VkDeviceMemory memory=VK_NULL_HANDLE; };
    std::vector<Copy> copies(moves.size());
    VkCommandPool pool=VK_NULL_HANDLE;VkCommandBuffer command=VK_NULL_HANDLE;
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags=VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;pool_info.queueFamilyIndex=queue_family;
    bool ok=CheckVk(vkCreateCommandPool(device,&pool_info,nullptr,&pool),"vkCreateCommandPool(static buffers)");
    if(ok){
        VkCommandBufferAllocateInfo allocate{};
        allocate.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocate.commandPool=pool;allocate.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;allocate.commandBufferCount=1;
        VkCommandBufferBeginInfo begin{};
        begin.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        ok=CheckVk(vkAllocateCommandBuffers(device,&allocate,&command),"vkAllocateCommandBuffers(static buffers)")&&
            CheckVk(vkBeginCommandBuffer(command,&begin),"vkBeginCommandBuffer(static buffers)");
    }
    if(ok){
        for(std::size_t i=0;i<moves.size();++i){
            const auto& move=moves[i];
            if(!*move.buffer||!move.bytes||!CreateBuffer(physical_device,device,move.bytes,move.usage|VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,&copies[i].buffer,&copies[i].memory))continue;
            const VkBufferCopy whole{0,0,move.bytes};
            vkCmdCopyBuffer(command,*move.buffer,copies[i].buffer,1,&whole);
        }
        VkMemoryBarrier barrier{};
        barrier.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER;barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask=VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_INDEX_READ_BIT;
        vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,0,1,&barrier,0,nullptr,0,nullptr);
        VkSubmitInfo submit{};
        submit.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO;submit.commandBufferCount=1;submit.pCommandBuffers=&command;
        ok=CheckVk(vkEndCommandBuffer(command),"vkEndCommandBuffer(static buffers)")&&
            CheckVk(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE),"vkQueueSubmit(static buffers)")&&
            CheckVk(vkQueueWaitIdle(queue),"vkQueueWaitIdle(static buffers)");
    }
    for(std::size_t i=0;i<moves.size();++i){
        if(ok&&copies[i].buffer){std::swap(copies[i].buffer,*moves[i].buffer);std::swap(copies[i].memory,*moves[i].memory);}
        if(copies[i].buffer)vkDestroyBuffer(device,copies[i].buffer,nullptr);
        if(copies[i].memory)vkFreeMemory(device,copies[i].memory,nullptr);
    }
    if(pool)vkDestroyCommandPool(device,pool,nullptr);
}

bool CreateMeshBuffer(VkPhysicalDevice physical_device,VkDevice device,MeshCacheGpu* gpu,VkDeviceSize* bytes){
    const auto& c=gpu->cache;*bytes=0;
    if(c.empty())return true;
    const VkDeviceSize frames=c.frame_vertices.size()*sizeof(mesh_cache::FrameVertex),faces=c.faces.size()*sizeof(mesh_cache::FaceVertex),
        indices=c.indices.size()*sizeof(std::uint16_t);
    gpu->faces_at=frames;gpu->indices_at=frames+faces;*bytes=frames+faces+indices;
    void* mapped=nullptr;
    if(!CreateBuffer(physical_device,device,*bytes,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,&gpu->buffer,&gpu->memory)||
        !CheckVk(vkMapMemory(device,gpu->memory,0,*bytes,0,&mapped),"vkMapMemory(meshes)"))return false;
    auto* out=static_cast<std::uint8_t*>(mapped);
    std::memcpy(out,c.frame_vertices.data(),static_cast<std::size_t>(frames));
    std::memcpy(out+frames,c.faces.data(),static_cast<std::size_t>(faces));
    std::memcpy(out+frames+faces,c.indices.data(),static_cast<std::size_t>(indices));
    vkUnmapMemory(device,gpu->memory);
    return true;
}

// Constants of the mesh shaders, see hogwarts.vert and hogwarts.frag.
struct MeshShaderConstants {
    struct Values { VkBool32 mesh=VK_TRUE,fog=VK_FALSE,lights=VK_FALSE,cutout=VK_TRUE; } values;
    std::array<VkSpecializationMapEntry,4> entries{{{8,offsetof(Values,mesh),sizeof(VkBool32)},{9,offsetof(Values,fog),sizeof(VkBool32)},
        {10,offsetof(Values,lights),sizeof(VkBool32)},{11,offsetof(Values,cutout),sizeof(VkBool32)}}};
    VkSpecializationInfo info{static_cast<std::uint32_t>(entries.size()),entries.data(),sizeof(Values),&values};
    MeshShaderConstants()=default;
    MeshShaderConstants(const MeshShaderConstants&)=delete;
    MeshShaderConstants& operator=(const MeshShaderConstants&)=delete;
};

// `info` is any scene pipeline of the eye pass; the states that differ between the scene pipelines are set here.
struct ScenePipelines { VkPipeline scene,mover,ghost,ghost_equal,ghost_prepass; };
bool CreateMeshPipelines(VkDevice device,const VkGraphicsPipelineCreateInfo& info,const ScenePipelines& scene,bool fog,bool dark_lights,MeshCacheGpu* gpu){
    if(gpu->cache.empty())return true;
    const MeshVertexInput input;MeshShaderConstants constants;constants.values.fog=fog?VK_TRUE:VK_FALSE;
    std::array<VkPipelineShaderStageCreateInfo,2> stages{info.pStages[0],info.pStages[1]};
    for(auto& stage:stages)stage.pSpecializationInfo=&constants.info;
    auto raster=*info.pRasterizationState;auto depth=*info.pDepthStencilState;auto attachment=*info.pColorBlendState->pAttachments;
    auto blend=*info.pColorBlendState;blend.pAttachments=&attachment;
    auto own=info;
    own.pStages=stages.data();own.pVertexInputState=&input.info;own.pRasterizationState=&raster;own.pDepthStencilState=&depth;own.pColorBlendState=&blend;
    constexpr VkColorComponentFlags kAll=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT|VK_COLOR_COMPONENT_A_BIT;
    bool ok=true;
    const auto add=[&](VkPipeline twin_of,VkCullModeFlags cull,VkCompareOp compare,bool writes_depth,bool blended,VkColorComponentFlags color,bool opaque){
        raster.cullMode=cull;
        depth.depthTestEnable=VK_TRUE;depth.depthCompareOp=compare;depth.depthWriteEnable=writes_depth?VK_TRUE:VK_FALSE;
        attachment={};attachment.colorWriteMask=color;attachment.blendEnable=blended?VK_TRUE:VK_FALSE;
        attachment.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;attachment.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        attachment.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;attachment.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        attachment.colorBlendOp=attachment.alphaBlendOp=VK_BLEND_OP_ADD;
        MeshCacheGpu::Twin twin;twin.scene=twin_of;twin.cooked_order=!opaque;
        for(unsigned kind=0;kind<twin.pipelines.size();++kind){
            const bool lights=(kind&1U)!=0U,masked=(kind&2U)!=0U;
            if((lights&&!(dark_lights&&opaque))||(!masked&&!opaque))continue;
            constants.values.lights=lights?VK_TRUE:VK_FALSE;constants.values.cutout=masked?VK_TRUE:VK_FALSE;
            ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&own,nullptr,&twin.pipelines[kind]),"vkCreateGraphicsPipelines(mesh)")&&ok;
        }
        gpu->twins.push_back(twin);
    };
    add(scene.scene,VK_CULL_MODE_NONE,VK_COMPARE_OP_LESS,true,false,kAll,true);
    add(scene.mover,VK_CULL_MODE_BACK_BIT,VK_COMPARE_OP_LESS,true,false,kAll,true);
    add(scene.ghost,VK_CULL_MODE_NONE,VK_COMPARE_OP_LESS,false,true,kAll,false);
    add(scene.ghost_equal,VK_CULL_MODE_NONE,VK_COMPARE_OP_LESS_OR_EQUAL,false,true,kAll,false);
    add(scene.ghost_prepass,VK_CULL_MODE_NONE,VK_COMPARE_OP_LESS,true,false,0,false);
    return ok;
}

// `info` draws the opaque part of a mirror capture.
bool CreateMeshMirrorPipeline(VkDevice device,const VkGraphicsPipelineCreateInfo& info,MeshCacheGpu* gpu){
    if(gpu->cache.empty())return true;
    const MeshVertexInput input;auto own=info;own.pVertexInputState=&input.info;
    return CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&own,nullptr,&gpu->mirror),"vkCreateGraphicsPipelines(mesh mirror)");
}

void DestroyMeshCache(VkDevice device,MeshCacheGpu* gpu){
    for(auto& twin:gpu->twins)for(const auto pipeline:twin.pipelines)if(pipeline)vkDestroyPipeline(device,pipeline,nullptr);
    gpu->twins.clear();
    if(gpu->mirror)vkDestroyPipeline(device,gpu->mirror,nullptr);
    if(gpu->buffer)vkDestroyBuffer(device,gpu->buffer,nullptr);
    if(gpu->memory)vkFreeMemory(device,gpu->memory,nullptr);
    gpu->mirror=VK_NULL_HANDLE;gpu->buffer=VK_NULL_HANDLE;gpu->memory=VK_NULL_HANDLE;
}

// The cooked vertices the scene buffer still needs, with the flags PatchSurfaceVertices gives them.
void CopyKeptVertices(const std::vector<GpuVertex>& vertices,std::uint32_t world_count,const MeshCacheGpu& gpu,bool hide_sky,GpuVertex* mapped){
    for(const auto& k:gpu.kept)for(std::uint32_t i=0;i<k.count;++i){
        auto v=vertices[k.first+i];v.polygon_flags=UploadedSurfaceFlags(v,k.first+i<world_count,false,hide_sky);
        mapped[k.at+i]=v;
    }
}
