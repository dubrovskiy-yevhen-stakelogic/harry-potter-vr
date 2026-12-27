// Creates and destroys EyeTargets. Included by xr_vulkan_smoke.cpp after XrVulkanSmoke::State.

// The GPU must have finished with the targets, and no swapchain image may be acquired.
void DestroyEyeTargets(VkDevice device,EyeTargets& targets){
    for(const auto& eyes:targets.framebuffers)for(const VkFramebuffer framebuffer:eyes)
        if(framebuffer!=VK_NULL_HANDLE)vkDestroyFramebuffer(device,framebuffer,nullptr);
    for(const auto* views:{&targets.image_views,&targets.depth_views})for(const auto& eyes:*views)for(const VkImageView view:eyes)
        if(view!=VK_NULL_HANDLE)vkDestroyImageView(device,view,nullptr);
    for(const VkImage image:targets.depth_images)if(image!=VK_NULL_HANDLE)vkDestroyImage(device,image,nullptr);
    for(const VkDeviceMemory memory:targets.depth_memories)if(memory!=VK_NULL_HANDLE)vkFreeMemory(device,memory,nullptr);
    if(targets.swapchain!=XR_NULL_HANDLE)xrDestroySwapchain(targets.swapchain);
    targets={};
}
// Needs the session, both formats and the render pass. After a failure `out` holds what was made so far.
bool CreateEyeTargets(const auto& state,std::uint32_t width,std::uint32_t height,EyeTargets& out){
    out.width=width;out.height=height;
    XrSwapchainCreateInfo swapchain_info{};
    swapchain_info.type = XR_TYPE_SWAPCHAIN_CREATE_INFO;
    swapchain_info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT;
    swapchain_info.format = state.color_format;
    swapchain_info.sampleCount = 1;
    swapchain_info.width = out.width;
    swapchain_info.height = out.height;
    swapchain_info.faceCount = 1;
    swapchain_info.arraySize = kViewCount;
    swapchain_info.mipCount = 1;
    if (!CheckXr(xrCreateSwapchain(state.session, &swapchain_info,
                                   &out.swapchain),
                 "xrCreateSwapchain")) {
        return false;
    }

    std::uint32_t image_count = 0;
    if (!CheckXr(xrEnumerateSwapchainImages(out.swapchain, 0, &image_count,
                                            nullptr),
                 "xrEnumerateSwapchainImages(count)")) {
        return false;
    }
    if (image_count == 0) {
        HPVR_LOGE("[hpvr.quest.session] status=NO_SWAPCHAIN_IMAGES");
        return false;
    }
    out.swapchain_images.resize(image_count);
    for (auto& image : out.swapchain_images) {
        image.type = XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR;
        image.next = nullptr;
    }
    if (!CheckXr(xrEnumerateSwapchainImages(
                     out.swapchain, image_count, &image_count,
                     reinterpret_cast<XrSwapchainImageBaseHeader*>(
                         out.swapchain_images.data())),
                 "xrEnumerateSwapchainImages(values)")) {
        return false;
    }

    out.image_views.resize(image_count);
    out.framebuffers.resize(image_count);
    out.depth_images.resize(image_count, VK_NULL_HANDLE);
    out.depth_memories.resize(image_count, VK_NULL_HANDLE);
    out.depth_views.resize(image_count);
    for (std::uint32_t image_index = 0; image_index < image_count;
         ++image_index) {
        VkImageCreateInfo depth_image_info{};
        depth_image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        depth_image_info.imageType = VK_IMAGE_TYPE_2D;
        depth_image_info.format = state.depth_format;
        depth_image_info.extent = {out.width, out.height, 1};
        depth_image_info.mipLevels = 1;
        depth_image_info.arrayLayers = kViewCount;
        depth_image_info.samples = VK_SAMPLE_COUNT_1_BIT;
        depth_image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
        depth_image_info.usage =
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        depth_image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        depth_image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (!CheckVk(vkCreateImage(state.device, &depth_image_info, nullptr,
                                   &out.depth_images[image_index]),
                     "vkCreateImage(depth)")) {
            return false;
        }
        VkMemoryRequirements depth_requirements{};
        vkGetImageMemoryRequirements(state.device,
                                     out.depth_images[image_index],
                                     &depth_requirements);
        std::uint32_t depth_memory_type = 0;
        if (!FindDeviceMemoryType(
                state.physical_device, depth_requirements.memoryTypeBits,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &depth_memory_type)) {
            HPVR_LOGE(
                "[hpvr.quest.session] status=NO_DEPTH_MEMORY_TYPE index=%u",
                image_index);
            return false;
        }
        VkMemoryAllocateInfo depth_allocate{};
        depth_allocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        depth_allocate.allocationSize = depth_requirements.size;
        depth_allocate.memoryTypeIndex = depth_memory_type;
        if (!CheckVk(vkAllocateMemory(
                         state.device, &depth_allocate, nullptr,
                         &out.depth_memories[image_index]),
                     "vkAllocateMemory(depth)") ||
            !CheckVk(vkBindImageMemory(
                         state.device, out.depth_images[image_index],
                         out.depth_memories[image_index], 0),
                     "vkBindImageMemory(depth)")) {
            return false;
        }
        for (std::uint32_t eye = 0; eye < kViewCount; ++eye) {
            VkImageViewCreateInfo view_info{};
            view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            view_info.image = out.swapchain_images[image_index].image;
            view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
            view_info.format = state.color_format;
            view_info.components = {
                VK_COMPONENT_SWIZZLE_IDENTITY,
                VK_COMPONENT_SWIZZLE_IDENTITY,
                VK_COMPONENT_SWIZZLE_IDENTITY,
                VK_COMPONENT_SWIZZLE_IDENTITY,
            };
            view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            view_info.subresourceRange.baseMipLevel = 0;
            view_info.subresourceRange.levelCount = 1;
            view_info.subresourceRange.baseArrayLayer = eye;
            view_info.subresourceRange.layerCount = 1;
            if (!CheckVk(vkCreateImageView(
                             state.device, &view_info, nullptr,
                             &out.image_views[image_index][eye]),
                         "vkCreateImageView")) {
                return false;
            }

            VkImageViewCreateInfo depth_view_info{};
            depth_view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            depth_view_info.image = out.depth_images[image_index];
            depth_view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
            depth_view_info.format = state.depth_format;
            depth_view_info.subresourceRange.aspectMask =
                VK_IMAGE_ASPECT_DEPTH_BIT;
            depth_view_info.subresourceRange.levelCount = 1;
            depth_view_info.subresourceRange.baseArrayLayer = eye;
            depth_view_info.subresourceRange.layerCount = 1;
            if (!CheckVk(vkCreateImageView(
                             state.device, &depth_view_info, nullptr,
                             &out.depth_views[image_index][eye]),
                         "vkCreateImageView(depth)")) {
                return false;
            }

            const std::array framebuffer_attachments{
                out.image_views[image_index][eye],
                out.depth_views[image_index][eye],
            };
            VkFramebufferCreateInfo framebuffer_info{};
            framebuffer_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            framebuffer_info.renderPass = state.render_pass;
            framebuffer_info.attachmentCount = framebuffer_attachments.size();
            framebuffer_info.pAttachments = framebuffer_attachments.data();
            framebuffer_info.width = out.width;
            framebuffer_info.height = out.height;
            framebuffer_info.layers = 1;
            if (!CheckVk(vkCreateFramebuffer(
                             state.device, &framebuffer_info, nullptr,
                             &out.framebuffers[image_index][eye]),
                         "vkCreateFramebuffer")) {
                return false;
            }
        }
    }
    return true;
}
bool CreateFrameCommands(const auto& state,VkCommandPoolCreateFlags flags,VkCommandPool* pool,FrameCommands* buffers){
    if(*pool==VK_NULL_HANDLE){
        VkCommandPoolCreateInfo info{};info.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        info.flags=flags;info.queueFamilyIndex=state.queue_family;
        if(!CheckVk(vkCreateCommandPool(state.device,&info,nullptr,pool),"vkCreateCommandPool"))return false;
    }
    VkCommandBufferAllocateInfo info{};info.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    info.commandPool=*pool;info.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;info.commandBufferCount=static_cast<std::uint32_t>(buffers->size());
    return CheckVk(vkAllocateCommandBuffers(state.device,&info,buffers->data()),"vkAllocateCommandBuffers");
}
// A fence and the command buffers for every swapchain image. Only grows: they do not depend on the size of the images.
bool EnsureFrameSlots(auto& state,std::size_t count){
    while(state.fences.size()<count){
        VkFence fence=VK_NULL_HANDLE;VkCommandPool pool=VK_NULL_HANDLE;FrameCommands shared{},own{};
        VkFenceCreateInfo info{};info.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;info.flags=VK_FENCE_CREATE_SIGNALED_BIT;
        if(!CheckVk(vkCreateFence(state.device,&info,nullptr,&fence),"vkCreateFence")||
           !CreateFrameCommands(state,VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,&state.command_pool,&shared)||
           !CreateFrameCommands(state,VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,&pool,&own)){
            if(pool!=VK_NULL_HANDLE)vkDestroyCommandPool(state.device,pool,nullptr);
            if(fence!=VK_NULL_HANDLE)vkDestroyFence(state.device,fence,nullptr);
            return false;
        }
        state.fences.push_back(fence);state.command_buffers.push_back(shared);
        state.frame_pools.push_back(pool);state.frame_buffers.push_back(own);
    }
    return true;
}
unsigned EyeWidth(const auto& state,int percent){return VrRenderExtent(state.recommended_width,percent,state.maximum_width);}
unsigned EyeHeight(const auto& state,int percent){return VrRenderExtent(state.recommended_height,percent,state.maximum_height);}
int WantedEyePercent(const auto& state){
    return EyeAllocationPercent(HPVR_PERF_SWITCH("scale",state.scene.GetVrSettings().render_scale),HPVR_PERF_SWITCH("alloc",1));
}
// Between two frames only. A failure keeps the present images: the picture then stays at the largest size they allow.
bool ResizeEyeTargets(auto& state,unsigned width,unsigned height){
    if(!CheckVk(vkDeviceWaitIdle(state.device),"eye size idle"))return false;
    EyeTargets next;
    const bool ok=CreateEyeTargets(state,width,height,next)&&next.swapchain_images.size()<=kSceneFrameSlots&&
        EnsureFrameSlots(state,next.swapchain_images.size())&&
        (!state.scene.IsGpuReady()||state.scene.ResizeReflections(width,height,state.color_format,state.depth_format));
    if(ok)std::swap(static_cast<EyeTargets&>(state),next);
    DestroyEyeTargets(state.device,next);
    HPVR_LOGI("[hpvr.quest.eye_size] status=%s width=%u height=%u images=%zu",ok?"RESIZED":"KEPT",state.width,state.height,state.swapchain_images.size());
    return ok;
}
// The scale of the level that is about to be uploaded: no waiting, nothing is drawn now.
void FitEyeTargets(auto& state){
    const int percent=WantedEyePercent(state);
    const unsigned width=EyeWidth(state,percent),height=EyeHeight(state,percent);
    if((width!=state.width||height!=state.height)&&!ResizeEyeTargets(state,width,height))state.eye_size.Failed(width);
}
void FollowRenderScale(auto& state){
    if(state.scene_load_future.valid()||!state.scene.IsGpuReady())return;
    if(state.eye_size.Due(state.width,EyeWidth(state,WantedEyePercent(state)),WallMs()))FitEyeTargets(state);
}
