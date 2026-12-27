struct MirrorPush {
    Matrix4 projection{};
    std::array<float,4> plane{},object{},params{},padding{};
};
static_assert(sizeof(MirrorPush)==128);
// The Erised rooms are under 13 m deep; farther from the glass itself (not from its plane) the room is walled off.
constexpr float kErisedMirrorRangeMeters=16.0F;
float BoxDistance(const std::array<float,3>& point,const std::array<float,3>& lo,const std::array<float,3>& hi){
    float squared=0;
    for(unsigned a=0;a<3;++a){const float d=point[a]-std::clamp(point[a],lo[a],hi[a]);squared+=d*d;}
    return std::sqrt(squared);
}
void QuestScene::RecordMirrorCapture(VkCommandBuffer command,const Matrix4& projection){
    HPVR_DRAW_GROUP(6);
    auto& s=*state_;s.captured_mirrors.assign(s.mirrors.size(),false);
    if(!IsGpuReady()||(s.map_id!=3&&s.map_id!=kHogwartsReturnMapId&&!HasErisedMirror(s.map_id))||!s.frontend.WorldVisible()||s.mirrors.empty()||WorldFullyCovered())return;
    Matrix4 inverse{};
    if(!InvertReflectionMatrix(projection,inverse)||std::abs(inverse[11])<1e-7F)return;
    const std::array<float,3> eye{inverse[8]/inverse[11],inverse[9]/inverse[11],inverse[10]/inverse[11]};
    const bool cull=HPVR_PERF_SWITCH("mirrorcull",1)&&s.mirror_culling.glass.size()==s.mirrors.size();
    for(unsigned i=0;i<s.mirrors.size();++i){
        const auto& m=s.mirrors[i];
        const auto mover=std::ranges::find_if(s.doors,[&](const auto& d){return d.actor_reference==m.mover_reference;});
        if((m.mover_reference&&(mover==s.doors.end()||!MirrorClosed(*mover)))||
           std::abs(DotVector(m.normal,SubtractVector(eye,m.center)))<.03F||
           (HasErisedMirror(s.map_id)&&BoxDistance(eye,m.minimum,m.maximum)>kErisedMirrorRangeMeters)){s.mirror_target.EnsureLayer(command,i);continue;}
        // No test for an eye behind the pane: maps 3 and 4 have a passage there, and it shows the reflection too.
        std::array<float,4> r{1,1,-1,-1};bool visible=false,clipped=false;
        for(unsigned corner=0;corner<8;++corner){
            std::array<float,4> p{};
            for(unsigned row=0;row<4;++row){p[row]=projection[12+row];for(unsigned axis=0;axis<3;++axis)p[row]+=projection[axis*4+row]*((corner&(1U<<axis))?m.maximum[axis]:m.minimum[axis]);}
            if(p[3]<=.01F){clipped=true;continue;}
            visible=true;r[0]=std::min(r[0],p[0]/p[3]);r[1]=std::min(r[1],p[1]/p[3]);r[2]=std::max(r[2],p[0]/p[3]);r[3]=std::max(r[3],p[1]/p[3]);
        }
        for(auto& x:r)x=std::clamp(x,-1.0F,1.0F);
        // A near-plane crossing can cover the eye even when all projected
        // front corners fall outside it. Keep a conservative capture there.
        if(visible&&clipped)r={-1,-1,1,1};
        const bool ripples=std::abs(m.normal[1])>.9F;  // water samples beside its own outline
        if(cull&&!ripples){
            // The composite reads the capture at its own pixels only: the outline of the faces is enough.
            const auto glass=view_window::TrianglesRect(projection,s.mirror_culling.glass[i]);
            r={std::max(r[0],glass.x0),std::max(r[1],glass.y0),std::min(r[2],glass.x1),std::min(r[3],glass.y1)};
        }
        if(!visible||r[2]<=r[0]||r[3]<=r[1]){s.mirror_target.EnsureLayer(command,i);continue;}
        const auto rectangle=r;s.captured_mirrors[i]=true;
    const auto& mirror=m;
    auto normal=mirror.normal;
    if(DotVector(normal,SubtractVector(eye,mirror.center))<0)normal=ScaleVector(normal,-1);
    MirrorPush push;push.projection=projection;push.plane={normal[0],normal[1],normal[2],-DotVector(normal,mirror.center)};
    const auto w=s.mirror_target.Width(),h=s.mirror_target.Height();
    VkViewport viewport{0,float(h),float(w),-float(h),0,1};
    const int x=std::max(0,int((rectangle[0]+1)*.5F*float(w))-12),y=std::max(0,int((1-rectangle[3])*.5F*float(h))-12);
    const unsigned right=std::min(w,unsigned((rectangle[2]+1)*.5F*float(w))+12),bottom=std::min(h,unsigned((1-rectangle[1])*.5F*float(h))+12);
    VkRect2D scissor{{x,y},{right-unsigned(x),bottom-unsigned(y)}};
    // Outside the scissor the capture is only the clear colour, which nothing but the water reads.
    s.mirror_target.Begin(command,i,cull&&!ripples?&scissor:nullptr);
    vkCmdSetViewport(command,0,1,&viewport);vkCmdSetScissor(command,0,1,&scissor);
    const auto reach=cull?view_window::MirrorViewOf(projection,push.plane,
        {2*float(x)/float(w)-1,1-2*float(bottom)/float(h),2*float(right)/float(w)-1,1-2*float(y)/float(h)}):view_window::MirrorView{};
    vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,s.mirror_capture_pipeline);
    vkCmdBindDescriptorSets(command,VK_PIPELINE_BIND_POINT_GRAPHICS,s.mirror_layout,0,1,&s.descriptor_set,1,&s.abyss_disabled_offset);
    const VkDeviceSize zero=0;vkCmdBindVertexBuffers(command,0,1,&s.vertex_buffer,&zero);
    const bool mesh_path=s.meshes.mirror&&(s.meshes.compact||HPVR_PERF_SWITCH("mesh",1));
    const bool reorder=HPVR_PERF_SWITCH("meshorder",1)!=0;
    bool scene_bound=true,indices_bound=false,sheets=false;  // sheets: `first` counts in the surface pass buffer
    const auto draw=[&](unsigned first,unsigned count,const std::array<float,3>& offset,float yaw){
        push.object={offset[0]+m.source_offset[0],offset[1]+m.source_offset[1],offset[2]+m.source_offset[2],yaw};
        vkCmdPushConstants(command,s.mirror_layout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(push),&push);
        if(!count)return;
        if(sheets){vkCmdDraw(command,count,1,first,0);return;}
        if(first<s.map_vertex_count||!mesh_path||!s.meshes.cache.Covers(first,count)){
            if(!scene_bound){
                vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,s.mirror_capture_pipeline);
                vkCmdBindVertexBuffers(command,0,1,&s.vertex_buffer,&zero);scene_bound=true;
            }
            vkCmdDraw(command,count,1,s.meshes.InScene(first),0);return;
        }
        if(scene_bound)vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,s.meshes.mirror);
        scene_bound=false;
        mesh_cache::Pieces(s.meshes.cache,first,count,[&](const mesh_cache::Piece& piece){
            MeshDraws::Bind(command,s.meshes,piece,&indices_bound);
            const bool whole=piece.count==piece.mesh->corners,ordered=whole&&reorder;
            if(!whole||piece.mesh->ordered)vkCmdDrawIndexed(command,ordered?piece.mesh->ordered:piece.count,1,
                piece.mesh->first_index+(ordered?piece.mesh->corners:piece.corner),0,0);
        });
    };
    // Same transform as mirror.vert; a sphere of a baked mesh holds every frame of it.
    const auto hidden=[&](const std::vector<perf::Sphere>& spheres,std::size_t index,const std::array<float,3>& offset,float yaw){
        if(!reach.valid||index>=spheres.size()||!spheres[index].valid())return false;
        const auto center=AddVector(AddVector(RotateYaw(spheres[index].center,yaw),offset),m.source_offset);
        return !view_window::Visible(reach,perf::Sphere{center,spheres[index].radius});
    };
    if(reach.valid&&!s.mirror_culling.world.empty()){
        view_window::VisibleClusters(s.mirror_culling.world,view_window::Moved(reach,m.source_offset),s.mirror_ranges);
        draw(0,0,{},0);
        for(const auto& range:s.mirror_ranges)vkCmdDraw(command,range.count,1,range.first,0);
    }else draw(0,s.map_vertex_count,{},0);
    for(const auto& prop:s.challenge.props){
        if(!PadlockVisible(s.frontend.progress,prop))continue;  // what RecordDraw hides has no reflection
        auto range=ChallengePropDrawRange(prop,ChallengeActivated(s.frontend.progress,prop.reference),s.bean_time);
        auto offset=ChallengePropOffset(prop,s.bean_time);
        if(HasFinaleRuntime(s.map_id)){  // the unspawned Stone and wreckage; the reflection moves but does not tip
            range=FinalePropDrawRange(s.finale,prop,range);Matrix4 model{};
            if(!FinalePropModel(s.finale,prop.reference,offset,prop.minimum,prop.maximum,model))continue;
            if(model[0]==1&&model[5]==1)offset={model[12],model[13],model[14]};
        }
        if(const auto b=s.charms.blocks.find(prop.reference);b!=s.charms.blocks.end())offset=AddVector(offset,b->second.offset);
        if(hidden(s.culling.props,std::size_t(&prop-s.challenge.props.data()),offset,0))continue;
        draw(range.first,range.second,offset,0);
        if(const auto head=KnightHeadRange(s.knight_heads,prop.reference);head.second)draw(head.first,head.second,offset,0);
    }
    for(const auto& door:s.doors){
        if(door.collision_only||IsMirrorBlocker(door,s.mirrors))continue;
        const auto origin=MoverPoint(door,{0,0,0});
        const auto xaxis=SubtractVector(MoverPoint(door,{1,0,0}),origin);
        const auto up=SubtractVector(MoverPoint(door,{0,1,0}),origin);
        if(std::abs(up[1]-1)>=.001F)continue;
        const float yaw=std::atan2(-xaxis[2],xaxis[0]);
        if(!hidden(s.culling.doors,std::size_t(&door-s.doors.data()),origin,yaw))draw(door.first_vertex,door.vertex_count,origin,yaw);
    }
    for(const auto& actor:s.character_draws){
        if(actor.child_template||!actor.enabled||actor.flying)continue;
        auto destination=AddVector(actor.base_origin,actor.cutscene_offset);float yaw=actor.yaw;
        if(actor.player&&!IsCutscenePlaying()){
            destination=s.last_player;destination[1]-=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;
            if(s.player_capsule_valid){destination=s.player_capsule;destination[1]-=kPlayerCapsuleHalfHeightMeters;}
            yaw=s.last_yaw+kTau*.5F;
        }
        const auto& clip=actor.clips.at(actor.active_clip);
        const float time=actor.animation_loop?std::fmod(actor.animation_time,clip.duration):std::min(actor.animation_time,clip.duration);
        const unsigned frame=std::min(clip.frame_count-1,unsigned(time/clip.duration*float(clip.frame_count)));
        const float angle=yaw-actor.base_yaw;
        const auto offset=SubtractVector(destination,RotateYaw(actor.base_origin,angle));
        if(hidden(s.culling.characters,std::size_t(&actor-s.character_draws.data()),offset,angle))continue;
        draw(clip.first_vertex+frame*actor.vertex_count,actor.vertex_count,offset,angle);
    }
    // Translucent sheets in the mirror. Lev4_Sneak2's James and Lily (Mover2) stand in the room with
    // their back to Harry: only the glass shows them.
    if(s.surface_pass.buffer&&HasErisedMirror(s.map_id)&&(s.surface_pass.pass.translucent.count||!s.surface_pass.pass.doors.empty())){
        vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,s.mirror_capture_blend);
        vkCmdBindVertexBuffers(command,0,1,&s.surface_pass.buffer,&zero);sheets=true;
        draw(s.surface_pass.pass.translucent.first,s.surface_pass.pass.translucent.count,{},0);
        for(const auto& entry:s.surface_pass.pass.doors){
            if(entry.door>=s.doors.size()||!entry.translucent.count)continue;
            const auto& door=s.doors[entry.door];
            const auto origin=MoverPoint(door,{0,0,0});
            const auto xaxis=SubtractVector(MoverPoint(door,{1,0,0}),origin);
            const float yaw=std::atan2(-xaxis[2],xaxis[0]);
            if(!hidden(s.culling.doors,entry.door,origin,yaw))draw(entry.translucent.first,entry.translucent.count,origin,yaw);
        }
    }
#if defined(HPVR_DEVELOPER_MAPS)
    if(static unsigned calls=0;calls++%90U==0U){
        std::uint64_t vertices=0;for(const auto& range:s.mirror_ranges)vertices+=range.count;
        HPVR_LOGI("[hpvr.quest.mirror.capture] mirror=%u area=%u,%u,%u,%u culled=%d world_draws=%zu world_vertices=%llu of %u",i,unsigned(x),unsigned(y),right,bottom,
            reach.valid?1:0,s.mirror_ranges.size(),static_cast<unsigned long long>(vertices),s.map_vertex_count);
    }
#endif
    vkCmdEndRenderPass(command);
    }
}
void QuestScene::RecordMirrorComposite(VkCommandBuffer command,const Matrix4& projection,unsigned width,unsigned height)const{
    const auto& s=*state_;
    if(s.mirrors.empty())return;
    MirrorPush push;push.projection=projection;
    const VkDeviceSize zero=0;vkCmdBindVertexBuffers(command,0,1,&s.vertex_buffer,&zero);
    for(unsigned i=0;i<s.mirrors.size();++i){
        const auto& mirror=s.mirrors[i];
        const auto door=std::ranges::find_if(s.doors,[&](const auto& d){return d.actor_reference==mirror.mover_reference;});
        if(mirror.mover_reference&&door==s.doors.end())continue;
        const bool closed=!mirror.mover_reference||MirrorClosed(*door);
        if(closed&&(i>=s.captured_mirrors.size()||!s.captured_mirrors[i]))continue;
        const auto extent=SubtractVector(mirror.maximum,mirror.minimum);
        push.plane={mirror.normal[0],mirror.normal[1],mirror.normal[2],0};
        push.object={mirror.center[0],mirror.center[1],mirror.center[2],
            std::max(.01F,std::abs(mirror.normal[2])*extent[0]+std::abs(mirror.normal[0])*extent[2])};
        push.padding={std::max(.01F,extent[1]),std::abs(mirror.normal[1])>.9F?1.0F:0.0F,float(i),mirror.blend_texture?1.0F:0.0F};
        push.params={closed?1.0F:2.0F,float(width),float(height),s.effects_clock.Seconds()};
        vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,closed?s.mirror_composite_pipeline:s.mirror_veil_pipeline);
        vkCmdBindDescriptorSets(command,VK_PIPELINE_BIND_POINT_GRAPHICS,s.mirror_layout,0,1,&s.descriptor_set,1,&s.abyss_disabled_offset);
        vkCmdPushConstants(command,s.mirror_layout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(push),&push);
        if(mirror.water_draw.second)vkCmdDraw(command,mirror.water_draw.second,1,s.meshes.InScene(mirror.water_draw.first),0);
        else for(const auto& range:mirror.ranges)vkCmdDraw(command,range.second,1,range.first,0);
    }
    vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,s.pipeline);
    vkCmdBindDescriptorSets(command,VK_PIPELINE_BIND_POINT_GRAPHICS,s.pipeline_layout,0,1,&s.descriptor_set,1,&s.abyss_disabled_offset);
    vkCmdPushConstants(command,s.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(projection),projection.data());
    const AuthoredDarkLightPush no_dark_lights{};
    vkCmdPushConstants(command,s.pipeline_layout,VK_SHADER_STAGE_VERTEX_BIT,sizeof(projection),sizeof(no_dark_lights),&no_dark_lights);
}
