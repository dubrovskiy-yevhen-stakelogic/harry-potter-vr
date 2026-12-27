// Subtitle / prompt overlay glue. Included by quest_scene.cpp
// after RefreshErrorNotice. The text pipeline (owned .int strings, wrapping,
// paging, timing, layout) is portable in hpvr/quest_subtitles.h; this file feeds
// it from the cutscene player, gameplay prompts and the dialogue channel, and
// draws its quads head-locked (the HUD frame) or world-locked (the HUD frame
// captured when the line appeared).

// Overlay metres per 640x480 menu unit: 44 columns span ~1.4 m at the HUD's
// 2.5 m, about 30 degrees, so a line reads without turning the head.
constexpr float kSubtitleMetersPerUnit=.0031F;

bool QuestScene::ShowSubtitle(subtitles::Channel channel,std::string_view text,float seconds,subtitles::Source source){
    auto& s=*state_;
    const bool shown=s.subtitle_panel.Show(channel,text,seconds,source,subtitles::SettingMode(s.frontend.vr.subtitles));
    if(shown)HPVR_LOGI("[hpvr.quest.subtitle] channel=%s source=%s seconds=%.2f text=%.*s",
        channel==subtitles::Channel::Dialogue?"DIALOGUE":"PROMPT",
        source==subtitles::Source::Voiced?"VOICED":source==subtitles::Source::Literal?"LITERAL":"POPUP",
        seconds,static_cast<int>(text.size()),text.data());
    return shown;
}
bool QuestScene::ShowPrompt(std::string_view key,float seconds){
    const auto text=subtitles::PromptText(state_->subtitle_strings,key);
    if(text.empty()){HPVR_LOGE("[hpvr.quest.subtitle] status=MISSING_PROMPT key=%.*s",static_cast<int>(key.size()),key.data());return false;}
    return ShowSubtitle(subtitles::Channel::Prompt,text,seconds,subtitles::Source::Popup);
}
void QuestScene::HidePrompt(){state_->subtitle_panel.Hide(subtitles::Channel::Prompt);}

void QuestScene::AdvanceSubtitles(float seconds){
    auto& s=*state_;auto& p=s.subtitle_panel;
    if(subtitles::SettingMode(s.frontend.vr.subtitles)==subtitles::Mode::Off){p.Clear();s.subtitle_starts=s.audio.DialogueStarts();return;}
    // ALL: caption every voiced line started on the dialogue channel since the
    // last tick (cutscene TALK/SAY, bump lines, lessons). Effects and story
    // pages have no hpdialog line, so they stay uncaptioned.
    if(const auto starts=s.audio.DialogueStarts();starts!=s.subtitle_starts){
        s.subtitle_starts=starts;
        const auto index=s.audio.CurrentDialogue();
        const auto name=subtitles::GameplayDialogueName(s.frontend.assets,index);
        const auto text=name.empty()?std::string{}:subtitles::DialogueText(s.subtitle_strings,name);
        if(!text.empty())(void)ShowSubtitle(subtitles::Channel::Dialogue,text,
            subtitles::LineSeconds(subtitles::Source::Voiced,s.audio.DialogueDurationSeconds(index)),subtitles::Source::Voiced);
    }
    // Lines hold while a menu pauses the world, like the voice.
    if(s.tracking_active&&!s.frontend.PausesWorld()&&std::isfinite(seconds))p.Advance(seconds);
}

void QuestScene::RefreshSubtitlePanel(){
    auto& s=*state_;if(!s.subtitle_mapped)return;
    if(s.subtitle_panel.generation==s.subtitle_generation)return;
    s.subtitle_generation=s.subtitle_panel.generation;s.subtitle_count=0;
    const auto glyph=s.front_draws.find("glyph_65");
    if(!s.subtitle_panel.Visible()||glyph==s.front_draws.end()||!glyph->second.count)return;
    // World-locked: each new line stays where the HUD frame was when it appeared.
    if(s.subtitle_panel.shown!=s.subtitle_shown){s.subtitle_shown=s.subtitle_panel.shown;s.subtitle_world_transform=s.hud_transform;}
    const auto base=s.vertices[glyph->second.first+s.meshes.front_shift].texture_layer-s.frontend.assets.font;
    auto* out=static_cast<GpuVertex*>(s.subtitle_mapped);
    for(const auto& q:subtitles::PanelQuads(s.subtitle_panel,s.frontend.assets.font,s.frontend.assets.white)){
        if(s.subtitle_count+6>subtitles::kVertexCapacity)break;
        const float px=(q.x-320)*kSubtitleMetersPerUnit,py=(240-q.y)*kSubtitleMetersPerUnit,pw=q.w*kSubtitleMetersPerUnit,ph=q.h*kSubtitleMetersPerUnit;
        for(const auto& corner:std::array<std::array<float,2>,6>{{{0,0},{0,1},{1,1},{0,0},{1,1},{1,0}}})
            out[s.subtitle_count++]={{px+corner[0]*pw,py-corner[1]*ph,0},{q.u+corner[0]*q.uw,q.v+corner[1]*q.vh},{0,0},
                base+q.texture,0x40000002U,0U,q.tint};
    }
}

void QuestScene::RecordSubtitleDraw(VkCommandBuffer command_buffer,const Matrix4& view_projection)const{
    const auto& s=*state_;
    if(!s.subtitle_count||s.subtitle_buffer==VK_NULL_HANDLE||!s.subtitle_panel.Visible())return;
    const auto& anchor=subtitles::SettingAnchor(s.frontend.vr.subtitles)==subtitles::Anchor::World?s.subtitle_world_transform:s.hud_transform;
    const AuthoredDarkLightPush no_dark_lights{};
    vkCmdPushConstants(command_buffer,s.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,sizeof(float)*16,sizeof(no_dark_lights),&no_dark_lights);
    vkCmdBindPipeline(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,s.frontend_pipeline);
    vkCmdBindDescriptorSets(command_buffer,VK_PIPELINE_BIND_POINT_GRAPHICS,s.pipeline_layout,0,1,&s.descriptor_set,1,&s.abyss_disabled_offset);
    const auto mvp=MultiplyMatrices(view_projection,anchor);
    vkCmdPushConstants(command_buffer,s.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(float)*mvp.size(),mvp.data());
    constexpr VkDeviceSize offset=0;vkCmdBindVertexBuffers(command_buffer,0,1,&s.subtitle_buffer,&offset);
    vkCmdDraw(command_buffer,s.subtitle_count,1,0,0);
}
