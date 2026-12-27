// Wood floors with screen-space reflections. Their ray march was two thirds of the frame in rooms with
// a varnished floor, so it runs once per eye at half size into a small texture; the floor then only
// reads it. Without such a floor in view nothing is traced and the picture is not copied either.
// Included in the anonymous namespace of quest_scene.cpp after CreateBuffer and CreateShaderModule.
constexpr std::uint32_t kWoodFloorFlag=0x10000000U;

struct WoodPassGpu {
    VkBuffer vertex_buffer=VK_NULL_HANDLE;VkDeviceMemory vertex_memory=VK_NULL_HANDLE;
    std::uint32_t vertex_count=0;
    struct Area { std::uint32_t first{},count{}; perf::Bounds bounds; };
    std::vector<Area> areas;  // 8 m pieces of the floors
    std::array<VkImage,2> images{};std::array<VkDeviceMemory,2> memories{};std::array<VkImageView,2> views{};
    VkSampler sampler=VK_NULL_HANDLE;VkRenderPass render_pass=VK_NULL_HANDLE;VkFramebuffer framebuffer=VK_NULL_HANDLE;
    VkPipelineLayout layout=VK_NULL_HANDLE;
    VkPipeline trace=VK_NULL_HANDLE,world=VK_NULL_HANDLE,world_culled=VK_NULL_HANDLE;std::array<VkPipeline,2> floor{};
    VkFormat color=VK_FORMAT_UNDEFINED,depth=VK_FORMAT_UNDEFINED;VkPhysicalDevice physical=VK_NULL_HANDLE;
    std::uint32_t screen_width=0,screen_height=0,eye_width=0,width=0,height=0;
    bool initialised=false,tracing=false;
};
// The history starts one frame after a floor comes into view: begin a little before it does.
constexpr float kWoodReach=2.0F;
constexpr std::uint32_t kWoodGutter=2;  // empty texels between the eyes

void DestroyWoodTarget(VkDevice device,WoodPassGpu* gpu){
    if(gpu->framebuffer)vkDestroyFramebuffer(device,gpu->framebuffer,nullptr);
    for(unsigned i=0;i<2;++i){
        if(gpu->views[i])vkDestroyImageView(device,gpu->views[i],nullptr);
        if(gpu->images[i])vkDestroyImage(device,gpu->images[i],nullptr);
        if(gpu->memories[i])vkFreeMemory(device,gpu->memories[i],nullptr);
    }
    gpu->framebuffer=VK_NULL_HANDLE;gpu->images={};gpu->views={};gpu->memories={};gpu->initialised=false;
    gpu->screen_width=gpu->screen_height=0;
}

void DestroyWoodPass(VkDevice device,WoodPassGpu* gpu){
    DestroyWoodTarget(device,gpu);
    for(auto pipeline:{gpu->trace,gpu->world,gpu->world_culled,gpu->floor[0],gpu->floor[1]})if(pipeline)vkDestroyPipeline(device,pipeline,nullptr);
    if(gpu->layout)vkDestroyPipelineLayout(device,gpu->layout,nullptr);
    if(gpu->render_pass)vkDestroyRenderPass(device,gpu->render_pass,nullptr);
    if(gpu->sampler)vkDestroySampler(device,gpu->sampler,nullptr);
    if(gpu->vertex_buffer)vkDestroyBuffer(device,gpu->vertex_buffer,nullptr);
    if(gpu->vertex_memory)vkFreeMemory(device,gpu->vertex_memory,nullptr);
    *gpu={};
}

// Both eyes side by side, each half the picture. The caller makes sure that no frame is being drawn.
bool CreateWoodTarget(VkDevice device,VkDescriptorSet set,std::uint32_t screen_width,std::uint32_t screen_height,WoodPassGpu* gpu){
    DestroyWoodTarget(device,gpu);
    gpu->eye_width=(screen_width+1)/2;
    gpu->width=gpu->eye_width*2+kWoodGutter;gpu->height=(screen_height+1)/2;
    for(unsigned i=0;i<2;++i){
        VkImageCreateInfo info{};info.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;info.imageType=VK_IMAGE_TYPE_2D;
        info.format=i?gpu->depth:gpu->color;info.extent={gpu->width,gpu->height,1};info.mipLevels=info.arrayLayers=1;
        info.samples=VK_SAMPLE_COUNT_1_BIT;info.tiling=VK_IMAGE_TILING_OPTIMAL;info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        info.usage=i?VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT
                    :VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
        if(!CheckVk(vkCreateImage(device,&info,nullptr,&gpu->images[i]),"vkCreateImage(wood trace)"))return false;
        VkMemoryRequirements need{};vkGetImageMemoryRequirements(device,gpu->images[i],&need);
        VkMemoryAllocateInfo allocate{};allocate.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;allocate.allocationSize=need.size;
        if(!(i&&FindMemoryType(gpu->physical,need.memoryTypeBits,VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT,&allocate.memoryTypeIndex))&&
            !FindMemoryType(gpu->physical,need.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,&allocate.memoryTypeIndex))return false;
        if(!CheckVk(vkAllocateMemory(device,&allocate,nullptr,&gpu->memories[i]),"vkAllocateMemory(wood trace)")||
            !CheckVk(vkBindImageMemory(device,gpu->images[i],gpu->memories[i],0),"vkBindImageMemory(wood trace)"))return false;
        VkImageViewCreateInfo view{};view.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;view.image=gpu->images[i];
        view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.format=info.format;
        view.subresourceRange={VkImageAspectFlags(i?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT),0,1,0,1};
        if(!CheckVk(vkCreateImageView(device,&view,nullptr,&gpu->views[i]),"vkCreateImageView(wood trace)"))return false;
    }
    VkFramebufferCreateInfo frame{};frame.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;frame.renderPass=gpu->render_pass;
    frame.attachmentCount=2;frame.pAttachments=gpu->views.data();frame.width=gpu->width;frame.height=gpu->height;frame.layers=1;
    if(!CheckVk(vkCreateFramebuffer(device,&frame,nullptr,&gpu->framebuffer),"vkCreateFramebuffer(wood trace)"))return false;
    const VkDescriptorImageInfo image{gpu->sampler,gpu->views[0],VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{};write.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;write.dstSet=set;write.dstBinding=7;
    write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=&image;
    vkUpdateDescriptorSets(device,1,&write,0,nullptr);
    gpu->screen_width=screen_width;gpu->screen_height=screen_height;
    return true;
}

// `info` is the scene pipeline with its opaque state; its shader stages are only copied.
bool CreateWoodPass(VkPhysicalDevice physical,VkDevice device,VkDescriptorSetLayout set_layout,VkDescriptorSet set,
    const std::vector<GpuVertex>& vertices,std::uint32_t world_count,VkFormat color,VkFormat depth,
    const VkGraphicsPipelineCreateInfo& info,WoodPassGpu* gpu){
    gpu->physical=physical;gpu->color=color;gpu->depth=depth;
    std::map<std::array<int,3>,std::vector<GpuVertex>> cells;
    for(std::uint32_t v=0;v+2<world_count;v+=3){
        if(!(vertices[v].polygon_flags&kWoodFloorFlag))continue;
        std::array<int,3> cell{};
        for(unsigned a=0;a<3;++a)cell[a]=static_cast<int>(std::floor(vertices[v].position[a]/8));
        for(unsigned k=0;k<3;++k)cells[cell].push_back(vertices[v+k]);
    }
    std::vector<GpuVertex> wood;
    for(const auto& [cell,floor]:cells){
        WoodPassGpu::Area area{static_cast<std::uint32_t>(wood.size()),static_cast<std::uint32_t>(floor.size()),{}};
        for(const auto& vertex:floor)area.bounds.Add({vertex.position[0],vertex.position[1],vertex.position[2]});
        gpu->areas.push_back(area);wood.insert(wood.end(),floor.begin(),floor.end());
    }
    gpu->vertex_count=static_cast<std::uint32_t>(wood.size());

    std::array<VkAttachmentDescription,2> attachments{};
    for(unsigned i=0;i<2;++i){
        auto& a=attachments[i];a.format=i?depth:color;a.samples=VK_SAMPLE_COUNT_1_BIT;a.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
        a.storeOp=i?VK_ATTACHMENT_STORE_OP_DONT_CARE:VK_ATTACHMENT_STORE_OP_STORE;
        a.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        a.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        a.finalLayout=i?VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    const VkAttachmentReference color_reference{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},depth_reference{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};subpass.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount=1;subpass.pColorAttachments=&color_reference;subpass.pDepthStencilAttachment=&depth_reference;
    constexpr VkPipelineStageFlags depth_stages=VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    std::array<VkSubpassDependency,2> dependencies{};
    dependencies[0].srcSubpass=VK_SUBPASS_EXTERNAL;
    dependencies[0].srcStageMask=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|depth_stages;
    dependencies[0].dstStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|depth_stages;
    dependencies[0].srcAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[0].dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstSubpass=VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;dependencies[1].dstStageMask=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[1].srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;dependencies[1].dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
    VkRenderPassCreateInfo pass{};pass.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount=2;pass.pAttachments=attachments.data();pass.subpassCount=1;pass.pSubpasses=&subpass;
    pass.dependencyCount=2;pass.pDependencies=dependencies.data();
    if(!CheckVk(vkCreateRenderPass(device,&pass,nullptr,&gpu->render_pass),"vkCreateRenderPass(wood trace)"))return false;
    VkSamplerCreateInfo sampler{};sampler.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler.magFilter=sampler.minFilter=VK_FILTER_LINEAR;sampler.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if(!CheckVk(vkCreateSampler(device,&sampler,nullptr,&gpu->sampler),"vkCreateSampler(wood trace)"))return false;
    // Every map binds the texture; one without such floors keeps the smallest one.
    if(!CreateWoodTarget(device,set,8,8,gpu))return false;
    if(!gpu->vertex_count)return true;

    const VkDeviceSize bytes=wood.size()*sizeof(GpuVertex);void* mapped=nullptr;
    if(!CreateBuffer(physical,device,bytes,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &gpu->vertex_buffer,&gpu->vertex_memory)||!CheckVk(vkMapMemory(device,gpu->vertex_memory,0,bytes,0,&mapped),"vkMapMemory(wood floors)"))return false;
    std::memcpy(mapped,wood.data(),static_cast<std::size_t>(bytes));vkUnmapMemory(device,gpu->vertex_memory);

    // The scene shader: once without these floors, and for the floors once per eye.
    struct Constants{std::int32_t source;std::uint32_t skipped;} constants{};
    constexpr std::array<VkSpecializationMapEntry,2> entries{{{0,offsetof(Constants,source),4},{1,offsetof(Constants,skipped),4}}};
    const VkSpecializationInfo special{2,entries.data(),sizeof(constants),&constants};
    std::array<VkPipelineShaderStageCreateInfo,2> stages{info.pStages[0],info.pStages[1]};
    for(auto& stage:stages)stage.pSpecializationInfo=&special;
    auto scene=info;scene.pStages=stages.data();
    constants={3,1U|kWoodFloorFlag};
    if(!CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&scene,nullptr,&gpu->world),"vkCreateGraphicsPipelines(world without wood)"))return false;
    // The static world stores its two-sided faces with both windings.
    auto raster=*info.pRasterizationState;raster.cullMode=VK_CULL_MODE_BACK_BIT;
    auto culled=scene;culled.pRasterizationState=&raster;
    if(!CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&culled,nullptr,&gpu->world_culled),"vkCreateGraphicsPipelines(world without wood, culled)"))return false;
    for(int eye=0;eye<2;++eye){
        constants={eye+1,1U};
        if(!CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&scene,nullptr,&gpu->floor[eye]),"vkCreateGraphicsPipelines(wood floor)"))return false;
    }

    const VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(float)*16};
    VkPipelineLayoutCreateInfo layout{};layout.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.setLayoutCount=1;layout.pSetLayouts=&set_layout;layout.pushConstantRangeCount=1;layout.pPushConstantRanges=&push;
    if(!CheckVk(vkCreatePipelineLayout(device,&layout,nullptr,&gpu->layout),"vkCreatePipelineLayout(wood trace)"))return false;
    const auto vertex=CreateShaderModule(device,kWoodTraceVertexSpirv,kWoodTraceVertexSpirvSize);
    const auto fragment=CreateShaderModule(device,kWoodTraceFragmentSpirv,kWoodTraceFragmentSpirvSize);
    bool ok=vertex&&fragment;
    if(ok){
        stages={info.pStages[0],info.pStages[1]};stages[0].module=vertex;stages[1].module=fragment;
        auto input=*info.pVertexInputState;input.vertexAttributeDescriptionCount=1;  // position comes first
        auto trace=info;trace.pStages=stages.data();trace.pVertexInputState=&input;trace.layout=gpu->layout;trace.renderPass=gpu->render_pass;
        ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&trace,nullptr,&gpu->trace),"vkCreateGraphicsPipelines(wood trace)");
    }
    if(vertex)vkDestroyShaderModule(device,vertex,nullptr);
    if(fragment)vkDestroyShaderModule(device,fragment,nullptr);
    if(ok)HPVR_LOGI("[hpvr.quest.wood] status=READY triangles=%u areas=%zu",gpu->vertex_count/3,gpu->areas.size());
    return ok;
}

bool WoodInView(const WoodPassGpu& gpu,std::span<const Matrix4> eyes){
    for(const auto& matrix:eyes){
        const auto frustum=perf::FrustumFromMatrix(matrix);
        for(const auto& area:gpu.areas){
            auto near_floor=area.bounds;
            for(unsigned a=0;a<3;++a){near_floor.minimum[a]-=kWoodReach;near_floor.maximum[a]+=kWoodReach;}
            if(perf::Visible(frustum,near_floor))return true;
        }
    }
    return false;
}

void DrawWoodInView(VkCommandBuffer command,const WoodPassGpu& gpu,const Matrix4& view_projection){
    const auto frustum=perf::FrustumFromMatrix(view_projection);
    std::uint32_t first=0,count=0;
    const auto flush=[&]{if(count)vkCmdDraw(command,count,1,first,0);count=0;};
    for(const auto& area:gpu.areas){
        if(!perf::Visible(frustum,area.bounds)){flush();continue;}
        if(!count)first=area.first;
        count+=area.count;
    }
    flush();
}

void RecordWoodTrace(VkCommandBuffer command,VkDescriptorSet set,std::uint32_t uniform_offset,std::span<const Matrix4> eyes,WoodPassGpu* gpu){
    if(!gpu->tracing&&gpu->initialised)return;
    const std::array<VkClearValue,2> clear{VkClearValue{.color={{0,0,0,0}}},VkClearValue{.depthStencil={1,0}}};
    VkRenderPassBeginInfo begin{};begin.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;begin.renderPass=gpu->render_pass;
    begin.framebuffer=gpu->framebuffer;begin.renderArea.extent={gpu->width,gpu->height};begin.clearValueCount=2;begin.pClearValues=clear.data();
    vkCmdBeginRenderPass(command,&begin,VK_SUBPASS_CONTENTS_INLINE);
    if(gpu->tracing){
        vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,gpu->trace);
        vkCmdBindDescriptorSets(command,VK_PIPELINE_BIND_POINT_GRAPHICS,gpu->layout,0,1,&set,1,&uniform_offset);
        constexpr VkDeviceSize offset=0;vkCmdBindVertexBuffers(command,0,1,&gpu->vertex_buffer,&offset);
        for(std::uint32_t eye=0;eye<eyes.size();++eye){
            const auto left=eye*(gpu->eye_width+kWoodGutter);
            // Exactly half the screen, so a texel always covers the same two by two pixels.
            const float w=float(gpu->screen_width)*.5F,h=float(gpu->screen_height)*.5F;
            const VkViewport viewport{float(left),h,w,-h,0,1};
            const VkRect2D scissor{{std::int32_t(left),0},{gpu->eye_width,gpu->height}};
            vkCmdSetViewport(command,0,1,&viewport);vkCmdSetScissor(command,0,1,&scissor);
            vkCmdPushConstants(command,gpu->layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(float)*16,eyes[eye].data());
            DrawWoodInView(command,*gpu,eyes[eye]);
        }
    }
    vkCmdEndRenderPass(command);gpu->initialised=true;
}
