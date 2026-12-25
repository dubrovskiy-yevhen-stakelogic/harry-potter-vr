// Quidditch brake and the pause menu are separate inputs, as in retail.
// Retail System/DefUser.ini binds `Z=Button bBroomBrake` and `LeftMouse=AltFire | Button bBroomBrake` (pickup.int
// ingame_help_19 "Press Z to SLOW DOWN") and `Escape=quit` (the menu). The port's broom brake is the B button, which is
// also the front-end back/pause. While Harry flies a Quidditch match (maps 13 and 21, no cutscene, no panel), B is the
// brake only; the pause menu stays on the Menu button (Quest left Menu, desk bench Tab/M). xr_vulkan_smoke.cpp latches
// a B press that started in flight until B is released, so a held brake never opens the menu when the match hands over
// to a cutscene or a panel.
bool QuestScene::QuidditchBrakeOwnsB() const{
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    const auto& s=*state_;
    return HasQuidditchMatch(s.map_id)&&s.quidditch.match&&!s.frontend.Visible()&&!IsCutscenePlaying();
#else
    return false;
#endif
}
