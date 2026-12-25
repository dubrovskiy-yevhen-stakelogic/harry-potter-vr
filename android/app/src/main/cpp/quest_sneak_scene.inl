// QuestScene side of the sneaking chapter (Lev4_Sneak id 22,
// Lev4_Sneak2 id 23; campaign rows with kMapSneak). The portable cloak and
// Filch/Mrs Norris AI live in hpvr/quest_sneak_session.h; quest_sneak_runtime.inl
// binds them to the scene draws, the event graph and QuestAudio.
//
// Called from AdvanceChallenge after the creature step. Returns false when a
// guard caught Harry and the death/reload transition has started
// (retail InvisibleHarry.stateDead -> LoadSelectedSlot).
bool QuestScene::AdvanceChallengeSneak(float step,const std::array<float,3>& body){
    auto& s=*state_;auto& c=s.challenge;
    if(!s.sneak.loaded){s.sneak_frozen=false;s.sneak_hand_alpha=1;s.sneak_opacity=1;return true;}
    // Retail playeraiming: Harry is aiming a spell, whatever (if anything) is
    // targeted. The VR port counts a held wand or a charging cast in any casting
    // mode; UpdateBasicCast has already stored this frame's held state.
    const bool aiming=SneakPlayerAiming(s.wand_was_held,s.basic_cast.charging,s.tracking_active,IsCutscenePlaying(),IsFrontEndVisible());
    // Line of sight against the static world collision, in scene metres.
    const auto& triangles=s.collision_triangles;
    const auto& runtime=s.sneak;
    const sneak::SightFn sight=[&triangles,&runtime](const sneak::Vec3& from,const sneak::Vec3& to){
        const auto a=runtime.ToScene(from),b=runtime.ToScene(to);
        const auto d=SubtractVector(b,a);const float length=std::sqrt(DotVector(d,d));
        return length<=.001F||BasicRayDistance(triangles,a,ScaleVector(d,1.0F/length))>=length-.05F;
    };
    // Guards staged by the running cutscene belong to it (Filch0-7, SneakNorris*).
    std::vector<std::int32_t> staged;
    if(s.intro_cutscene.playing)for(const auto& track:s.intro_cutscene.tracks)if(!track.camera&&track.actor_reference)staged.push_back(track.actor_reference);
    SyncSneakCutsceneCapture(s.sneak,staged,s.character_draws);
    PlaceCapturedGuards(s.sneak,s.character_draws);  // a save during the scene banks the staged spot
    // Rug steps are heard at 64 uu, stone and wood at 192; a mover reads as stone.
    const auto surface=s.sneak.floors.Under(s.sneak.FromScene(body));
    if(surface!=s.sneak_surface)HPVR_LOGI("[hpvr.quest.sneak] floor=%u",static_cast<unsigned>(s.sneak_surface=surface));
    // Guard chases are clipped against the static world (retail HitWall).
    sneak::MoveFn move;
    if(SneakClipsGuardMoves(runtime))move=[&triangles,&runtime](const sneak::Vec3& from,const sneak::Vec3& to){
        return ClipSneakGuardMove(runtime,from,to,[&triangles](const std::array<float,3>& origin,const std::array<float,3>& direction){
            return BasicRayDistance(triangles,origin,direction);});
    };
    const auto frame=AdvanceSneakRuntime(s.sneak,step,body,aiming,surface,IsCutscenePlaying(),
        s.character_draws,c.graph,s.audio,s.frontend.assets,sight,move);
    s.sneak_frozen=frame.frozen;s.sneak_hand_alpha=frame.hand_alpha;s.sneak_opacity=frame.opacity;
    // TakeAllBeansTrigger (Lev4_Sneak2 bean room): -25 of Harry's current total
    // (banked + this map's pickups), clamped at 0; spent like Fred's merchant.
    for(std::uint32_t i=0;i<frame.take_beans;++i){SpendTakeAllBeans(s.frontend);c.checkpoint_pending=true;}
    if(frame.restart){
        HPVR_LOGI("[hpvr.quest.sneak] status=CAUGHT reload=LAST_SAVE");
        s.sneak_frozen=false;
        BeginChallengeDeath("SNEAK_CAUGHT");
        return false;
    }
    return true;
}
