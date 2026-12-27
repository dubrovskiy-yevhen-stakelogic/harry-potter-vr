// The VR menu on the GPU: one picture drawn by hpvr/quest_vr_panel.h on the CPU, uploaded where it changed.
// Included in the anonymous namespace of quest_scene.cpp after CreateBuffer and CreateShaderModule.
struct VrPanelGpu {
    static constexpr std::uint32_t kLevels=6;
    // Drawn in one frame: two or three rows and the explanation. A new page takes four and is shown when it is complete.
    static constexpr int kPixelsPerFrame=260000;
    static constexpr int kPixelsWhilePlaying=50000; // the pinned debugger: its numbers change once a second, over a few frames
    vrpanel::Image picture;std::vector<vrpanel::Rect> waiting; // drawn, not uploaded yet
    VkImage image=VK_NULL_HANDLE;VkDeviceMemory memory=VK_NULL_HANDLE;VkImageView view=VK_NULL_HANDLE;VkSampler sampler=VK_NULL_HANDLE;
    VkBuffer staging=VK_NULL_HANDLE;VkDeviceMemory staging_memory=VK_NULL_HANDLE;std::uint32_t* mapped=nullptr;
    VkDescriptorSetLayout set_layout=VK_NULL_HANDLE;VkDescriptorPool pool=VK_NULL_HANDLE;VkDescriptorSet set=VK_NULL_HANDLE;
    VkPipelineLayout layout=VK_NULL_HANDLE;VkPipeline pipeline=VK_NULL_HANDLE;
    bool filled=false;
    bool current=false; // shows the open page; false while the menu is closed
};
struct VrPanelPush { Matrix4 mvp;std::array<float,2> half; };

void DestroyVrPanel(VkDevice device,VrPanelGpu* gpu){
    if(gpu->pipeline)vkDestroyPipeline(device,gpu->pipeline,nullptr);
    if(gpu->layout)vkDestroyPipelineLayout(device,gpu->layout,nullptr);
    if(gpu->pool)vkDestroyDescriptorPool(device,gpu->pool,nullptr);
    if(gpu->set_layout)vkDestroyDescriptorSetLayout(device,gpu->set_layout,nullptr);
    if(gpu->sampler)vkDestroySampler(device,gpu->sampler,nullptr);
    if(gpu->view)vkDestroyImageView(device,gpu->view,nullptr);
    if(gpu->image)vkDestroyImage(device,gpu->image,nullptr);
    if(gpu->memory)vkFreeMemory(device,gpu->memory,nullptr);
    if(gpu->mapped)vkUnmapMemory(device,gpu->staging_memory);
    if(gpu->staging)vkDestroyBuffer(device,gpu->staging,nullptr);
    if(gpu->staging_memory)vkFreeMemory(device,gpu->staging_memory,nullptr);
    *gpu={};
}

// `info` is the pipeline of the game's own menu pages: no depth, the same render pass.
bool CreateVrPanel(VkPhysicalDevice physical,VkDevice device,const VkGraphicsPipelineCreateInfo& info,VrPanelGpu* gpu){
    constexpr std::uint32_t width=vrpanel::kWidth,height=vrpanel::kHeight;
    VkImageCreateInfo image{};image.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;image.imageType=VK_IMAGE_TYPE_2D;
    image.format=VK_FORMAT_R8G8B8A8_SRGB;image.extent={width,height,1};image.mipLevels=VrPanelGpu::kLevels;image.arrayLayers=1;
    image.samples=VK_SAMPLE_COUNT_1_BIT;image.tiling=VK_IMAGE_TILING_OPTIMAL;
    image.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if(!CheckVk(vkCreateImage(device,&image,nullptr,&gpu->image),"vkCreateImage(vr panel)"))return false;
    VkMemoryRequirements needs{};vkGetImageMemoryRequirements(device,gpu->image,&needs);
    VkMemoryAllocateInfo allocate{};allocate.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;allocate.allocationSize=needs.size;
    if(!FindMemoryType(physical,needs.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,&allocate.memoryTypeIndex)||
       !CheckVk(vkAllocateMemory(device,&allocate,nullptr,&gpu->memory),"vkAllocateMemory(vr panel)")||
       !CheckVk(vkBindImageMemory(device,gpu->image,gpu->memory,0),"vkBindImageMemory(vr panel)"))return false;
    VkImageViewCreateInfo view{};view.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;view.image=gpu->image;
    view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.format=image.format;view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,VrPanelGpu::kLevels,0,1};
    if(!CheckVk(vkCreateImageView(device,&view,nullptr,&gpu->view),"vkCreateImageView(vr panel)"))return false;
    VkSamplerCreateInfo sampler{};sampler.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler.magFilter=sampler.minFilter=VK_FILTER_LINEAR;sampler.mipmapMode=VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler.mipLodBias=-.4F;sampler.maxLod=float(VrPanelGpu::kLevels);
    if(!CheckVk(vkCreateSampler(device,&sampler,nullptr,&gpu->sampler),"vkCreateSampler(vr panel)"))return false;
    void* mapped=nullptr;
    if(!CreateBuffer(physical,device,VkDeviceSize(width)*height*4,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,&gpu->staging,&gpu->staging_memory)||
       !CheckVk(vkMapMemory(device,gpu->staging_memory,0,VK_WHOLE_SIZE,0,&mapped),"vkMapMemory(vr panel)"))return false;
    gpu->mapped=static_cast<std::uint32_t*>(mapped);

    VkDescriptorSetLayoutBinding binding{};binding.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;binding.descriptorCount=1;
    binding.stageFlags=VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo sets{};sets.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;sets.bindingCount=1;sets.pBindings=&binding;
    if(!CheckVk(vkCreateDescriptorSetLayout(device,&sets,nullptr,&gpu->set_layout),"vkCreateDescriptorSetLayout(vr panel)"))return false;
    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1};
    VkDescriptorPoolCreateInfo pool{};pool.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;pool.maxSets=1;pool.poolSizeCount=1;pool.pPoolSizes=&size;
    if(!CheckVk(vkCreateDescriptorPool(device,&pool,nullptr,&gpu->pool),"vkCreateDescriptorPool(vr panel)"))return false;
    VkDescriptorSetAllocateInfo set{};set.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;set.descriptorPool=gpu->pool;
    set.descriptorSetCount=1;set.pSetLayouts=&gpu->set_layout;
    if(!CheckVk(vkAllocateDescriptorSets(device,&set,&gpu->set),"vkAllocateDescriptorSets(vr panel)"))return false;
    const VkDescriptorImageInfo texture{gpu->sampler,gpu->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{};write.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;write.dstSet=gpu->set;write.descriptorCount=1;
    write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=&texture;
    vkUpdateDescriptorSets(device,1,&write,0,nullptr);

    const VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(VrPanelPush)};
    VkPipelineLayoutCreateInfo layout{};layout.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.setLayoutCount=1;layout.pSetLayouts=&gpu->set_layout;layout.pushConstantRangeCount=1;layout.pPushConstantRanges=&push;
    if(!CheckVk(vkCreatePipelineLayout(device,&layout,nullptr,&gpu->layout),"vkCreatePipelineLayout(vr panel)"))return false;
    const auto vertex=CreateShaderModule(device,kPanelVertexSpirv,kPanelVertexSpirvSize);
    const auto fragment=CreateShaderModule(device,kPanelFragmentSpirv,kPanelFragmentSpirvSize);
    bool ok=vertex&&fragment;
    if(ok){
        std::array<VkPipelineShaderStageCreateInfo,2> stages{info.pStages[0],info.pStages[1]};stages[0].module=vertex;stages[1].module=fragment;
        VkPipelineVertexInputStateCreateInfo input{};input.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        auto raster=*info.pRasterizationState;raster.cullMode=VK_CULL_MODE_NONE;
        auto attachment=info.pColorBlendState->pAttachments[0];attachment.blendEnable=VK_TRUE; // premultiplied
        attachment.srcColorBlendFactor=attachment.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
        attachment.dstColorBlendFactor=attachment.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        attachment.colorBlendOp=attachment.alphaBlendOp=VK_BLEND_OP_ADD;
        auto blend=*info.pColorBlendState;blend.pAttachments=&attachment;
        auto panel=info;panel.pStages=stages.data();panel.pVertexInputState=&input;panel.pRasterizationState=&raster;
        panel.pColorBlendState=&blend;panel.layout=gpu->layout;
        ok=CheckVk(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&panel,nullptr,&gpu->pipeline),"vkCreateGraphicsPipelines(vr panel)");
    }
    if(vertex)vkDestroyShaderModule(device,vertex,nullptr);
    if(fragment)vkDestroyShaderModule(device,fragment,nullptr);
    if(ok)gpu->picture.Update({}); // the empty panel, so that opening the menu only adds its rows
    return ok;
}

// Before the render passes, while no earlier frame reads the picture. Without a change it records nothing.
void RecordVrPanelUpload(VkCommandBuffer command,const vrpanel::View& view,int budget,VrPanelGpu* gpu){
    const auto drawn=gpu->picture.Update(view,budget);
    for(const auto& r:drawn)if(std::ranges::none_of(gpu->waiting,[&](const auto& w){return w.x0==r.x0&&w.y0==r.y0;}))gpu->waiting.push_back(r);
    auto changed=std::move(gpu->waiting);gpu->waiting.clear();
    const auto whole=[](const vrpanel::Rect& r){return r.x1-r.x0==vrpanel::kWidth&&r.y1-r.y0==vrpanel::kHeight;};
    if(!gpu->filled||std::ranges::any_of(changed,whole))changed={{0,0,vrpanel::kWidth,vrpanel::kHeight}};
    if(!gpu->picture.complete){gpu->waiting=std::move(changed);return;}
    gpu->current=true;
    if(changed.empty())return;
    std::vector<VkBufferImageCopy> copies;
    for(const auto& r:changed){
        for(int y=r.y0;y<r.y1;++y){
            const auto at=static_cast<std::size_t>(y)*vrpanel::kWidth+static_cast<std::size_t>(r.x0);
            std::memcpy(gpu->mapped+at,gpu->picture.pixels.data()+at,static_cast<std::size_t>(r.x1-r.x0)*4);
        }
        VkBufferImageCopy copy{};copy.bufferOffset=(VkDeviceSize(r.y0)*vrpanel::kWidth+VkDeviceSize(r.x0))*4;copy.bufferRowLength=vrpanel::kWidth;
        copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageOffset={r.x0,r.y0,0};
        copy.imageExtent={static_cast<std::uint32_t>(r.x1-r.x0),static_cast<std::uint32_t>(r.y1-r.y0),1};
        copies.push_back(copy);
    }
    const auto barrier=[&](std::uint32_t level,std::uint32_t levels,VkImageLayout from,VkImageLayout to,VkAccessFlags before,VkAccessFlags after,
        VkPipelineStageFlags source,VkPipelineStageFlags target){
        VkImageMemoryBarrier b{};b.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;b.oldLayout=from;b.newLayout=to;b.srcAccessMask=before;b.dstAccessMask=after;
        b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=gpu->image;
        b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,level,levels,0,1};
        vkCmdPipelineBarrier(command,source,target,0,0,nullptr,0,nullptr,1,&b);
    };
    barrier(0,VrPanelGpu::kLevels,gpu->filled?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
    vkCmdCopyBufferToImage(command,gpu->staging,gpu->image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,static_cast<std::uint32_t>(copies.size()),copies.data());
    for(std::uint32_t level=1;level<VrPanelGpu::kLevels;++level){
        barrier(level-1,1,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageBlit blit{};blit.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,level-1,0,1};blit.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,level,0,1};
        blit.srcOffsets[1]={vrpanel::kWidth>>(level-1),vrpanel::kHeight>>(level-1),1};blit.dstOffsets[1]={vrpanel::kWidth>>level,vrpanel::kHeight>>level,1};
        vkCmdBlitImage(command,gpu->image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,gpu->image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&blit,VK_FILTER_LINEAR);
    }
    barrier(0,VrPanelGpu::kLevels-1,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    barrier(VrPanelGpu::kLevels-1,1,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    gpu->filled=true;
}

void DrawVrPanel(VkCommandBuffer command,const VrPanelGpu& gpu,const Matrix4& mvp){
    if(!gpu.filled||!gpu.current)return;
    const VrPanelPush push{mvp,{vrpanel::kMetresWide*.5F,vrpanel::kMetresWide*.5F*float(vrpanel::kHeight)/float(vrpanel::kWidth)}};
    vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,gpu.pipeline);
    vkCmdBindDescriptorSets(command,VK_PIPELINE_BIND_POINT_GRAPHICS,gpu.layout,0,1,&gpu.set,0,nullptr);
    vkCmdPushConstants(command,gpu.layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
    vkCmdDraw(command,6,1,0,0);
}
