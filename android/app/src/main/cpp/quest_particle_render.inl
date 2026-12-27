// Vulkan rendering of the generic ParticleFX emitters
// simulated by world_fx. The CPU side (texture atlas, blend
// selection, billboards, batching, budget) is src/quest quest_particle_render.h
// and host-tested; this file only owns the GPU objects:
//   * the atlas layers appended to the scene texture array at load,
//   * three pipelines (translucent / modulated / alpha) from shaders/particle_fx.frag
//     with the shared particle.vert and particle pipeline layout,
//   * one host-visible vertex buffer sized by the particle budget.
// Included by quest_scene.cpp in the GPU-only helper section (after
// CreateShaderModule), inside namespace hpvr::quest's anonymous namespace.
// Requires: CheckVk, CreateBuffer, CreateShaderModule, ParticleGpuVertex,
// ParticlePushConstants, kMaximumCombinedTextureLayers, HPVR_LOGI/HPVR_LOGE and
// kParticleFxFragmentSpirv (generated particle_fx_frag.spv.h).

struct ParticleFxGpu {
    particle_render::Atlas atlas;
    particle_render::Budget budget;
    std::array<VkPipeline, particle_render::kBlendCount> pipelines{};
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void* mapped = nullptr;
    std::uint32_t vertex_capacity = 0;
    std::array<particle_render::Batch, 32> batches{};
    particle_render::FrameStats last{};
    std::uint64_t frames = 0;
    [[nodiscard]] bool ready() const {
        return mapped && !atlas.tiles.empty() &&
            std::ranges::all_of(pipelines, [](VkPipeline p) { return p != VK_NULL_HANDLE; });
    }
};
static_assert(sizeof(particle_render::Vertex) == sizeof(ParticleGpuVertex));

// Load time: decode every texture the map's emitters reference and append the
// atlas layers. Does nothing unless world-fx drawing is enabled for the map, so
// shipped maps keep their exact texture array. Missing textures fall back to
// the glow tile; a failure here never rejects the map (particles just stay off).
void AppendParticleFxAtlas(ParticleFxGpu& gpu, const world_fx::World& world, const std::filesystem::path& data_root,
    std::uint32_t layer_width, std::uint32_t layer_height, std::vector<std::uint8_t>& texture_rgba8,
    std::uint32_t& texture_layers) {
    gpu.atlas = {};
    if (!world.draw_enabled) return;  // shipped maps keep their exact texture array
    const std::size_t layer_bytes = std::size_t(layer_width) * layer_height * 4;
    if (!layer_width || !layer_height || texture_layers >= kMaximumCombinedTextureLayers ||
        texture_rgba8.size() != layer_bytes * texture_layers) {
        HPVR_LOGE("[hpvr.quest.particles] atlas=SKIPPED layers=%u bytes=%zu", texture_layers, texture_rgba8.size());
        return;
    }
    std::filesystem::path package = data_root / "system/HPParticle.u";
    if (!std::filesystem::exists(package)) package = data_root / "System/HPParticle.u";
    if (!std::filesystem::exists(package)) package.clear();
    const auto room = std::min<std::uint32_t>(3, kMaximumCombinedTextureLayers - texture_layers);
    auto atlas = particle_render::MakeAtlas(layer_width, layer_height, texture_layers, room, 4);
    const auto keys = particle_render::WorldTextures(world);
    const auto report = particle_render::LoadAtlas(atlas, data_root, keys, package);
    if (atlas.tiles.empty() || atlas.rgba8.size() != layer_bytes * atlas.layer_count) {
        HPVR_LOGE("[hpvr.quest.particles] atlas=EMPTY requested=%zu rejected=%zu", report.requested, report.rejected);
        return;
    }
    texture_rgba8.insert(texture_rgba8.end(), atlas.rgba8.begin(), atlas.rgba8.end());
    texture_layers += atlas.layer_count;
    atlas.rgba8.clear();
    atlas.rgba8.shrink_to_fit();  // pixels live in the scene texture array
    for (const auto& rejected : atlas.rejected_paths)
        HPVR_LOGE("[hpvr.quest.particles] texture=REJECTED path=%s (glow fallback)", rejected.c_str());
    HPVR_LOGI("[hpvr.quest.particles] atlas=READY textures=%zu loaded=%zu rejected=%zu layers=%u first_layer=%u tiles=%zu",
        report.requested, report.loaded, report.rejected, atlas.layer_count, atlas.first_layer, atlas.tiles.size());
    for (const auto& book : atlas.flipbooks)
        HPVR_LOGI("[hpvr.quest.particles] fire=READY first_tile=%u frames=%u rate=%.0f", book.first, book.frames, book.rate);
    gpu.atlas = std::move(atlas);
}

// CreateGpu: `base` is the particle pipeline create info (particle layout,
// particle.vert, ParticleGpuVertex input, depth test without writes) and
// `stages` its two stages; only the fragment stage and the blend change.
bool CreateParticleFxGpu(ParticleFxGpu& gpu, VkPhysicalDevice physical_device, VkDevice device,
    VkGraphicsPipelineCreateInfo base, const VkPipelineShaderStageCreateInfo (&stages)[2],
    const VkPipelineColorBlendStateCreateInfo& blend_base, VkPipelineColorBlendAttachmentState attachment) {
    const VkShaderModule fragment = CreateShaderModule(device, kParticleFxFragmentSpirv, kParticleFxFragmentSpirvSize);
    if (fragment == VK_NULL_HANDLE) return false;
    bool ok = true;
    for (std::uint32_t mode = 0; mode < particle_render::kBlendCount && ok; ++mode) {
        const VkSpecializationMapEntry entry{0, 0, sizeof(std::uint32_t)};
        const VkSpecializationInfo specialization{1, &entry, sizeof(mode), &mode};
        VkPipelineShaderStageCreateInfo fx_stages[2]{stages[0], stages[1]};
        fx_stages[1].module = fragment;
        fx_stages[1].pSpecializationInfo = &specialization;
        attachment.blendEnable = VK_TRUE;
        attachment.colorBlendOp = VK_BLEND_OP_ADD;
        switch (static_cast<particle_render::Blend>(mode)) {
        case particle_render::Blend::translucent:
            attachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
            attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
            break;
        case particle_render::Blend::modulated:
            attachment.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
            attachment.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR;
            break;
        case particle_render::Blend::alpha:
            attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            break;
        }
        // Destination alpha carries the opaque-world SSR mask: never touch it.
        attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        attachment.alphaBlendOp = VK_BLEND_OP_ADD;
        VkPipelineColorBlendStateCreateInfo blend = blend_base;
        blend.attachmentCount = 1;
        blend.pAttachments = &attachment;
        VkGraphicsPipelineCreateInfo info = base;
        info.stageCount = 2;
        info.pStages = fx_stages;
        info.pColorBlendState = &blend;
        ok = CheckVk(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &gpu.pipelines[mode]),
                     "vkCreateGraphicsPipelines(particle_fx)");
    }
    vkDestroyShaderModule(device, fragment, nullptr);
    if (!ok) return false;
    gpu.vertex_capacity = static_cast<std::uint32_t>(particle_render::VertexCapacity(gpu.budget));
    return CreateBuffer(physical_device, device, VkDeviceSize(gpu.vertex_capacity) * sizeof(ParticleGpuVertex),
               VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
               &gpu.buffer, &gpu.memory) &&
        vkMapMemory(device, gpu.memory, 0, VK_WHOLE_SIZE, 0, &gpu.mapped) == VK_SUCCESS;
}

void DestroyParticleFxGpu(ParticleFxGpu& gpu, VkDevice device) {
    for (auto& pipeline : gpu.pipelines) {
        if (pipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, pipeline, nullptr);
        pipeline = VK_NULL_HANDLE;
    }
    if (gpu.mapped) vkUnmapMemory(device, gpu.memory);
    if (gpu.buffer) vkDestroyBuffer(device, gpu.buffer, nullptr);
    if (gpu.memory) vkFreeMemory(device, gpu.memory, nullptr);
    gpu.mapped = nullptr;
    gpu.buffer = VK_NULL_HANDLE;
    gpu.memory = VK_NULL_HANDLE;
    gpu.vertex_capacity = 0;
}

// RecordSpellDraw: builds the frame's billboards from the shared head pose
// (`effect_view` column-major: column 0 right, 1 up, 3 position), so both eyes
// record identical vertices, then draws one call per (blend, layer) batch.
// Leaves the scene's particle pipeline bound with `restore_buffer` at binding 0. With `repeat` the vertices go there
// instead: the first eye has uploaded the same ones.
void RecordParticleFx(ParticleFxGpu& gpu, VkCommandBuffer command_buffer, const world_fx::World& world,
    const std::array<float, 16>& effect_view, const std::array<float, 16>& view_projection,
    VkPipelineLayout layout, VkPipeline restore_pipeline, VkBuffer restore_buffer,
    ParticleGpuVertex* repeat) {
    if (!world.draw_enabled || !gpu.ready()) return;
    particle_render::Camera camera;
    camera.right = {effect_view[0], effect_view[1], effect_view[2]};
    camera.up = {effect_view[4], effect_view[5], effect_view[6]};
    camera.head = {effect_view[12], effect_view[13], effect_view[14]};
    gpu.last = particle_render::BuildDrawList(world, gpu.atlas, camera, gpu.budget,
        static_cast<particle_render::Vertex*>(repeat ? static_cast<void*>(repeat) : gpu.mapped), gpu.vertex_capacity, gpu.batches.data(), gpu.batches.size());
    if ((++gpu.frames % 1800U) == 1U)
        HPVR_LOGI("[hpvr.quest.particles] emitters=%zu/%zu culled=%zu over_budget=%zu particles=%zu batches=%zu",
            gpu.last.emitters_drawn, gpu.last.emitters_considered, gpu.last.emitters_culled,
            gpu.last.emitters_over_budget, gpu.last.particles, gpu.last.batches);
    // Shard/TriTube (3/4) have geometry; only unknown primitives (> 4) fall back.
    if (gpu.last.emitters_unsupported_primitive && (gpu.frames % 1800U) == 1U)
        HPVR_LOGE("[hpvr.quest.particles] primitive=UNSUPPORTED emitters=%zu (drawn as billboards)",
            gpu.last.emitters_unsupported_primitive);
    if (!gpu.last.batches) return;
    constexpr VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(command_buffer, 0, 1, &gpu.buffer, &offset);
    VkPipeline bound = VK_NULL_HANDLE;
    for (std::size_t i = 0; i < gpu.last.batches; ++i) {
        const auto& batch = gpu.batches[i];
        const auto pipeline = gpu.pipelines[static_cast<std::size_t>(batch.blend)];
        if (pipeline != bound) {
            vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            bound = pipeline;
        }
        // UVs are absolute atlas coordinates, so the rect is identity.
        const ParticlePushConstants push{view_projection, {1, 1, 1, 1}, batch.layer, {}, {0, 0, 1, 1}};
        vkCmdPushConstants(command_buffer, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
        vkCmdDraw(command_buffer, batch.vertex_count, 1, batch.first_vertex, 0);
    }
    vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, restore_pipeline);
    vkCmdBindVertexBuffers(command_buffer, 0, 1, &restore_buffer, &offset);
}
