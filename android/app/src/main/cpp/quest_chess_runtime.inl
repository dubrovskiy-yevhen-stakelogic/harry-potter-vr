// QuestScene side of the wizard chess board (quest_chess_scene.inl).
// Runs inside AdvanceChallenge on HasChessBoard maps. Returns false when a
// piece reached Harry and the death transition has started.
bool QuestScene::AdvanceChallengeChess(float step,const std::array<float,3>& body){
    auto& s=*state_;auto& c=s.challenge;auto& k=s.chess;
    s.world_fx.markers.clear();  // rebuilt below during Harry's turn
    if(!k.loaded||k.finished)return true;
    // Cutscenes (CutScene1 briefing, CutScene2 exit) freeze the board.
    if(IsCutscenePlaying()){k.wand_valid=false;return true;}
    auto feet=body;feet[1]-=kPlayerCapsuleHalfHeightMeters;
    chess::FrameInput input;
    input.seconds=step;input.harry=k.frame.PointToUnreal(feet);
    if(k.wand_valid)input.wand=k.frame.RayToUnreal(k.wand_origin,k.wand_direction);
    input.trigger=k.wand_valid&&k.trigger;
    k.wand_valid=false;
    auto frame=k.session.Update(input);
    const bool was_locked=k.locked;
    k.locked=frame.player_locked;
    if(k.locked!=was_locked)HPVR_LOGI("[hpvr.quest.chess] status=%s",k.locked?"BOARD_LOCKED":"BOARD_RELEASED");
    // The logical square is authoritative: the rig follows Harry's square
    // (and his timed move between squares) through the platform transport.
    if(frame.anchor){
        auto delta=SubtractVector(k.frame.PointToScene(*frame.anchor),feet);delta[1]=0;
        if(DotVector(delta,delta)>1e-6F)s.platform_transport=AddVector(s.platform_transport,delta);
    }
    k.highlights=std::move(frame.highlights);k.hovered=frame.hovered;k.hovered_valid=frame.hovered_valid;
    // ChessSelectFlaredSquare markers, PHYS_Trailer ChessTrail, explode() ChessExplo.
    s.world_fx.markers=ChessMarkerGlows(k,k.session.controller().board().centre_z);
    for(std::size_t i=0;i<k.piece_references.size();++i){
        const auto piece=std::ranges::find(frame.pieces,static_cast<int>(i),&chess::PieceDraw::slot);
        if(piece!=frame.pieces.end())world_fx::SetEmitterPosition(s.world_fx,k.piece_references[i],k.frame.PointToScene(piece->position));
        world_fx::SetEmitterEmission(s.world_fx,k.piece_references[i],piece!=frame.pieces.end()&&piece->trail);
    }
    for(const auto& at:frame.explosions)(void)world_fx::SpawnClassBurst(s.world_fx,kChessRuntimeParticles[0],k.frame.PointToScene(at));
    for(const auto slot:ApplyChessPieces(k,frame.pieces,s.character_draws)){
        k.session.OnIdleAnimationEnd(slot);
        for(auto& a:s.character_draws)if(a.actor_reference==k.piece_references[static_cast<std::size_t>(slot)])a.animation_time=0;
    }
    for(const auto& cue:frame.audio){
        const auto split=cue.sound.find_last_of('.');const auto name=cue.sound.substr(split==std::string::npos?0:split+1);
        const auto d=SubtractVector(k.frame.PointToScene(cue.position),s.last_player);const float distance=std::sqrt(DotVector(d,d));
        if(const auto sound=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffect(*sound,.85F/(1+distance*.25F));
    }
    if(frame.rejected)HPVR_LOGI("[hpvr.quest.chess] move=REJECTED");
    if(frame.popup){
        k.popup=std::string(frame.popup->key);k.popup_time=frame.popup->seconds;
        HPVR_LOGI("[hpvr.quest.chess] popup=%s seconds=%.1f",k.popup.c_str(),k.popup_time);
        (void)ShowPrompt(k.popup,k.popup_time); // ingame_help_25 with VR wording
    }
    k.popup_time=std::max(0.0F,k.popup_time-step);
    for(const auto& tag:frame.dispatch){(void)c.graph.Dispatch(tag);c.checkpoint_pending=true;}
    if(frame.finished){k.finished=true;k.locked=false;s.world_fx.markers.clear();HPVR_LOGI("[hpvr.quest.chess] status=BOARD_CLEARED");}
    if(frame.request_death){
        // Retail stateDead runs twice (ChessDeath and the board); the session sends it once.
        s.world_fx.markers.clear();for(const auto ref:k.piece_references)world_fx::SetEmitterEmission(s.world_fx,ref,false);
        k.locked=false;BeginChallengeDeath("CHESS_PIECE");return false;
    }
    return true;
}
// Wand pose -> board pointing ray. While Harry stands on the board the wand
// selects squares instead of casting (retail ChessMode: AltFire is a no-op).
bool QuestScene::UpdateChessWand(const ViewPose& wand,bool tracked,bool held){
    auto& k=state_->chess;
    if(!k.loaded||!k.locked)return false;
    Matrix4 model{};
    k.wand_valid=tracked&&state_->tracking_active&&!state_->frontend.Visible()&&BuildRigidTransform(wand,&model);
    if(k.wand_valid){
        k.wand_direction={-model[8],-model[9],-model[10]};
        k.wand_origin=AddVector({model[12],model[13],model[14]},ScaleVector(k.wand_direction,0.34F));
    }
    k.trigger=held;
    return true;
}
bool QuestScene::ChessLocksPlayer() const{return HasChessBoard(state_->map_id)&&state_->chess.loaded&&state_->chess.locked;}
