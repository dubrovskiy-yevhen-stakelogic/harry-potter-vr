// GPU half of hpvr/quest_surface_pass.h: translucent and modulated BSP/mover faces are
// taken out of the opaque draws (PF_Invisible in the uploaded copy only) and blended after the opaque
// scene and the planar mirrors, before the ghosts and particles. No render target or extra pass:
// the same shaders with three more pipelines. Alpha keeps the reflection-history mask.
static_assert(surface_pass::kPanUnitsPerTexture==2048.0F&&surface_pass::kFlipbookFrames==wand::kHp1FireFrames&&
    surface_pass::kFlipbook==wand::kHp1SurfaceFlipbook&&surface_pass::kWet==wand::kHp1SurfaceWet&&surface_pass::kSky==kBroomSkyFlag);

struct SurfacePassGpu {
    surface_pass::Pass<GpuVertex> pass;
    VkBuffer buffer=VK_NULL_HANDLE;
    VkDeviceMemory memory=VK_NULL_HANDLE;
    VkDeviceSize bytes=0;
    VkPipeline translucent=VK_NULL_HANDLE,modulated=VK_NULL_HANDLE,sky=VK_NULL_HANDLE;
    VkPipeline sky_behind=VK_NULL_HANDLE;  // the same sheets where nothing else was drawn (quest_sky_window.inl)
};

// Clock shared by auto-pan, wet ripple and fire frames; only the dark-light slot 1 colour is free on
// draws without lights (its radius stays 0, or carries an actor opacity).
void SetSurfaceClock(AuthoredDarkLightPush& push,double seconds){
    const double clock=std::fmod(std::max(0.0,seconds),surface_pass::kClockPeriodSeconds);
    push.color_strength[1]={float(clock),float(std::fmod(std::floor(clock*surface_pass::kFlipbookFramesPerSecond),surface_pass::kFlipbookFrames)),0,0};
}

// Flags of one vertex as the shaders see them.
std::uint32_t UploadedSurfaceFlags(const GpuVertex& v,bool world,bool mover,bool hide_sky){
    auto flags=surface_pass::GpuFlags(v.polygon_flags,world,mover,v.has_lightmap!=0);
    if((world||mover)&&(surface_pass::BlendOf(v.polygon_flags)!=surface_pass::Blend::opaque||
        (hide_sky&&(flags&surface_pass::kSky))))flags|=surface_pass::kInvisible;
    else flags&=~surface_pass::kTranslucent;  // mirrors stay opaque: their alpha is the wood mask, not a cover
    return flags;
}

// Uploaded copy of the scene vertices: `mapped` already holds `vertices`.
void PatchSurfaceVertices(const std::vector<GpuVertex>& vertices,std::uint32_t world_count,const std::vector<DoorDraw>& doors,
    bool hide_sky,GpuVertex* mapped){
    const auto patch=[&](std::size_t i,bool world,bool mover){
        const auto flags=UploadedSurfaceFlags(vertices[i],world,mover,hide_sky);
        if(flags!=vertices[i].polygon_flags)mapped[i].polygon_flags=flags;
    };
    for(std::size_t i=0;i<vertices.size();++i)patch(i,i<world_count,false);
    for(const auto& door:doors)if(!door.collision_only)
        for(std::size_t i=door.first_vertex;i<std::min(vertices.size(),std::size_t(door.first_vertex)+door.vertex_count);++i)patch(i,false,true);
}

bool CreateSurfacePass(VkPhysicalDevice physical_device,VkDevice device,const std::vector<GpuVertex>& vertices,
    std::uint32_t world_count,const std::vector<DoorDraw>& doors,SurfacePassGpu* gpu){
    gpu->pass=surface_pass::Build(std::span<const GpuVertex>(vertices),world_count,std::span<const DoorDraw>(doors));
    std::size_t door_faces=0;
    for(const auto& door:gpu->pass.doors)door_faces+=(door.modulated.count+door.translucent.count)/3;
    HPVR_LOGI("[hpvr.quest.surface.pass] status=READY modulated=%u translucent=%u sky=%u doors=%zu door_triangles=%zu",
        gpu->pass.modulated.count/3,gpu->pass.translucent.count/3,gpu->pass.sky.count/3,gpu->pass.doors.size(),door_faces);
    if(gpu->pass.empty())return true;
    const VkDeviceSize bytes=gpu->pass.vertices.size()*sizeof(GpuVertex);
    void* mapped=nullptr;
    gpu->bytes=bytes;
    if(!CreateBuffer(physical_device,device,bytes,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,&gpu->buffer,&gpu->memory)||
        !CheckVk(vkMapMemory(device,gpu->memory,0,bytes,0,&mapped),"vkMapMemory(surface pass)"))return false;
    std::memcpy(mapped,gpu->pass.vertices.data(),static_cast<std::size_t>(bytes));
    vkUnmapMemory(device,gpu->memory);
    gpu->pass.vertices.clear();gpu->pass.vertices.shrink_to_fit();
    return true;
}

// `info` is the scene pipeline; its depth, blend and rasterization states are restored before returning.
bool CreateSurfacePipelines(VkDevice device,const VkGraphicsPipelineCreateInfo& info,VkPipelineDepthStencilStateCreateInfo& depth,
    VkPipelineColorBlendAttachmentState& attachment,VkPipelineRasterizationStateCreateInfo& rasterization,SurfacePassGpu* gpu){
    const auto old_depth=depth;const auto old_attachment=attachment;const auto old_raster=rasterization;
    depth.depthTestEnable=VK_TRUE;depth.depthWriteEnable=VK_FALSE;depth.depthCompareOp=VK_COMPARE_OP_LESS_OR_EQUAL;
    rasterization.cullMode=VK_CULL_MODE_BACK_BIT;  // two-sided faces have both windings in the buffer
    attachment.blendEnable=VK_TRUE;
    attachment.colorBlendOp=attachment.alphaBlendOp=VK_BLEND_OP_ADD;
    attachment.srcAlphaBlendFactor=VK_BLEND_FACTOR_ZERO;attachment.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
    attachment.srcColorBlendFactor=VK_BLEND_FACTOR_ONE;attachment.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    bool ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&info,nullptr,&gpu->translucent),"vkCreateGraphicsPipelines(translucent)");
    attachment.srcColorBlendFactor=VK_BLEND_FACTOR_DST_COLOR;attachment.dstColorBlendFactor=VK_BLEND_FACTOR_SRC_COLOR;
    ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&info,nullptr,&gpu->modulated),"vkCreateGraphicsPipelines(modulated)")&&ok;
    attachment.srcColorBlendFactor=VK_BLEND_FACTOR_ONE;attachment.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    depth.depthTestEnable=VK_FALSE;rasterization.cullMode=VK_CULL_MODE_NONE;
    ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&info,nullptr,&gpu->sky),"vkCreateGraphicsPipelines(sky sheets)")&&ok;
    depth.depthTestEnable=VK_TRUE;
    ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&info,nullptr,&gpu->sky_behind),"vkCreateGraphicsPipelines(sky sheets behind)")&&ok;
    depth=old_depth;attachment=old_attachment;rasterization=old_raster;
    return ok;
}

void DestroySurfacePass(VkDevice device,SurfacePassGpu* gpu){
    for(auto pipeline:{gpu->translucent,gpu->modulated,gpu->sky,gpu->sky_behind})if(pipeline)vkDestroyPipeline(device,pipeline,nullptr);
    if(gpu->buffer)vkDestroyBuffer(device,gpu->buffer,nullptr);
    if(gpu->memory)vkFreeMemory(device,gpu->memory,nullptr);
    *gpu={};
}

// Expects the scene descriptor set and full viewport; leaves the scene pipeline and buffer bound.
void RecordSurfacePass(VkCommandBuffer command,VkPipelineLayout layout,VkPipeline scene_pipeline,VkBuffer scene_buffer,
    const SurfacePassGpu& gpu,const std::vector<DoorDraw>& doors,const std::vector<SceneLight>& dark_lights,
    const Matrix4& view_projection,const AuthoredDarkLightPush& world_push,double seconds){
    if(!gpu.buffer||(!gpu.pass.modulated.count&&!gpu.pass.translucent.count&&gpu.pass.doors.empty()))return;
    constexpr VkDeviceSize offset=0;
    vkCmdBindVertexBuffers(command,0,1,&gpu.buffer,&offset);
    const auto push=[&](const Matrix4& mvp,const AuthoredDarkLightPush& lights){
        vkCmdPushConstants(command,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(float)*mvp.size(),mvp.data());
        vkCmdPushConstants(command,layout,VK_SHADER_STAGE_VERTEX_BIT,sizeof(float)*16,sizeof(lights),&lights);
    };
    // Modulated faces darken what is behind them, translucent ones then add their own light on top.
    for(const bool translucent:{false,true}){
        vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,translucent?gpu.translucent:gpu.modulated);
        const auto& world=translucent?gpu.pass.translucent:gpu.pass.modulated;
        if(world.count){push(view_projection,world_push);vkCmdDraw(command,world.count,1,world.first,0);}
        for(const auto& entry:gpu.pass.doors){
            const auto& range=translucent?entry.translucent:entry.modulated;
            if(!range.count||entry.door>=doors.size())continue;
            const auto& door=doors[entry.door];
            const auto origin=MoverPoint(door,{0,0,0});
            const auto x=SubtractVector(MoverPoint(door,{1,0,0}),origin),y=SubtractVector(MoverPoint(door,{0,1,0}),origin),
                z=SubtractVector(MoverPoint(door,{0,0,1}),origin);
            const Matrix4 model{x[0],x[1],x[2],0,y[0],y[1],y[2],0,z[0],z[1],z[2],0,origin[0],origin[1],origin[2],1};
            auto lights=BuildAuthoredDarkLightPush(dark_lights,MoverPoint(door,door.pivot),origin,{x,y,z});
            if(lights.position_radius[1][3]<=0)SetSurfaceClock(lights,seconds);
            push(MultiplyMatrices(view_projection,model),lights);
            vkCmdDraw(command,range.count,1,range.first,0);
        }
    }
    vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,scene_pipeline);
    vkCmdBindVertexBuffers(command,0,1,&scene_buffer,&offset);
    vkCmdPushConstants(command,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(float)*view_projection.size(),view_projection.data());
}
