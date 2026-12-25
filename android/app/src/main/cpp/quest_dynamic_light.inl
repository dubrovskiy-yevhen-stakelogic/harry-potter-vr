// GPU half of hpvr/hp1_dynamic_lightmap.h: script-ramped TriggerLights (bright and dark), pulsing
// LightTypes and wavering LightEffects. Their light map tiles are merged on the CPU when a level moves or a noise
// step passes (20 Hz, near the player only) and copied into the light map before the eyes are drawn. A frame
// waits for its own fence before the next one starts, so one staging buffer is enough.
struct DynamicLightTiles {
    wand::Hp1DynamicLightmaps source;
    std::vector<std::array<float,3>> centres;           // local metres, one per tile
    std::vector<std::uint32_t> applied_ramp,applied_animation;
    std::vector<float> levels;
    std::vector<std::uint32_t> ramp_keys,animation_keys; // one per light, this frame
    std::size_t cursor=0;
    VkBuffer buffer=VK_NULL_HANDLE;
    VkDeviceMemory memory=VK_NULL_HANDLE;
    std::uint8_t* mapped=nullptr;
};
constexpr VkDeviceSize kDynamicLightBytes=64U*1024U;    // texels one frame may upload: 16384
constexpr float kDynamicLightRangeMeters=30.0F;         // farther tiles only follow their TriggerLight ramps

void PrepareDynamicLightTiles(const std::filesystem::path& map,std::uint32_t width,std::uint32_t height,
    const hpvr_hp1_player_start_report& start,float yaw,DynamicLightTiles* tiles){
    *tiles={};
    tiles->source=wand::prepare_hp1_dynamic_lightmaps(map,kMaximumTriangles,width,height);
    auto& source=tiles->source;
    if(source.status!=wand::Hp1ProfileStatus::ok){
        HPVR_LOGE("[hpvr.quest.light.dynamic] status=REJECTED reason=%s",source.error.c_str());source={};return;}
    std::erase_if(source.tiles,[](const auto& tile){return VkDeviceSize(tile.width+2U)*(tile.height+2U)*4U>kDynamicLightBytes;});
    wand::Hp1ActorVisual point;
    for(const auto& tile:source.tiles){
        point.location_unreal={tile.centre_unreal[0],tile.centre_unreal[1],tile.centre_unreal[2]};
        tiles->centres.push_back(ActorLocalPosition(point,start,yaw));
    }
    std::size_t dark=0,triggers=0;
    for(const auto& light:source.lights){dark+=light.dark?1U:0U;triggers+=light.trigger?1U:0U;}
    HPVR_LOGI("[hpvr.quest.light.dynamic] status=READY lights=%zu triggers=%zu dark=%zu tiles=%zu texels=%zu",
        source.lights.size(),triggers,dark,source.tiles.size(),source.texels);
}

bool CreateDynamicLightTiles(VkPhysicalDevice physical_device,VkDevice device,DynamicLightTiles* tiles){
    const auto count=tiles->source.tiles.size();
    // The uploaded atlas holds every TriggerLight switched off and the others at full level.
    tiles->applied_ramp.assign(count,0);tiles->applied_animation.assign(count,~0U);tiles->cursor=0;
    if(!count)return true;
    void* mapped=nullptr;
    if(!CreateBuffer(physical_device,device,kDynamicLightBytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,&tiles->buffer,&tiles->memory)||
        !CheckVk(vkMapMemory(device,tiles->memory,0,kDynamicLightBytes,0,&mapped),"vkMapMemory(dynamic light)"))return false;
    tiles->mapped=static_cast<std::uint8_t*>(mapped);
    return true;
}

void DestroyDynamicLightTiles(VkDevice device,DynamicLightTiles* tiles){
    if(tiles->mapped)vkUnmapMemory(device,tiles->memory);
    if(tiles->buffer)vkDestroyBuffer(device,tiles->buffer,nullptr);
    if(tiles->memory)vkFreeMemory(device,tiles->memory,nullptr);
    tiles->mapped=nullptr;tiles->buffer=VK_NULL_HANDLE;tiles->memory=VK_NULL_HANDLE;
}

// Outside a render pass. Tiles beyond the frame's budget wait for the next frame.
void RecordDynamicLightTiles(VkCommandBuffer command,VkImage lightmap,DynamicLightTiles& tiles,const world_fx::World& fx,
    const std::array<float,3>& player,double seconds){
    const auto& source=tiles.source;
    if(!tiles.mapped||source.tiles.empty())return;
    namespace dynamic=wand::dynamic_lightmap;
    const auto step=static_cast<std::uint32_t>(std::max(0.0,seconds)*dynamic::kStepsPerSecond);
    tiles.levels.resize(source.lights.size());tiles.ramp_keys.resize(source.lights.size());tiles.animation_keys.resize(source.lights.size());
    for(std::size_t i=0;i<source.lights.size();++i){
        const auto& light=source.lights[i];
        const float ramp=light.trigger?std::clamp(world_fx::LightScale(fx,light.actor_reference),0.0F,1.0F):1.0F;
        const float type=dynamic::TypeLevel(light,seconds,step);
        tiles.levels[i]=ramp*type;
        tiles.ramp_keys[i]=light.trigger?static_cast<std::uint32_t>(std::lround(ramp*255.0F)):0U;
        tiles.animation_keys[i]=ramp>0?static_cast<std::uint32_t>(std::lround(type*100.0F))+
            (dynamic::EffectAnimates(light.effect)?(step+1U)*128U:0U):0U;
    }
    std::array<VkBufferImageCopy,64> copies{};
    std::uint32_t copy_count=0;
    VkDeviceSize used=0;
    for(std::size_t n=0;n<source.tiles.size()&&copy_count<copies.size();++n){
        const auto index=(tiles.cursor+n)%source.tiles.size();
        const auto& tile=source.tiles[index];
        std::uint32_t ramp=0,animation=0;
        for(const auto& entry:tile.lights){
            ramp=ramp*257U+tiles.ramp_keys[entry.light];
            animation=animation*31U+tiles.animation_keys[entry.light];
        }
        const auto delta=SubtractVector(tiles.centres[index],player);
        const bool near_player=DotVector(delta,delta)<kDynamicLightRangeMeters*kDynamicLightRangeMeters;
        if(ramp==tiles.applied_ramp[index]&&(animation==tiles.applied_animation[index]||!near_player))continue;
        const VkDeviceSize bytes=VkDeviceSize(tile.width+2U)*(tile.height+2U)*4U;
        if(used+bytes>kDynamicLightBytes){tiles.cursor=index;break;}
        dynamic::MergeTile(tile,source.lights,tiles.levels,seconds,step,tiles.mapped+used);
        auto& copy=copies[copy_count++];
        copy.bufferOffset=used;
        copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        copy.imageOffset={static_cast<std::int32_t>(tile.x)-1,static_cast<std::int32_t>(tile.y)-1,0};
        copy.imageExtent={tile.width+2U,tile.height+2U,1};
        used+=bytes;
        tiles.applied_ramp[index]=ramp;tiles.applied_animation[index]=animation;
        if(copy_count==copies.size())tiles.cursor=(index+1U)%source.tiles.size();
    }
    if(!copy_count)return;
    VkImageMemoryBarrier barrier{};
    barrier.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask=VK_ACCESS_SHADER_READ_BIT;barrier.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.image=lightmap;barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&barrier);
    vkCmdCopyBufferToImage(command,tiles.buffer,lightmap,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,copy_count,copies.data());
    std::swap(barrier.srcAccessMask,barrier.dstAccessMask);std::swap(barrier.oldLayout,barrier.newLayout);
    vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&barrier);
}
