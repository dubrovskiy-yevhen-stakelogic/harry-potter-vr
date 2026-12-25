// Scene glue for the sneaking chapter (Lev4_Sneak id 22, Lev4_Sneak2 id 23).
//
// STATUS: included by quest_scene.cpp inside its namespace,
// after quest_lumos_scene.inl. QuestScene::AdvanceChallengeSneak
// (quest_sneak_scene.inl) drives it on kMapSneak rows (ids 22/23). The
// portable logic, hpvr/quest_sneak_session.h, is host-built and tested.
//
// Uses only quest_scene.cpp types: CharacterDraw, MapEventGraph, QuestAudio,
// FrontAssets, GameplayDialogueIndex. Like the other scene .inl files it is
// included inside quest_scene.cpp's namespace, so quest_scene.cpp must include
// "hpvr/quest_sneak_session.h" with its other headers first.

struct SneakRuntime {
    hpvr::quest::sneak::Session session;
    bool loaded=false;
    hpvr::quest::sneak::FloorSurfaces floors;  // rug / wood / stone under Harry
    // guard index -> character_draws index (cutscene doubles share the class)
    std::vector<std::ptrdiff_t> draw_of_guard;
    // Scene frame (ActorLocalPosition): package metres minus the player start,
    // rotated by the player-start yaw. Lev4_Sneak2's PlayerStart1 is yawed.
    std::array<float,3> origin_m{};
    float yaw=0;
    // Guards a running cutscene currently stages (the cutscene owns their draw).
    std::vector<std::int32_t> captured;
    // QuidPlayer ring flyers (Lev4_Sneak RoundTheTower) and their draws.
    // Presentation only: not part of the checkpoint payload.
    std::vector<hpvr::quest::sneak_tower::Flyer> flyers;
    std::vector<std::ptrdiff_t> draw_of_flyer;
    [[nodiscard]] std::array<float,3> ToScene(const hpvr::quest::sneak::Vec3& unreal) const{
        const auto m=hpvr::quest::sneak::ToSceneMeters(unreal);
        return RotateYaw({m[0]-origin_m[0],m[1]-origin_m[1],m[2]-origin_m[2]},yaw);
    }
    [[nodiscard]] hpvr::quest::sneak::Vec3 FromScene(const std::array<float,3>& scene) const{
        const auto m=RotateYaw(scene,-yaw);
        return hpvr::quest::sneak::FromSceneMeters({m[0]+origin_m[0],m[1]+origin_m[1],m[2]+origin_m[2]});
    }
};

inline bool LoadSneakRuntime(SneakRuntime& runtime,const hpvr::wand::Hp1ActorVisualCensus& census,
                             const std::vector<CharacterDraw>& draws,const std::array<float,3>& origin_m={},float yaw=0){
    SneakRuntime next;next.origin_m=origin_m;next.yaw=yaw;
    if(!next.session.Load(census))return false;
    for(const auto& guard:next.session.world().guards()){
        std::ptrdiff_t found=-1;
        for(std::size_t i=0;i<draws.size();++i)if(draws[i].actor_reference==guard.actor_reference){found=static_cast<std::ptrdiff_t>(i);break;}
        next.draw_of_guard.push_back(found);
    }
    // QuidPlayer.PostBeginPlay/Fly: FlyOnPath(Path) from map load.
    std::string flyer_error;
    next.flyers=hpvr::quest::sneak_tower::LoadFlyers(census,{},&flyer_error);
    if(!flyer_error.empty())HPVR_LOGI("[hpvr.quest.sneak.tower] status=FLYER_SKIPPED error=%s",flyer_error.c_str());
    for(const auto& f:next.flyers){
        std::ptrdiff_t found=-1;
        for(std::size_t i=0;i<draws.size();++i)if(draws[i].actor_reference==f.actor_reference){found=static_cast<std::ptrdiff_t>(i);break;}
        next.draw_of_flyer.push_back(found);
    }
    next.loaded=true;runtime=std::move(next);return true;
}

// MapEventKind::actor_trigger hook. Returns true when consumed.
inline bool TriggerSneakActor(SneakRuntime& runtime,std::int32_t reference){
    return runtime.loaded&&runtime.session.OnActorTrigger(reference);
}

// Cutscene capture: a guard that is a track of the running cutscene is left to
// the cutscene runner; when the scene releases it, the AI resumes from the
// staged spot (Teleport/MoveTo) instead of snapping back.
inline void SyncSneakCutsceneCapture(SneakRuntime& runtime,const std::vector<std::int32_t>& staged,
                                     const std::vector<CharacterDraw>& draws){
    if(!runtime.loaded)return;
    auto& world=runtime.session.world();
    for(auto it=runtime.captured.begin();it!=runtime.captured.end();){
        if(std::ranges::find(staged,*it)!=staged.end()){++it;continue;}
        const auto ref=*it;
        for(const auto& g:world.guards())if(g.actor_reference==ref){
            for(const auto& d:draws)if(d.actor_reference==ref){
                const auto spawn=runtime.ToScene(g.spawn);
                const auto at=runtime.FromScene({spawn[0]+d.cutscene_offset[0],spawn[1]+d.cutscene_offset[1],spawn[2]+d.cutscene_offset[2]});
                (void)world.Place(ref,at,g.spawn_yaw-(d.yaw-d.base_yaw));
                break;
            }
            break;
        }
        world.SetCaptured(ref,false);it=runtime.captured.erase(it);
    }
    for(const auto ref:staged){
        if(std::ranges::find(runtime.captured,ref)!=runtime.captured.end())continue;
        if(std::ranges::none_of(world.guards(),[&](const auto& g){return g.actor_reference==ref;}))continue;
        world.SetCaptured(ref,true);runtime.captured.push_back(ref);
    }
}

// The guard's draw is the truth while a scene stages it: World keeps the
// same spot, so no save can bank the spawn of a guard the scene has already moved.
inline bool PlaceGuardAtDraw(SneakRuntime& runtime,std::int32_t ref,const std::vector<CharacterDraw>& draws){
    auto& world=runtime.session.world();
    for(const auto& g:world.guards())if(g.actor_reference==ref)for(const auto& d:draws)if(d.actor_reference==ref){
        const auto at=runtime.FromScene(AddVector(runtime.ToScene(g.spawn),d.cutscene_offset));
        return world.Place(ref,at,g.spawn_yaw-(d.yaw-d.base_yaw));  // scene yaw runs against Unreal yaw
    }
    return false;
}
inline void PlaceCapturedGuards(SneakRuntime& runtime,const std::vector<CharacterDraw>& draws){
    if(runtime.loaded)for(const auto ref:runtime.captured)(void)PlaceGuardAtDraw(runtime,ref,draws);
}
// Restore: older saves were committed while CutScene2 (Lev4_Sneak) still owned Filch0,
// so the bank holds his spawn (on Harry) and the cast record the staged spot. The two
// agree in every sound save; where they do not, the cast record wins. A guard that
// would still stand on Harry goes back to his spawn, or a step away from it.
inline unsigned ReconcileRestoredGuards(SneakRuntime& runtime,std::vector<CharacterDraw>& draws,const std::array<float,3>& player_head_m){
    if(!runtime.loaded)return 0;
    unsigned moved=0;auto& world=runtime.session.world();
    const auto player=runtime.FromScene(AddVector(player_head_m,{0,-kPlayerEyeHeightMeters,0}));
    std::vector<std::int32_t> refs;for(const auto& g:world.guards())refs.push_back(g.actor_reference);
    const auto apart=[&](const hpvr::quest::sneak::Vec3& at){
        return std::abs(at[2]-player[2])>120?1e6F:std::hypot(at[0]-player[0],at[1]-player[1]);};
    for(const auto ref:refs){
        const auto guard=[&]{return *std::ranges::find(world.guards(),ref,&std::decay_t<decltype(world.guards().front())>::actor_reference);};
        const auto draw=std::ranges::find(draws,ref,&CharacterDraw::actor_reference);
        if(draw==draws.end())continue;
        const auto banked=runtime.ToScene(guard().location);
        const auto drawn=AddVector(runtime.ToScene(guard().spawn),draw->cutscene_offset);
        const auto d=SubtractVector(banked,drawn);
        if(std::sqrt(DotVector(d,d))>1.0F&&PlaceGuardAtDraw(runtime,ref,draws)){++moved;
            HPVR_LOGI("[hpvr.quest.sneak] status=GUARD_RECONCILED ref=%d moved_m=%.2f",ref,std::sqrt(DotVector(d,d)));}
        auto g=guard();
        if(apart(g.location)<90){  // 90 uu: both capsules plus an arm
            auto at=g.spawn;
            if(apart(at)<200){const float dx=g.location[0]-player[0],dy=g.location[1]-player[1],length=std::hypot(dx,dy);
                const float x=length>1?dx/length:std::cos(g.yaw),y=length>1?dy/length:std::sin(g.yaw);
                at={player[0]+x*200,player[1]+y*200,g.location[2]};}
            if(world.Place(ref,at,g.yaw)){++moved;
                HPVR_LOGI("[hpvr.quest.sneak] status=GUARD_CLEARED_FROM_PLAYER ref=%d",ref);}
        }
    }
    return moved;
}

struct SneakFrame {
    bool restart=false;      // call BeginChallengeDeath("SNEAK_CAUGHT")
    bool frozen=false;       // block locomotion, jump and casting
    float hand_alpha=1;      // translucent hands/wand
    float opacity=1;         // InvisibleHarry Opacity (cutscene pawn draw)
    std::uint32_t take_beans=0;
};

// A cutscene camera target that is a CutMark riding a Mover (AttachTag): Lev4_Sneak
// CutScene17 'Preface CamMark0' aims at CutMark23, which outsidetowerMarkMover (Mover28,
// AttachTag outsidetowerMark) lifts 384 uu over 8 s. Character targets are left alone.
inline std::array<float,3> AttachedCutsceneTarget(const WorldAudioRuntime& w,const std::vector<DoorDraw>& doors,
                                                  const IntroCutscene& scene,const std::array<float,3>& target){
    for(const auto& loc:scene.locations)if(AsciiFold(loc.alias)==scene.camera_target){
        Matrix4 m{};
        if(target!=loc.position||!AttachedPropTransform(w,doors,loc.actor_reference,loc.position,&m))return target;
        return {m[12],m[13],m[14]};
    }
    return target;
}

// QuidPlayer flight: moves each flyer's draw along its ring, as the
// guards' draws move (offset from the spawn, yaw from the tangent).
inline void AdvanceSneakFlyers(SneakRuntime& runtime,float seconds,std::vector<CharacterDraw>& draws){
    for(std::size_t i=0;i<runtime.flyers.size()&&i<runtime.draw_of_flyer.size();++i){
        auto& f=runtime.flyers[i];hpvr::quest::sneak_tower::Advance(f,seconds);
        const auto index=runtime.draw_of_flyer[i];
        if(index<0||static_cast<std::size_t>(index)>=draws.size())continue;
        auto& draw=draws[static_cast<std::size_t>(index)];
        const auto now=runtime.ToScene(f.location),spawn=runtime.ToScene(f.spawn);
        for(unsigned k=0;k<3;++k)draw.cutscene_offset[k]=now[k]-spawn[k];
        draw.yaw=draw.base_yaw-(f.yaw-f.spawn_yaw);
        if(draw.active_clip!="fly"&&draw.clips.contains("fly")){draw.active_clip="fly";draw.animation_time=0;draw.animation_loop=true;}
    }
}

// player_center_m: player collision centre in scene metres. Audio is
// QuestAudio on device (PlayDialogue / PlayWorldEffect); templated so the
// CPU-only host test can pass a recorder.
template<class Audio>
SneakFrame AdvanceSneakRuntime(SneakRuntime& runtime,float seconds,const std::array<float,3>& player_center_m,
                                      bool aiming,hpvr::quest::sneak::Surface surface,bool in_cutscene,
                                      std::vector<CharacterDraw>& draws,MapEventGraph& graph,Audio& audio,
                                      const FrontAssets& assets,const hpvr::quest::sneak::SightFn& sight={},
                                      const hpvr::quest::sneak::MoveFn& move={}/*wall clip*/){
    namespace sneak=hpvr::quest::sneak;
    SneakFrame frame;
    if(!runtime.loaded)return frame;
    sneak::PlayerInput input;
    input.position=runtime.FromScene(player_center_m);
    input.aiming=aiming;input.surface=surface;input.in_cutscene=in_cutscene;
    const auto out=runtime.session.Advance(seconds,input,sight,move);
    for(const auto& key:out.dialogue_keys)
        if(const auto index=GameplayDialogueIndex(assets,key))(void)audio.PlayDialogue(*index);
    for(const auto& sound:out.sounds){
        const auto dot=sound.find_last_of('.');
        if(const auto index=GameplayDialogueIndex(assets,dot==std::string::npos?sound:sound.substr(dot+1)))
            (void)audio.PlayWorldEffect(*index,.85F);
    }
    for(const auto& tag:out.dispatch_tags)(void)graph.Dispatch(tag);
    const auto& guards=runtime.session.world().guards();
    for(std::size_t i=0;i<guards.size()&&i<runtime.draw_of_guard.size();++i){
        const auto index=runtime.draw_of_guard[i];
        if(index<0||static_cast<std::size_t>(index)>=draws.size())continue;
        auto& draw=draws[static_cast<std::size_t>(index)];
        const auto& g=guards[i];
        if(std::ranges::find(runtime.captured,g.actor_reference)!=runtime.captured.end())continue;
        const auto now=runtime.ToScene(g.location),spawn=runtime.ToScene(g.spawn);
        for(unsigned k=0;k<3;++k)draw.cutscene_offset[k]=now[k]-spawn[k];
        // Scene yaw runs against Unreal yaw (quest_authored_pose.h).
        draw.yaw=draw.base_yaw-(g.yaw-g.spawn_yaw);
        if(draw.active_clip!=g.clip&&draw.clips.contains(g.clip)){draw.active_clip=g.clip;draw.animation_time=0;}
        draw.animation_loop=g.mode!=sneak::Mode::Caught;
    }
    frame.restart=out.restart;frame.frozen=out.freeze_player;frame.hand_alpha=out.hand_alpha;frame.take_beans=out.take_beans;
    frame.opacity=out.opacity;
    AdvanceSneakFlyers(runtime,seconds,draws);
    return frame;
}

// Guard wall clip (retail HitWall): a guard step that crosses world
// collision stops 5 uu short of it, so a RunLocation chase ends at the wall
// (LookAround) instead of walking through it. World::Advance hands it to the
// RunLocation chase only: retail patrol/RuningToStation have no HitWall and walk
// their authored segments (PHYS_Walking). Mrs Norris chases with it too
// (HitWall is in BaseSneakActor); her authored jumps ignore it.
inline bool SneakClipsGuardMoves(const SneakRuntime& runtime){return runtime.loaded;}
template<class RayFn>
hpvr::quest::sneak::Vec3 ClipSneakGuardMove(const SneakRuntime& runtime,const hpvr::quest::sneak::Vec3& from,const hpvr::quest::sneak::Vec3& to,const RayFn& ray){
    const auto a=runtime.ToScene(from),b=runtime.ToScene(to);
    const auto d=SubtractVector(b,a);const float length=std::sqrt(DotVector(d,d));
    if(!(length>.001F))return to;
    const float hit=ray(a,ScaleVector(d,1.0F/length));
    if(!(hit<length))return to;
    const float keep=std::clamp((hit-.1F)/length,0.F,1.F);
    return {from[0]+(to[0]-from[0])*keep,from[1]+(to[1]-from[1])*keep,from[2]+(to[2]-from[2])*keep};
}

// Retail playeraiming (InvisibleHarry/BaseSneakActor): any held or charging
// cast counts, targeted or not; never while tracking is lost, in a cutscene or menu.
inline bool SneakPlayerAiming(bool wand_held,bool charging,bool tracking,bool cutscene,bool front_end){
    return (wand_held||charging)&&tracking&&!cutscene&&!front_end;
}
// Retail FlipendoVaseMing/FlipendoVaseBronze 'break' destroys the vase without
// TriggerEvent, so a broken vase never fires its Event (never lures Filch).
inline bool SneakVaseBreaksSilently(bool sneak_map,bool breakable){return sneak_map&&breakable;}
// ...but a Trigger on its Tag breaks it (waitforspell.Trigger -> 'break').
inline bool SneakVaseBreaksOnTrigger(bool sneak_map,bool breakable){return sneak_map&&breakable;}
// TakeAllBeansTrigger: retail numBeans-=25 (floor 0) on Harry's current total,
// i.e. what the HUD shows, recorded as spent beans so banked stays per-map.
inline void SpendTakeAllBeans(QuestFrontEnd& front){
    front.progress.spent_beans+=std::min(hpvr::quest::sneak::kTakeAllBeansCost,front.ReportValue(0));
}

inline std::string SaveSneakRuntime(const SneakRuntime& runtime){return runtime.loaded?runtime.session.Serialize():std::string{};}
inline bool RestoreSneakRuntime(SneakRuntime& runtime,std::string_view state){
    return runtime.loaded&&runtime.session.Restore(state);
}
