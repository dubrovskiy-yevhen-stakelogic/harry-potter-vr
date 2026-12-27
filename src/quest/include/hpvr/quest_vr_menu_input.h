#pragma once
// What the frame loop does with the controllers around the VR menu, without OpenXR, so that tests run the same steps.
// `state` is the state of xr_vulkan_smoke.cpp. Order in a frame: ReadMenuButton, HideCarried, the front end, KeepFromGame.
#include "hpvr/quest_view.h"
#include "hpvr/quest_vr_menu.h"
namespace hpvr::quest::vrmenu {
// The game's own Menu press and the VR menu, from the raw buttons of this sample.
// Fills vr_menu_requested, back_held and the sample for the menu pages, except the left trigger, X and Y.
void ReadMenuButton(auto& state,const LocomotionInput& sticks,bool focused,bool menu_pressed,const std::array<float,2>& grips,std::int64_t now_ms){
    auto& m=state.menu;
    const auto press=m.button.Update(focused,menu_pressed,grips[0],grips[1],now_ms);
    const bool b_pressed=state.back_held;
    state.vr_menu_requested=press.toggle;
#if defined(_WIN32)
    // SteamVR may keep the left Menu button for itself: both grips + B opens the VR menu too.
    if(state.vr_chord.Update(focused,b_pressed,grips[0],grips[1]))state.vr_menu_requested=true;
    const bool b=b_pressed&&!state.vr_chord.consumed;
#else
    const bool b=b_pressed;
#endif
    state.back_held=b||press.tap;
    m.tap=press.tap;
    Input sample;
    if(sticks.move_active)sample.left={sticks.move_x,sticks.move_y};
    if(sticks.turn_active)sample.right={sticks.turn_x,sticks.turn_y};
    sample.right_trigger=state.trigger_value;
    sample.a=state.jump_held;sample.b=b;sample.tap=press.tap;sample.now_ms=now_ms;
    m.sample=sample;
}
// Another program came in front: what is down now does nothing until it was let go.
void ForgetPresses(auto& state){state.menu.button={};state.menu.sample={};state.menu.tap=false;state.vr_chord={};}

std::array<bool,Carry::kControls> HeldControls(const auto& state,const LocomotionInput& sticks){
    return {std::hypot(sticks.move_x,sticks.move_y)>.18F,std::hypot(sticks.turn_x,sticks.turn_y)>.18F,
        state.trigger_value>.15F||state.cast_held,state.jump_held,state.back_held||state.brake_held};
}
void HideControls(auto& state,const std::array<bool,Carry::kControls>& hidden,LocomotionInput* sticks,bool* cast_held){
    if(hidden[Carry::MoveStick]){sticks->move_x=sticks->move_y=0;state.sprint_enabled=sticks->sprint=false;}
    if(hidden[Carry::TurnStick])sticks->turn_x=sticks->turn_y=0;
    if(hidden[Carry::Trigger]){state.trigger_value=0;state.cast_held=*cast_held=false;}
    if(hidden[Carry::Jump])state.jump_held=false;
    if(hidden[Carry::Back])state.back_held=state.brake_held=false;
}
// With the new sample: what is still held since the menu stays hidden, what was let go is free again.
void HideCarried(auto& state,LocomotionInput* sticks,bool* cast_held){
    HideControls(state,state.menu.carry.Filter(HeldControls(state,*sticks)),sticks,cast_held);
}
// After the front end, in every frame in which the menu was or is open.
void KeepFromGame(auto& state,LocomotionInput* sticks,bool* cast_held){
    state.menu.carry.Hold(HeldControls(state,*sticks));
    HideControls(state,state.menu.carry.held,sticks,cast_held);
}
} // namespace hpvr::quest::vrmenu
