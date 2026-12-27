// GPU half of hpvr/quest_static_world.h: the opaque world in device-local memory with one pipeline per class.
// Drawn by quest_static_world_draw.inl. Mirrors, collision and light keep using the cooked vertices.

inline constexpr bool kPerfSwitchesLive=false;

struct StaticWorldGpu {
    static_world::World<GpuVertex> world;  // kept on the CPU too: the GPU side can be created again without a load
    VkBuffer vertices=VK_NULL_HANDLE,indices=VK_NULL_HANDLE;
    VkDeviceMemory vertex_memory=VK_NULL_HANDLE,index_memory=VK_NULL_HANDLE;
    VkPipeline plain=VK_NULL_HANDLE,masked=VK_NULL_HANDLE;  // null, special, wood: the scene's mover pipeline (full shader, back faces culled)
    // What one eye's draws share; written at the start of its world pass.
    struct Eye {
        Matrix4 view_projection{};
        AuthoredDarkLightPush lights{};
        perf::Vec3 position{};
        float minimum_angular_radius=0;
        std::vector<static_world::Run> runs;
        perf::CullStats total;
        std::array<std::size_t,static_world::kClasses> draws{};
    };
    mutable Eye eye;  // RecordDraw is const
};

// World vertices with the flags PatchSurfaceVertices uploads; it works on mapped memory, this on the CPU.
std::vector<GpuVertex> StaticWorldVertices(const std::vector<GpuVertex>& vertices,std::uint32_t world_count){
    std::vector<GpuVertex> out(vertices.begin(),vertices.begin()+std::ptrdiff_t(std::min<std::size_t>(world_count,vertices.size())));
    const bool hide_sky=surface_pass::HasSkySheets(std::span<const GpuVertex>(out));
    for(auto& v:out)v.polygon_flags=UploadedSurfaceFlags(v,true,false,hide_sky);
    return out;
}

bool CreateStaticWorldBuffers(VkPhysicalDevice physical_device,VkDevice device,VkQueue queue,std::uint32_t queue_family,StaticWorldGpu* gpu){
    if(gpu->world.empty())return true;
    const VkDeviceSize vertex_bytes=gpu->world.vertices.size()*sizeof(GpuVertex),index_bytes=gpu->world.indices.size()*sizeof(std::uint32_t);
    VkBuffer staging=VK_NULL_HANDLE;VkDeviceMemory staging_memory=VK_NULL_HANDLE;VkCommandPool pool=VK_NULL_HANDLE;
    void* mapped=nullptr;
    bool ok=CreateBuffer(physical_device,device,vertex_bytes+index_bytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,&staging,&staging_memory)&&
        CreateBuffer(physical_device,device,vertex_bytes,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,&gpu->vertices,&gpu->vertex_memory)&&
        CreateBuffer(physical_device,device,index_bytes,VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,&gpu->indices,&gpu->index_memory)&&
        CheckVk(vkMapMemory(device,staging_memory,0,VK_WHOLE_SIZE,0,&mapped),"vkMapMemory(static world)");
    VkCommandBuffer command=VK_NULL_HANDLE;
    if(ok){
        std::memcpy(mapped,gpu->world.vertices.data(),static_cast<std::size_t>(vertex_bytes));
        std::memcpy(static_cast<std::uint8_t*>(mapped)+vertex_bytes,gpu->world.indices.data(),static_cast<std::size_t>(index_bytes));
        vkUnmapMemory(device,staging_memory);
        VkCommandPoolCreateInfo pool_info{};
        pool_info.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool_info.flags=VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;pool_info.queueFamilyIndex=queue_family;
        ok=CheckVk(vkCreateCommandPool(device,&pool_info,nullptr,&pool),"vkCreateCommandPool(static world)");
    }
    if(ok){
        VkCommandBufferAllocateInfo allocate{};
        allocate.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocate.commandPool=pool;allocate.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;allocate.commandBufferCount=1;
        VkCommandBufferBeginInfo begin{};
        begin.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        ok=CheckVk(vkAllocateCommandBuffers(device,&allocate,&command),"vkAllocateCommandBuffers(static world)")&&
            CheckVk(vkBeginCommandBuffer(command,&begin),"vkBeginCommandBuffer(static world)");
    }
    if(ok){
        const VkBufferCopy vertex_copy{0,0,vertex_bytes},index_copy{vertex_bytes,0,index_bytes};
        vkCmdCopyBuffer(command,staging,gpu->vertices,1,&vertex_copy);
        vkCmdCopyBuffer(command,staging,gpu->indices,1,&index_copy);
        VkMemoryBarrier barrier{};
        barrier.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER;barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask=VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_INDEX_READ_BIT;
        vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,0,1,&barrier,0,nullptr,0,nullptr);
        VkSubmitInfo submit{};
        submit.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO;submit.commandBufferCount=1;submit.pCommandBuffers=&command;
        ok=CheckVk(vkEndCommandBuffer(command),"vkEndCommandBuffer(static world)")&&
            CheckVk(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE),"vkQueueSubmit(static world)")&&
            CheckVk(vkQueueWaitIdle(queue),"vkQueueWaitIdle(static world)");
    }
    if(pool)vkDestroyCommandPool(device,pool,nullptr);
    if(staging)vkDestroyBuffer(device,staging,nullptr);
    if(staging_memory)vkFreeMemory(device,staging_memory,nullptr);
    return ok;  // DestroyGpu frees what was created
}

// `info` is the scene pipeline with back-face culling: the same state, only smaller shaders.
bool CreateStaticWorldPipelines(VkDevice device,const VkGraphicsPipelineCreateInfo& info,bool abyss_fog,StaticWorldGpu* gpu){
    if(gpu->world.empty())return true;
    const auto vertex=CreateShaderModule(device,kWorldSurfaceVertexSpirv,kWorldSurfaceVertexSpirvSize);
    if(!vertex)return false;
    const auto create=[&](const unsigned char* code,std::size_t bytes,VkPipeline* pipeline){
        const auto module=CreateShaderModule(device,code,bytes);
        if(!module)return false;
        std::array<VkPipelineShaderStageCreateInfo,2> stages{info.pStages[0],info.pStages[1]};
        stages[0].module=vertex;stages[1].module=module;
        auto own=info;own.pStages=stages.data();
        const bool ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&own,nullptr,pipeline),"vkCreateGraphicsPipelines(static world)");
        vkDestroyShaderModule(device,module,nullptr);
        return ok;
    };
    // Masked faces in the fog are few: they stay with the full shader.
    const bool ok=abyss_fog?create(kWorldPlainFogFragmentSpirv,kWorldPlainFogFragmentSpirvSize,&gpu->plain):
        create(kWorldPlainFragmentSpirv,kWorldPlainFragmentSpirvSize,&gpu->plain)&&
        create(kWorldMaskedFragmentSpirv,kWorldMaskedFragmentSpirvSize,&gpu->masked);
    vkDestroyShaderModule(device,vertex,nullptr);
    return ok;
}

void DestroyStaticWorld(VkDevice device,StaticWorldGpu* gpu){
    for(auto* pipeline:{&gpu->plain,&gpu->masked}){if(*pipeline)vkDestroyPipeline(device,*pipeline,nullptr);*pipeline=VK_NULL_HANDLE;}
    for(auto* buffer:{&gpu->vertices,&gpu->indices}){if(*buffer)vkDestroyBuffer(device,*buffer,nullptr);*buffer=VK_NULL_HANDLE;}
    for(auto* memory:{&gpu->vertex_memory,&gpu->index_memory}){if(*memory)vkFreeMemory(device,*memory,nullptr);*memory=VK_NULL_HANDLE;}
}
