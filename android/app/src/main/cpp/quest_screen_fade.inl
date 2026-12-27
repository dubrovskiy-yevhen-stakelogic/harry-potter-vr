// The one full-view quad drawn over the world, the wand and the HUD: death, cutscene black, flashes, the snare's pen.
// Included by quest_scene.cpp after QuestScene::State.

// Colour and opacity of that quad this frame; opacity 0: no quad.
std::array<float,4> QuestScene::ScreenFade()const{
    const auto& s=*state_;
    if(s.death_time>=0)return {0,0,0,std::clamp(s.death_time/.4F,0.0F,1.0F)};
    // TriggeredViewFlash reuses the full-view fade quad (comfort-capped tint).
    const auto tint=world_fx::FlashTint(s.world_fx);  // zero while world-fx drawing is off
    const float black_fade=CutsceneBlackAlpha();  // the one owner of FadeIn/FadeOut, level opening and shot cuts
    if(tint[3]<=.002F&&black_fade<=.002F&&s.snare.pen_fade>.002F)
        return {0,0,0,std::min(s.snare.pen_fade,1.0F)*.9F};  // head outside the closed pen
    // Its own flash model (only fires where world-fx does not own the flash).
    if(tint[3]<=.002F&&black_fade<=.002F)return lumos::FlashTint(s.lumos.flash);
    if(black_fade>=tint[3])return {0,0,0,black_fade};
    return {tint[0]/tint[3],tint[1]/tint[3],tint[2]/tint[3],tint[3]};
}
// The quad hides everything drawn before it: the world behind it needs no draw, no mirror and no reflection history.
bool QuestScene::WorldFullyCovered()const{
    return HPVR_PERF_SWITCH("blackskip",1)&&IsGpuReady()&&ScreenFade()[3]>=1.0F;
}
