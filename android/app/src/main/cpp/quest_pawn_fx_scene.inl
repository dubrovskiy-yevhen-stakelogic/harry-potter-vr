// Scene glue for hpvr/quest_pawn_fx.h: the trails and halos retail pawns
// carry (Snitch, Bludgers, Quaffle, FlyingKey, Peeves, BathroomClub, Harry's broom).
// The per-map simulations own the pawns; TickPawnFx only follows them. Include in
// quest_scene.cpp's anonymous namespace after quest_world_fx.inl.

// Classes that scripts spawn for one burst.
void LoadFxClasses(world_fx::World& world,const std::filesystem::path& data_root,unsigned map_id){
    std::filesystem::path package=data_root/"system/HPParticle.u";
    if(!std::filesystem::exists(package))package=data_root/"System/HPParticle.u";
    std::vector<std::string> names;
    if(HasFinaleRuntime(map_id))names={"hpparticle.smokeexplo_01"};
    if(HasTrollChase(map_id))names={"hpparticle.chessexplo","hpparticle.fireseedsmoke"};
    if(names.empty())return;
    const auto loaded=world_fx::LoadRuntimeClasses(world,package,names);
    HPVR_LOGI("[hpvr.quest.pawnfx] burst_classes=%zu/%zu",loaded,names.size());
}

// Load time, after LoadSceneWorldFx and before the particle atlas.
void LoadPawnFx(world_fx::World& world,const std::filesystem::path& data_root,const wand::Hp1ActorVisualCensus& census,
    const hpvr_hp1_player_start_report& start,float yaw){
    if(!world.draw_enabled)return;
    std::filesystem::path package=data_root/"system/HPParticle.u";
    if(!std::filesystem::exists(package))package=data_root/"System/HPParticle.u";
    if(!std::filesystem::exists(package))package.clear();
    particle_fx::Frame frame;frame.origin_m={start.position_m[0],start.position_m[1],start.position_m[2]};
    frame.yaw=yaw;frame.meters_per_unit=kMetersPerUnrealUnit;
    const auto report=pawn_fx::Attach(world,package,census,frame);
    HPVR_LOGI("[hpvr.quest.pawnfx] trails=%zu halos=%zu shadows=%zu rejected=%zu",report.trails,report.halos,report.shadows,report.rejected);
}

// BroomShadow: one floor probe per frame, the other shadows keep their last floor.
struct PawnShadows{
    struct Body{std::int32_t actor=0;std::array<float,3> position{},heading{};bool visible=false;};
    std::vector<Body> bodies;                       // rebuilt every tick
    std::map<std::int32_t,float> floors;
    std::size_t next=0;
};
inline void DropPawnShadows(PawnShadows& r,world_fx::World& world,const std::vector<CollisionTriangle>& triangles){
    if(r.bodies.empty())return;
    const auto& probe=r.bodies[r.next++%r.bodies.size()];
    float floor=probe.position[1]-pawn_fx::kShadowDropMeters;const float lowest=floor;
    for(const auto& t:collision::NearPoint(triangles,probe.position[0],probe.position[2])){
        const float x=probe.position[0],z=probe.position[2];float height=0;
        if(x<t.minimum[0]||x>t.maximum[0]||z<t.minimum[2]||z>t.maximum[2]||t.minimum[1]>probe.position[1]||t.maximum[1]<=floor||
           std::abs(t.normal[1])<.35F)continue;
        if(CollisionTriangleHeightAtXZ(t,x,z,&height)&&height<probe.position[1]&&height>floor)floor=height;
    }
    if(floor>lowest)r.floors[probe.actor]=floor;else r.floors.erase(probe.actor);
    for(const auto& body:r.bodies){
        const auto known=r.floors.find(body.actor);
        const bool grounded=known!=r.floors.end()&&known->second<body.position[1];
        pawn_fx::MoveShadow(world,body.actor,{body.position[0],grounded?known->second:0,body.position[2]},body.heading,body.visible&&grounded);
    }
}

// Centre of an actor's drawn body: where Actor.Location (and a trailer) sits.
inline std::array<float,3> CharacterCentre(const CharacterDraw& draw){
    return AddVector(ScaleVector(AddVector(draw.visual_minimum,draw.visual_maximum),.5F),draw.cutscene_offset);
}

// BroomHarry.Tick: Trail (attached at bone BroomTail) ParentBlend = Min(Speed/200, 1).
// The mounted Harry is not posed per frame in VR, so the tail is 0.9 m behind and 0.75 m
// below the eyes along his heading.
inline void FollowBroomTrail(world_fx::World& world,std::int32_t harry,const std::array<float,3>& eye,float yaw,float speed_uu,bool riding){
    const auto found=world.emitter_by_reference.find(harry);
    if(found==world.emitter_by_reference.end())return;
    const std::array<float,3> tail{eye[0]+std::sin(yaw)*.9F,eye[1]-.75F,eye[2]+std::cos(yaw)*.9F};
    const float blend=std::clamp(speed_uu/200.0F,0.0F,1.0F);
    pawn_fx::Move(world,harry,tail,riding&&blend>.05F);
    world.emitters[found->second].params.alpha_start={blend,0};
}


// ---- Runtime meshes: script-spawned HProps/HPModels bodies -----------------
// Appended after the HUD bake like the map 9 chase meshes (no cook change), drawn
// with a free rotation. Vertices are in the UE mesh frame (loader axes).
struct FxPropMesh{std::uint32_t first=0,count=0;};
struct FxPropDraw{FxPropMesh mesh;std::array<float,16> model{};};
struct FxProps{
    std::map<std::string,FxPropMesh,std::less<>> meshes;  // folded export name
    std::uint64_t vertex_total=0;
    std::vector<FxPropDraw> draws;                         // rebuilt every tick
    debris::Field debris;
    std::array<float,16> hand{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};  // last tracked wand pose (flute)
    bool hand_valid=false;
    std::array<float,3> flute_axis{0,0,1};                 // long axis of the flute mesh
    [[nodiscard]] FxPropMesh Find(std::string_view name)const{const auto f=meshes.find(name);return f==meshes.end()?FxPropMesh{}:f->second;}
};
inline std::vector<std::string> FxPropMeshesFor(unsigned map_id,const wand::Hp1ActorVisualCensus& census){
    std::vector<std::string> out;
    const auto add=[&](std::initializer_list<const char*> names){out.insert(out.end(),names.begin(),names.end());};
    if(map_id>kLastChapterOneMapId&&std::ranges::any_of(census.actors,[](const auto& a){return AsciiFold(a.qualified_class_name).ends_with(".spikybush");}))
        add({"skspikybushthornmesh"});  // Hub2.SpikeyPlantSpike
    if(HasFire1Runtime(map_id))add({"fireseedmesh"});  // HPBase.FireSeeds
    if(HasTrollChase(map_id))add({"trollthrowfrag1mesh","trollthrowfrag2mesh","trollthrowfrag3mesh","trollthrowtoiletbroken1mesh",
        "trollthrowtoiletbroken2mesh","trollthrowstoneshardmesh","trollthrowwoodbitmesh"});
    if(HasFluffyBoss(map_id))add({"flutemesh"});
    if(HasChessBoard(map_id))add({"chesswhitechunk1mesh","chesswhitechunk2mesh","chesswhitechunk3mesh",
        "chessblackchunk1mesh","chessblackchunk2mesh","chessblackchunk3mesh"});
    if(HasFinaleRuntime(map_id))for(const auto name:debris::kColumnShards)out.emplace_back(name);
    return out;
}
// A mesh that does not load is skipped: its body keeps the particle stand-in.
void LoadFxProps(FxProps& r,const std::filesystem::path& root,unsigned map_id,const wand::Hp1ActorVisualCensus& census,
    std::vector<GpuVertex>& vertices,std::vector<std::uint8_t>& pixels,std::uint32_t& layers){
    FxProps next;
    const auto names=FxPropMeshesFor(map_id,census);
    for(const auto file:debris::kMeshPackages){
        if(next.meshes.size()==names.size())break;
        auto package=root/"system"/file;if(!std::filesystem::exists(package))package=root/"System"/file;
        const auto table=wand::inspect_hp1_package_link_table(package);
        if(table.status!=wand::Hp1ProfileStatus::ok)continue;
        for(const auto& name:names){
            if(next.meshes.contains(name))continue;
            const auto found=std::ranges::find_if(table.exports,[&](const auto& e){
                return !e.object_path.empty()&&AsciiFold(e.object_path.back())==name&&AsciiFold(e.qualified_class_name).ends_with("mesh");});
            if(found==table.exports.end())continue;
            LoadedStaticMesh mesh;
            if(!LoadStaticMesh(package.string(),found->reference,layers,&mesh)||mesh.vertices.empty()||
               layers+mesh.report.texture_layer_count>kMaximumCombinedTextureLayers)continue;
            const FxPropMesh entry{static_cast<std::uint32_t>(vertices.size()),static_cast<std::uint32_t>(mesh.vertices.size())};
            std::array<float,3> low{1e9F,1e9F,1e9F},high{-1e9F,-1e9F,-1e9F};
            for(const auto& v:mesh.vertices){
                vertices.push_back({{v.position_m[0],v.position_m[1],v.position_m[2]},{v.texture_uv[0],v.texture_uv[1]},{0,0},
                    layers+v.texture_layer,v.polygon_flags,0,0x00a0a0a0U});
                for(unsigned a=0;a<3;++a){low[a]=std::min(low[a],v.position_m[a]);high[a]=std::max(high[a],v.position_m[a]);}
            }
            pixels.insert(pixels.end(),mesh.textures.begin(),mesh.textures.end());layers+=mesh.report.texture_layer_count;
            next.meshes.emplace(name,entry);next.vertex_total+=entry.count;
            const auto size=SubtractVector(high,low);
            HPVR_LOGI("[hpvr.quest.fxprops] mesh=%s vertices=%u min=%.3f,%.3f,%.3f size=%.3f,%.3f,%.3f",name.c_str(),entry.count,
                low[0],low[1],low[2],size[0],size[1],size[2]);
            if(name=="flutemesh")for(unsigned a=0;a<3;++a)next.flute_axis[a]=size[a]>=std::max({size[0],size[1],size[2]})-1e-6F?1.0F:0.0F;
        }
    }
    if(!names.empty())HPVR_LOGI("[hpvr.quest.fxprops] status=%s meshes=%zu/%zu vertices=%llu",next.meshes.size()==names.size()?"READY":"INCOMPLETE",
        next.meshes.size(),names.size(),static_cast<unsigned long long>(next.vertex_total));
    for(const auto& name:names)if(!next.meshes.contains(name))HPVR_LOGE("[hpvr.quest.fxprops] status=MISSING mesh=%s",name.c_str());
    r=std::move(next);
}
// Model matrix of a loader-frame mesh at `at` (scene metres) with a UE rotator
// (pitch, yaw, roll in units). Loader axes: x=-Y, y=Z, z=X of the UE mesh frame.
inline std::array<float,16> FxPropModel(const std::array<float,3>& at,const std::array<float,3>& rotator,float start_yaw,float scale){
    const auto r=[](float units){return units*kTau/65536.0F;};
    const float cp=std::cos(r(rotator[0])),sp=std::sin(r(rotator[0])),cy=std::cos(r(rotator[1])),sy=std::sin(r(rotator[1])),
        cr=std::cos(r(rotator[2])),sr=std::sin(r(rotator[2]));
    const std::array<std::array<float,3>,3> u{{{cp*cy,cp*sy,sp},{sr*sp*cy-cr*sy,sr*sp*sy+cr*cy,-sr*cp},{-(cr*sp*cy+sr*sy),cy*sr-cr*sp*sy,cr*cp}}};
    const auto scene=[&](const std::array<float,3>& d,float sign){return ScaleVector(RotateYaw({d[1],d[2],-d[0]},start_yaw),sign*scale);};
    const auto x=scene(u[1],-1),y=scene(u[2],1),z=scene(u[0],1);
    return {x[0],x[1],x[2],0,y[0],y[1],y[2],0,z[0],z[1],z[2],0,at[0],at[1],at[2],1};
}
inline void DrawFxProp(FxProps& r,std::string_view mesh,const std::array<float,3>& at,const std::array<float,3>& rotator,float start_yaw,float scale=1){
    if(const auto found=r.Find(mesh);found.count&&r.draws.size()<256)r.draws.push_back({found,FxPropModel(at,rotator,start_yaw,scale)});
}

// ---- Fluffy: three AnimChannels --------------------------------------------
// Fluffy.PostBeginPlay creates one AT_Replace channel per head at bone_headL01/M01/R01.
// The cook holds whole-body frames only, so the channels are composed on the CPU from
// the owned skeleton (like the broom avatar) into a small dynamic buffer that replaces
// the cooked frame of this one draw.
struct FluffyPoser{
    static constexpr unsigned kSlots=4;                 // written ahead of the frames in flight
    static constexpr float kStep=1.0F/36;
    wand::Hp1SkeletalSkin skin;wand::Hp1Animation animation;
    std::map<std::string,std::size_t,std::less<>> sequences;
    std::array<std::size_t,fluffy::kHeads> head_bones{};
    std::vector<std::uint32_t> point_of;                // per draw vertex
    std::vector<GpuVertex> frame,from;                  // drawn pose, pose a tween starts from
    std::array<float,3> origin{};                       // scene place of the skeleton's zero point
    float yaw=0,scale=1,elapsed=0,tween=0,tween_length=0;
    std::array<std::string,fluffy::kHeads> clips{};
    std::int32_t actor=0;
    std::uint32_t generation=0,slot=0;
    bool loaded=false,active=false;
    void* mapped=nullptr;
    template<class Point>std::array<float,3> Local(const Point& p)const{
        return RotateYaw({p.y*scale,p.z*scale,p.x*scale},yaw);}
#ifndef HPVR_QUEST_CPU_ONLY
    VkBuffer buffer=VK_NULL_HANDLE;VkDeviceMemory memory=VK_NULL_HANDLE;
#endif
};
bool LoadFluffyPoser(FluffyPoser& r,const std::filesystem::path& root,const std::vector<CharacterDraw>& draws,
    const std::vector<GpuVertex>& vertices,std::int32_t actor){
    const auto draw=std::ranges::find(draws,actor,&CharacterDraw::actor_reference);
    if(draw==draws.end()||!draw->clips.contains("bodybreath"))return false;
    auto package=root/"system/HarryPotter.u";if(!std::filesystem::exists(package))package=root/"System/HarryPotter.u";
    const auto table=wand::inspect_hp1_package_link_table(package);
    const auto mesh=std::ranges::find_if(table.exports,[](const auto& e){return !e.object_path.empty()&&AsciiFold(e.object_path.back())=="skfluffymesh"&&
        AsciiFold(e.qualified_class_name).ends_with("mesh");});
    if(table.status!=wand::Hp1ProfileStatus::ok||mesh==table.exports.end())return false;
    FluffyPoser next;
    next.skin=wand::load_hp1_skeletal_skin(package,mesh->reference);
    next.animation=wand::load_hp1_animation(package,next.skin.census.animation_reference);
    const auto topology=wand::build_hp1_skeletal_triangle_mesh(package,mesh->reference,kMetersPerUnrealUnit);
    if(next.skin.status!=wand::Hp1ProfileStatus::ok||next.animation.status!=wand::Hp1ProfileStatus::ok||
       topology.vertices.size()!=draw->vertex_count)return false;
    for(std::size_t i=0;i<next.animation.sequences.size();++i)next.sequences.emplace(AsciiFold(next.animation.sequences[i].name),i);
    constexpr std::array<std::string_view,fluffy::kHeads> names{"bone_headl01","bone_headm01","bone_headr01"};
    for(unsigned h=0;h<fluffy::kHeads;++h){
        const auto bone=std::ranges::find_if(next.skin.bones,[&](const auto& b){return AsciiFold(b.name)==names[h];});
        if(bone==next.skin.bones.end())return false;
        next.head_bones[h]=static_cast<std::size_t>(bone-next.skin.bones.begin());
    }
    const auto first=vertices.begin()+draw->clips.at("bodybreath").first_vertex;
    next.frame.assign(first,first+draw->vertex_count);next.from=next.frame;
    for(const auto& v:topology.vertices)next.point_of.push_back(v.point_index);
    // Where the cook put the mesh (Mesh.Origin and MeshAdjust, no per-pose floor) and its size (class DrawScale 2, which
    // the placed actor does not repeat) are read off its first cooked frame, so the posed heads and the whole-body clips
    // are one dog.
    next.yaw=draw->base_yaw;next.scale=kMetersPerUnrealUnit;
    const auto rest=wand::sample_hp1_skeletal_animation(next.skin,next.animation,next.sequences.at("bodybreath"),0,true);
    if(rest.status!=wand::Hp1ProfileStatus::ok)return false;
    const float share=1.0F/float(next.frame.size());
    std::array<float,3> cooked_centre{},centre{};
    std::vector<std::array<float,3>> cooked,local;
    for(std::size_t i=0;i<next.frame.size();++i){
        const auto& c=next.frame[i].position;
        cooked.push_back({c[0],c[1],c[2]});local.push_back(next.Local(rest.points.at(next.point_of[i])));
        cooked_centre=AddVector(cooked_centre,ScaleVector(cooked.back(),share));centre=AddVector(centre,ScaleVector(local.back(),share));
    }
    float dot=0,square=0;
    for(std::size_t i=0;i<cooked.size();++i){
        const auto c=SubtractVector(cooked[i],cooked_centre),l=SubtractVector(local[i],centre);dot+=DotVector(c,l);square+=DotVector(l,l);}
    if(!(square>0)||!(dot>0))return false;
    const float size=dot/square;next.scale*=size;next.origin=SubtractVector(cooked_centre,ScaleVector(centre,size));
    for(std::size_t i=0;i<cooked.size();++i){
        const auto off=SubtractVector(cooked[i],AddVector(next.origin,ScaleVector(local[i],size)));if(DotVector(off,off)>.0004F)return false;}
    next.actor=actor;next.loaded=true;
    r=std::move(next);return true;
}
void LoadFluffyHeads(FluffyPoser& r,const std::filesystem::path& root,const std::vector<CharacterDraw>& draws,
    const std::vector<GpuVertex>& vertices,std::int32_t actor){
    const bool ready=LoadFluffyPoser(r,root,draws,vertices,actor);
    HPVR_LOGI("[hpvr.quest.fluffy.heads] status=%s scale=%.3f vertices=%zu bones=%zu,%zu,%zu sequences=%zu",ready?"READY":"BODY_CLIP_ONLY",r.scale/kMetersPerUnrealUnit,r.frame.size(),
        r.head_bones[0],r.head_bones[1],r.head_bones[2],r.sequences.size());
}
// One tick: body clip + head cues -> drawn vertices. Inactive while the whole body plays
// one clip (fall, on the ground) or a cutscene owns it.
inline void PoseFluffyHeads(FluffyPoser& r,const fluffy::Step& step,bool allowed,float seconds){
    const auto body=r.sequences.find(std::string_view(step.body_clip));
    const std::string_view name=step.body_clip;
    if(!r.loaded||!allowed||body==r.sequences.end()||name=="fullfall"||name=="fullonground"){r.active=false;r.clips={};return;}
    r.elapsed+=seconds;r.tween=std::max(0.0F,r.tween-seconds);
    if(r.active&&r.elapsed<FluffyPoser::kStep)return;
    r.elapsed=0;
    std::array<wand::Hp1AnimationChannel,fluffy::kHeads> channels{};
    bool changed=false,asleep=false;
    for(unsigned h=0;h<fluffy::kHeads;++h){
        const auto clip=r.sequences.find(std::string_view(step.heads[h].clip));
        if(clip==r.sequences.end()){r.active=false;return;}
        channels[h]={r.head_bones[h],clip->second,step.heads[h].seconds,step.heads[h].loop};
        if(r.clips[h]!=step.heads[h].clip){changed=true;asleep=asleep||std::string_view(step.heads[h].clip)=="headlfallasleep";
            // The sleep cycle each head draws (idle barks/blinks are not logged)
            const auto sleepy=[](std::string_view c){return c=="headlfallasleep"||c=="fullsleep"||c=="fullwake";};
            if(sleepy(r.clips[h])||sleepy(step.heads[h].clip))HPVR_LOGI("[hpvr.quest.fluffy.heads] status=POSE head=%c clip=%s","LMR"[h],step.heads[h].clip);
            r.clips[h]=step.heads[h].clip;}
    }
    const auto pose=wand::sample_hp1_skeletal_animation(r.skin,r.animation,body->second,step.body_seconds,step.body_loop,false,channels);
    if(pose.status!=wand::Hp1ProfileStatus::ok||pose.points.size()<r.skin.points.size()){r.active=false;return;}
    // playAnim('headLFallasleep',1.0,0.5) tweens half a second; the others 0.2 s.
    if(changed&&r.active){r.from=r.frame;r.tween=r.tween_length=asleep?.5F:.2F;}
    const float blend=r.tween_length>0?1-r.tween/r.tween_length:1.0F;
    for(std::size_t i=0;i<r.point_of.size();++i){
        const auto at=AddVector(r.origin,r.Local(pose.points[r.point_of[i]]));
        for(unsigned a=0;a<3;++a)r.frame[i].position[a]=blend>=1?at[a]:r.from[i].position[a]+(at[a]-r.from[i].position[a])*blend;
    }
    r.active=true;
    if(r.mapped){
        r.slot=(r.slot+1)%FluffyPoser::kSlots;
        std::memcpy(static_cast<GpuVertex*>(r.mapped)+std::size_t(r.slot)*r.frame.size(),r.frame.data(),r.frame.size()*sizeof(GpuVertex));
    }
}

// Hub5.FluteNoteFX (dud notes) and FluteSleepFX (a head listens), spawned at the flute
// pointing up; the script moves the emitter with the flute.
inline constexpr std::int32_t kFluteNoteFx=-0x30000001,kFluteSleepFx=-0x30000002;
void RegisterFluteFx(world_fx::World& world,const std::filesystem::path& root){
    auto package=root/"system/Hub5.u";if(!std::filesystem::exists(package))package=root/"System/Hub5.u";
    const std::array<std::string,2> names{"hub5.flutenotefx","hub5.flutesleepfx"};
    const auto defaults=particle_fx::LoadClassDefaults(package,names,package.parent_path()/"Engine.u");
    for(std::size_t i=0;i<names.size();++i){
        const auto found=defaults.classes.find(names[i]);
        const auto reference=i?kFluteSleepFx:kFluteNoteFx;
        if(found==defaults.classes.end()||world.emitter_by_reference.contains(reference)){HPVR_LOGE("[hpvr.quest.fluffy.fx] class=%s status=MISSING",names[i].c_str());continue;}
        particle_fx::Emitter e;e.actor_reference=reference;e.class_name=names[i];e.params=particle_fx::ResolveParams(found->second);
        e.params.particles_max=0;e.forward={0,1,0};e.right={1,0,0};e.up={0,0,1};e.unreal_axes=world.unreal_axes;
        e.emitting=e.emitting_before_toggle=false;
        world.emitter_by_reference[reference]=world.emitters.size();world.emitters.push_back(std::move(e));
        HPVR_LOGI("[hpvr.quest.fluffy.fx] class=%s status=READY texture=%s",names[i].c_str(),world.emitters.back().params.texture.c_str());
    }
}

// The bodies of TickPawnFx: meshes in flight and the Voldemort fight's moving emitters.
template<class SceneState>
void TickFxProps(SceneState& s,float seconds){
    auto& r=s.fx_props;r.draws.clear();
    const auto& frame=s.gameplay_visuals.frame;
    if(!s.gameplay_visuals.loaded)return;
    const float yaw=frame.yaw;
    const auto events=r.debris.Step(seconds,[&](const debris::Vec3& p){return GameplayFloorBelow(frame,s.collision_triangles,p);});
    for(const auto& at:events.smoke)(void)world_fx::SpawnClassBurst(s.world_fx,"hpparticle.smokeexplo_01",frame.ToScene(at));
    for(const auto& [mesh,at]:events.rested){
        (void)world_fx::SpawnClassBurst(s.world_fx,"hpparticle.fireseedsmoke",frame.ToScene(at));
        const auto sound=debris::FallSound(mesh,(r.debris.bodies().size()&1U)!=0);
        const auto d=SubtractVector(frame.ToScene(at),s.last_player);
        if(const auto clip=GameplayDialogueIndex(s.frontend.assets,std::string(sound)))(void)s.audio.PlayWorldEffect(*clip,.6F/(1+.15F*std::sqrt(DotVector(d,d))));
    }
    for(const auto& b:r.debris.bodies())if(debris::HasMesh(b.kind))DrawFxProp(r,b.mesh,frame.ToScene(b.position),b.rotation,yaw,b.scale);
    if(HasCreatureRuntime(s.map_id))for(const auto& spike:s.gameplay_visuals.spikes.instances())
        DrawFxProp(r,"skspikybushthornmesh",frame.ToScene(spike.position),{float(spike.rotation[0]),float(spike.rotation[1]),float(spike.rotation[2])},yaw);
    if(s.fire2.loaded)for(const auto& shot:s.fire2.shots)if(!shot.fire){
        // SpikeyPlantSpike.Tick: rotator(travel) with the spawn pitch (aim pitch + 3/4 turn) added.
        const auto v=RotateYaw(shot.velocity,-yaw);const projectile_visuals::Vec3 uu{-v[2],v[0],v[1]};
        const auto turn=projectile_visuals::RotatorFromVector(uu);
        DrawFxProp(r,"skspikybushthornmesh",shot.position,{float(2*turn[0]-projectile_visuals::kQuarterTurn),float(turn[1]),0},yaw);
    }
    if(HasFire1Runtime(s.map_id)&&s.fire1.loaded)for(const auto& seed:s.fire1.level.seeds.seeds()){
        // PickupSeed flies to the camera in 0.25 s; SeedSpin turns it in the air.
        const float shrink=seed.state==fireseed::SeedState::pickup?std::clamp(seed.flight/std::max(.001F,s.fire1.level.seeds.tuning().pickup_flight),.2F,1.0F):1.0F;
        const float turn=seed.state==fireseed::SeedState::landed?0.0F:std::fmod(seed.age*40000,65536.0F);
        DrawFxProp(r,"fireseedmesh",Fire1ToScene(s.fire1,seed.position),{turn,turn*.7F,0},yaw,shrink);
    }
    if(HasChessBoard(s.map_id))for(const auto& chunk:s.chess.session.presentation().chunks()){
        auto name=AsciiFold(chunk.mesh.substr(chunk.mesh.find('.')+1));name+="mesh";
        DrawFxProp(r,name,s.chess.frame.PointToScene(chunk.position),{},yaw);
    }
    if(HasTrollChase(s.map_id)){  // BaseToiletObject.explode(HitNormal): ChessExplo and the pieces
        const auto exploded=std::exchange(s.troll.exploded,{});
        for(const auto& e:exploded){
            (void)world_fx::SpawnClassBurst(s.world_fx,"hpparticle.chessexplo",TrollToLocal(s.troll,e.position));
            const float speed=troll::Length(e.velocity);
            const debris::Vec3 normal=e.by_spell&&speed>1?debris::Vec3{-e.velocity[0]/speed,-e.velocity[1]/speed,-e.velocity[2]/speed}:debris::Vec3{0,0,1};
            r.debris.TrollFragments(static_cast<unsigned>(e.object),e.position,e.velocity,normal,150,100);
        }
    }
    if(HasFluffyBoss(s.map_id)&&s.fluffy_control.wand_hidden&&r.hand_valid){
        // HProps.Flute at weaponLoc: along the pointing hand, mouth end at the tip (0.34 m ahead).
        if(const auto flute=r.Find("flutemesh");flute.count){
            const auto& h=r.hand;const std::array<float,3> x{h[0],h[1],h[2]},y{h[4],h[5],h[6]},z{h[8],h[9],h[10]};
            std::array<std::array<float,3>,3> columns{x,y,z};
            if(r.flute_axis[0]>0)columns={ScaleVector(z,-1),y,x};
            else if(r.flute_axis[1]>0)columns={x,ScaleVector(z,-1),y};
            else columns={ScaleVector(x,-1),y,ScaleVector(z,-1)};
            const auto at=AddVector({h[12],h[13],h[14]},ScaleVector(z,-.12F));
            r.draws.push_back({flute,{columns[0][0],columns[0][1],columns[0][2],0,columns[1][0],columns[1][1],columns[1][2],0,
                columns[2][0],columns[2][1],columns[2][2],0,at[0],at[1],at[2],1}});
        }
    }
    if(HasFluffyBoss(s.map_id)){
        const auto& flute=s.fluffy.level.flute;
        const bool playing=flute.playing&&r.hand_valid&&!s.intro_cutscene.playing,lulled=playing&&s.fluffy_lulled;
        // v = (0,0,15) >> weaponRot: just above the hand.
        const std::array<float,3> at{r.hand[12]+r.hand[4]*.3F,r.hand[13]+r.hand[5]*.3F,r.hand[14]+r.hand[6]*.3F};
        for(const auto reference:{kFluteNoteFx,kFluteSleepFx}){
            world_fx::SetEmitterPosition(s.world_fx,reference,at);
            world_fx::SetEmitterEmission(s.world_fx,reference,playing&&lulled==(reference==kFluteSleepFx));
        }
    }
}

template<class SceneState>
void TickPawnFx(SceneState& s,float seconds){
    auto& world=s.world_fx;
    for(auto& k:s.knight_heads.heads)if(AdvanceKnightHead(k,s.knight_heads.turn_seconds,seconds)){  // Knight.PlayHeadMoveSound
        const auto d=SubtractVector(s.last_player,k.at);const float distance=std::sqrt(DotVector(d,d));
        if(distance<kKnightHearing)if(const auto sound=GameplayDialogueIndex(s.frontend.assets,k.rng>>31U?"armor_head_move2":"armor_head_move1"))
            (void)s.audio.PlayWorldEffectFrom(*sound,.55F*(1-distance/kKnightHearing),effect_mix::LegacyEffectSource(s.map_id,k.reference,effect_mix::Slot::misc));
    }
    if(!world.draw_enabled)return;
    TickFxProps(s,seconds);
    auto& shadows=s.pawn_shadows;shadows.bodies.clear();
    const bool riding=!s.intro_cutscene.playing;
    const auto harry_shadow=[&](std::int32_t actor){
        shadows.bodies.push_back({actor,AddVector(s.last_player,{0,-.5F,0}),{-std::sin(s.last_yaw),0,-std::cos(s.last_yaw)},riding});};
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    // Lev2_Quid1 / Lev3_Quid2: QuidditchPawn trails and halos (poses are the drawn ones).
    if(HasQuidditchMatch(s.map_id)&&s.quidditch.match){
        const auto& match=*s.quidditch.match;
        for(const auto& pose:s.quidditch.poses){
            pawn_fx::Move(world,pose.actor_reference,pose.position_m,pose.visible);
            if(world.emitter_by_reference.contains(pawn_fx::ShadowReference(pose.actor_reference)))
                shadows.bodies.push_back({pose.actor_reference,pose.position_m,{std::sin(pose.yaw),0,std::cos(pose.yaw)},pose.visible});
        }
        for(const auto& draw:s.character_draws)if(draw.player){
            FollowBroomTrail(world,draw.actor_reference,s.last_player,s.last_yaw,match.harry_speed(),riding);
            std::erase_if(shadows.bodies,[&](const auto& body){return body.actor==draw.actor_reference;});
            harry_shadow(draw.actor_reference);
        }
    }
#endif
    // Maps 2, 9 and 26: the mounted Harry of the broom runtime.
    if(s.broom.active)for(const auto& draw:s.character_draws)if(draw.player){
        FollowBroomTrail(world,draw.actor_reference,s.last_player,s.last_yaw,
            std::sqrt(DotVector(s.broom.motion.velocity,s.broom.motion.velocity))/kMetersPerUnrealUnit,riding);
        harry_shadow(draw.actor_reference);
    }
    DropPawnShadows(shadows,world,s.collision_triangles);
    // tut1Peeves / tut3Peeves: state patrol (and the departure flight) spawns PeevesTrail, EndState shuts it down.
    for(const auto& draw:s.character_draws){
        const bool tutorial=s.map_id==0&&draw.actor_reference==2968;
        const bool corridor=s.map_id==kHogwartsReturnMapId&&draw.actor_reference==s.hogwarts_return.metadata.peeves_actor;
        const bool arena=s.lumos_peeves_loaded&&draw.actor_reference==s.lumos_peeves.metadata.peeves_actor;
        if(!tutorial&&!corridor&&!arena)continue;
        const bool patrol=tutorial?s.tut1_peeves_trail:
            peeves::Presentation((arena?s.lumos_peeves:s.hogwarts_return).battle.motion).moving;
        pawn_fx::Move(world,draw.actor_reference,CharacterCentre(draw),draw.enabled&&patrol&&!s.intro_cutscene.playing);
    }
    // ChocolateFrog.attachedParticleClass (maps 4 and 15): baseProps.Destroyed calls Shutdown on pickup.
    for(const auto& bean:s.beans)if(bean.kind==1&&bean.actor_reference>0)
        world_fx::SetEmitterEmission(world,bean.actor_reference,!ChallengeCollected(s.frontend.progress,bean.actor_reference));
    // Hub3.BathroomClub: LevFX from the end of the 2 s Levitating wait until FallingState.
    if(HasTrollChase(s.map_id)&&s.troll.club_actor&&s.troll.chapter.fight().started){
        const auto& fight=s.troll.chapter.fight();
        pawn_fx::Move(world,s.troll.club_actor,TrollToLocal(s.troll,fight.club_position),
            fight.club_fx&&(fight.club==troll::ClubPhase::levitating||fight.club==troll::ClubPhase::moving));
    }
}

// Rows that draw BroomHoop rings: the Lev_Tut2 lesson, the Snitch trail and, on
// Lev5_FlyKeys, the FlyingKey (a Snitch) trail.
[[nodiscard]] constexpr bool HasBroomHoopRings(unsigned map_id){return map_id==2||HasQuidditchMatch(map_id)||map_id==flykeys::kFlyKeysMapId;}

#if HPVR_ENABLE_QUIDDITCH_RUNTIME
// FlyingKey BroomHoopTrail (InitialHoopTrailEnd 0): the newest hoop is HoopNextToHit until
// the next one is laid 1.5 s later, the one before it is HoopDisappearing; TrailOff hides all.
inline std::vector<quidditch::HoopTrailDraw> CollectFlyKeysHoops(const FlyKeysRuntime& rt){
    std::vector<quidditch::HoopTrailDraw> out;
    if(!rt.loaded||!rt.game.trail_on)return out;
    const float fade=quidditch::QuidMetadata{}.hoop_fade_seconds;
    for(std::size_t i=0;i<rt.game.hoops.size();++i){
        const auto& hoop=rt.game.hoops[i];
        const bool newest=i+1==rt.game.hoops.size();
        const float gone=newest?0.0F:rt.game.hoops[i+1].age;  // it began to disappear when the next one was laid
        if(gone>=fade)continue;
        quidditch::HoopTrailDraw draw;
        draw.center_m=rt.frame.ToScene(hoop.location);
        auto normal=SubtractVector(rt.frame.ToScene({hoop.location[0]+hoop.forward[0]*100,hoop.location[1]+hoop.forward[1]*100,hoop.location[2]+hoop.forward[2]*100}),draw.center_m);
        if(!NormalizeVector(normal,&normal))continue;
        draw.normal_m=normal;draw.stage=std::clamp(static_cast<int>(hoop.stage),1,5);
        draw.target=newest;draw.alpha=1-gone/fade;
        draw.id=static_cast<std::uint32_t>(gameplay_visuals::LocationKey({hoop.location[0],hoop.location[1],hoop.location[2]}));  // one pattern per hoop
        out.push_back(draw);
    }
    return out;
}
#endif
